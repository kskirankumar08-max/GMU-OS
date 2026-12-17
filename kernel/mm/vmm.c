#include "vmm.h"
#include "pmm.h"

extern uint8_t _kernel_start[];
extern uint8_t _kernel_end[];

static vmm_stats_t vmm_stats;

void vmm_invlpg(uint64_t virt)
{
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
}

uint64_t vmm_get_active_cr3(void)
{
    uint64_t cr3_val;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3_val));
    return cr3_val;
}

void vmm_switch_pml4(uint64_t pml4_phys)
{
    __asm__ volatile (
        "mov %0, %%cr3\n\t"
        : : "r"(pml4_phys) : "memory"
    );
}

uint64_t vmm_get_kernel_pml4(void)
{
    return vmm_stats.kernel_pml4_phys;
}

const vmm_stats_t *vmm_get_stats(void)
{
    return &vmm_stats;
}

int vmm_map_page(uint64_t pml4_phys, uint64_t virt, uint64_t phys, uint64_t flags)
{
    virt &= VMM_PAGE_MASK;
    phys &= VMM_PAGE_MASK;

    uint64_t pml4_idx = VMM_PML4_INDEX(virt);
    uint64_t pdpt_idx = VMM_PDPT_INDEX(virt);
    uint64_t pd_idx   = VMM_PD_INDEX(virt);
    uint64_t pt_idx   = VMM_PT_INDEX(virt);

    vmm_page_table_t *pml4 = (vmm_page_table_t *)pml4_phys;

    /* 1. Walk or allocate PDPT */
    if (!(pml4->entries[pml4_idx] & VMM_FLAG_PRESENT)) {
        void *new_pdpt = pmm_alloc_block();
        if (!new_pdpt) return -1;
        for (int i = 0; i < 512; i++) {
            ((vmm_page_table_t *)new_pdpt)->entries[i] = 0;
        }
        pml4->entries[pml4_idx] = (uint64_t)new_pdpt | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | (flags & VMM_FLAG_USER);
        vmm_stats.page_tables_allocated++;
    }
    vmm_page_table_t *pdpt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pml4->entries[pml4_idx]);

    /* 2. Walk or allocate PD */
    if (!(pdpt->entries[pdpt_idx] & VMM_FLAG_PRESENT)) {
        void *new_pd = pmm_alloc_block();
        if (!new_pd) return -1;
        for (int i = 0; i < 512; i++) {
            ((vmm_page_table_t *)new_pd)->entries[i] = 0;
        }
        pdpt->entries[pdpt_idx] = (uint64_t)new_pd | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | (flags & VMM_FLAG_USER);
        vmm_stats.page_tables_allocated++;
    }
    vmm_page_table_t *pd = (vmm_page_table_t *)VMM_ENTRY_ADDR(pdpt->entries[pdpt_idx]);

    /* 3. Walk or allocate PT */
    if (!(pd->entries[pd_idx] & VMM_FLAG_PRESENT)) {
        void *new_pt = pmm_alloc_block();
        if (!new_pt) return -1;
        for (int i = 0; i < 512; i++) {
            ((vmm_page_table_t *)new_pt)->entries[i] = 0;
        }
        pd->entries[pd_idx] = (uint64_t)new_pt | VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | (flags & VMM_FLAG_USER);
        vmm_stats.page_tables_allocated++;
    }
    vmm_page_table_t *pt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pd->entries[pd_idx]);

    /* 4. Set Page Table Entry - Unique Present Mapping Guard */
    int was_present = (pt->entries[pt_idx] & VMM_FLAG_PRESENT) != 0;
    int will_be_present = (flags & VMM_FLAG_PRESENT) != 0;

    pt->entries[pt_idx] = phys | flags;

    if (!was_present && will_be_present) {
        vmm_stats.mapped_pages_count++;
    } else if (was_present && !will_be_present) {
        if (vmm_stats.mapped_pages_count > 0) {
            vmm_stats.mapped_pages_count--;
        }
    }

    vmm_invlpg(virt);
    return 0;
}

int vmm_map_range(uint64_t pml4_phys, uint64_t virt_start, uint64_t phys_start, uint64_t size_bytes, uint64_t flags)
{
    if (size_bytes == 0) return 0;

    uint64_t pages = (size_bytes + VMM_PAGE_SIZE - 1) / VMM_PAGE_SIZE;
    for (uint64_t i = 0; i < pages; i++) {
        uint64_t v = virt_start + (i * VMM_PAGE_SIZE);
        uint64_t p = phys_start + (i * VMM_PAGE_SIZE);
        if (vmm_map_page(pml4_phys, v, p, flags) != 0) {
            return -1;
        }
    }
    return 0;
}

int vmm_unmap_page(uint64_t pml4_phys, uint64_t virt)
{
    virt &= VMM_PAGE_MASK;
    uint64_t pml4_idx = VMM_PML4_INDEX(virt);
    uint64_t pdpt_idx = VMM_PDPT_INDEX(virt);
    uint64_t pd_idx   = VMM_PD_INDEX(virt);
    uint64_t pt_idx   = VMM_PT_INDEX(virt);

    vmm_page_table_t *pml4 = (vmm_page_table_t *)pml4_phys;
    if (!(pml4->entries[pml4_idx] & VMM_FLAG_PRESENT)) return -1;
    vmm_page_table_t *pdpt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pml4->entries[pml4_idx]);

    if (!(pdpt->entries[pdpt_idx] & VMM_FLAG_PRESENT)) return -1;
    vmm_page_table_t *pd = (vmm_page_table_t *)VMM_ENTRY_ADDR(pdpt->entries[pdpt_idx]);

    if (!(pd->entries[pd_idx] & VMM_FLAG_PRESENT)) return -1;
    vmm_page_table_t *pt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pd->entries[pd_idx]);

    if (!(pt->entries[pt_idx] & VMM_FLAG_PRESENT)) return -1;

    pt->entries[pt_idx] = 0;
    if (vmm_stats.mapped_pages_count > 0) {
        vmm_stats.mapped_pages_count--;
    }

    vmm_invlpg(virt);
    return 0;
}

uint64_t vmm_virt_to_phys(uint64_t pml4_phys, uint64_t virt)
{
    uint64_t offset = virt & (VMM_PAGE_SIZE - 1);
    virt &= VMM_PAGE_MASK;

    uint64_t pml4_idx = VMM_PML4_INDEX(virt);
    uint64_t pdpt_idx = VMM_PDPT_INDEX(virt);
    uint64_t pd_idx   = VMM_PD_INDEX(virt);
    uint64_t pt_idx   = VMM_PT_INDEX(virt);

    vmm_page_table_t *pml4 = (vmm_page_table_t *)pml4_phys;
    if (!(pml4->entries[pml4_idx] & VMM_FLAG_PRESENT)) return 0;
    vmm_page_table_t *pdpt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pml4->entries[pml4_idx]);

    if (!(pdpt->entries[pdpt_idx] & VMM_FLAG_PRESENT)) return 0;
    vmm_page_table_t *pd = (vmm_page_table_t *)VMM_ENTRY_ADDR(pdpt->entries[pdpt_idx]);

    if (!(pd->entries[pd_idx] & VMM_FLAG_PRESENT)) return 0;
    vmm_page_table_t *pt = (vmm_page_table_t *)VMM_ENTRY_ADDR(pd->entries[pd_idx]);

    if (!(pt->entries[pt_idx] & VMM_FLAG_PRESENT)) return 0;

    return VMM_ENTRY_ADDR(pt->entries[pt_idx]) | offset;
}

void vmm_init(const gmu_boot_info_t *boot_info)
{
    vmm_stats.inherited_cr3 = vmm_get_active_cr3();
    vmm_stats.mapped_pages_count = 0;
    vmm_stats.page_tables_allocated = 0;

    /* 1. Allocate root PML4 table for the kernel */
    void *new_pml4 = pmm_alloc_block();
    vmm_page_table_t *pml4 = (vmm_page_table_t *)new_pml4;
    for (int i = 0; i < 512; i++) {
        pml4->entries[i] = 0;
    }
    vmm_stats.kernel_pml4_phys = (uint64_t)new_pml4;
    vmm_stats.page_tables_allocated = 1;

    /* 2. Map Low 1 MiB (IVT, BDA, EBDA, ROMs): Present, Writable */
    vmm_map_range(vmm_stats.kernel_pml4_phys, 0x00000000ULL, 0x00000000ULL, 0x00100000ULL, VMM_FLAGS_KERNEL_DATA);

    /* 3. Map all detected physical RAM identity-mapped */
    const pmm_stats_t *pstats = pmm_get_stats();
    uint64_t ram_size = pstats->highest_page * VMM_PAGE_SIZE;
    if (ram_size > 0x100000000ULL) {
        ram_size = 0x100000000ULL; /* Cap to 4 GiB */
    }

    /* Map RAM above 1MB up to top of memory */
    if (ram_size > 0x00100000ULL) {
        vmm_map_range(vmm_stats.kernel_pml4_phys, 0x00100000ULL, 0x00100000ULL, ram_size - 0x00100000ULL, VMM_FLAGS_KERNEL_DATA);
    }

    /* 4. Ensure Kernel Code has Executable flag (NX = 0) */
    uint64_t kstart = (uint64_t)_kernel_start;
    uint64_t kend = (uint64_t)_kernel_end;
    vmm_map_range(vmm_stats.kernel_pml4_phys, kstart, kstart, kend - kstart, VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE);

    /* 5. Map Framebuffer MMIO range: Present, Writable, PCD, PWT, NX */
    vmm_map_range(vmm_stats.kernel_pml4_phys,
                  boot_info->fb.fb_base,
                  boot_info->fb.fb_base,
                  boot_info->fb.fb_size,
                  VMM_FLAGS_KERNEL_MMIO);

    /* 6. Map UEFI Boot Info and Memory Map buffer */
    vmm_map_range(vmm_stats.kernel_pml4_phys,
                  (uint64_t)boot_info,
                  (uint64_t)boot_info,
                  sizeof(gmu_boot_info_t),
                  VMM_FLAGS_KERNEL_DATA);

    vmm_map_range(vmm_stats.kernel_pml4_phys,
                  boot_info->mmap_addr,
                  boot_info->mmap_addr,
                  boot_info->mmap_size,
                  VMM_FLAGS_KERNEL_DATA);

    /* 7. SAFE ATOMIC CR3 SWITCH: Hand over to independent kernel page tables */
    vmm_switch_pml4(vmm_stats.kernel_pml4_phys);
}

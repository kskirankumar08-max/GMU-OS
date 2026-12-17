#ifndef GMU_KERNEL_VMM_H
#define GMU_KERNEL_VMM_H

#include <stdint.h>
#include <stddef.h>
#include "include/bootinfo.h"

#define VMM_PAGE_SIZE           4096ULL
#define VMM_PAGE_MASK           (~(VMM_PAGE_SIZE - 1))

/* Paging Flags */
#define VMM_FLAG_PRESENT        (1ULL << 0)
#define VMM_FLAG_WRITABLE       (1ULL << 1)
#define VMM_FLAG_USER           (1ULL << 2)
#define VMM_FLAG_PWT            (1ULL << 3)
#define VMM_FLAG_PCD            (1ULL << 4)
#define VMM_FLAG_ACCESSED       (1ULL << 5)
#define VMM_FLAG_DIRTY          (1ULL << 6)
#define VMM_FLAG_HUGE           (1ULL << 7)
#define VMM_FLAG_GLOBAL         (1ULL << 8)
#define VMM_FLAG_NX             (1ULL << 63)

/* Standard Kernel Mapping Combinations */
#define VMM_FLAGS_KERNEL_CODE   (VMM_FLAG_PRESENT)
#define VMM_FLAGS_KERNEL_DATA   (VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_NX)
#define VMM_FLAGS_KERNEL_MMIO   (VMM_FLAG_PRESENT | VMM_FLAG_WRITABLE | VMM_FLAG_PCD | VMM_FLAG_PWT | VMM_FLAG_NX)

/* Page Table Index Extraction */
#define VMM_PML4_INDEX(vaddr)   (((vaddr) >> 39) & 0x1FFULL)
#define VMM_PDPT_INDEX(vaddr)   (((vaddr) >> 30) & 0x1FFULL)
#define VMM_PD_INDEX(vaddr)     (((vaddr) >> 21) & 0x1FFULL)
#define VMM_PT_INDEX(vaddr)     (((vaddr) >> 12) & 0x1FFULL)
#define VMM_ENTRY_ADDR(entry)   ((entry) & 0x000FFFFFFFFFF000ULL)

typedef struct {
    uint64_t entries[512];
} __attribute__((aligned(VMM_PAGE_SIZE))) vmm_page_table_t;

typedef struct {
    uint64_t inherited_cr3;
    uint64_t kernel_pml4_phys;
    uint64_t mapped_pages_count;
    uint64_t page_tables_allocated;
} vmm_stats_t;

void vmm_init(const gmu_boot_info_t *boot_info);
int vmm_map_page(uint64_t pml4_phys, uint64_t virt, uint64_t phys, uint64_t flags);
int vmm_map_range(uint64_t pml4_phys, uint64_t virt_start, uint64_t phys_start, uint64_t size_bytes, uint64_t flags);
int vmm_unmap_page(uint64_t pml4_phys, uint64_t virt);
uint64_t vmm_virt_to_phys(uint64_t pml4_phys, uint64_t virt);
void vmm_invlpg(uint64_t virt);

uint64_t vmm_get_kernel_pml4(void);
void vmm_switch_pml4(uint64_t pml4_phys);
uint64_t vmm_get_active_cr3(void);
const vmm_stats_t *vmm_get_stats(void);

#endif /* GMU_KERNEL_VMM_H */

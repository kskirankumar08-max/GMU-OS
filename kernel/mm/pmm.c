#include "pmm.h"

extern uint8_t _kernel_start[];
extern uint8_t _kernel_end[];

static uint64_t pmm_bitmap[PMM_BITMAP_WORDS];
static pmm_stats_t pmm_stats;

static inline void pmm_set_bit(uint64_t page)
{
    if (page < PMM_MAX_PAGES) {
        pmm_bitmap[page / 64] |= (1ULL << (page % 64));
    }
}

static inline void pmm_clear_bit(uint64_t page)
{
    if (page < PMM_MAX_PAGES) {
        pmm_bitmap[page / 64] &= ~(1ULL << (page % 64));
    }
}

static inline int pmm_test_bit(uint64_t page)
{
    if (page >= PMM_MAX_PAGES) {
        return 1;
    }
    return (pmm_bitmap[page / 64] & (1ULL << (page % 64))) != 0;
}

static void pmm_reserve_range(uint64_t start_addr, uint64_t length_bytes)
{
    if (length_bytes == 0) return;

    uint64_t start_page = start_addr / PAGE_SIZE;
    uint64_t end_page = (start_addr + length_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    for (uint64_t p = start_page; p < end_page && p < PMM_MAX_PAGES; p++) {
        if (!pmm_test_bit(p)) {
            pmm_set_bit(p);
            pmm_stats.used_frames++;
            if (pmm_stats.free_frames > 0) {
                pmm_stats.free_frames--;
            }
            if (pmm_stats.usable_memory_bytes >= PAGE_SIZE) {
                pmm_stats.usable_memory_bytes -= PAGE_SIZE;
            }
            pmm_stats.kernel_reserved_frames++;
        }
    }
}

void pmm_init(const gmu_boot_info_t *boot_info)
{
    /* 1. Mark ALL memory as reserved/used initially */
    for (uint64_t i = 0; i < PMM_BITMAP_WORDS; i++) {
        pmm_bitmap[i] = 0xFFFFFFFFFFFFFFFFULL;
    }

    pmm_stats.total_memory_bytes = boot_info->total_ram_bytes;
    pmm_stats.usable_memory_bytes = 0;
    pmm_stats.total_frames = 0;
    pmm_stats.free_frames = 0;
    pmm_stats.used_frames = 0;
    pmm_stats.reserved_frames = 0;
    pmm_stats.highest_page = 0;
    pmm_stats.firmware_reserved_frames = 0;
    pmm_stats.kernel_reserved_frames = 0;

    /* 2. Traverse UEFI memory map and mark usable segments as free (0) */
    uint64_t desc_size = boot_info->mmap_desc_size;
    uint64_t desc_count = boot_info->mmap_size / desc_size;

    for (uint64_t i = 0; i < desc_count; i++) {
        const gmu_mem_desc_t *desc = (const gmu_mem_desc_t *)(boot_info->mmap_addr + (i * desc_size));
        
        uint64_t start_page = desc->physical_start / PAGE_SIZE;
        uint64_t page_count = desc->number_of_pages;
        uint64_t end_page = start_page + page_count;

        if (end_page > pmm_stats.highest_page && end_page <= PMM_MAX_PAGES) {
            pmm_stats.highest_page = end_page;
        }

        /* Usable types: Conventional (7), BootServicesCode (3), BootServicesData (4) */
        if (desc->type == 7 || desc->type == 3 || desc->type == 4) {
            for (uint64_t p = start_page; p < end_page && p < PMM_MAX_PAGES; p++) {
                pmm_clear_bit(p);
                pmm_stats.free_frames++;
                pmm_stats.usable_memory_bytes += PAGE_SIZE;
            }
        }
    }

    pmm_stats.total_frames = pmm_stats.highest_page;
    pmm_stats.used_frames = pmm_stats.total_frames - pmm_stats.free_frames;
    pmm_stats.firmware_reserved_frames = pmm_stats.used_frames;

    /* 3. Explicitly reserve critical regions */
    /* 3A: First 1 MiB (IVT, BDA, EBDA, Video/BIOS ROMs) */
    pmm_reserve_range(0x00000000ULL, 0x00100000ULL);

    /* 3B: Kernel Image and BSS / Stack */
    uint64_t kstart = (uint64_t)_kernel_start;
    uint64_t kend = (uint64_t)_kernel_end;
    pmm_reserve_range(kstart, kend - kstart);

    /* 3C: UEFI Boot Info & Memory Map Buffer */
    pmm_reserve_range((uint64_t)boot_info, sizeof(gmu_boot_info_t));
    pmm_reserve_range(boot_info->mmap_addr, boot_info->mmap_size);

    /* 3D: Framebuffer (if within 4 GiB range) */
    if (boot_info->fb.fb_base < PMM_MAX_MEMORY) {
        pmm_reserve_range(boot_info->fb.fb_base, boot_info->fb.fb_size);
    }

    /* 3E: Inherited active UEFI page tables hierarchy (CR3 and surrounding tables) */
    uint64_t inherited_cr3 = 0;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(inherited_cr3));
    if (inherited_cr3 != 0) {
        uint64_t pt_base = inherited_cr3 & ~0xFFFFFULL;
        pmm_reserve_range(pt_base, 0x100000ULL); /* 1 MiB containing UEFI page tables */
    }

    pmm_stats.reserved_frames = pmm_stats.used_frames;
}

void *pmm_alloc_block(void)
{
    for (uint64_t w = 0; w < (pmm_stats.highest_page / 64) + 1 && w < PMM_BITMAP_WORDS; w++) {
        if (pmm_bitmap[w] != 0xFFFFFFFFFFFFFFFFULL) {
            int bit = __builtin_ctzll(~pmm_bitmap[w]);
            uint64_t page = w * 64 + bit;

            if (page >= pmm_stats.highest_page) {
                return 0; /* Out of memory */
            }

            pmm_set_bit(page);
            pmm_stats.used_frames++;
            if (pmm_stats.free_frames > 0) {
                pmm_stats.free_frames--;
            }
            if (pmm_stats.usable_memory_bytes >= PAGE_SIZE) {
                pmm_stats.usable_memory_bytes -= PAGE_SIZE;
            }

            return (void *)(page * PAGE_SIZE);
        }
    }
    return 0; /* Exhausted */
}

void pmm_free_block(void *ptr)
{
    uint64_t addr = (uint64_t)ptr;
    if (addr % PAGE_SIZE != 0 || addr >= PMM_MAX_MEMORY) {
        return;
    }

    uint64_t page = addr / PAGE_SIZE;
    if (!pmm_test_bit(page)) {
        return; /* Already free */
    }

    pmm_clear_bit(page);
    if (pmm_stats.used_frames > 0) {
        pmm_stats.used_frames--;
    }
    pmm_stats.free_frames++;
    pmm_stats.usable_memory_bytes += PAGE_SIZE;
}

void *pmm_alloc_blocks(size_t count)
{
    if (count == 0) return 0;
    if (count == 1) return pmm_alloc_block();

    uint64_t consecutive = 0;
    uint64_t start_page = 0;

    for (uint64_t p = 0; p < pmm_stats.highest_page; p++) {
        if (!pmm_test_bit(p)) {
            if (consecutive == 0) {
                start_page = p;
            }
            consecutive++;
            if (consecutive == count) {
                /* Allocate all */
                for (uint64_t k = start_page; k < start_page + count; k++) {
                    pmm_set_bit(k);
                }
                pmm_stats.used_frames += count;
                if (pmm_stats.free_frames >= count) {
                    pmm_stats.free_frames -= count;
                } else {
                    pmm_stats.free_frames = 0;
                }
                if (pmm_stats.usable_memory_bytes >= count * PAGE_SIZE) {
                    pmm_stats.usable_memory_bytes -= count * PAGE_SIZE;
                } else {
                    pmm_stats.usable_memory_bytes = 0;
                }
                return (void *)(start_page * PAGE_SIZE);
            }
        } else {
            consecutive = 0;
        }
    }

    return 0; /* No contiguous block available */
}

void pmm_free_blocks(void *ptr, size_t count)
{
    uint64_t addr = (uint64_t)ptr;
    if (addr % PAGE_SIZE != 0 || count == 0) return;

    for (size_t i = 0; i < count; i++) {
        pmm_free_block((void *)(addr + (i * PAGE_SIZE)));
    }
}

const pmm_stats_t *pmm_get_stats(void)
{
    return &pmm_stats;
}

int pmm_is_block_free(uint64_t paddr)
{
    uint64_t page = paddr / PAGE_SIZE;
    return !pmm_test_bit(page);
}

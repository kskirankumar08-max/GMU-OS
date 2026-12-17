#ifndef GMU_KERNEL_PMM_H
#define GMU_KERNEL_PMM_H

#include <stdint.h>
#include <stddef.h>
#include "include/bootinfo.h"

#define PAGE_SIZE 4096ULL
#define PAGE_SHIFT 12ULL

/* Max physical memory supported by bitmap: 4 GiB (1,048,576 pages) */
#define PMM_MAX_MEMORY       0x100000000ULL
#define PMM_MAX_PAGES        (PMM_MAX_MEMORY / PAGE_SIZE)
#define PMM_BITMAP_WORDS     (PMM_MAX_PAGES / 64)

typedef struct {
    uint64_t total_memory_bytes;
    uint64_t usable_memory_bytes;
    uint64_t total_frames;
    uint64_t free_frames;
    uint64_t used_frames;
    uint64_t reserved_frames;
    uint64_t highest_page;
    uint64_t firmware_reserved_frames;
    uint64_t kernel_reserved_frames;
} pmm_stats_t;

void pmm_init(const gmu_boot_info_t *boot_info);
void *pmm_alloc_block(void);
void pmm_free_block(void *ptr);
void *pmm_alloc_blocks(size_t count);
void pmm_free_blocks(void *ptr, size_t count);

const pmm_stats_t *pmm_get_stats(void);
int pmm_is_block_free(uint64_t paddr);

#endif /* GMU_KERNEL_PMM_H */

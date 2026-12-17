#include "heap.h"
#include "vmm.h"
#include "pmm.h"

static heap_block_t *first_block = 0;
static heap_stats_t  heap_stats;
static uint64_t      current_heap_end = 0;

static inline size_t align16(size_t s)
{
    return (s + 15) & ~15ULL;
}

void kheap_init(void)
{
    uint64_t pages = KERNEL_HEAP_INITIAL_SIZE / VMM_PAGE_SIZE;
    uint64_t pml4 = vmm_get_kernel_pml4();

    /* 1. Allocate and map initial physical pages for virtual heap space */
    for (uint64_t i = 0; i < pages; i++) {
        void *pframe = pmm_alloc_block();
        if (!pframe) {
            return; /* Out of physical memory */
        }
        uint64_t vaddr = KERNEL_HEAP_START + (i * VMM_PAGE_SIZE);
        vmm_map_page(pml4, vaddr, (uint64_t)pframe, VMM_FLAGS_KERNEL_DATA);
    }

    current_heap_end = KERNEL_HEAP_START + KERNEL_HEAP_INITIAL_SIZE;

    /* 2. Initialize first single large free block */
    first_block = (heap_block_t *)KERNEL_HEAP_START;
    first_block->magic = HEAP_MAGIC_FREE;
    first_block->size  = KERNEL_HEAP_INITIAL_SIZE - sizeof(heap_block_t);
    first_block->next  = 0;
    first_block->prev  = 0;

    heap_stats.total_heap_bytes = first_block->size;
    heap_stats.used_heap_bytes  = 0;
    heap_stats.free_heap_bytes  = first_block->size;
    heap_stats.alloc_count      = 0;
    heap_stats.free_count       = 0;
}

void *kmalloc(size_t size)
{
    if (size == 0) return 0;

    size = align16(size);
    heap_block_t *curr = first_block;

    while (curr) {
        if (curr->magic == HEAP_MAGIC_FREE && curr->size >= size) {
            /* Can we split this block? Need room for split header + 16-byte payload */
            if (curr->size >= size + sizeof(heap_block_t) + 16) {
                heap_block_t *split = (heap_block_t *)((uint8_t *)curr + sizeof(heap_block_t) + size);
                split->magic = HEAP_MAGIC_FREE;
                split->size  = curr->size - size - sizeof(heap_block_t);
                split->next  = curr->next;
                split->prev  = curr;

                if (split->next) {
                    split->next->prev = split;
                }
                curr->next = split;
                curr->size = size;
            }

            curr->magic = HEAP_MAGIC_ALLOC;
            heap_stats.used_heap_bytes += curr->size;
            if (heap_stats.free_heap_bytes >= curr->size) {
                heap_stats.free_heap_bytes -= curr->size;
            } else {
                heap_stats.free_heap_bytes = 0;
            }
            heap_stats.alloc_count++;

            return (void *)((uint8_t *)curr + sizeof(heap_block_t));
        }
        curr = curr->next;
    }

    /* Out of heap memory */
    return 0;
}

void kfree(void *ptr)
{
    if (!ptr) return;

    uint64_t addr = (uint64_t)ptr;
    if (addr < KERNEL_HEAP_START + sizeof(heap_block_t) || addr >= current_heap_end) {
        return; /* Invalid pointer */
    }

    heap_block_t *block = (heap_block_t *)((uint8_t *)ptr - sizeof(heap_block_t));

    /* Verify allocation magic (guards against corruption and double-free) */
    if (block->magic != HEAP_MAGIC_ALLOC) {
        return;
    }

    block->magic = HEAP_MAGIC_FREE;
    if (heap_stats.used_heap_bytes >= block->size) {
        heap_stats.used_heap_bytes -= block->size;
    }
    heap_stats.free_heap_bytes += block->size;
    heap_stats.free_count++;

    /* Coalesce with forward adjacent block if free */
    if (block->next && block->next->magic == HEAP_MAGIC_FREE) {
        block->size += sizeof(heap_block_t) + block->next->size;
        block->next = block->next->next;
        if (block->next) {
            block->next->prev = block;
        }
    }

    /* Coalesce with backward adjacent block if free */
    if (block->prev && block->prev->magic == HEAP_MAGIC_FREE) {
        block->prev->size += sizeof(heap_block_t) + block->size;
        block->prev->next = block->next;
        if (block->next) {
            block->next->prev = block->prev;
        }
    }
}

void *krealloc(void *ptr, size_t new_size)
{
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) {
        kfree(ptr);
        return 0;
    }

    heap_block_t *block = (heap_block_t *)((uint8_t *)ptr - sizeof(heap_block_t));
    if (block->magic != HEAP_MAGIC_ALLOC) {
        return 0;
    }

    new_size = align16(new_size);
    if (block->size >= new_size) {
        return ptr; /* Current capacity sufficient */
    }

    void *new_ptr = kmalloc(new_size);
    if (!new_ptr) return 0;

    /* Copy existing contents */
    uint8_t *src = (uint8_t *)ptr;
    uint8_t *dst = (uint8_t *)new_ptr;
    size_t copy_len = (block->size < new_size) ? block->size : new_size;
    for (size_t i = 0; i < copy_len; i++) {
        dst[i] = src[i];
    }

    kfree(ptr);
    return new_ptr;
}

const heap_stats_t *kheap_get_stats(void)
{
    return &heap_stats;
}

#ifndef GMU_KERNEL_HEAP_H
#define GMU_KERNEL_HEAP_H

#include <stdint.h>
#include <stddef.h>

#define KERNEL_HEAP_START        0x0000000040000000ULL /* 1 GiB virtual boundary */
#define KERNEL_HEAP_INITIAL_SIZE (1024 * 1024ULL)       /* 1 MiB initial capacity */
#define KERNEL_HEAP_MAX_SIZE     (64 * 1024 * 1024ULL)  /* 64 MiB maximum capacity */

#define HEAP_MAGIC_ALLOC         0x474D5541ULL         /* "GMUA" */
#define HEAP_MAGIC_FREE          0x474D5546ULL         /* "GMUF" */

typedef struct heap_block {
    uint64_t magic;              /* HEAP_MAGIC_ALLOC or HEAP_MAGIC_FREE */
    uint64_t size;               /* Payload capacity in bytes */
    struct heap_block *next;     /* Next block in chain */
    struct heap_block *prev;     /* Previous block in chain */
} __attribute__((aligned(16))) heap_block_t;

typedef struct {
    uint64_t total_heap_bytes;
    uint64_t used_heap_bytes;
    uint64_t free_heap_bytes;
    uint64_t alloc_count;
    uint64_t free_count;
} heap_stats_t;

void kheap_init(void);
void *kmalloc(size_t size);
void kfree(void *ptr);
void *krealloc(void *ptr, size_t new_size);

const heap_stats_t *kheap_get_stats(void);

#endif /* GMU_KERNEL_HEAP_H */

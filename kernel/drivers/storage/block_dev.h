#ifndef GMU_STORAGE_BLOCK_DEV_H
#define GMU_STORAGE_BLOCK_DEV_H

#include <stdint.h>
#include <stddef.h>

#define BLOCK_DEV_NAME_LEN  32
#define BLOCK_DEV_MODEL_LEN 48
#define BLOCK_DEV_SER_LEN   24

#define BLOCK_DEV_OK         0
#define BLOCK_DEV_ERR_IO    -1
#define BLOCK_DEV_ERR_BOUNDS -2
#define BLOCK_DEV_ERR_NODEV  -3
#define BLOCK_DEV_ERR_TIMEOUT -4

typedef struct block_dev block_dev_t;

struct block_dev {
    char name[BLOCK_DEV_NAME_LEN];
    char model[BLOCK_DEV_MODEL_LEN];
    char serial[BLOCK_DEV_SER_LEN];
    uint64_t total_sectors;
    uint32_t sector_size;
    uint8_t  is_ready;
    uint8_t  drive_type; /* 0 = ATA, 1 = ATAPI */

    /* Driver hooks */
    int (*read_sectors)(block_dev_t *dev, uint64_t lba, uint32_t count, void *buf);
};

/* Block device subsystem functions */
int block_dev_register(block_dev_t *dev);
block_dev_t *block_dev_get_default(void);
int block_dev_get_count(void);
block_dev_t *block_dev_get_by_index(int idx);
int block_dev_read(block_dev_t *dev, uint64_t lba, uint32_t count, void *buf);

#endif /* GMU_STORAGE_BLOCK_DEV_H */

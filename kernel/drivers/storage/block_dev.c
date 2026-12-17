#include "block_dev.h"

#define MAX_BLOCK_DEVS 4

static block_dev_t *registered_devs[MAX_BLOCK_DEVS] = {0};
static int dev_count = 0;

int block_dev_register(block_dev_t *dev)
{
    if (!dev) return -1;
    if (dev_count >= MAX_BLOCK_DEVS) return -1;

    registered_devs[dev_count++] = dev;
    return 0;
}

block_dev_t *block_dev_get_default(void)
{
    for (int i = 0; i < dev_count; i++) {
        if (registered_devs[i] && registered_devs[i]->is_ready) {
            return registered_devs[i];
        }
    }
    return NULL;
}

int block_dev_get_count(void)
{
    return dev_count;
}

/* Returns pointer to registered block device; persists for kernel lifetime */
block_dev_t *block_dev_get_by_index(int idx)
{
    if (idx < 0 || idx >= dev_count || idx >= MAX_BLOCK_DEVS) {
        return NULL;
    }
    return registered_devs[idx];
}

int block_dev_read(block_dev_t *dev, uint64_t lba, uint32_t count, void *buf)
{
    if (!dev || !dev->is_ready) {
        return BLOCK_DEV_ERR_NODEV;
    }
    if (!buf || count == 0) {
        return BLOCK_DEV_ERR_IO;
    }

    /* Overflow and Bounds Checking */
    if (lba >= dev->total_sectors) {
        return BLOCK_DEV_ERR_BOUNDS;
    }
    if (lba + count > dev->total_sectors || lba + count < lba) {
        return BLOCK_DEV_ERR_BOUNDS;
    }

    if (!dev->read_sectors) {
        return BLOCK_DEV_ERR_IO;
    }

    return dev->read_sectors(dev, lba, count, buf);
}

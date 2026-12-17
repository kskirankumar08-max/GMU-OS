#ifndef GMU_FS_FAT32_H
#define GMU_FS_FAT32_H

#include <stdint.h>
#include <stddef.h>
#include "drivers/storage/block_dev.h"

#define FAT32_MAX_PATH_LEN    256
#define FAT32_MAX_NAME_LEN    128

/* File Attributes */
#define FAT_ATTR_READ_ONLY    0x01
#define FAT_ATTR_HIDDEN       0x02
#define FAT_ATTR_SYSTEM       0x04
#define FAT_ATTR_VOLUME_ID    0x08
#define FAT_ATTR_DIRECTORY    0x10
#define FAT_ATTR_ARCHIVE      0x20
#define FAT_ATTR_LFN          (FAT_ATTR_READ_ONLY | FAT_ATTR_HIDDEN | FAT_ATTR_SYSTEM | FAT_ATTR_VOLUME_ID)

/* FAT32 Cluster Constants */
#define FAT32_CLUSTER_FREE    0x00000000
#define FAT32_CLUSTER_BAD     0x0FFFFFF7
#define FAT32_CLUSTER_EOC_MIN 0x0FFFFFF8
#define FAT32_CLUSTER_EOC_MAX 0x0FFFFFFF
#define FAT32_CLUSTER_MASK    0x0FFFFFFF

#define FAT32_OK               0
#define FAT32_ERR_NOT_FOUND   -1
#define FAT32_ERR_IO          -2
#define FAT32_ERR_INVALID_BPB -3
#define FAT32_ERR_NOT_DIR     -4
#define FAT32_ERR_IS_DIR      -5
#define FAT32_ERR_CYCLIC      -6
#define FAT32_ERR_PARAM       -7

typedef struct {
    char     name[FAT32_MAX_NAME_LEN];
    uint32_t size;
    uint32_t first_cluster;
    uint8_t  attr;
    uint8_t  is_dir;
    uint16_t crt_date;
    uint16_t crt_time;
} fat32_file_info_t;

typedef struct {
    block_dev_t *dev;
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t bytes_per_cluster;
    uint32_t reserved_sectors;
    uint32_t num_fats;
    uint32_t fat_size_sectors;
    uint32_t root_cluster;
    uint64_t vbr_lba;
    uint64_t fat1_lba;
    uint64_t fat2_lba;
    uint64_t data_lba;
    uint64_t total_sectors;
    uint32_t total_clusters;
    char     volume_label[12];
    uint8_t  is_mounted;
} fat32_vol_info_t;

/* Public Filesystem Interface */
int fat32_init(block_dev_t *dev);
const fat32_vol_info_t *fat32_get_volume_info(void);

int fat32_list_dir(const char *path, fat32_file_info_t *entries, int max_entries);
int fat32_find_file(const char *path, fat32_file_info_t *out_info);
int fat32_read_file(const char *path, void *buffer, uint32_t max_bytes, uint32_t *bytes_read);

const char *fat32_get_cwd(void);
int fat32_set_cwd(const char *path);

#endif /* GMU_FS_FAT32_H */

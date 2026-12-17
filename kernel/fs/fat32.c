#include "fat32.h"

#define SECTOR_BUFFER_SIZE 512

static fat32_vol_info_t vol_info;
static char current_working_dir[FAT32_MAX_PATH_LEN] = "/";

/* Temporary sector buffer to avoid large stack allocations */
static uint8_t g_sector_buf[SECTOR_BUFFER_SIZE];
static uint8_t g_fat_cache_buf[SECTOR_BUFFER_SIZE];
static uint64_t g_cached_fat_lba = 0xFFFFFFFFFFFFFFFFULL;

/* String helpers */
static int str_len(const char *s)
{
    int len = 0;
    while (s && s[len]) len++;
    return len;
}

static int str_case_eq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = *a;
        char cb = *b;
        if (ca >= 'a' && ca <= 'z') ca -= ('a' - 'A');
        if (cb >= 'a' && cb <= 'z') cb -= ('a' - 'A');
        if (ca != cb) return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void str_copy(char *dest, const char *src, int max_len)
{
    int i = 0;
    while (src && src[i] && i < max_len - 1) {
        dest[i] = src[i];
        i++;
    }
    dest[i] = '\0';
}

/* Helper: Read FAT entry for a cluster */
static int fat32_get_next_cluster(uint32_t cluster, uint32_t *next_cluster)
{
    if (!vol_info.is_mounted || !vol_info.dev) {
        return FAT32_ERR_IO;
    }
    if (cluster < 2 || cluster == FAT32_CLUSTER_BAD || cluster >= vol_info.total_clusters + 2) {
        return FAT32_ERR_PARAM;
    }

    uint64_t fat_offset_bytes = (uint64_t)cluster * 4;
    uint64_t fat_sector_lba = vol_info.fat1_lba + (fat_offset_bytes / vol_info.bytes_per_sector);
    uint32_t entry_offset = (uint32_t)(fat_offset_bytes % vol_info.bytes_per_sector);

    /* Use simple FAT sector cache */
    if (g_cached_fat_lba != fat_sector_lba) {
        int r = block_dev_read(vol_info.dev, fat_sector_lba, 1, g_fat_cache_buf);
        if (r != 0) {
            return FAT32_ERR_IO;
        }
        g_cached_fat_lba = fat_sector_lba;
    }

    uint32_t raw_val = *(uint32_t *)(&g_fat_cache_buf[entry_offset]);
    *next_cluster = raw_val & FAT32_CLUSTER_MASK;
    return FAT32_OK;
}

/* Helper: Convert cluster to first physical LBA */
static inline uint64_t fat32_cluster_to_lba(uint32_t cluster)
{
    return vol_info.data_lba + (uint64_t)(cluster - 2) * vol_info.sectors_per_cluster;
}

/* Calculate 8-bit FAT checksum for 11-byte short directory name */
static uint8_t fat32_calc_lfn_checksum(const uint8_t *short_name)
{
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) {
        sum = (uint8_t)(((sum & 1) ? 0x80 : 0) + (sum >> 1) + short_name[i]);
    }
    return sum;
}

/* Normalize and format standard 8.3 filename */
static void fat32_format_short_name(const char *raw_name, char *out_name)
{
    int out_idx = 0;

    /* Base name: up to 8 characters, space-padded */
    for (int i = 0; i < 8; i++) {
        if (raw_name[i] != ' ' && raw_name[i] != '\0') {
            out_name[out_idx++] = raw_name[i];
        }
    }

    /* Extension: up to 3 characters, space-padded */
    if (raw_name[8] != ' ' && raw_name[8] != '\0') {
        out_name[out_idx++] = '.';
        for (int i = 8; i < 11; i++) {
            if (raw_name[i] != ' ' && raw_name[i] != '\0') {
                out_name[out_idx++] = raw_name[i];
            }
        }
    }
    out_name[out_idx] = '\0';
}

/* Volume Mount and BPB Validation */
int fat32_init(block_dev_t *dev)
{
    if (!dev || !dev->is_ready) {
        return FAT32_ERR_IO;
    }

    vol_info.dev = dev;
    vol_info.is_mounted = 0;
    g_cached_fat_lba = 0xFFFFFFFFFFFFFFFFULL;

    /* 1. Read Sector 0 */
    if (block_dev_read(dev, 0, 1, g_sector_buf) != 0) {
        return FAT32_ERR_IO;
    }

    /* Check 0xAA55 Signature */
    uint16_t sig = *(uint16_t *)(&g_sector_buf[510]);
    if (sig != 0xAA55) {
        return FAT32_ERR_INVALID_BPB;
    }

    uint64_t vbr_lba = 0;
    int partition_found = 0;

    /* Scan all 4 MBR partition table entries (offsets 446, 462, 478, 494) */
    for (int p = 0; p < 4; p++) {
        int entry_offset = 446 + (p * 16);
        uint8_t p_type = g_sector_buf[entry_offset + 4];
        uint32_t p_lba = *(uint32_t *)(&g_sector_buf[entry_offset + 8]);
        uint32_t p_sec = *(uint32_t *)(&g_sector_buf[entry_offset + 12]);

        /* Check for FAT32 partition types (0x0B = CHS, 0x0C = LBA) with non-zero LBA */
        if ((p_type == 0x0B || p_type == 0x0C) && p_lba > 0) {
            /* Validate partition boundaries against device capacity */
            if ((uint64_t)p_lba < dev->total_sectors &&
                ((uint64_t)p_lba + p_sec) <= dev->total_sectors &&
                ((uint64_t)p_lba + p_sec) >= (uint64_t)p_lba) {
                vbr_lba = p_lba;
                partition_found = 1;
                break;
            }
        }
    }

    if (partition_found) {
        if (block_dev_read(dev, vbr_lba, 1, g_sector_buf) != 0) {
            return FAT32_ERR_IO;
        }
        /* Verify VBR 0xAA55 signature */
        if (*(uint16_t *)(&g_sector_buf[510]) != 0xAA55) {
            return FAT32_ERR_INVALID_BPB;
        }
    } else {
        /* Superfloppy format: VBR is at Sector 0 */
        vbr_lba = 0;
    }

    /* 2. Parse and Validate BIOS Parameter Block */
    uint16_t bps = *(uint16_t *)(&g_sector_buf[11]);
    uint8_t  spc = g_sector_buf[13];
    uint16_t rsvd = *(uint16_t *)(&g_sector_buf[14]);
    uint8_t  num_fats = g_sector_buf[16];
    uint16_t root_ent = *(uint16_t *)(&g_sector_buf[17]);
    uint16_t tot16 = *(uint16_t *)(&g_sector_buf[19]);
    uint32_t tot32 = *(uint32_t *)(&g_sector_buf[32]);
    uint32_t fat32 = *(uint32_t *)(&g_sector_buf[36]);
    uint32_t root_clus = *(uint32_t *)(&g_sector_buf[44]);

    /* Verification rules */
    if (bps != 512 && bps != 1024 && bps != 2048 && bps != 4096) {
        return FAT32_ERR_INVALID_BPB;
    }
    if (spc == 0 || (spc & (spc - 1)) != 0) {
        return FAT32_ERR_INVALID_BPB; /* Must be power of 2 */
    }
    if (rsvd == 0 || (num_fats != 1 && num_fats != 2)) {
        return FAT32_ERR_INVALID_BPB;
    }
    if (root_ent != 0) {
        return FAT32_ERR_INVALID_BPB; /* FAT12/16, not FAT32 */
    }
    if (fat32 == 0 || root_clus < 2) {
        return FAT32_ERR_INVALID_BPB;
    }

    uint64_t total_sec = (tot32 != 0) ? tot32 : tot16;
    if (total_sec == 0 || total_sec > dev->total_sectors) {
        total_sec = dev->total_sectors;
    }

    uint64_t data_start_lba = vbr_lba + rsvd + ((uint64_t)num_fats * fat32);
    if (data_start_lba >= total_sec) {
        return FAT32_ERR_INVALID_BPB;
    }

    uint64_t data_sec = total_sec - data_start_lba;
    uint32_t total_clusters = (uint32_t)(data_sec / spc);

    vol_info.bytes_per_sector = bps;
    vol_info.sectors_per_cluster = spc;
    vol_info.bytes_per_cluster = bps * spc;
    vol_info.reserved_sectors = rsvd;
    vol_info.num_fats = num_fats;
    vol_info.fat_size_sectors = fat32;
    vol_info.root_cluster = root_clus;
    vol_info.vbr_lba = vbr_lba;
    vol_info.fat1_lba = vbr_lba + rsvd;
    vol_info.fat2_lba = vol_info.fat1_lba + fat32;
    vol_info.data_lba = data_start_lba;
    vol_info.total_sectors = total_sec;
    vol_info.total_clusters = total_clusters;

    /* Extract Volume Label (offset 71 in FAT32 BPB) */
    char *vlabel = (char *)(&g_sector_buf[71]);
    int vl_idx = 0;
    for (int i = 0; i < 11; i++) {
        if (vlabel[i] != ' ' && vlabel[i] != '\0') {
            vol_info.volume_label[vl_idx++] = vlabel[i];
        }
    }
    vol_info.volume_label[vl_idx] = '\0';
    if (vl_idx == 0) {
        str_copy(vol_info.volume_label, "NO NAME", 12);
    }

    vol_info.is_mounted = 1;
    str_copy(current_working_dir, "/", FAT32_MAX_PATH_LEN);

    return FAT32_OK;
}

const fat32_vol_info_t *fat32_get_volume_info(void)
{
    return &vol_info;
}

/* Parse directory entries starting from a given cluster */
static int fat32_scan_directory_cluster(uint32_t start_cluster,
                                       fat32_file_info_t *entries,
                                       int max_entries,
                                       const char *search_name,
                                       fat32_file_info_t *found_entry)
{
    uint32_t curr_clus = start_cluster;
    int entry_count = 0;
    uint32_t visited = 0;

    /* Buffer and state for assembling and validating Long File Names (LFN) */
    char lfn_buf[FAT32_MAX_NAME_LEN];
    lfn_buf[0] = '\0';
    uint8_t lfn_checksum = 0;
    uint8_t lfn_expected_order = 0;
    uint8_t lfn_is_valid = 0;

    while (curr_clus >= 2 && curr_clus < FAT32_CLUSTER_EOC_MIN) {
        /* Explicit rejection of free and bad cluster markers */
        if (curr_clus == FAT32_CLUSTER_FREE || curr_clus == FAT32_CLUSTER_BAD) {
            break;
        }

        if (++visited > vol_info.total_clusters + 1) {
            return FAT32_ERR_CYCLIC; /* Cyclic cluster chain protection */
        }

        uint64_t clus_lba = fat32_cluster_to_lba(curr_clus);

        for (uint32_t s = 0; s < vol_info.sectors_per_cluster; s++) {
            if (block_dev_read(vol_info.dev, clus_lba + s, 1, g_sector_buf) != 0) {
                return FAT32_ERR_IO;
            }

            for (int e = 0; e < 512; e += 32) {
                uint8_t *entry = &g_sector_buf[e];
                uint8_t first = entry[0];

                if (first == 0x00) {
                    /* End of directory */
                    if (search_name) {
                        return FAT32_ERR_NOT_FOUND;
                    }
                    return entry_count;
                }
                if (first == 0xE5) {
                    /* Deleted entry: reset LFN state */
                    lfn_buf[0] = '\0';
                    lfn_is_valid = 0;
                    lfn_expected_order = 0;
                    continue;
                }

                uint8_t attr = entry[11];

                /* Long File Name (LFN) Entry Handling */
                if ((attr & FAT_ATTR_LFN) == FAT_ATTR_LFN) {
                    uint8_t order = entry[0] & 0x1F;
                    uint8_t is_last_chunk = (entry[0] & 0x40) != 0;
                    uint8_t chk = entry[13];

                    if (is_last_chunk) {
                        /* Start of a new LFN sequence */
                        lfn_checksum = chk;
                        lfn_expected_order = order;
                        lfn_is_valid = 1;
                        lfn_buf[0] = '\0';
                    } else {
                        /* Continuation chunk: must match checksum and contiguous descending order */
                        if (!lfn_is_valid || chk != lfn_checksum || order != (lfn_expected_order - 1)) {
                            /* Broken sequence: reject LFN safely */
                            lfn_is_valid = 0;
                            lfn_expected_order = 0;
                            lfn_buf[0] = '\0';
                            continue;
                        }
                    }

                    if (lfn_is_valid && order > 0 && order <= 20) {
                        lfn_expected_order = order;
                        int lfn_offset = (order - 1) * 13;
                        if (lfn_offset + 13 < FAT32_MAX_NAME_LEN) {
                            int o = 0;
                            /* chars 1..5 at offsets 1,3,5,7,9 */
                            for (int k = 1; k <= 9; k += 2) {
                                uint16_t uc = *(uint16_t *)(&entry[k]);
                                if (uc != 0 && uc != 0xFFFF) lfn_buf[lfn_offset + (o++)] = (char)uc;
                            }
                            /* chars 6..11 at offsets 14,16,18,20,22,24 */
                            for (int k = 14; k <= 24; k += 2) {
                                uint16_t uc = *(uint16_t *)(&entry[k]);
                                if (uc != 0 && uc != 0xFFFF) lfn_buf[lfn_offset + (o++)] = (char)uc;
                            }
                            /* chars 12..13 at offsets 28,30 */
                            for (int k = 28; k <= 30; k += 2) {
                                uint16_t uc = *(uint16_t *)(&entry[k]);
                                if (uc != 0 && uc != 0xFFFF) lfn_buf[lfn_offset + (o++)] = (char)uc;
                            }
                            if (is_last_chunk || lfn_buf[lfn_offset + o] == '\0') {
                                lfn_buf[lfn_offset + o] = '\0';
                            }
                        }
                    }
                    continue;
                }

                /* Skip volume labels and reset LFN state */
                if (attr & FAT_ATTR_VOLUME_ID) {
                    lfn_buf[0] = '\0';
                    lfn_is_valid = 0;
                    lfn_expected_order = 0;
                    continue;
                }

                /* Standard Directory Entry */
                fat32_file_info_t item;
                int use_lfn = 0;

                /* Standard FAT LFN validation: sequence complete to order 1, and checksum matches short name */
                if (lfn_is_valid && lfn_expected_order == 1 && lfn_buf[0] != '\0') {
                    uint8_t calc_chk = fat32_calc_lfn_checksum((const uint8_t *)entry);
                    if (calc_chk == lfn_checksum) {
                        use_lfn = 1;
                    }
                }

                if (use_lfn) {
                    str_copy(item.name, lfn_buf, FAT32_MAX_NAME_LEN);
                } else {
                    fat32_format_short_name((char *)entry, item.name);
                }

                /* Reset LFN state after consuming */
                lfn_is_valid = 0;
                lfn_expected_order = 0;
                lfn_buf[0] = '\0';

                uint16_t chi = *(uint16_t *)(&entry[20]);
                uint16_t clo = *(uint16_t *)(&entry[26]);
                item.first_cluster = ((uint32_t)chi << 16) | clo;
                item.size = *(uint32_t *)(&entry[28]);
                item.attr = attr;
                item.is_dir = (attr & FAT_ATTR_DIRECTORY) != 0;
                item.crt_date = *(uint16_t *)(&entry[16]);
                item.crt_time = *(uint16_t *)(&entry[14]);

                /* If searching for a specific name */
                if (search_name) {
                    if (str_case_eq(item.name, search_name)) {
                        if (found_entry) {
                            *found_entry = item;
                        }
                        return FAT32_OK;
                    }
                } else {
                    /* Listing directory contents */
                    if (entries && entry_count < max_entries) {
                        entries[entry_count++] = item;
                    }
                }
            }
        }

        /* Follow cluster chain */
        if (fat32_get_next_cluster(curr_clus, &curr_clus) != 0) {
            break;
        }
        if (curr_clus == FAT32_CLUSTER_FREE || curr_clus == FAT32_CLUSTER_BAD) {
            break;
        }
    }

    if (search_name) {
        return FAT32_ERR_NOT_FOUND;
    }
    return entry_count;
}

/* Internal path parser: traverses path tokens to find target entry */
static int fat32_resolve_path(const char *path, fat32_file_info_t *out_info, uint32_t *parent_cluster)
{
    if (!vol_info.is_mounted) {
        return FAT32_ERR_IO;
    }
    if (!path || path[0] == '\0') {
        return FAT32_ERR_PARAM;
    }

    /* Start at root directory cluster */
    uint32_t curr_cluster = vol_info.root_cluster;

    /* Handle root path directly */
    if (path[0] == '/' && path[1] == '\0') {
        if (out_info) {
            str_copy(out_info->name, "/", FAT32_MAX_NAME_LEN);
            out_info->first_cluster = vol_info.root_cluster;
            out_info->is_dir = 1;
            out_info->size = 0;
            out_info->attr = FAT_ATTR_DIRECTORY;
        }
        if (parent_cluster) *parent_cluster = vol_info.root_cluster;
        return FAT32_OK;
    }

    /* Tokenize path */
    const char *p = path;
    if (*p == '/') p++;

    char token[FAT32_MAX_NAME_LEN];
    fat32_file_info_t cur_item;

    while (*p) {
        int t = 0;
        while (*p && *p != '/' && t < FAT32_MAX_NAME_LEN - 1) {
            token[t++] = *p++;
        }
        token[t] = '\0';
        while (*p == '/') p++;

        int is_last = (*p == '\0');

        if (parent_cluster) *parent_cluster = curr_cluster;

        /* Handle "." (stay in current directory) */
        if (token[0] == '.' && token[1] == '\0') {
            continue;
        }

        /* Search token in current directory cluster */
        int r = fat32_scan_directory_cluster(curr_cluster, NULL, 0, token, &cur_item);
        if (r != FAT32_OK) {
            return FAT32_ERR_NOT_FOUND;
        }

        if (!is_last) {
            if (!cur_item.is_dir) {
                return FAT32_ERR_NOT_DIR;
            }
            curr_cluster = cur_item.first_cluster;
            if (curr_cluster == 0) {
                curr_cluster = vol_info.root_cluster; /* FAT32 ".." to root cluster */
            }
        }
    }

    if (out_info) {
        *out_info = cur_item;
        if (out_info->is_dir && out_info->first_cluster == 0) {
            out_info->first_cluster = vol_info.root_cluster;
        }
    }
    return FAT32_OK;
}

/* Normalize and canonicalize relative or absolute path against current working directory */
static void fat32_normalize_path(const char *in_path, char *out_path)
{
    char temp[FAT32_MAX_PATH_LEN];
    if (!in_path || in_path[0] == '\0') {
        str_copy(out_path, current_working_dir, FAT32_MAX_PATH_LEN);
        return;
    }

    if (in_path[0] == '/') {
        str_copy(temp, in_path, FAT32_MAX_PATH_LEN);
    } else {
        int p = 0;
        int cwd_len = str_len(current_working_dir);
        for (int i = 0; i < cwd_len && p < FAT32_MAX_PATH_LEN - 1; i++) {
            temp[p++] = current_working_dir[i];
        }
        if (p > 0 && temp[p - 1] != '/' && p < FAT32_MAX_PATH_LEN - 1) {
            temp[p++] = '/';
        }
        for (int i = 0; in_path[i] && p < FAT32_MAX_PATH_LEN - 1; i++) {
            temp[p++] = in_path[i];
        }
        temp[p] = '\0';
    }

    /* Tokenize in-place into segment pointer array (16 pointers = 128 bytes on stack) */
    char *segments[16];
    int seg_count = 0;

    char *p = temp;
    while (*p) {
        while (*p == '/') p++;
        if (*p == '\0') break;

        char *tok = p;
        while (*p && *p != '/') {
            p++;
        }
        if (*p == '/') {
            *p++ = '\0';
        }

        if (tok[0] == '.' && tok[1] == '\0') {
            /* Current dir: skip */
            continue;
        } else if (tok[0] == '.' && tok[1] == '.' && tok[2] == '\0') {
            /* Parent dir: pop */
            if (seg_count > 0) {
                seg_count--;
            }
        } else {
            if (seg_count < 16) {
                segments[seg_count++] = tok;
            }
        }
    }

    /* Reconstruct canonical path */
    if (seg_count == 0) {
        out_path[0] = '/';
        out_path[1] = '\0';
    } else {
        int o = 0;
        for (int i = 0; i < seg_count; i++) {
            if (o < FAT32_MAX_PATH_LEN - 1) out_path[o++] = '/';
            int slen = str_len(segments[i]);
            for (int j = 0; j < slen && o < FAT32_MAX_PATH_LEN - 1; j++) {
                out_path[o++] = segments[i][j];
            }
        }
        out_path[o] = '\0';
    }
}

int fat32_list_dir(const char *path, fat32_file_info_t *entries, int max_entries)
{
    char norm_path[FAT32_MAX_PATH_LEN];
    fat32_normalize_path(path, norm_path);

    fat32_file_info_t target_dir;
    int r = fat32_resolve_path(norm_path, &target_dir, NULL);
    if (r != FAT32_OK) {
        return r;
    }
    if (!target_dir.is_dir) {
        return FAT32_ERR_NOT_DIR;
    }

    return fat32_scan_directory_cluster(target_dir.first_cluster, entries, max_entries, NULL, NULL);
}

int fat32_find_file(const char *path, fat32_file_info_t *out_info)
{
    char norm_path[FAT32_MAX_PATH_LEN];
    fat32_normalize_path(path, norm_path);

    return fat32_resolve_path(norm_path, out_info, NULL);
}

int fat32_read_file(const char *path, void *buffer, uint32_t max_bytes, uint32_t *bytes_read)
{
    if (bytes_read) *bytes_read = 0;

    char norm_path[FAT32_MAX_PATH_LEN];
    fat32_normalize_path(path, norm_path);

    fat32_file_info_t file_info;
    int r = fat32_resolve_path(norm_path, &file_info, NULL);
    if (r != FAT32_OK) {
        return r;
    }
    if (file_info.is_dir) {
        return FAT32_ERR_IS_DIR;
    }
    if (file_info.size == 0) {
        return FAT32_OK;
    }

    uint32_t to_read = file_info.size;
    if (to_read > max_bytes) {
        to_read = max_bytes;
    }

    uint8_t *dst = (uint8_t *)buffer;
    uint32_t bytes_copied = 0;
    uint32_t curr_cluster = file_info.first_cluster;
    uint32_t visited = 0;

    while (curr_cluster >= 2 && curr_cluster < FAT32_CLUSTER_EOC_MIN && bytes_copied < to_read) {
        if (curr_cluster == FAT32_CLUSTER_FREE || curr_cluster == FAT32_CLUSTER_BAD) {
            break; /* Explicitly reject free and bad clusters */
        }

        if (++visited > vol_info.total_clusters + 1) {
            return FAT32_ERR_CYCLIC;
        }

        uint64_t clus_lba = fat32_cluster_to_lba(curr_cluster);

        for (uint32_t s = 0; s < vol_info.sectors_per_cluster && bytes_copied < to_read; s++) {
            uint32_t chunk = to_read - bytes_copied;
            if (chunk >= vol_info.bytes_per_sector) {
                /* Read full sector directly into caller's buffer if aligned */
                if (block_dev_read(vol_info.dev, clus_lba + s, 1, dst + bytes_copied) != 0) {
                    return FAT32_ERR_IO;
                }
                bytes_copied += vol_info.bytes_per_sector;
            } else {
                /* Read partial sector through bounce buffer */
                if (block_dev_read(vol_info.dev, clus_lba + s, 1, g_sector_buf) != 0) {
                    return FAT32_ERR_IO;
                }
                for (uint32_t b = 0; b < chunk; b++) {
                    dst[bytes_copied++] = g_sector_buf[b];
                }
            }
        }

        if (fat32_get_next_cluster(curr_cluster, &curr_cluster) != 0) {
            break;
        }
        if (curr_cluster == FAT32_CLUSTER_FREE || curr_cluster == FAT32_CLUSTER_BAD) {
            break;
        }
    }

    if (bytes_read) {
        *bytes_read = bytes_copied;
    }
    return FAT32_OK;
}

const char *fat32_get_cwd(void)
{
    return current_working_dir;
}

int fat32_set_cwd(const char *path)
{
    char norm_path[FAT32_MAX_PATH_LEN];
    fat32_normalize_path(path, norm_path);

    fat32_file_info_t info;
    int r = fat32_resolve_path(norm_path, &info, NULL);
    if (r != FAT32_OK) {
        return r;
    }
    if (!info.is_dir) {
        return FAT32_ERR_NOT_DIR;
    }

    str_copy(current_working_dir, norm_path, FAT32_MAX_PATH_LEN);
    return FAT32_OK;
}

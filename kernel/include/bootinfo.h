#ifndef GMU_KERNEL_BOOTINFO_H
#define GMU_KERNEL_BOOTINFO_H

#include <stdint.h>

#define GMU_MAGIC_BOOT 0x474D5536344F5332ULL /* "GMU64OS2" */

typedef enum {
    GMU_PIXEL_RGB = 0,
    GMU_PIXEL_BGR = 1,
    GMU_PIXEL_BITMASK = 2
} gmu_pixel_format_t;

/* Framebuffer definition passed to the 64-bit kernel */
typedef struct {
    uint64_t fb_base;        /* 64-bit physical address of framebuffer */
    uint64_t fb_size;        /* Total framebuffer size in bytes */
    uint32_t width;          /* Horizontal resolution in pixels */
    uint32_t height;         /* Vertical resolution in pixels */
    uint32_t pitch;          /* Pixels per scanline */
    gmu_pixel_format_t format; /* Pixel color channel ordering */
} gmu_framebuffer_t;

/* Memory descriptor structure passed from EFI GetMemoryMap */
typedef struct {
    uint32_t type;           /* EFI memory type */
    uint32_t pad;
    uint64_t physical_start; /* Physical start address */
    uint64_t virtual_start;  /* Virtual start address */
    uint64_t number_of_pages;/* Number of 4 KiB pages */
    uint64_t attribute;      /* Memory attributes */
} gmu_mem_desc_t;

/* Master boot information packet handed to 64-bit kernel */
typedef struct {
    uint64_t magic;              /* GMU_MAGIC_BOOT */
    uint32_t version_major;      /* 0 */
    uint32_t version_minor;      /* 2 */
    
    gmu_framebuffer_t fb;        /* Display graphics buffer */
    
    uint64_t mmap_addr;          /* Pointer to array of gmu_mem_desc_t */
    uint64_t mmap_size;          /* Total size of memory map */
    uint64_t mmap_desc_size;     /* Size of individual descriptor */
    uint32_t mmap_desc_version;  /* Descriptor structure version */
    uint32_t pad;
    
    uint64_t total_ram_bytes;    /* Total detected usable physical RAM */
    uint64_t rsdp_addr;          /* ACPI RSDP table address if discovered */
} gmu_boot_info_t;

#endif /* GMU_KERNEL_BOOTINFO_H */

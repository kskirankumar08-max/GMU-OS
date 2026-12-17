#include "ata.h"
#include "arch/x86_64/io.h"

#define ATA_POLL_TIMEOUT 100000

static block_dev_t primary_master_dev;
static int ata_initialized = 0;

/* Helper: 400ns delay by reading alternate status register 4 times */
static inline void ata_delay_400ns(void)
{
    inb(ATA_PRIMARY_CTRL_BASE);
    inb(ATA_PRIMARY_CTRL_BASE);
    inb(ATA_PRIMARY_CTRL_BASE);
    inb(ATA_PRIMARY_CTRL_BASE);
}

/* Helper: Poll until BSY clears */
static int ata_wait_not_busy(void)
{
    for (uint32_t i = 0; i < ATA_POLL_TIMEOUT; i++) {
        uint8_t status = inb(ATA_PRIMARY_IO_BASE + ATA_REG_STATUS);
        if (!(status & ATA_STATUS_BSY)) {
            return 0;
        }
        io_wait();
    }
    return BLOCK_DEV_ERR_TIMEOUT;
}

/* Helper: Poll until DRQ is set or ERR is reported */
static int ata_wait_drq(void)
{
    for (uint32_t i = 0; i < ATA_POLL_TIMEOUT; i++) {
        uint8_t status = inb(ATA_PRIMARY_IO_BASE + ATA_REG_STATUS);
        if (status & ATA_STATUS_ERR) {
            return BLOCK_DEV_ERR_IO;
        }
        if (status & ATA_STATUS_DF) {
            return BLOCK_DEV_ERR_IO;
        }
        if (!(status & ATA_STATUS_BSY) && (status & ATA_STATUS_DRQ)) {
            return 0;
        }
        io_wait();
    }
    return BLOCK_DEV_ERR_TIMEOUT;
}

/* String cleanup for ATA IDENTIFY words */
static void ata_format_string(char *dest, const uint16_t *src, int word_count, int max_dest)
{
    int d = 0;
    for (int i = 0; i < word_count && d < max_dest - 2; i++) {
        dest[d++] = (char)(src[i] >> 8);
        dest[d++] = (char)(src[i] & 0xFF);
    }
    dest[d] = '\0';

    /* Trim trailing spaces */
    while (d > 0 && (dest[d - 1] == ' ' || dest[d - 1] == '\0')) {
        dest[--d] = '\0';
    }
}

/* Native PIO LBA28/LBA48 Read Function */
static int ata_read_sectors_internal(block_dev_t *dev, uint64_t lba, uint32_t count, void *buf)
{
    (void)dev;
    uint8_t *byte_buf = (uint8_t *)buf;

    for (uint32_t s = 0; s < count; s++) {
        uint64_t cur_lba = lba + s;

        if (ata_wait_not_busy() != 0) {
            return BLOCK_DEV_ERR_TIMEOUT;
        }

        if (cur_lba < 0x10000000ULL) {
            /* LBA28 Mode */
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_DRIVE_HEAD, 0xE0 | ((cur_lba >> 24) & 0x0F));
            ata_delay_400ns();
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_FEATURES, 0x00);
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_SEC_COUNT, 1);
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_LO, (uint8_t)(cur_lba & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_MID, (uint8_t)((cur_lba >> 8) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_HI, (uint8_t)((cur_lba >> 16) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_COMMAND, ATA_CMD_READ_SECTORS);
        } else {
            /* LBA48 Mode */
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_DRIVE_HEAD, 0x40);
            ata_delay_400ns();
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_SEC_COUNT, 0);
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_LO, (uint8_t)((cur_lba >> 24) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_MID, (uint8_t)((cur_lba >> 32) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_HI, (uint8_t)((cur_lba >> 40) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_SEC_COUNT, 1);
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_LO, (uint8_t)(cur_lba & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_MID, (uint8_t)((cur_lba >> 8) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_HI, (uint8_t)((cur_lba >> 16) & 0xFF));
            outb(ATA_PRIMARY_IO_BASE + ATA_REG_COMMAND, ATA_CMD_READ_SECTORS_EXT);
        }

        /* Wait for Data Request Ready */
        if (ata_wait_drq() != 0) {
            return BLOCK_DEV_ERR_IO;
        }

        /* Read 256 words (512 bytes) from Data Register */
        uint16_t *target = (uint16_t *)(byte_buf + (s * 512));
        for (int i = 0; i < 256; i++) {
            target[i] = inw(ATA_PRIMARY_IO_BASE + ATA_REG_DATA);
        }

        ata_delay_400ns();

        /* Verify final status after sector data transfer */
        uint8_t final_status = inb(ATA_PRIMARY_IO_BASE + ATA_REG_STATUS);
        if (final_status & (ATA_STATUS_ERR | ATA_STATUS_DF)) {
            return BLOCK_DEV_ERR_IO;
        }
    }

    return BLOCK_DEV_OK;
}

int ata_init(void)
{
    if (ata_initialized) {
        return 0;
    }

    /* 1. Select Primary Master drive (0xA0) */
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_DRIVE_HEAD, 0xA0);
    ata_delay_400ns();

    /* 2. Clear Sector Count and LBA registers */
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_SEC_COUNT, 0);
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_LO, 0);
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_MID, 0);
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_HI, 0);

    /* 3. Send IDENTIFY Command */
    outb(ATA_PRIMARY_IO_BASE + ATA_REG_COMMAND, ATA_CMD_IDENTIFY);
    ata_delay_400ns();

    /* 4. Check status: detect absent device or floating bus (0x00 or 0xFF) */
    uint8_t status = inb(ATA_PRIMARY_IO_BASE + ATA_REG_STATUS);
    if (status == 0x00 || status == 0xFF) {
        return BLOCK_DEV_ERR_NODEV; /* No device on primary bus or floating bus */
    }

    /* Wait for BSY to clear */
    if (ata_wait_not_busy() != 0) {
        return BLOCK_DEV_ERR_TIMEOUT;
    }

    /* Check for ATAPI devices */
    uint8_t cl = inb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_MID);
    uint8_t ch = inb(ATA_PRIMARY_IO_BASE + ATA_REG_LBA_HI);
    if ((cl == 0x14 && ch == 0xEB) || (cl == 0x69 && ch == 0x96)) {
        return BLOCK_DEV_ERR_NODEV; /* ATAPI device (CD-ROM), not ATA HDD */
    }

    /* Wait for Data Request Ready */
    if (ata_wait_drq() != 0) {
        return BLOCK_DEV_ERR_IO;
    }

    /* 5. Read 256-word IDENTIFY buffer */
    uint16_t id_buf[256];
    for (int i = 0; i < 256; i++) {
        id_buf[i] = inw(ATA_PRIMARY_IO_BASE + ATA_REG_DATA);
    }

    /* 6. Populate Block Device Structure */
    const char *dev_name = "ata0m";
    int n = 0;
    while (dev_name[n] && n < BLOCK_DEV_NAME_LEN - 1) {
        primary_master_dev.name[n] = dev_name[n];
        n++;
    }
    primary_master_dev.name[n] = '\0';

    ata_format_string(primary_master_dev.model, &id_buf[27], 20, BLOCK_DEV_MODEL_LEN);
    ata_format_string(primary_master_dev.serial, &id_buf[10], 10, BLOCK_DEV_SER_LEN);

    primary_master_dev.sector_size = 512;
    primary_master_dev.drive_type = 0;

    /* Check LBA48 vs LBA28 sector capacity */
    int lba48_supported = (id_buf[83] & (1 << 10)) != 0;
    if (lba48_supported) {
        uint64_t s48 = ((uint64_t)id_buf[103] << 48) |
                       ((uint64_t)id_buf[102] << 32) |
                       ((uint64_t)id_buf[101] << 16) |
                       ((uint64_t)id_buf[100]);
        primary_master_dev.total_sectors = s48;
    } else {
        uint32_t s28 = ((uint32_t)id_buf[61] << 16) | (uint32_t)id_buf[60];
        primary_master_dev.total_sectors = s28;
    }

    primary_master_dev.read_sectors = ata_read_sectors_internal;
    primary_master_dev.is_ready = 1;

    /* Register device */
    block_dev_register(&primary_master_dev);
    ata_initialized = 1;

    return BLOCK_DEV_OK;
}

block_dev_t *ata_get_primary_master(void)
{
    if (!ata_initialized) {
        ata_init();
    }
    return &primary_master_dev;
}

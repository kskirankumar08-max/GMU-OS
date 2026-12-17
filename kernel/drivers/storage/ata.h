#ifndef GMU_STORAGE_ATA_H
#define GMU_STORAGE_ATA_H

#include <stdint.h>
#include <stddef.h>
#include "block_dev.h"

/* Primary ATA Legacy IO Ports */
#define ATA_PRIMARY_IO_BASE     0x1F0
#define ATA_PRIMARY_CTRL_BASE   0x3F6

/* ATA Register Offsets */
#define ATA_REG_DATA            0x00
#define ATA_REG_ERROR           0x01 /* Read */
#define ATA_REG_FEATURES        0x01 /* Write */
#define ATA_REG_SEC_COUNT       0x02
#define ATA_REG_LBA_LO          0x03
#define ATA_REG_LBA_MID         0x04
#define ATA_REG_LBA_HI          0x05
#define ATA_REG_DRIVE_HEAD      0x06
#define ATA_REG_STATUS          0x07 /* Read */
#define ATA_REG_COMMAND         0x07 /* Write */

#define ATA_REG_ALT_STATUS      0x00 /* At CTRL_BASE */
#define ATA_REG_DEV_CONTROL     0x00 /* At CTRL_BASE */

/* Status Register Bits */
#define ATA_STATUS_ERR          0x01
#define ATA_STATUS_IDX          0x02
#define ATA_STATUS_CORR         0x04
#define ATA_STATUS_DRQ          0x08
#define ATA_STATUS_DSC          0x10
#define ATA_STATUS_DF           0x20
#define ATA_STATUS_DRDY         0x40
#define ATA_STATUS_BSY          0x80

/* ATA Commands */
#define ATA_CMD_READ_SECTORS     0x20
#define ATA_CMD_READ_SECTORS_EXT 0x24
#define ATA_CMD_IDENTIFY         0xEC
#define ATA_CMD_IDENTIFY_PACKET  0xA1

int ata_init(void);
block_dev_t *ata_get_primary_master(void);

#endif /* GMU_STORAGE_ATA_H */

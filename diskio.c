#include <stdint.h>
#include "disk.h"
#include "ff.h"
#include "diskio.h"

#define ATA_DATA 0x1F0
#define ATA_ERROR 0x1F1
#define ATA_SECTOR_COUNT 0x1F2
#define ATA_LBA_LOW 0x1F3
#define ATA_LBA_MID 0x1F4
#define ATA_LBA_HIGH 0x1F5
#define ATA_DEVICE 0x1F6
#define ATA_STATUS 0x1F7
#define ATA_COMMAND 0x1F7
#define ATA_ALT_STATUS 0x3F6
#define ATA_CONTROL 0x3F6

#define ATA_STATUS_ERR 0x01
#define ATA_STATUS_DRQ 0x08
#define ATA_STATUS_DF 0x20
#define ATA_STATUS_BSY 0x80
#define ATA_COMMAND_IDENTIFY 0xEC
#define ATA_COMMAND_READ 0x20
#define ATA_COMMAND_WRITE 0x30
#define ATA_COMMAND_FLUSH 0xE7
#define ATA_MAX_LBA28 0x10000000u
#define ATA_TIMEOUT 1000000u

static uint16_t identify_data[256];
static uint32_t ata_sector_count;
static int ata_initialized;
static int ata_flush_supported;

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline uint16_t inw(uint16_t port) {
    uint16_t value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outw(uint16_t port, uint16_t value) {
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static void ata_delay(void) {
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
}

static int ata_wait_idle(uint8_t* final_status) {
    for (uint32_t timeout = ATA_TIMEOUT; timeout > 0; timeout--) {
        uint8_t status = inb(ATA_ALT_STATUS);
        if (status == 0 || status == 0xFF) {
            return 0;
        }
        if (!(status & ATA_STATUS_BSY)) {
            if (final_status) {
                *final_status = inb(ATA_STATUS);
            }
            return 1;
        }
    }
    return 0;
}

static int ata_wait_data(void) {
    for (uint32_t timeout = ATA_TIMEOUT; timeout > 0; timeout--) {
        uint8_t status = inb(ATA_STATUS);
        if (status == 0 || status == 0xFF || (status & (ATA_STATUS_ERR | ATA_STATUS_DF))) {
            return 0;
        }
        if (!(status & ATA_STATUS_BSY) && (status & ATA_STATUS_DRQ)) {
            return 1;
        }
    }
    return 0;
}

static int ata_wait_complete(void) {
    uint8_t status;
    if (!ata_wait_idle(&status)) {
        return 0;
    }
    return !(status & (ATA_STATUS_ERR | ATA_STATUS_DF));
}

static int ata_identify(void) {
    uint8_t status;

    ata_initialized = 0;
    ata_sector_count = 0;
    outb(ATA_DEVICE, 0xA0);
    ata_delay();

    outb(ATA_SECTOR_COUNT, 0);
    outb(ATA_LBA_LOW, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HIGH, 0);
    outb(ATA_COMMAND, ATA_COMMAND_IDENTIFY);

    status = inb(ATA_STATUS);
    if (status == 0 || status == 0xFF) {
        return 0;
    }

    for (uint32_t timeout = ATA_TIMEOUT; timeout > 0; timeout--) {
        status = inb(ATA_ALT_STATUS);
        if (status == 0 || status == 0xFF) {
            return 0;
        }
        if (!(status & ATA_STATUS_BSY)) {
            break;
        }
    }
    if (status & ATA_STATUS_BSY) {
        return 0;
    }
    if (inb(ATA_LBA_MID) != 0 || inb(ATA_LBA_HIGH) != 0 || !ata_wait_data()) {
        return 0;
    }

    for (int i = 0; i < 256; i++) {
        identify_data[i] = inw(ATA_DATA);
    }
    if (!(identify_data[49] & (1u << 9))) {
        return 0;
    }

    ata_sector_count = (uint32_t)identify_data[60] |
                       ((uint32_t)identify_data[61] << 16);
    if (ata_sector_count == 0) {
        return 0;
    }
    if (ata_sector_count > ATA_MAX_LBA28) {
        ata_sector_count = ATA_MAX_LBA28;
    }

    ata_flush_supported = (identify_data[83] & (1u << 12)) != 0;
    ata_initialized = 1;
    return 1;
}

static int ata_select_lba(uint32_t lba) {
    if (!ata_wait_idle(0)) {
        return 0;
    }
    outb(ATA_DEVICE, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    ata_delay();
    return ata_wait_idle(0);
}

static int ata_read_one(uint32_t lba, uint8_t* buffer) {
    if (!buffer || lba >= ata_sector_count || lba >= ATA_MAX_LBA28) {
        return 0;
    }
    if (!ata_initialized && !ata_identify()) {
        return 0;
    }
    if (!ata_select_lba(lba)) {
        return 0;
    }

    outb(ATA_SECTOR_COUNT, 1);
    outb(ATA_LBA_LOW, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, ATA_COMMAND_READ);
    if (!ata_wait_data()) {
        return 0;
    }

    for (int i = 0; i < 256; i++) {
        uint16_t word = inw(ATA_DATA);
        buffer[i * 2] = (uint8_t)word;
        buffer[i * 2 + 1] = (uint8_t)(word >> 8);
    }
    return ata_wait_complete();
}

static int ata_write_one(uint32_t lba, const uint8_t* buffer) {
    if (!buffer || lba >= ata_sector_count || lba >= ATA_MAX_LBA28) {
        return 0;
    }
    if (!ata_initialized && !ata_identify()) {
        return 0;
    }
    if (!ata_select_lba(lba)) {
        return 0;
    }

    outb(ATA_SECTOR_COUNT, 1);
    outb(ATA_LBA_LOW, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, ATA_COMMAND_WRITE);
    if (!ata_wait_data()) {
        return 0;
    }

    for (int i = 0; i < 256; i++) {
        uint16_t word = (uint16_t)buffer[i * 2] |
                        ((uint16_t)buffer[i * 2 + 1] << 8);
        outw(ATA_DATA, word);
    }
    return ata_wait_complete();
}

int read_sector(uint32_t lba, uint8_t* buffer) {
    return ata_read_one(lba, buffer) ? 0 : -1;
}

int write_sector(uint32_t lba, uint8_t* buffer) {
    return ata_write_one(lba, buffer) ? 0 : -1;
}

DSTATUS disk_initialize(BYTE pdrv) {
    if (pdrv != 0) {
        return STA_NOINIT;
    }
    return ata_identify() ? 0 : STA_NOINIT;
}

DSTATUS disk_status(BYTE pdrv) {
    if (pdrv != 0 || !ata_initialized) {
        return STA_NOINIT;
    }
    return 0;
}

DRESULT disk_read(BYTE pdrv, BYTE* buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !buff || count == 0) {
        return RES_PARERR;
    }
    if (!ata_initialized && disk_initialize(pdrv) != 0) {
        return RES_NOTRDY;
    }
    if (sector >= ata_sector_count || count > ata_sector_count - sector) {
        return RES_PARERR;
    }

    for (UINT i = 0; i < count; i++) {
        if (!ata_read_one(sector + i, buff + i * 512)) {
            return RES_ERROR;
        }
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE* buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !buff || count == 0) {
        return RES_PARERR;
    }
    if (!ata_initialized && disk_initialize(pdrv) != 0) {
        return RES_NOTRDY;
    }
    if (sector >= ata_sector_count || count > ata_sector_count - sector) {
        return RES_PARERR;
    }

    for (UINT i = 0; i < count; i++) {
        if (!ata_write_one(sector + i, buff + i * 512)) {
            return RES_ERROR;
        }
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void* buff) {
    if (pdrv != 0 || !ata_initialized) {
        return RES_NOTRDY;
    }
    if (cmd != CTRL_SYNC && !buff) {
        return RES_PARERR;
    }

    switch (cmd) {
        case CTRL_SYNC:
            if (!ata_flush_supported) {
                return RES_OK;
            }
            outb(ATA_DEVICE, 0xE0);
            ata_delay();
            outb(ATA_COMMAND, ATA_COMMAND_FLUSH);
            return ata_wait_complete() ? RES_OK : RES_ERROR;
        case GET_SECTOR_COUNT:
            *(LBA_t*)buff = ata_sector_count;
            return RES_OK;
        case GET_SECTOR_SIZE:
            *(WORD*)buff = 512;
            return RES_OK;
        case GET_BLOCK_SIZE:
            *(DWORD*)buff = 1;
            return RES_OK;
        default:
            return RES_PARERR;
    }
}
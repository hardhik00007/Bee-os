#include <stdint.h>
#include "ata.h"

#define ATA_DATA       0x1F0
#define ATA_ERROR      0x1F1
#define ATA_FEATURES   0x1F1
#define ATA_SECCOUNT   0x1F2
#define ATA_LBA0       0x1F3
#define ATA_LBA1       0x1F4
#define ATA_LBA2       0x1F5
#define ATA_DRIVE      0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7
#define ATA_ALT_STATUS 0x3F6

#define ATA_SR_ERR 0x01
#define ATA_SR_DRQ 0x08
#define ATA_SR_DF  0x20
#define ATA_SR_BSY 0x80

#define ATA_CMD_IDENTIFY 0xEC
#define ATA_CMD_READ     0x20
#define ATA_CMD_WRITE    0x30
#define ATA_CMD_FLUSH    0xE7
#define ATA_LBA28_LIMIT  0x10000000u
#define ATA_WAIT_LIMIT   1000000u

static uint32_t disk_sectors;
static int disk_ready;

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

static void io_delay(void) {
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
    (void)inb(ATA_ALT_STATUS);
}

static int wait_status(int require_drq) {
    for (uint32_t i = 0; i < ATA_WAIT_LIMIT; ++i) {
        uint8_t status = inb(ATA_STATUS);
        if (status == 0x00 || status == 0xFF) return 0;
        if (status & (ATA_SR_ERR | ATA_SR_DF)) return 0;
        if (!(status & ATA_SR_BSY)) {
            if (!require_drq || (status & ATA_SR_DRQ)) return 1;
        }
    }
    return 0;
}

static int range_valid(uint32_t lba, uint32_t count) {
    if (!disk_ready || !count || count > 255) return 0;
    if (lba >= ATA_LBA28_LIMIT || count > ATA_LBA28_LIMIT - lba) return 0;
    if (lba >= disk_sectors || count > disk_sectors - lba) return 0;
    return 1;
}

int ata_init(void) {
    disk_ready = 0;
    disk_sectors = 0;
    /* This driver polls status; disable the device's ATA interrupt line. */
    outb(ATA_ALT_STATUS, 0x02);
    io_delay();
    outb(ATA_DRIVE, 0xA0); /* Primary master. */
    io_delay();
    outb(ATA_SECCOUNT, 0);
    outb(ATA_LBA0, 0);
    outb(ATA_LBA1, 0);
    outb(ATA_LBA2, 0);
    outb(ATA_COMMAND, ATA_CMD_IDENTIFY);

    uint8_t status = inb(ATA_STATUS);
    if (status == 0x00 || status == 0xFF || !wait_status(1)) return 0;
    if (inb(ATA_LBA1) != 0 || inb(ATA_LBA2) != 0) return 0;

    uint16_t identify[256];
    for (unsigned i = 0; i < 256; ++i) identify[i] = inw(ATA_DATA);
    if (!(identify[49] & (1u << 9))) return 0; /* LBA support required. */

    disk_sectors = (uint32_t)identify[60] | ((uint32_t)identify[61] << 16);
    if (disk_sectors < 1024) {
        disk_sectors = 0;
        return 0;
    }
    disk_ready = 1;
    return 1;
}

int ata_read_sectors(uint32_t lba, uint32_t count, void *buffer) {
    if (!buffer || !range_valid(lba, count)) return 0;
    uint16_t *destination = (uint16_t *)buffer;

    for (uint32_t sector = 0; sector < count; ++sector) {
        uint32_t current = lba + sector;
        outb(ATA_DRIVE, (uint8_t)(0xE0 | ((current >> 24) & 0x0F)));
        io_delay();
        outb(ATA_FEATURES, 0);
        outb(ATA_SECCOUNT, 1);
        outb(ATA_LBA0, (uint8_t)current);
        outb(ATA_LBA1, (uint8_t)(current >> 8));
        outb(ATA_LBA2, (uint8_t)(current >> 16));
        outb(ATA_COMMAND, ATA_CMD_READ);
        if (!wait_status(1)) return 0;
        for (unsigned word = 0; word < 256; ++word)
            *destination++ = inw(ATA_DATA);
        if (!wait_status(0)) return 0;
    }
    return 1;
}

int ata_write_sectors(uint32_t lba, uint32_t count, const void *buffer) {
    if (!buffer || !range_valid(lba, count)) return 0;
    const uint16_t *source = (const uint16_t *)buffer;

    for (uint32_t sector = 0; sector < count; ++sector) {
        uint32_t current = lba + sector;
        outb(ATA_DRIVE, (uint8_t)(0xE0 | ((current >> 24) & 0x0F)));
        io_delay();
        outb(ATA_FEATURES, 0);
        outb(ATA_SECCOUNT, 1);
        outb(ATA_LBA0, (uint8_t)current);
        outb(ATA_LBA1, (uint8_t)(current >> 8));
        outb(ATA_LBA2, (uint8_t)(current >> 16));
        outb(ATA_COMMAND, ATA_CMD_WRITE);
        if (!wait_status(1)) return 0;
        for (unsigned word = 0; word < 256; ++word)
            outw(ATA_DATA, *source++);
        if (!wait_status(0)) return 0;
    }

    outb(ATA_COMMAND, ATA_CMD_FLUSH);
    return wait_status(0);
}

uint32_t ata_sector_count(void) {
    return disk_sectors;
}

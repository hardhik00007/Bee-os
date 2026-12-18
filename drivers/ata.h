#ifndef BEE_ATA_H
#define BEE_ATA_H

#include <stdint.h>

/* Primary-channel ATA PIO interface for QEMU's emulated IDE disk. */
int ata_init(void);
int ata_read_sectors(uint32_t lba, uint32_t count, void *buffer);
int ata_write_sectors(uint32_t lba, uint32_t count, const void *buffer);
uint32_t ata_sector_count(void);

#endif

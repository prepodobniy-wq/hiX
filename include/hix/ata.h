/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _HIX_ATA_H
#define _HIX_ATA_H

#include <hix/types.h>

#define ATA_SECTOR_SIZE	512

bool ata_present(void);
u32 ata_sector_count(void);
int ata_read_sectors(u32 lba, u32 count, void *buf);
int ata_write_sectors(u32 lba, u32 count, const void *buf);

#endif /* _HIX_ATA_H */

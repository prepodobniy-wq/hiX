// SPDX-License-Identifier: GPL-2.0-only
/*
 * ata: small polling PIO driver for the primary IDE channel.
 *
 * This is deliberately limited to the QEMU/legacy ATA path used by the
 * persistent hix disk. No DMA, partitions or filesystem policy belongs here.
 */
#define pr_fmt(fmt) "ata: " fmt

#include <hix/kernel.h>
#include <hix/ata.h>
#include <hix/driver.h>
#include <asm/io.h>

#define ATA_DATA	0x1F0
#define ATA_ERROR	0x1F1
#define ATA_SECCOUNT	0x1F2
#define ATA_LBA0	0x1F3
#define ATA_LBA1	0x1F4
#define ATA_LBA2	0x1F5
#define ATA_HDDEVSEL	0x1F6
#define ATA_STATUS	0x1F7
#define ATA_COMMAND	0x1F7
#define ATA_CONTROL	0x3F6

#define ATA_SR_ERR	0x01
#define ATA_SR_DRQ	0x08
#define ATA_SR_DF	0x20
#define ATA_SR_BSY	0x80

#define ATA_CMD_IDENTIFY	0xEC
#define ATA_CMD_READ_PIO	0x20
#define ATA_CMD_WRITE_PIO	0x30

#define ATA_TIMEOUT	1000000

static bool present;
static u32 sectors;

static u8 status(void)
{
	return inb(ATA_STATUS);
}

static int wait_ready(bool data)
{
	unsigned int i;
	u8 s;

	for (i = 0; i < ATA_TIMEOUT; i++) {
		s = status();
		if (s == 0 || s == 0xFF)
			return -ENODEV;
		if (s & ATA_SR_ERR)
			return -EIO;
		if (s & ATA_SR_DF)
			return -EIO;
		if (!(s & ATA_SR_BSY) && (!data || (s & ATA_SR_DRQ)))
			return 0;
		io_wait();
	}
	return -ETIMEDOUT;
}

static void select_lba(u32 lba)
{
	outb(ATA_HDDEVSEL, 0xE0 | ((lba >> 24) & 0x0F));
	io_wait();
}

static int ata_identify(void)
{
	u16 id[256];
	int i, ret;

	outb(ATA_HDDEVSEL, 0xA0);
	io_wait();
	outb(ATA_SECCOUNT, 0);
	outb(ATA_LBA0, 0);
	outb(ATA_LBA1, 0);
	outb(ATA_LBA2, 0);
	outb(ATA_COMMAND, ATA_CMD_IDENTIFY);
	ret = wait_ready(true);
	if (ret)
		return ret;
	insw(ATA_DATA, id, 256);
	if (!(id[49] & (1u << 9)))
		return -ENODEV;
	sectors = (u32)id[60] | ((u32)id[61] << 16);
	if (!sectors)
		return -ENODEV;
	/* Keep the device in a known idle state after IDENTIFY. */
	for (i = 0; i < 4; i++)
		inb(ATA_STATUS);
	return 0;
}

static int ata_transfer(u32 lba, u32 count, void *buf, bool write)
{
	u32 i;
	u8 *p = buf;
	int ret;

	if (!present || !count || count > 255 || lba >= sectors ||
	    count > sectors - lba || !buf)
		return -EINVAL;
	for (i = 0; i < count; i++) {
		select_lba(lba + i);
		outb(ATA_SECCOUNT, 1);
		outb(ATA_LBA0, (u8)(lba + i));
		outb(ATA_LBA1, (u8)((lba + i) >> 8));
		outb(ATA_LBA2, (u8)((lba + i) >> 16));
		outb(ATA_COMMAND, write ? ATA_CMD_WRITE_PIO : ATA_CMD_READ_PIO);
		ret = wait_ready(true);
		if (ret)
			return ret;
		if (write)
			outsw(ATA_DATA, p + i * ATA_SECTOR_SIZE, ATA_SECTOR_SIZE / 2);
		else
			insw(ATA_DATA, p + i * ATA_SECTOR_SIZE, ATA_SECTOR_SIZE / 2);
		if (write) {
			ret = wait_ready(false);
			if (ret)
				return ret;
		}
	}
	return 0;
}

bool ata_present(void)
{
	return present;
}

u32 ata_sector_count(void)
{
	return sectors;
}

int ata_read_sectors(u32 lba, u32 count, void *buf)
{
	return ata_transfer(lba, count, buf, false);
}

int ata_write_sectors(u32 lba, u32 count, const void *buf)
{
	return ata_transfer(lba, count, (void *)buf, true);
}

static int ata_probe(void)
{
	u8 s;

	outb(ATA_CONTROL, 2);
	outb(ATA_HDDEVSEL, 0xA0);
	io_wait();
	s = status();
	return s != 0 && s != 0xFF ? 0 : -ENODEV;
}

static int ata_start(void)
{
	int ret = ata_identify();

	if (ret)
		return ret;
	present = true;
	pr_notice("primary master: %u sectors (%u MiB), PIO polling\n",
		  sectors, sectors / 2048);
	return 0;
}

static struct hix_driver ata_driver = {
	.name = "ata",
	.kind = "storage",
	.level = DRV_LEVEL_LATE,
	.probe = ata_probe,
	.start = ata_start,
};

HIX_DRIVER(ata_driver);

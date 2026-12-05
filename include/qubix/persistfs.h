/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _QUBIX_PERSISTFS_H
#define _QUBIX_PERSISTFS_H

#include <hix/types.h>

#define HIXFS_MAGIC		"HIXFS01"
#define HIXFS_VERSION		3
#define HIXFS_MAX_FILES		64
#define HIXFS_NAME_MAX		23
#define HIXFS_META_SECTORS	5
#define HIXFS_META_A		1
#define HIXFS_META_B		7
#define HIXFS_JOURNAL_SECTOR	13
#define HIXFS_JOURNAL_META	14
#define HIXFS_DATA_START	19

#define HIXFS_JOURNAL_PREPARED	1

struct hixfs_header {
	char magic[8];
	u32 version;
	u32 generation;
	u32 count;
	u32 records_hash;
} __packed;

struct hixfs_record {
	char name[HIXFS_NAME_MAX + 1];
	u32 start;
	u32 size;
	u32 data_hash;
} __packed;

struct hixfs_journal {
	char magic[8];
	u32 version;
	u32 state;
	u32 generation;
	u32 meta_hash;
} __packed;

int persistfs_mount(void);
int persistfs_sync(void);

#endif /* _QUBIX_PERSISTFS_H */

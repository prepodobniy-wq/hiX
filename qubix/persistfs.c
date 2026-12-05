// SPDX-License-Identifier: GPL-2.0-only
/*
 * persistfs: a small journaled store for externally supplied programs.
 *
 * The RAM VFS remains the live filesystem.  A sync writes new payload blocks
 * first, records the complete new metadata in the journal, and only then
 * replaces both metadata copies.  A prepared journal is recovered on mount
 * after an interrupted commit.
 */
#define pr_fmt(fmt) "persistfs: " fmt

#include <hix/kernel.h>
#include <hix/ata.h>
#include <aether/kalloc.h>
#include <qubix/persistfs.h>
#include <qubix/vfs.h>

#define HIXFS_MAX_FILE_SIZE	(256 * 1024)

static bool mounted;
static u32 generation;

static u32 hash_update(u32 h, const void *data, size_t len)
{
	const u8 *p = data;

	while (len--)
		h = (h ^ *p++) * 16777619u;
	return h;
}

static u32 hash_bytes(const void *data, size_t len)
{
	return hash_update(2166136261u, data, len);
}

static int read_bytes(u32 sector, void *buf, size_t len)
{
	u8 *p = buf;

	while (len) {
		size_t n = min(len, (size_t)ATA_SECTOR_SIZE);
		u8 block[ATA_SECTOR_SIZE];
		int ret = ata_read_sectors(sector++, 1, block);

		if (ret)
			return ret;
		memcpy(p, block, n);
		p += n;
		len -= n;
	}
	return 0;
}

static int write_bytes(u32 sector, const void *buf, size_t len)
{
	const u8 *p = buf;

	if (len % ATA_SECTOR_SIZE)
		return -EINVAL;
	while (len) {
		int ret = ata_write_sectors(sector++, 1, p);

		if (ret)
			return ret;
		p += ATA_SECTOR_SIZE;
		len -= ATA_SECTOR_SIZE;
	}
	return 0;
}

static int write_journal(const struct hixfs_journal *journal)
{
	u8 block[ATA_SECTOR_SIZE];

	memset(block, 0, sizeof(block));
	memcpy(block, journal, sizeof(*journal));
	return ata_write_sectors(HIXFS_JOURNAL_SECTOR, 1, block);
}

static bool valid_meta(const u8 *meta, struct hixfs_header *out)
{
	const struct hixfs_header *h = (const struct hixfs_header *)meta;

	if (memcmp(h->magic, HIXFS_MAGIC, 7) ||
	    h->version != HIXFS_VERSION || h->count > HIXFS_MAX_FILES)
		return false;
	if (h->records_hash !=
	    hash_bytes(meta + sizeof(*h),
		       h->count * sizeof(struct hixfs_record)))
		return false;
	memcpy(out, h, sizeof(*out));
	return true;
}

static bool valid_journal(const struct hixfs_journal *j)
{
	return !memcmp(j->magic, HIXFS_MAGIC, 7) &&
	       j->version == HIXFS_VERSION &&
	       j->state == HIXFS_JOURNAL_PREPARED;
}

static int file_hash(const struct hixfs_record *r)
{
	u8 block[ATA_SECTOR_SIZE];
	u32 hash = 2166136261u;
	u32 left = r->size;
	u32 sector = r->start;

	while (left) {
		u32 n = min(left, (u32)ATA_SECTOR_SIZE);
		int ret = ata_read_sectors(sector++, 1, block);

		if (ret)
			return ret;
		hash = hash_update(hash, block, n);
		left -= n;
	}
	return (int)hash;
}

static bool payload_valid(const u8 *meta)
{
	const struct hixfs_header *h = (const struct hixfs_header *)meta;
	const struct hixfs_record *records =
		(const struct hixfs_record *)(meta + sizeof(*h));
	int i;

	for (i = 0; i < (int)h->count; i++) {
		int hash;
		u32 sectors_needed =
			(records[i].size + ATA_SECTOR_SIZE - 1) / ATA_SECTOR_SIZE;

		if (!records[i].name[0] || strchr(records[i].name, '/') ||
		    records[i].size > HIXFS_MAX_FILE_SIZE ||
		    records[i].start < HIXFS_DATA_START ||
		    records[i].start > ata_sector_count() ||
		    sectors_needed > ata_sector_count() - records[i].start)
			return false;
		hash = file_hash(&records[i]);
		if (hash < 0 || (u32)hash != records[i].data_hash)
			return false;
	}
	return true;
}

static int import_file(const struct hixfs_record *r)
{
	char path[VFS_PATH_MAX];
	struct file *f;
	u8 *data;
	size_t done = 0;
	int ret;

	if (!r->name[0] || strchr(r->name, '/') ||
	    r->size > HIXFS_MAX_FILE_SIZE)
		return -ENOEXEC;
	data = kmalloc(r->size ? r->size : 1);
	if (!data)
		return -ENOMEM;
	while (done < r->size) {
		size_t n = min((size_t)r->size - done, (size_t)ATA_SECTOR_SIZE);

		ret = read_bytes(r->start + done / ATA_SECTOR_SIZE,
				 data + done, n);
		if (ret)
			goto out;
		done += n;
	}
	if (hash_bytes(data, r->size) != r->data_hash) {
		ret = -EIO;
		goto out;
	}
	snprintf(path, sizeof(path), "/games/%s", r->name);
	ret = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC, &f);
	if (!ret) {
		ret = vfs_write(f, (const char *)data, r->size);
		vfs_close(f);
		if (ret == (int)r->size)
			ret = 0;
		else if (ret >= 0)
			ret = -EIO;
	}
out:
	kfree(data);
	return ret;
}

static int recover_journal(u8 *meta, struct hixfs_header *current)
{
	u8 journal_meta[HIXFS_META_SECTORS * ATA_SECTOR_SIZE];
	struct hixfs_journal journal;
	struct hixfs_header candidate;
	int ret;

	ret = read_bytes(HIXFS_JOURNAL_SECTOR, &journal, sizeof(journal));
	if (ret || !valid_journal(&journal))
		return 0;
	ret = read_bytes(HIXFS_JOURNAL_META, journal_meta,
			 sizeof(journal_meta));
	if (ret || !valid_meta(journal_meta, &candidate) ||
	    candidate.generation != journal.generation ||
	    hash_bytes(journal_meta, sizeof(journal_meta)) != journal.meta_hash ||
	    !payload_valid(journal_meta)) {
		memset(&journal, 0, sizeof(journal));
		return write_journal(&journal);
	}
	if (current && candidate.generation <= current->generation) {
		memset(&journal, 0, sizeof(journal));
		return write_journal(&journal);
	}
		return 0;
	ret = write_bytes(HIXFS_META_A, journal_meta, sizeof(journal_meta));
	if (!ret)
	ret = write_bytes(HIXFS_META_B, journal_meta, sizeof(journal_meta));
	if (!ret) {
		memcpy(meta, journal_meta, sizeof(journal_meta));
		if (current)
			memcpy(current, &candidate, sizeof(candidate));
		memset(&journal, 0, sizeof(journal));
		ret = write_journal(&journal);
	}
	return ret;
}

int persistfs_mount(void)
{
	u8 meta[HIXFS_META_SECTORS * ATA_SECTOR_SIZE];
	struct hixfs_header a, b, header;
	const struct hixfs_record *records;
	int ret, i, imported = 0;

	mounted = false;
	generation = 0;
	if (!ata_present())
		return -ENODEV;
	/* Read both copies independently; an invalid copy is simply ignored. */
	{
		u8 copy_a[HIXFS_META_SECTORS * ATA_SECTOR_SIZE];
		u8 copy_b[HIXFS_META_SECTORS * ATA_SECTOR_SIZE];
		bool va, vb;

		va = !read_bytes(HIXFS_META_A, copy_a, sizeof(copy_a)) &&
		     valid_meta(copy_a, &a);
		vb = !read_bytes(HIXFS_META_B, copy_b, sizeof(copy_b)) &&
		     valid_meta(copy_b, &b);
		if (va && (!vb || a.generation >= b.generation)) {
			memcpy(meta, copy_a, sizeof(meta));
			header = a;
		} else if (vb) {
			memcpy(meta, copy_b, sizeof(meta));
			header = b;
		} else {
			memset(meta, 0, sizeof(meta));
			memset(&header, 0, sizeof(header));
		}
	}
	ret = recover_journal(meta, header.magic[0] ? &header : NULL);
	if (ret)
		return ret;
	if (!valid_meta(meta, &header))
		return -ENOEXEC;
	ret = vfs_mkdir("/games");
	if (ret && ret != -EEXIST)
		return ret;
	records = (const struct hixfs_record *)(meta + sizeof(header));
	for (i = 0; i < (int)header.count; i++) {
		ret = import_file(&records[i]);
		if (ret)
			pr_warn("skipping %s (%d)\n", records[i].name, ret);
		else
			imported++;
	}
	generation = header.generation;
	mounted = true;
	pr_notice("mounted %d game file(s), generation %u\n",
		  imported, generation);
	return imported;
}

int persistfs_sync(void)
{
	struct dirent_rec entries[HIXFS_MAX_FILES];
	u8 meta[HIXFS_META_SECTORS * ATA_SECTOR_SIZE];
	struct hixfs_header *header = (struct hixfs_header *)meta;
	struct hixfs_record *records =
		(struct hixfs_record *)(meta + sizeof(*header));
	u8 block[ATA_SECTOR_SIZE];
	long count;
	u32 sector = HIXFS_DATA_START;
	int i, ret;

	if (!mounted || !ata_present())
		return 0;
	count = vfs_readdir("/games", entries, HIXFS_MAX_FILES);
	if (count < 0)
		return (int)count;
	if (count > HIXFS_MAX_FILES)
		return -ENOSPC;
	memset(meta, 0, sizeof(meta));
	memcpy(header->magic, HIXFS_MAGIC, 7);
	header->version = HIXFS_VERSION;
	header->generation = generation + 1;
	for (i = 0; i < count; i++) {
		struct file *f;
		char path[VFS_PATH_MAX];
		u32 left, hash = 2166136261u;
		size_t nlen;

		if (entries[i].type != VT_REG ||
		    entries[i].size > HIXFS_MAX_FILE_SIZE)
			continue;
		nlen = strlen(entries[i].name);
		if (!nlen || nlen > HIXFS_NAME_MAX)
			return -ENAMETOOLONG;
		memcpy(records[header->count].name, entries[i].name, nlen + 1);
		records[header->count].start = sector;
		records[header->count].size = entries[i].size;
		snprintf(path, sizeof(path), "/games/%s", entries[i].name);
		ret = vfs_open(path, O_RDONLY, &f);
		if (ret)
			return ret;
		left = entries[i].size;
		while (left) {
			u32 n = min(left, (u32)ATA_SECTOR_SIZE);
			ssize_t got = vfs_read(f, (char *)block, n);

			if (got != (ssize_t)n) {
				vfs_close(f);
				return got < 0 ? (int)got : -EIO;
			}
			ret = ata_write_sectors(sector++, 1, block);
			if (ret) {
				vfs_close(f);
				return ret;
			}
			hash = hash_update(hash, block, n);
			left -= n;
			if (n < ATA_SECTOR_SIZE)
				memset(block, 0, ATA_SECTOR_SIZE);
		}
		vfs_close(f);
		records[header->count].data_hash = hash;
		header->count++;
		if (header->count > HIXFS_MAX_FILES ||
		    sector > ata_sector_count())
			return -ENOSPC;
	}
	header->records_hash = hash_bytes(meta + sizeof(*header),
					  header->count * sizeof(*records));
	{
		struct hixfs_journal journal = {
			.magic = HIXFS_MAGIC,
			.version = HIXFS_VERSION,
			.state = HIXFS_JOURNAL_PREPARED,
			.generation = header->generation,
			.meta_hash = hash_bytes(meta, sizeof(meta)),
		};

		ret = write_bytes(HIXFS_JOURNAL_META, meta, sizeof(meta));
		if (!ret)
			ret = write_journal(&journal);
		if (!ret)
			ret = write_bytes(HIXFS_META_A, meta, sizeof(meta));
		if (!ret)
			ret = write_bytes(HIXFS_META_B, meta, sizeof(meta));
		if (!ret) {
			memset(&journal, 0, sizeof(journal));
			ret = write_journal(&journal);
		}
	}
	if (!ret)
		generation = header->generation;
	return ret;
}

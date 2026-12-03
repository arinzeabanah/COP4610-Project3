/*
 * Part 3 (Create): name conversion, building and placing directory entries,
 * cluster allocation, and FSInfo upkeep. Author: Arinze Abanah.
 */
#include "create.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BPB_FSINFO       48            /* boot sector offset of the FSInfo sector number */
#define FSI_LEAD_SIG     0x41615252u
#define FSI_STRUC_SIG    0x61417272u
#define FSI_TRAIL_SIG    0xAA550000u
#define FSI_STRUC_OFF    484
#define FSI_FREE_OFF     488
#define FSI_NEXT_OFF     492
#define FSI_TRAIL_OFF    508
#define FSI_UNKNOWN      0xFFFFFFFFu
#define MAX_DIR_BYTES    (1u << 21)    /* FAT spec limit on the size of a directory */

/* Raw entry offsets not already named in dir.h */
#define DIR_OFF_CRT_TIME   14
#define DIR_OFF_CRT_DATE   16
#define DIR_OFF_ACC_DATE   18
#define DIR_OFF_WRT_TIME   22
#define DIR_OFF_WRT_DATE   24

/* ---------- raw image I/O for fields outside the data region ---------- */

static bool image_read(FAT32 *fs, long offset, uint8_t *buf, size_t len)
{
    return fseek(fs->fp, offset, SEEK_SET) == 0 && fread(buf, 1, len, fs->fp) == len;
}

static bool image_write(FAT32 *fs, long offset, const uint8_t *buf, size_t len)
{
    if (fseek(fs->fp, offset, SEEK_SET) != 0 || fwrite(buf, 1, len, fs->fp) != len)
        return false;
    return fflush(fs->fp) == 0;
}

/* ---------- names and raw entries ---------- */

static bool valid_name_char(unsigned char c)
{
    return c > 127 || isalnum(c) || (c != '\0' && strchr("$%'-_@~`!(){}^#&", c));
}

bool name_to_raw83(const char *name, uint8_t out[DIR_NAME_LEN])
{
    memset(out, ' ', DIR_NAME_LEN);
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        memcpy(out, name, strlen(name));
        return true;
    }

    const char *dot = strchr(name, '.');
    size_t base_len = dot ? (size_t)(dot - name) : strlen(name);
    size_t ext_len = dot ? strlen(dot + 1) : 0;

    if (base_len == 0 || base_len > 8 || ext_len > 3)
        return false;
    if (dot != NULL && (ext_len == 0 || strchr(dot + 1, '.') != NULL))
        return false;

    for (size_t i = 0; i < base_len; i++) {
        if (!valid_name_char((unsigned char)name[i]))
            return false;
        out[i] = (uint8_t)toupper((unsigned char)name[i]);
    }
    for (size_t i = 0; i < ext_len; i++) {
        if (!valid_name_char((unsigned char)dot[1 + i]))
            return false;
        out[8 + i] = (uint8_t)toupper((unsigned char)dot[1 + i]);
    }
    return true;
}

void fat_timestamp(uint16_t *date, uint16_t *time_out)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    int year = t->tm_year + 1900 - 1980;   /* FAT dates count years from 1980 */

    if (year < 0)
        year = 0;
    *date = (uint16_t)((year << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday);
    *time_out = (uint16_t)((t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2));
}

void build_dir_entry(uint8_t raw[DIR_ENTRY_SIZE], const uint8_t name[DIR_NAME_LEN],
                     uint8_t attr, uint32_t first_cluster, uint32_t size)
{
    uint16_t date, tm;

    memset(raw, 0, DIR_ENTRY_SIZE);
    memcpy(raw, name, DIR_NAME_LEN);
    raw[DIR_OFF_ATTR] = attr;
    fat_timestamp(&date, &tm);
    put_le16(raw + DIR_OFF_CRT_TIME, tm);
    put_le16(raw + DIR_OFF_CRT_DATE, date);
    put_le16(raw + DIR_OFF_ACC_DATE, date);
    put_le16(raw + DIR_OFF_WRT_TIME, tm);
    put_le16(raw + DIR_OFF_WRT_DATE, date);
    put_le16(raw + DIR_OFF_CLUS_HI, (uint16_t)(first_cluster >> 16));
    put_le16(raw + DIR_OFF_CLUS_LO, (uint16_t)(first_cluster & 0xFFFF));
    put_le32(raw + DIR_OFF_FILE_SIZE, size);
}

bool dir_read_entry(FAT32 *fs, uint32_t dir_cluster, uint32_t entry_offset,
                    uint8_t raw[DIR_ENTRY_SIZE])
{
    if (entry_offset + DIR_ENTRY_SIZE > fs->bytes_per_cluster)
        return false;
    return image_read(fs, cluster_offset(fs, dir_cluster) + entry_offset, raw,
                      DIR_ENTRY_SIZE);
}

bool dir_write_entry(FAT32 *fs, uint32_t dir_cluster, uint32_t entry_offset,
                     const uint8_t raw[DIR_ENTRY_SIZE])
{
    if (!cluster_valid(fs, dir_cluster) ||
        entry_offset + DIR_ENTRY_SIZE > fs->bytes_per_cluster)
        return false;
    return image_write(fs, cluster_offset(fs, dir_cluster) + entry_offset, raw,
                       DIR_ENTRY_SIZE);
}

bool dir_add_entry(FAT32 *fs, uint32_t dir_cluster, const uint8_t raw[DIR_ENTRY_SIZE],
                   uint32_t *out_cluster, uint32_t *out_offset)
{
    if (!chain_valid(fs, dir_cluster))
        return false;   /* never write into a damaged directory */

    uint8_t *buf = malloc(fs->bytes_per_cluster);
    if (buf == NULL)
        return false;

    /* reuse the first deleted (0xE5) or never-used (0x00) slot */
    uint32_t cluster = dir_cluster, clusters_seen = 0;
    while (true) {
        if (!read_cluster(fs, cluster, buf))
            break;
        clusters_seen++;
        for (uint32_t off = 0; off < fs->bytes_per_cluster; off += DIR_ENTRY_SIZE) {
            if (buf[off] != ENTRY_END && buf[off] != ENTRY_FREE)
                continue;
            bool placed = dir_write_entry(fs, cluster, off, raw);
            if (placed) {
                if (out_cluster)
                    *out_cluster = cluster;
                if (out_offset)
                    *out_offset = off;
            }
            free(buf);
            return placed;
        }
        uint32_t next = fat_get(fs, cluster);
        if (is_eoc(next))
            break;
        cluster = next;   /* safe: chain_valid checked every link */
    }
    free(buf);

    /* every slot is taken: grow the directory by one zeroed cluster */
    uint32_t fresh;
    if ((uint64_t)clusters_seen * fs->bytes_per_cluster >= MAX_DIR_BYTES ||
        !fat_extend_chain(fs, cluster, &fresh) || !dir_write_entry(fs, fresh, 0, raw))
        return false;
    if (out_cluster)
        *out_cluster = fresh;
    if (out_offset)
        *out_offset = 0;
    return true;
}

/* ---------- FSInfo ---------- */

/* Byte offset of the FSInfo sector, or -1 if it is missing or its signatures are wrong. */
static long fsinfo_offset(FAT32 *fs)
{
    uint8_t field[2], sig[4];

    if (!image_read(fs, BPB_FSINFO, field, 2))
        return -1;
    uint16_t sector = le16(field);
    if (sector == 0 || sector >= fs->reserved_sectors)
        return -1;

    long off = (long)sector * fs->bytes_per_sector;
    if (!image_read(fs, off, sig, 4) || le32(sig) != FSI_LEAD_SIG ||
        !image_read(fs, off + FSI_STRUC_OFF, sig, 4) || le32(sig) != FSI_STRUC_SIG ||
        !image_read(fs, off + FSI_TRAIL_OFF, sig, 4) || le32(sig) != FSI_TRAIL_SIG)
        return -1;
    return off;
}

void fsinfo_adjust(FAT32 *fs, int delta, uint32_t next_free_hint)
{
    long off = fsinfo_offset(fs);
    uint8_t field[4];

    if (off < 0)
        return;
    if (image_read(fs, off + FSI_FREE_OFF, field, 4) && le32(field) != FSI_UNKNOWN) {
        put_le32(field, (uint32_t)((int64_t)le32(field) + delta));
        image_write(fs, off + FSI_FREE_OFF, field, 4);
    }
    put_le32(field, next_free_hint);
    image_write(fs, off + FSI_NEXT_OFF, field, 4);
}

/* ---------- cluster allocation ---------- */

/*
 * Walks the active FAT one sector at a time, starting at cluster `from` and
 * wrapping around once. Without count_out it returns the first free cluster
 * (0 if none); with count_out it counts every free cluster instead.
 */
static uint32_t scan_fat(FAT32 *fs, uint32_t from, uint32_t *count_out)
{
    uint32_t per_sector = fs->bytes_per_sector / 4;
    long fat_start = (long)fs->reserved_sectors * fs->bytes_per_sector +
                     (long)fs->active_fat * fs->fat_size * fs->bytes_per_sector;
    uint8_t *buf = malloc(fs->bytes_per_sector);
    uint32_t loaded = UINT32_MAX;   /* FAT sector currently held in buf */
    uint32_t found = 0, count = 0;

    if (buf == NULL)
        return 0;
    if (!cluster_valid(fs, from))
        from = 2;

    for (uint32_t i = 0; i < fs->total_clusters; i++) {
        uint32_t cluster = 2 + (from - 2 + i) % fs->total_clusters;
        uint32_t sector = cluster / per_sector;
        if (sector != loaded) {
            if (!image_read(fs, fat_start + (long)sector * fs->bytes_per_sector, buf,
                            fs->bytes_per_sector))
                break;
            loaded = sector;
        }
        if ((le32(buf + (cluster % per_sector) * 4) & FAT_ENTRY_MASK) != FAT_FREE)
            continue;
        if (count_out == NULL) {
            found = cluster;
            break;
        }
        count++;
    }

    free(buf);
    if (count_out != NULL)
        *count_out = count;
    return found;
}

uint32_t fat_free_count(FAT32 *fs)
{
    uint32_t count = 0;
    scan_fat(fs, 2, &count);
    return count;
}

uint32_t fat_alloc_cluster(FAT32 *fs)
{
    static uint32_t hint = 2;   /* resume searching where the last allocation stopped */

    uint32_t cluster = scan_fat(fs, hint, NULL);
    if (cluster == 0)
        return 0;

    uint8_t *zeros = calloc(1, fs->bytes_per_cluster);
    bool ok = zeros != NULL && write_cluster(fs, cluster, zeros) &&
              fat_set(fs, cluster, FAT_EOC);
    free(zeros);
    if (!ok)
        return 0;

    hint = cluster + 1;
    fsinfo_adjust(fs, -1, cluster);
    return cluster;
}

bool fat_extend_chain(FAT32 *fs, uint32_t last, uint32_t *new_cluster)
{
    uint32_t cluster = fat_alloc_cluster(fs);
    if (cluster == 0)
        return false;
    if (!fat_set(fs, last, cluster)) {
        fat_set(fs, cluster, FAT_FREE);   /* give it back */
        fsinfo_adjust(fs, 1, cluster);
        return false;
    }
    if (new_cluster != NULL)
        *new_cluster = cluster;
    return true;
}

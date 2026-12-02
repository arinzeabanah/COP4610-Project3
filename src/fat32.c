#include "fat32.h"

#include <stdlib.h>
#include <string.h>

#define BOOT_SECTOR_SIZE 512

/* Boot sector (BPB) byte offsets, from the Microsoft FAT32 specification. */
#define BPB_BYTS_PER_SEC 11
#define BPB_SEC_PER_CLUS 13
#define BPB_RSVD_SEC_CNT 14
#define BPB_NUM_FATS     16
#define BPB_TOT_SEC_16   19
#define BPB_TOT_SEC_32   32
#define BPB_FAT_SZ_32    36
#define BPB_ROOT_ENT_CNT 17
#define BPB_FAT_SZ_16    22
#define BPB_EXT_FLAGS    40
#define BPB_ROOT_CLUS    44
#define BS_SIGNATURE     510   /* bytes 0x55 0xAA */

#define EXT_FLAGS_NO_MIRROR  0x0080   /* bit 7: only the active FAT is in use */
#define EXT_FLAGS_ACTIVE_FAT 0x000F   /* bits 0-3: zero-based active FAT number */

uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

/* Copies the last path component of path into out (e.g. "dir/fat32.img" -> "fat32.img"). */
static void base_name(const char *path, char *out, size_t out_len)
{
    const char *slash = strrchr(path, '/');
    const char *start = slash ? slash + 1 : path;
    strncpy(out, start, out_len - 1);
    out[out_len - 1] = '\0';
}

/* FAT32 allows only these sector sizes. */
static bool is_valid_sector_size(uint16_t bytes)
{
    return bytes == 512 || bytes == 1024 || bytes == 2048 || bytes == 4096;
}

/* Sectors per cluster must be a power of two between 1 and 128. */
static bool is_valid_cluster_factor(uint8_t sectors)
{
    return sectors != 0 && (sectors & (sectors - 1)) == 0 && sectors <= 128;
}

/* Fills the BPB fields of fs from a raw boot sector. Returns false if values are invalid. */
static bool parse_boot_sector(FAT32 *fs, const uint8_t *bs)
{
    /* boot sector signature, and fields that are always 0 on FAT32 (FAT12/16 only) */
    if (bs[BS_SIGNATURE] != 0x55 || bs[BS_SIGNATURE + 1] != 0xAA ||
        le16(bs + BPB_ROOT_ENT_CNT) != 0 || le16(bs + BPB_FAT_SZ_16) != 0)
        return false;

    fs->bytes_per_sector = le16(bs + BPB_BYTS_PER_SEC);
    fs->sectors_per_cluster = bs[BPB_SEC_PER_CLUS];
    fs->reserved_sectors = le16(bs + BPB_RSVD_SEC_CNT);
    fs->num_fats = bs[BPB_NUM_FATS];
    fs->total_sectors = le32(bs + BPB_TOT_SEC_32);
    if (fs->total_sectors == 0)
        fs->total_sectors = le16(bs + BPB_TOT_SEC_16);
    fs->fat_size = le32(bs + BPB_FAT_SZ_32);
    fs->root_cluster = le32(bs + BPB_ROOT_CLUS);
    uint16_t ext_flags = le16(bs + BPB_EXT_FLAGS);
    fs->fat_mirrored = (ext_flags & EXT_FLAGS_NO_MIRROR) == 0;
    fs->active_fat = fs->fat_mirrored ? 0 : (uint8_t)(ext_flags & EXT_FLAGS_ACTIVE_FAT);

    if (!is_valid_sector_size(fs->bytes_per_sector) ||
        !is_valid_cluster_factor(fs->sectors_per_cluster) ||
        fs->reserved_sectors == 0 || fs->num_fats == 0 || fs->fat_size == 0 ||
        fs->active_fat >= fs->num_fats)
        return false;

    uint64_t first_data = fs->reserved_sectors + (uint64_t)fs->num_fats * fs->fat_size;
    if (fs->total_sectors <= first_data)
        return false;
    fs->first_data_sector = (uint32_t)first_data;
    fs->total_clusters = (fs->total_sectors - fs->first_data_sector) /
                         fs->sectors_per_cluster;
    fs->bytes_per_cluster = (uint32_t)fs->bytes_per_sector * fs->sectors_per_cluster;

    /* every data cluster (plus the 2 reserved entries) must have a FAT entry */
    if (fs->total_clusters == 0 ||
        fat32_entries_per_fat(fs) < (uint64_t)fs->total_clusters + 2)
        return false;
    return cluster_valid(fs, fs->root_cluster);
}

FAT32 *fat32_mount(const char *path)
{
    FILE *fp = fopen(path, "r+b");
    if (fp == NULL)
        return NULL;

    uint8_t bs[BOOT_SECTOR_SIZE];
    if (fread(bs, 1, BOOT_SECTOR_SIZE, fp) != BOOT_SECTOR_SIZE) {
        fclose(fp);
        return NULL;
    }

    FAT32 *fs = calloc(1, sizeof(FAT32));
    if (fs == NULL) {
        fclose(fp);
        return NULL;
    }
    fs->fp = fp;
    base_name(path, fs->image_name, sizeof(fs->image_name));

    if (!parse_boot_sector(fs, bs)) {
        fat32_unmount(fs);
        return NULL;
    }

    fseek(fp, 0, SEEK_END);
    fs->image_size = ftell(fp);

    /* reject truncated images: the file must hold every sector the boot sector claims */
    uint64_t expected = (uint64_t)fs->total_sectors * fs->bytes_per_sector;
    if (fs->image_size < 0 || (uint64_t)fs->image_size < expected) {
        fat32_unmount(fs);
        return NULL;
    }
    return fs;
}

void fat32_unmount(FAT32 *fs)
{
    if (fs == NULL)
        return;
    if (fs->fp != NULL) {
        fflush(fs->fp);
        fclose(fs->fp);
    }
    free(fs);
}

uint32_t fat32_entries_per_fat(const FAT32 *fs)
{
    return (uint32_t)(((uint64_t)fs->fat_size * fs->bytes_per_sector) / 4);
}

long cluster_offset(const FAT32 *fs, uint32_t cluster)
{
    uint64_t sector = fs->first_data_sector +
                      (uint64_t)(cluster - 2) * fs->sectors_per_cluster;
    return (long)(sector * fs->bytes_per_sector);
}

bool cluster_valid(const FAT32 *fs, uint32_t cluster)
{
    return cluster >= 2 && cluster < fs->total_clusters + 2;
}

bool is_eoc(uint32_t value)
{
    return (value & FAT_ENTRY_MASK) >= FAT_EOC_MIN;
}

/* Byte offset of cluster n's entry inside FAT number fat_index. */
static long fat_entry_offset(const FAT32 *fs, uint32_t fat_index, uint32_t cluster)
{
    uint64_t fat_start = (uint64_t)fs->reserved_sectors * fs->bytes_per_sector +
                         (uint64_t)fat_index * fs->fat_size * fs->bytes_per_sector;
    return (long)(fat_start + (uint64_t)cluster * 4);
}

bool fat_read(FAT32 *fs, uint32_t cluster, uint32_t *out)
{
    uint8_t raw[4];
    if (cluster >= fat32_entries_per_fat(fs))
        return false;
    if (fseek(fs->fp, fat_entry_offset(fs, fs->active_fat, cluster), SEEK_SET) != 0 ||
        fread(raw, 1, 4, fs->fp) != 4)
        return false;
    *out = le32(raw) & FAT_ENTRY_MASK;
    return true;
}

bool chain_valid(FAT32 *fs, uint32_t start)
{
    uint32_t cluster = start;
    /* a chain can't be longer than the number of clusters; more steps means it loops */
    for (uint32_t steps = 0; steps < fs->total_clusters; steps++) {
        uint32_t next;
        if (!cluster_valid(fs, cluster) || !fat_read(fs, cluster, &next))
            return false;
        if (is_eoc(next))
            return true;
        cluster = next;  /* FAT_FREE, FAT_BAD and out-of-range values fail next check */
    }
    return false;
}

uint32_t fat_get(FAT32 *fs, uint32_t cluster)
{
    uint32_t value;
    if (!fat_read(fs, cluster, &value))
        return FAT_EOC;  /* callers that need to detect errors use fat_read */
    return value;
}

bool fat_set(FAT32 *fs, uint32_t cluster, uint32_t value)
{
    if (cluster >= fat32_entries_per_fat(fs))
        return false;
    /* mirrored: update every copy; otherwise only the active FAT is in use */
    uint32_t first = fs->fat_mirrored ? 0 : fs->active_fat;
    uint32_t last = fs->fat_mirrored ? fs->num_fats : (uint32_t)fs->active_fat + 1;
    for (uint32_t i = first; i < last; i++) {
        long off = fat_entry_offset(fs, i, cluster);
        uint8_t raw[4];
        if (fseek(fs->fp, off, SEEK_SET) != 0 || fread(raw, 1, 4, fs->fp) != 4)
            return false;
        /* keep the reserved upper 4 bits as they were */
        uint32_t merged = (le32(raw) & ~FAT_ENTRY_MASK) | (value & FAT_ENTRY_MASK);
        put_le32(raw, merged);
        if (fseek(fs->fp, off, SEEK_SET) != 0 || fwrite(raw, 1, 4, fs->fp) != 4)
            return false;
    }
    fflush(fs->fp);
    return true;
}

bool read_cluster(FAT32 *fs, uint32_t cluster, uint8_t *buf)
{
    if (!cluster_valid(fs, cluster))
        return false;
    if (fseek(fs->fp, cluster_offset(fs, cluster), SEEK_SET) != 0)
        return false;
    return fread(buf, 1, fs->bytes_per_cluster, fs->fp) == fs->bytes_per_cluster;
}

bool write_cluster(FAT32 *fs, uint32_t cluster, const uint8_t *buf)
{
    if (!cluster_valid(fs, cluster))
        return false;
    if (fseek(fs->fp, cluster_offset(fs, cluster), SEEK_SET) != 0)
        return false;
    if (fwrite(buf, 1, fs->bytes_per_cluster, fs->fp) != fs->bytes_per_cluster)
        return false;
    fflush(fs->fp);
    return true;
}

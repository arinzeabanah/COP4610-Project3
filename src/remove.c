/* Removing directory entries and freeing cluster chains. Author: Robyn Wilson. */
#include "remove.h"
#include "create.h"

#include <stdlib.h>
#include <string.h>

#define LFN_OFF_CHECKSUM 13
#define MAX_LFN_SLOTS    20   /* a long name never needs more slots than this */

/* Where one 32-byte slot lives, plus the checksum if it is a long-name slot. */
typedef struct {
    uint32_t cluster;
    uint32_t offset;
    uint8_t checksum;
} Slot;

/* Checksum of a short name, as stored in the long-name slots that belong to it. */
static uint8_t short_name_checksum(const uint8_t name[DIR_NAME_LEN])
{
    uint8_t sum = 0;
    for (int i = 0; i < DIR_NAME_LEN; i++)
        sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + name[i]);
    return sum;
}

static bool mark_deleted(FAT32 *fs, uint32_t cluster, uint32_t offset)
{
    uint8_t raw[DIR_ENTRY_SIZE];
    if (!dir_read_entry(fs, cluster, offset, raw))
        return false;
    raw[0] = ENTRY_FREE;
    return dir_write_entry(fs, cluster, offset, raw);
}

/* Marks the long-name slots of entry as deleted, and the entry itself unless keep_short. */
static bool remove_slots(FAT32 *fs, uint32_t dir_start, const DirEntry *entry,
                         bool keep_short)
{
    if (!chain_valid(fs, dir_start))
        return false;
    uint8_t *buf = malloc(fs->bytes_per_cluster);
    if (buf == NULL)
        return false;

    Slot lfn[MAX_LFN_SLOTS];   /* long-name slots seen just before the current slot */
    int count = 0;
    uint32_t cluster = dir_start;
    bool ok = false;

    while (read_cluster(fs, cluster, buf)) {
        for (uint32_t off = 0; off < fs->bytes_per_cluster; off += DIR_ENTRY_SIZE) {
            const uint8_t *raw = buf + off;
            if (cluster == entry->dir_cluster && off == entry->entry_offset) {
                uint8_t sum = short_name_checksum(entry->raw_name);
                ok = keep_short || mark_deleted(fs, cluster, off);
                for (int i = 0; ok && i < count; i++)
                    if (lfn[i].checksum == sum)
                        ok = mark_deleted(fs, lfn[i].cluster, lfn[i].offset);
                free(buf);
                return ok;
            }
            bool is_lfn = raw[0] != ENTRY_FREE && raw[DIR_OFF_ATTR] == ATTR_LONG_NAME;
            if (is_lfn && count < MAX_LFN_SLOTS) {
                lfn[count].cluster = cluster;
                lfn[count].offset = off;
                lfn[count].checksum = raw[LFN_OFF_CHECKSUM];
                count++;
            } else {
                count = 0;
            }
        }
        uint32_t next;
        if (!fat_read(fs, cluster, &next) || is_eoc(next))
            break;
        cluster = next;
    }
    free(buf);
    return false;
}

bool dir_remove_entry(FAT32 *fs, uint32_t dir_start, const DirEntry *entry)
{
    return remove_slots(fs, dir_start, entry, false);
}

bool dir_remove_long_name(FAT32 *fs, uint32_t dir_start, const DirEntry *entry)
{
    return remove_slots(fs, dir_start, entry, true);
}

bool fat_free_chain(FAT32 *fs, uint32_t start)
{
    uint32_t cluster = start;
    int freed = 0;
    bool ok = true;

    while (cluster_valid(fs, cluster)) {
        uint32_t next;
        if (!fat_read(fs, cluster, &next) || !fat_set(fs, cluster, FAT_FREE)) {
            ok = false;
            break;
        }
        freed++;
        if (is_eoc(next))
            break;
        cluster = next;
    }
    if (freed > 0)
        fsinfo_adjust(fs, freed, start);
    return ok;
}

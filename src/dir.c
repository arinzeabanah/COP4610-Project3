#include "dir.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void format_83_name(const uint8_t *raw, char *out)
{
    int len = 0;
    int name_end = 8;
    while (name_end > 0 && raw[name_end - 1] == ' ')
        name_end--;
    for (int i = 0; i < name_end; i++)
        out[len++] = (char)raw[i];
    /* 0x05 in the first byte stands for a real 0xE5 character */
    if (len > 0 && (uint8_t)out[0] == 0x05)
        out[0] = (char)0xE5;

    int ext_end = 11;
    while (ext_end > 8 && raw[ext_end - 1] == ' ')
        ext_end--;
    if (ext_end > 8) {
        out[len++] = '.';
        for (int i = 8; i < ext_end; i++)
            out[len++] = (char)raw[i];
    }
    out[len] = '\0';
}

uint32_t entry_cluster(const uint8_t *raw)
{
    return ((uint32_t)le16(raw + DIR_OFF_CLUS_HI) << 16) | le16(raw + DIR_OFF_CLUS_LO);
}

bool entry_is_dir(const DirEntry *entry)
{
    return (entry->attr & ATTR_DIRECTORY) != 0;
}

/* Fills a DirEntry from a raw 32-byte entry. */
static void decode_entry(const uint8_t *raw, uint32_t cluster, uint32_t offset, DirEntry *e)
{
    memcpy(e->raw_name, raw, DIR_NAME_LEN);
    format_83_name(raw, e->name);
    e->attr = raw[DIR_OFF_ATTR];
    e->first_cluster = entry_cluster(raw);
    e->size = le32(raw + DIR_OFF_FILE_SIZE);
    e->dir_cluster = cluster;
    e->entry_offset = offset;
}

bool dir_iterate(FAT32 *fs, uint32_t cluster, dir_visit_fn visit, void *ctx)
{
    /* Check the whole chain first so a damaged directory reports an error
     * before anything is visited (and a cycle can't repeat entries). */
    if (!chain_valid(fs, cluster))
        return false;
    uint8_t *buf = malloc(fs->bytes_per_cluster);
    if (buf == NULL)
        return false;

    while (true) {
        if (!read_cluster(fs, cluster, buf))
            break;
        for (uint32_t off = 0; off < fs->bytes_per_cluster; off += DIR_ENTRY_SIZE) {
            const uint8_t *raw = buf + off;
            if (raw[0] == ENTRY_END)
                goto finished;
            if (raw[0] == ENTRY_FREE)
                continue;
            uint8_t attr = raw[DIR_OFF_ATTR];
            if ((attr & ATTR_LONG_NAME) == ATTR_LONG_NAME || (attr & ATTR_VOLUME_ID))
                continue;

            DirEntry entry;
            decode_entry(raw, cluster, off, &entry);
            if (!visit(&entry, ctx))
                goto finished;
        }
        uint32_t next;
        if (!fat_read(fs, cluster, &next))
            break;
        if (is_eoc(next))
            goto finished;
        cluster = next;  /* safe: chain_valid already checked every link */
    }
    free(buf);
    return false;
finished:
    free(buf);
    return true;
}

/* Context passed through dir_iterate by dir_find. */
typedef struct {
    const char *target;
    DirEntry *out;
    bool found;
} FindCtx;

static bool names_equal(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b))
            return false;
        a++;
        b++;
    }
    return *a == *b;
}

static bool find_visit(const DirEntry *entry, void *ctx)
{
    FindCtx *fc = ctx;
    if (names_equal(entry->name, fc->target)) {
        *fc->out = *entry;
        fc->found = true;
        return false;  /* stop */
    }
    return true;
}

DirLookup dir_find(FAT32 *fs, uint32_t cluster, const char *name, DirEntry *out)
{
    FindCtx fc = { name, out, false };
    bool ok = dir_iterate(fs, cluster, find_visit, &fc);
    if (fc.found)
        return DIR_FOUND;
    return ok ? DIR_NOT_FOUND : DIR_READ_ERROR;
}

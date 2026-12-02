#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "fat32.h"

#define DIR_ENTRY_SIZE   32
#define DIR_NAME_LEN     11     /* raw 8.3 name: 8 name chars + 3 extension chars */
#define ENTRY_FREE       0xE5   /* first name byte of a deleted entry */
#define ENTRY_END        0x00   /* first name byte: no more entries follow */

#define ATTR_READ_ONLY   0x01
#define ATTR_HIDDEN      0x02
#define ATTR_SYSTEM      0x04
#define ATTR_VOLUME_ID   0x08
#define ATTR_DIRECTORY   0x10
#define ATTR_ARCHIVE     0x20
#define ATTR_LONG_NAME   0x0F

/* Raw entry field offsets */
#define DIR_OFF_ATTR       11
#define DIR_OFF_CLUS_HI    20
#define DIR_OFF_CLUS_LO    26
#define DIR_OFF_FILE_SIZE  28

/* A decoded short (8.3) directory entry plus where it lives on disk. */
typedef struct {
    char name[13];          /* "NAME" or "NAME.EXT", NUL terminated */
    uint8_t raw_name[DIR_NAME_LEN];
    uint8_t attr;
    uint32_t first_cluster;
    uint32_t size;
    uint32_t dir_cluster;   /* cluster of the directory holding this entry */
    uint32_t entry_offset;  /* byte offset of the entry inside dir_cluster */
} DirEntry;

/* Called once per entry; return false to stop iterating early. */
typedef bool (*dir_visit_fn)(const DirEntry *entry, void *ctx);

/* Result of a directory lookup. */
typedef enum {
    DIR_FOUND,
    DIR_NOT_FOUND,
    DIR_READ_ERROR      /* the directory's cluster chain is broken or unreadable */
} DirLookup;

/* Visits every valid short entry in the directory starting at cluster.
 * Skips deleted, long-name and volume-label entries. Returns false if the cluster chain
 * is invalid, loops, or can't be read; the chain is checked before any entry is visited. */
bool dir_iterate(FAT32 *fs, uint32_t cluster, dir_visit_fn visit, void *ctx);

/* Looks up name (case-insensitive) in the directory; fills out when DIR_FOUND. */
DirLookup dir_find(FAT32 *fs, uint32_t cluster, const char *name, DirEntry *out);

/* Converts a raw 11-byte 8.3 name to "NAME" / "NAME.EXT". out must hold 13 bytes. */
void format_83_name(const uint8_t *raw, char *out);

/* First cluster stored in a raw 32-byte entry. */
uint32_t entry_cluster(const uint8_t *raw);

/* True if the entry is a directory. */
bool entry_is_dir(const DirEntry *entry);

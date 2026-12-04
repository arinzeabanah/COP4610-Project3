#pragma once
/*
 * remove.h - helpers for removing directory entries and freeing clusters.
 * Used by mv (Part 5), rm and rmdir (Part 6). Author: Robyn Wilson.
 */
#include <stdbool.h>
#include <stdint.h>

#include "dir.h"
#include "fat32.h"

/* Marks the entry as deleted, along with any long-name slots that belong to it.
 * dir_start is the first cluster of the directory holding the entry. */
bool dir_remove_entry(FAT32 *fs, uint32_t dir_start, const DirEntry *entry);

/* Marks only the long-name slots that belong to the entry as deleted; the short entry
 * itself is kept. Used when an entry is renamed in place. */
bool dir_remove_long_name(FAT32 *fs, uint32_t dir_start, const DirEntry *entry);

/* Frees every cluster of the chain starting at start and updates FSInfo.
 * The caller must have checked the chain with chain_valid. */
bool fat_free_chain(FAT32 *fs, uint32_t start);

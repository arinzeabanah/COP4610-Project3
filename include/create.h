#pragma once
/*
 * create.h - Part 3 (Create): helpers for making new entries and allocating space.
 * Author: Arinze Abanah.
 *
 * Built on fat32.h (fat_set, read_cluster, write_cluster, chain_valid). Part 5 and
 * Part 6 can reuse these for write, mv, rm and rmdir; see the notes on each one.
 */
#include <stdbool.h>
#include <stdint.h>

#include "dir.h"
#include "fat32.h"

/* ---------- names and raw entries ---------- */

/* Converts "foo" or "foo.txt" into the space-padded uppercase 11-byte form.
 * Returns false if it is not a legal 8.3 short name ("." and ".." are allowed). */
bool name_to_raw83(const char *name, uint8_t out[DIR_NAME_LEN]);

/* Current local time in FAT date and time format. (Part 5: use when updating
 * a file's write time.) */
void fat_timestamp(uint16_t *date, uint16_t *time);

/* Fills a raw 32-byte entry: name, attributes, first cluster, size, and the
 * creation/write/access timestamps set to now. */
void build_dir_entry(uint8_t raw[DIR_ENTRY_SIZE], const uint8_t name[DIR_NAME_LEN],
                     uint8_t attr, uint32_t first_cluster, uint32_t size);

/* Read or overwrite the 32-byte entry at entry_offset inside dir_cluster.
 * (Part 5: read an open file's entry, change the size/cluster, write it back.) */
bool dir_read_entry(FAT32 *fs, uint32_t dir_cluster, uint32_t entry_offset,
                    uint8_t raw[DIR_ENTRY_SIZE]);
bool dir_write_entry(FAT32 *fs, uint32_t dir_cluster, uint32_t entry_offset,
                     const uint8_t raw[DIR_ENTRY_SIZE]);

/* Stores raw in the first free slot of the directory starting at dir_cluster,
 * adding a zeroed cluster to the directory if every slot is taken. Refuses to
 * touch a directory whose cluster chain is broken. Where the entry landed is
 * returned through out_cluster / out_offset (either may be NULL).
 * (Part 5: mv into another directory.) */
bool dir_add_entry(FAT32 *fs, uint32_t dir_cluster, const uint8_t raw[DIR_ENTRY_SIZE],
                   uint32_t *out_cluster, uint32_t *out_offset);

/* ---------- cluster allocation ---------- */

/* Finds a free cluster, zeroes it, and marks it end-of-chain. 0 if the image is full. */
uint32_t fat_alloc_cluster(FAT32 *fs);

/* Allocates one zeroed cluster and links it after `last`. (Part 5: growing a file.) */
bool fat_extend_chain(FAT32 *fs, uint32_t last, uint32_t *new_cluster);

/* Number of free clusters. (Part 5: check there is room before writing anything.) */
uint32_t fat_free_count(FAT32 *fs);

/* Adds delta to the FSInfo free-cluster count and stores a next-free hint.
 * Does nothing if the FSInfo sector is missing or invalid.
 * (Part 6: after freeing n clusters with fat_set(..., FAT_FREE), call
 * fsinfo_adjust(fs, n, first_freed) so the count stays correct.) */
void fsinfo_adjust(FAT32 *fs, int delta, uint32_t next_free_hint);

#pragma once

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#define FAT_ENTRY_MASK   0x0FFFFFFFu  /* upper 4 bits of a FAT32 entry are reserved */
#define FAT_EOC_MIN      0x0FFFFFF8u  /* values >= this mark end of a cluster chain */
#define FAT_EOC          0x0FFFFFFFu  /* value written to terminate a chain */
#define FAT_FREE         0x00000000u  /* unallocated cluster */
#define FAT_BAD          0x0FFFFFF7u  /* cluster marked as bad */
#define MAX_NAME_LEN     256

/* Boot sector (BPB) values plus fields derived from them. */
typedef struct {
    FILE *fp;                       /* open handle to the image ("r+b") */
    char image_name[MAX_NAME_LEN];  /* base name of the image, used in the prompt */
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t num_fats;
    uint32_t total_sectors;
    uint32_t fat_size;              /* sectors occupied by ONE FAT */
    uint32_t root_cluster;
    bool fat_mirrored;              /* BPB_ExtFlags bit 7 clear: all FATs kept identical */
    uint8_t active_fat;             /* FAT to use when not mirrored (ExtFlags bits 0-3) */
    uint32_t first_data_sector;
    uint32_t total_clusters;        /* clusters in the data region */
    uint32_t bytes_per_cluster;
    long image_size;                /* bytes */
} FAT32;

/* Opens the image and parses its boot sector. Returns NULL on failure. */
FAT32 *fat32_mount(const char *path);
/* Closes the image and frees the structure. */
void fat32_unmount(FAT32 *fs);

/* Number of 32-bit entries in a single FAT. */
uint32_t fat32_entries_per_fat(const FAT32 *fs);
/* Byte offset in the image where cluster n's data starts. */
long cluster_offset(const FAT32 *fs, uint32_t cluster);
/* True if cluster number is a valid data cluster for this image. */
bool cluster_valid(const FAT32 *fs, uint32_t cluster);
/* True if a FAT value marks the end of a chain. */
bool is_eoc(uint32_t value);

/* Reads the FAT entry for cluster n (from the active FAT) into *out. False on error. */
bool fat_read(FAT32 *fs, uint32_t cluster, uint32_t *out);
/* True if the chain starting at start reaches end-of-chain through valid clusters only
 * (no free/bad/out-of-range links, no cycles). */
bool chain_valid(FAT32 *fs, uint32_t start);
/* Same as fat_read but returns FAT_EOC on error (use when errors need no handling). */
uint32_t fat_get(FAT32 *fs, uint32_t cluster);
/* Writes value into the entry for cluster n: every FAT copy when mirroring is on,
 * otherwise only the active FAT. Returns false on error. */
bool fat_set(FAT32 *fs, uint32_t cluster, uint32_t value);

/* Reads/writes one whole cluster (bytes_per_cluster bytes). Return false on error. */
bool read_cluster(FAT32 *fs, uint32_t cluster, uint8_t *buf);
bool write_cluster(FAT32 *fs, uint32_t cluster, const uint8_t *buf);

/* Little-endian decode/encode helpers for on-disk fields. */
uint16_t le16(const uint8_t *p);
uint32_t le32(const uint8_t *p);
void put_le16(uint8_t *p, uint16_t v);
void put_le32(uint8_t *p, uint32_t v);

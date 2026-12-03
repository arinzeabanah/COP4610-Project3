#pragma once
/*
 * openfile.h - Part 4 (Read): the open-file table. Author: Arinze Abanah.
 *
 * The table lives in Shell (shell->open_files). A file is identified by where
 * its directory entry sits (dir_cluster + entry_offset), so files with the same
 * name in different directories never collide.
 */
#include <stdbool.h>
#include <stdint.h>

#include "dir.h"

#define MAX_OPEN_FILES  10
#define OPEN_PATH_LEN   4096

#define MODE_READ   0x1
#define MODE_WRITE  0x2

typedef struct {
    bool in_use;
    char name[13];               /* "NAME" or "NAME.EXT" */
    char flag[4];                /* flag as typed: -r, -w, -rw, -wr */
    int mode;                    /* MODE_READ | MODE_WRITE bits */
    uint32_t offset;             /* current read/write position in bytes */
    char path[OPEN_PATH_LEN];    /* path inside the image, like "BLUE/HELLO" */
    uint32_t dir_cluster;        /* cluster holding the file's directory entry */
    uint32_t entry_offset;       /* byte offset of the entry inside dir_cluster */
} OpenFile;

/* Mode bits for -r, -w, -rw, -wr; 0 for anything else. */
int parse_open_flag(const char *flag);

/* Index of the open file whose directory entry is `entry`, or -1. */
int open_file_find(const OpenFile *files, const DirEntry *entry);

/* Adds an entry to the first free slot. Returns its index, or -1 if all 10 are used. */
int open_file_add(OpenFile *files, const DirEntry *entry, const char *flag, int mode,
                  const char *path);

void open_file_remove(OpenFile *files, int index);
int open_file_count(const OpenFile *files);

/* True if any open file is somewhere inside the directory at dir_path. */
bool open_file_any_under(const OpenFile *files, const char *dir_path);

/* Joins a directory path and a name ("" + "A" -> "A", "A" + "B" -> "A/B"). */
void join_path(const char *dir_path, const char *name, char *out, size_t out_len);

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "fat32.h"
#include "lexer.h"
#include "openfile.h"

#define MAX_PATH_LEN 4096
#define MAX_DIR_DEPTH 256

/* Shell state shared by every command. The current working directory lives here only. */
typedef struct {
    FAT32 *fs;
    uint32_t cwd_cluster;           /* first cluster of the current working directory */
    char cwd_path[MAX_PATH_LEN];    /* path inside the image, "" means root */
    uint32_t parents[MAX_DIR_DEPTH];/* clusters of the directories above cwd; cd .. pops */
    size_t depth;                   /* number of entries in parents (0 at root) */
    bool running;                   /* set to false by exit */
    OpenFile open_files[MAX_OPEN_FILES]; /* files opened with "open" (Part 4) */
} Shell;

/* Every command has this signature; tokens->items[0] is the command name. */
typedef void (*command_fn)(Shell *shell, tokenlist *tokens);

/* Part 1: Mounting */
void cmd_info(Shell *shell, tokenlist *tokens);
void cmd_exit(Shell *shell, tokenlist *tokens);

/* Part 2: Navigation */
void cmd_cd(Shell *shell, tokenlist *tokens);
void cmd_ls(Shell *shell, tokenlist *tokens);

/* Part 3: Create */
void cmd_mkdir(Shell *shell, tokenlist *tokens);
void cmd_creat(Shell *shell, tokenlist *tokens);

/* Part 4: Read */
void cmd_open(Shell *shell, tokenlist *tokens);
void cmd_close(Shell *shell, tokenlist *tokens);
void cmd_lsof(Shell *shell, tokenlist *tokens);
void cmd_lseek(Shell *shell, tokenlist *tokens);
void cmd_read(Shell *shell, tokenlist *tokens);

/* Part 5: Update */
void cmd_write(Shell *shell, tokenlist *tokens);
void cmd_mv(Shell *shell, tokenlist *tokens);

/* Part 6: Delete */
void cmd_rm(Shell *shell, tokenlist *tokens);
void cmd_rmdir(Shell *shell, tokenlist *tokens);

/* Part 4 helpers, also for Part 5 (write) and Part 6:
 * find_open_file looks up name in the current directory and prints the error and
 * returns -1 if it does not exist, is a directory, or is not open. Otherwise it
 * fills out and returns the index into shell->open_files. */
int find_open_file(Shell *shell, const char *name, DirEntry *out);
/* Copies len bytes starting at offset of the file into buf. False on a broken chain. */
bool file_read_bytes(FAT32 *fs, const DirEntry *file, uint32_t offset, uint32_t len,
                     uint8_t *buf);

/* Prints a uniform error message for a command given the wrong number of arguments. */
void print_usage_error(const char *usage);

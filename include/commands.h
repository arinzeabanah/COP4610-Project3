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

/* Prints a uniform error message for a command given the wrong number of arguments. */
void print_usage_error(const char *usage);

/* Entry point: mounts the FAT32 image and runs the command shell. */
#include "commands.h"
#include "fat32.h"
#include "lexer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    command_fn fn;
} Command;

/* Every shell command and the function that runs it. */
static const Command COMMANDS[] = {
    { "info", cmd_info },
    { "exit", cmd_exit },
    { "cd",   cmd_cd },
    { "ls",   cmd_ls },
    { "mkdir", cmd_mkdir },
    { "creat", cmd_creat },
    { "open",  cmd_open },
    { "close", cmd_close },
    { "lsof",  cmd_lsof },
    { "lseek", cmd_lseek },
    { "read",  cmd_read },
    { "write", cmd_write },
    { "mv",    cmd_mv },
    { "rm",    cmd_rm },
    { "rmdir", cmd_rmdir },
};

#define NUM_COMMANDS (sizeof(COMMANDS) / sizeof(COMMANDS[0]))

/* Prints the prompt in the form [NAME_OF_IMAGE]/[PATH_IN_IMAGE]/> */
static void print_prompt(const Shell *shell)
{
    if (shell->cwd_path[0] == '\0')
        printf("%s/> ", shell->fs->image_name);
    else
        printf("%s/%s/> ", shell->fs->image_name, shell->cwd_path);
    fflush(stdout);
}

static void dispatch(Shell *shell, tokenlist *tokens)
{
    for (size_t i = 0; i < NUM_COMMANDS; i++) {
        if (strcmp(tokens->items[0], COMMANDS[i].name) == 0) {
            COMMANDS[i].fn(shell, tokens);
            return;
        }
    }
    printf("Error: unknown command '%s'\n", tokens->items[0]);
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        printf("Usage: %s [FAT32 IMAGE]\n", argv[0]);
        return EXIT_FAILURE;
    }

    FAT32 *fs = fat32_mount(argv[1]);
    if (fs == NULL) {
        printf("Error: %s does not exist or is not a valid FAT32 image\n", argv[1]);
        return EXIT_FAILURE;
    }

    Shell shell;
    memset(&shell, 0, sizeof(shell));
    shell.fs = fs;
    shell.cwd_cluster = fs->root_cluster;
    shell.running = true;

    while (shell.running) {
        print_prompt(&shell);
        char *input = get_input();
        if (input[0] == '\0' && feof(stdin)) {  /* Ctrl-D: leave like exit */
            free(input);
            printf("\n");
            break;
        }
        tokenlist *tokens = get_tokens(input);
        if (tokens->size > 0)
            dispatch(&shell, tokens);
        free(input);
        free_tokens(tokens);
    }

    fat32_unmount(fs);
    return EXIT_SUCCESS;
}

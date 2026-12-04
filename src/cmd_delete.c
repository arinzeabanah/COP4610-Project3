/* Part 6: Delete (rm, rmdir). Author: Robyn Wilson. */
#include "commands.h"
#include "dir.h"
#include "remove.h"

#include <stdio.h>
#include <string.h>

/* Looks up name in the current directory. Prints the error if it can't be found. */
static bool find_target(Shell *shell, const char *name, DirEntry *out)
{
    DirLookup result = dir_find(shell->fs, shell->cwd_cluster, name, out);
    if (result == DIR_READ_ERROR) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return false;
    }
    if (result == DIR_NOT_FOUND) {
        printf("Error: %s does not exist\n", name);
        return false;
    }
    return true;
}

/* Removes the entry first and then frees its clusters, so an interruption can only
 * leave unused clusters behind, never an entry pointing at free space. */
static bool delete_entry(Shell *shell, const DirEntry *entry)
{
    if (!dir_remove_entry(shell->fs, shell->cwd_cluster, entry))
        return false;
    return entry->first_cluster == 0 || fat_free_chain(shell->fs, entry->first_cluster);
}

void cmd_rm(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("rm [FILENAME]");
        return;
    }
    DirEntry file;
    if (!find_target(shell, tokens->items[1], &file))
        return;
    if (entry_is_dir(&file)) {
        printf("Error: %s is a directory\n", file.name);
        return;
    }
    if (open_file_find(shell->open_files, &file) >= 0) {
        printf("Error: %s is open\n", file.name);
        return;
    }
    if (file.first_cluster != 0 && !chain_valid(shell->fs, file.first_cluster)) {
        printf("Error: %s is damaged (broken cluster chain)\n", file.name);
        return;
    }
    if (!delete_entry(shell, &file))
        printf("Error: could not remove %s\n", file.name);
}

/* Stops at the first entry other than "." and "..". */
static bool find_content(const DirEntry *entry, void *ctx)
{
    if (strcmp(entry->name, ".") == 0 || strcmp(entry->name, "..") == 0)
        return true;
    *(bool *)ctx = true;
    return false;
}

void cmd_rmdir(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("rmdir [DIRNAME]");
        return;
    }
    const char *name = tokens->items[1];
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        printf("Error: cannot remove %s\n", name);
        return;
    }

    DirEntry dir;
    if (!find_target(shell, name, &dir))
        return;
    if (!entry_is_dir(&dir)) {
        printf("Error: %s is not a directory\n", dir.name);
        return;
    }

    char path[OPEN_PATH_LEN];
    join_path(shell->cwd_path, dir.name, path, sizeof(path));
    if (open_file_any_under(shell->open_files, path)) {
        printf("Error: a file is open in %s\n", dir.name);
        return;
    }

    bool has_content = false;
    if (dir.first_cluster == shell->fs->root_cluster ||
        !dir_iterate(shell->fs, dir.first_cluster, find_content, &has_content)) {
        printf("Error: %s is damaged (broken cluster chain)\n", dir.name);
        return;
    }
    if (has_content) {
        printf("Error: %s is not empty\n", dir.name);
        return;
    }
    if (!delete_entry(shell, &dir))
        printf("Error: could not remove %s\n", dir.name);
}

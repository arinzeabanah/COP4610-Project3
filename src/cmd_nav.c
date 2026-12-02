/* Part 2: Navigation (cd, ls). */
#include "commands.h"
#include "dir.h"

#include <stdio.h>
#include <string.h>

/* Removes the last component of the path ("A/B" -> "A", "A" -> ""). */
static void path_pop(char *path)
{
    char *slash = strrchr(path, '/');
    if (slash != NULL)
        *slash = '\0';
    else
        path[0] = '\0';
}

/* Appends a component to the path. Returns false if it would not fit. */
static bool path_push(char *path, const char *name)
{
    size_t len = strlen(path);
    size_t needed = len + (len > 0 ? 1 : 0) + strlen(name) + 1;
    if (needed > MAX_PATH_LEN)
        return false;
    if (len > 0)
        strcat(path, "/");
    strcat(path, name);
    return true;
}

void cmd_cd(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("cd [DIRNAME]");
        return;
    }
    const char *name = tokens->items[1];
    FAT32 *fs = shell->fs;

    if (strcmp(name, ".") == 0)
        return;
    if (strcmp(name, "..") == 0) {
        /* Parents are remembered on the way down, so going up never depends on reading
         * the (possibly damaged) current directory. At the root, stay put like a shell. */
        if (shell->depth > 0) {
            shell->cwd_cluster = shell->parents[--shell->depth];
            path_pop(shell->cwd_path);
        }
        return;
    }

    DirEntry entry;
    DirLookup result = dir_find(fs, shell->cwd_cluster, name, &entry);
    if (result == DIR_READ_ERROR) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return;
    }
    if (result == DIR_NOT_FOUND) {
        printf("Error: %s does not exist\n", name);
        return;
    }
    if (!entry_is_dir(&entry)) {
        printf("Error: %s is not a directory\n", name);
        return;
    }

    /* Validate the destination before touching any shell state. Cluster 0 is only legal in
     * a ".." entry (meaning root), and ".." is handled above, so here it means damage. */
    uint32_t target = entry.first_cluster;
    if (!cluster_valid(fs, target)) {
        printf("Error: %s points to an invalid cluster\n", name);
        return;
    }
    if (!chain_valid(fs, target)) {
        printf("Error: %s is damaged (broken cluster chain)\n", name);
        return;
    }
    if (shell->depth >= MAX_DIR_DEPTH || !path_push(shell->cwd_path, entry.name)) {
        printf("Error: path too long\n");
        return;
    }
    shell->parents[shell->depth++] = shell->cwd_cluster;
    shell->cwd_cluster = target;
}

static bool print_entry_name(const DirEntry *entry, void *ctx)
{
    (void)ctx;
    printf("%s\n", entry->name);
    return true;
}

void cmd_ls(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 1) {
        print_usage_error("ls");
        return;
    }
    if (!chain_valid(shell->fs, shell->cwd_cluster)) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return;
    }
    /* The root directory stores no "." or ".." entries on disk, so print them here. */
    if (shell->cwd_cluster == shell->fs->root_cluster)
        printf(".\n..\n");
    if (!dir_iterate(shell->fs, shell->cwd_cluster, print_entry_name, NULL))
        printf("Error: could not read the current directory\n");
}

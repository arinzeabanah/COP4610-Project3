/* Part 3: Create (mkdir, creat). Author: Arinze Abanah. */
#include "commands.h"
#include "create.h"
#include "dir.h"

#include <stdio.h>
#include <string.h>

/*
 * Checks that name can be added to the current directory and fills raw with its
 * 8.3 form. Prints the reason and returns false if not.
 */
static bool check_new_name(Shell *shell, const char *name, uint8_t raw[DIR_NAME_LEN])
{
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        printf("Error: %s is a reserved name\n", name);
        return false;
    }
    if (!name_to_raw83(name, raw)) {
        printf("Error: %s is not a valid name (up to 8 letters, digits or "
               "$%%'-_@~`!(){}^#&)\n", name);
        return false;
    }

    DirEntry existing;
    DirLookup result = dir_find(shell->fs, shell->cwd_cluster, name, &existing);
    if (result == DIR_READ_ERROR) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return false;
    }
    if (result == DIR_FOUND) {
        printf("Error: %s already exists\n", name);
        return false;
    }
    return true;
}

void cmd_mkdir(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("mkdir [DIRNAME]");
        return;
    }
    const char *name = tokens->items[1];
    FAT32 *fs = shell->fs;
    uint8_t raw_name[DIR_NAME_LEN];

    if (!check_new_name(shell, name, raw_name))
        return;

    uint32_t cluster = fat_alloc_cluster(fs);
    if (cluster == 0) {
        printf("Error: no free space left on the image\n");
        return;
    }

    /* "." points at the new directory; ".." at its parent, stored as 0 for the root */
    uint32_t parent = shell->cwd_cluster == fs->root_cluster ? 0 : shell->cwd_cluster;
    uint8_t dot_name[DIR_NAME_LEN], dotdot_name[DIR_NAME_LEN];
    uint8_t dot[DIR_ENTRY_SIZE], dotdot[DIR_ENTRY_SIZE], entry[DIR_ENTRY_SIZE];

    name_to_raw83(".", dot_name);
    name_to_raw83("..", dotdot_name);
    build_dir_entry(dot, dot_name, ATTR_DIRECTORY, cluster, 0);
    build_dir_entry(dotdot, dotdot_name, ATTR_DIRECTORY, parent, 0);
    build_dir_entry(entry, raw_name, ATTR_DIRECTORY, cluster, 0);

    if (!dir_write_entry(fs, cluster, 0, dot) ||
        !dir_write_entry(fs, cluster, DIR_ENTRY_SIZE, dotdot) ||
        !dir_add_entry(fs, shell->cwd_cluster, entry, NULL, NULL)) {
        fat_set(fs, cluster, FAT_FREE);   /* undo the allocation */
        fsinfo_adjust(fs, 1, cluster);
        printf("Error: could not create directory %s\n", name);
    }
}

void cmd_creat(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("creat [FILENAME]");
        return;
    }
    const char *name = tokens->items[1];
    uint8_t raw_name[DIR_NAME_LEN], entry[DIR_ENTRY_SIZE];

    if (!check_new_name(shell, name, raw_name))
        return;

    /* a 0-byte file owns no clusters, so its first cluster is 0 */
    build_dir_entry(entry, raw_name, ATTR_ARCHIVE, 0, 0);
    if (!dir_add_entry(shell->fs, shell->cwd_cluster, entry, NULL, NULL))
        printf("Error: could not create file %s\n", name);
}

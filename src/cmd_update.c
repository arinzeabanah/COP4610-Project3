/* Part 5: Update (write, mv). Author: Robyn Wilson. */
#include "commands.h"
#include "create.h"
#include "dir.h"
#include "remove.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Raw entry offsets not named in dir.h */
#define DIR_OFF_NT_FLAGS 12   /* lowercase display hints set by some systems */
#define DIR_OFF_ACC_DATE 18
#define DIR_OFF_WRT_TIME 22
#define DIR_OFF_WRT_DATE 24

/* ---------- write ---------- */

/* Counts the clusters in a file and finds the last one. False if the chain is broken. */
static bool measure_chain(FAT32 *fs, uint32_t first, uint32_t *count, uint32_t *last)
{
    *count = 0;
    *last = 0;
    if (first == 0)
        return true;   /* an empty file owns no clusters */
    if (!chain_valid(fs, first))
        return false;
    for (uint32_t cluster = first; !is_eoc(cluster); cluster = fat_get(fs, cluster)) {
        *last = cluster;
        (*count)++;
    }
    return true;
}

/* Frees the clusters added by a failed grow_chain, restoring the old chain. */
static void undo_growth(FAT32 *fs, uint32_t old_last, uint32_t first_new)
{
    if (first_new == 0)
        return;
    if (old_last != 0) {
        if (fat_get(fs, old_last) != first_new)
            return;
        fat_set(fs, old_last, FAT_EOC);
    }
    fat_free_chain(fs, first_new);
}

/* Appends `extra` clusters after old_last (0 if the file has none). *first is updated
 * when the file gets its first cluster. Nothing stays allocated on failure. */
static bool grow_chain(FAT32 *fs, uint32_t *first, uint32_t old_last, uint32_t extra)
{
    uint32_t last = old_last;
    uint32_t first_new = 0;

    for (uint32_t i = 0; i < extra; i++) {
        uint32_t fresh = 0;
        if (last == 0)
            fresh = fat_alloc_cluster(fs);
        else if (!fat_extend_chain(fs, last, &fresh))
            fresh = 0;
        if (fresh == 0) {
            undo_growth(fs, old_last, first_new);
            return false;
        }
        if (first_new == 0)
            first_new = fresh;
        last = fresh;
    }
    if (old_last == 0)
        *first = first_new;
    return true;
}

/* Copies len bytes of data into the file starting at offset. The chain must be long enough. */
static bool write_bytes(FAT32 *fs, uint32_t first, uint32_t offset, const char *data,
                        uint32_t len)
{
    uint32_t cluster = first;
    for (uint32_t skip = offset / fs->bytes_per_cluster; skip > 0; skip--)
        cluster = fat_get(fs, cluster);

    uint8_t *buf = malloc(fs->bytes_per_cluster);
    if (buf == NULL)
        return false;

    uint32_t done = 0;
    while (done < len) {
        uint32_t start = (offset + done) % fs->bytes_per_cluster;
        uint32_t chunk = fs->bytes_per_cluster - start;
        if (chunk > len - done)
            chunk = len - done;
        /* read first so the bytes around the new data are preserved */
        if (!read_cluster(fs, cluster, buf))
            break;
        memcpy(buf + start, data + done, chunk);
        if (!write_cluster(fs, cluster, buf))
            break;
        done += chunk;
        if (done < len)
            cluster = fat_get(fs, cluster);
    }
    free(buf);
    return done == len;
}

/* Stores the file's new first cluster, size and write time in its directory entry. */
static bool update_file_entry(FAT32 *fs, const DirEntry *file, uint32_t first, uint32_t size)
{
    uint8_t raw[DIR_ENTRY_SIZE];
    uint16_t date, time_now;

    if (!dir_read_entry(fs, file->dir_cluster, file->entry_offset, raw))
        return false;
    fat_timestamp(&date, &time_now);
    put_le16(raw + DIR_OFF_CLUS_HI, (uint16_t)(first >> 16));
    put_le16(raw + DIR_OFF_CLUS_LO, (uint16_t)(first & 0xFFFF));
    put_le32(raw + DIR_OFF_FILE_SIZE, size);
    put_le16(raw + DIR_OFF_WRT_TIME, time_now);
    put_le16(raw + DIR_OFF_WRT_DATE, date);
    put_le16(raw + DIR_OFF_ACC_DATE, date);
    raw[DIR_OFF_ATTR] |= ATTR_ARCHIVE;
    return dir_write_entry(fs, file->dir_cluster, file->entry_offset, raw);
}

void cmd_write(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 3) {
        print_usage_error("write [FILENAME] \"[STRING]\"");
        return;
    }
    const char *quoted = tokens->items[2];
    size_t quoted_len = strlen(quoted);
    if (quoted_len < 2 || quoted[0] != '"' || quoted[quoted_len - 1] != '"') {
        printf("Error: STRING must be enclosed in quotation marks\n");
        return;
    }

    DirEntry file;
    int index = find_open_file(shell, tokens->items[1], &file);
    if (index < 0)
        return;
    OpenFile *open_file = &shell->open_files[index];
    if (!(open_file->mode & MODE_WRITE)) {
        printf("Error: %s is not open for writing\n", open_file->name);
        return;
    }

    const char *data = quoted + 1;
    uint32_t len = (uint32_t)(quoted_len - 2);
    uint32_t offset = open_file->offset;
    if (len == 0)
        return;
    if (len > UINT32_MAX - offset) {
        printf("Error: %s would exceed the maximum file size\n", open_file->name);
        return;
    }
    uint32_t end = offset + len;
    uint32_t new_size = end > file.size ? end : file.size;

    FAT32 *fs = shell->fs;
    uint32_t have, last;
    uint32_t first = file.first_cluster;
    uint32_t need = (new_size - 1) / fs->bytes_per_cluster + 1;
    if (!measure_chain(fs, first, &have, &last)) {
        printf("Error: %s is damaged (broken cluster chain)\n", open_file->name);
        return;
    }
    /* check for room before changing anything */
    if (need > have) {
        if (need - have > fat_free_count(fs) ||
            !grow_chain(fs, &first, last, need - have)) {
            printf("Error: not enough free space on the image\n");
            return;
        }
    }

    if (!write_bytes(fs, first, offset, data, len) ||
        !update_file_entry(fs, &file, first, new_size)) {
        printf("Error: could not write to %s\n", open_file->name);
        return;
    }
    open_file->offset = end;
}

/* ---------- mv ---------- */

/* Gives the entry a new name in the same directory. The name is changed in place, so this
 * works even when the directory is full and the disk has no free clusters. */
static bool rename_entry(Shell *shell, const DirEntry *source,
                         const uint8_t name[DIR_NAME_LEN])
{
    FAT32 *fs = shell->fs;
    uint8_t raw[DIR_ENTRY_SIZE];

    if (!dir_read_entry(fs, source->dir_cluster, source->entry_offset, raw))
        return false;
    memcpy(raw, name, DIR_NAME_LEN);
    raw[DIR_OFF_NT_FLAGS] = 0;

    /* An old long name would no longer match the new short name, so remove it first
     * (its checksum is taken from the old name). */
    if (!dir_remove_long_name(fs, shell->cwd_cluster, source))
        return false;
    return dir_write_entry(fs, source->dir_cluster, source->entry_offset, raw);
}

/* Points a moved directory's ".." entry at its new parent (stored as 0 for the root). */
static bool set_parent(FAT32 *fs, uint32_t dir_cluster, uint32_t parent)
{
    DirEntry dotdot;
    uint8_t raw[DIR_ENTRY_SIZE];

    if (dir_find(fs, dir_cluster, "..", &dotdot) != DIR_FOUND ||
        !dir_read_entry(fs, dotdot.dir_cluster, dotdot.entry_offset, raw))
        return false;
    if (parent == fs->root_cluster)
        parent = 0;
    put_le16(raw + DIR_OFF_CLUS_HI, (uint16_t)(parent >> 16));
    put_le16(raw + DIR_OFF_CLUS_LO, (uint16_t)(parent & 0xFFFF));
    return dir_write_entry(fs, dotdot.dir_cluster, dotdot.entry_offset, raw);
}

/* Moves source from the current directory into the directory entry `dest`. */
static void move_into(Shell *shell, const DirEntry *source, const DirEntry *dest)
{
    FAT32 *fs = shell->fs;
    /* ".." stores 0 when the parent is the root directory */
    uint32_t target = dest->first_cluster == 0 ? fs->root_cluster : dest->first_cluster;

    if (entry_is_dir(source) && target == source->first_cluster) {
        printf("Error: cannot move %s into itself\n", source->name);
        return;
    }
    if (target == shell->cwd_cluster) {
        printf("Error: %s is already in that directory\n", source->name);
        return;
    }
    if (!chain_valid(fs, target) ||
        (entry_is_dir(source) && !chain_valid(fs, source->first_cluster))) {
        printf("Error: cannot move %s (broken cluster chain)\n", source->name);
        return;
    }

    DirEntry clash;
    DirLookup result = dir_find(fs, target, source->name, &clash);
    if (result != DIR_NOT_FOUND) {
        printf("Error: %s already exists in the destination\n", source->name);
        return;
    }

    uint8_t raw[DIR_ENTRY_SIZE];
    if (!dir_read_entry(fs, source->dir_cluster, source->entry_offset, raw) ||
        !dir_add_entry(fs, target, raw, NULL, NULL)) {
        printf("Error: could not move %s\n", source->name);
        return;
    }
    if (!dir_remove_entry(fs, shell->cwd_cluster, source) ||
        (entry_is_dir(source) && !set_parent(fs, source->first_cluster, target)))
        printf("Error: could not finish moving %s\n", source->name);
}

void cmd_mv(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 3) {
        print_usage_error("mv [FILENAME/DIRNAME] [NEW_FILENAME/DIRECTORY]");
        return;
    }
    const char *name = tokens->items[1];
    const char *dest_name = tokens->items[2];
    FAT32 *fs = shell->fs;

    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        printf("Error: cannot move %s\n", name);
        return;
    }

    DirEntry source, dest;
    DirLookup result = dir_find(fs, shell->cwd_cluster, name, &source);
    if (result == DIR_READ_ERROR) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return;
    }
    if (result == DIR_NOT_FOUND) {
        printf("Error: %s does not exist\n", name);
        return;
    }

    /* the file, or anything inside the directory, must be closed */
    char path[OPEN_PATH_LEN];
    join_path(shell->cwd_path, source.name, path, sizeof(path));
    if (open_file_find(shell->open_files, &source) >= 0 ||
        (entry_is_dir(&source) && open_file_any_under(shell->open_files, path))) {
        printf("Error: %s must be closed before it can be moved\n", source.name);
        return;
    }

    result = dir_find(fs, shell->cwd_cluster, dest_name, &dest);
    if (result == DIR_READ_ERROR) {
        printf("Error: could not read the current directory (broken cluster chain)\n");
        return;
    }
    if (result == DIR_FOUND) {
        if (!entry_is_dir(&dest))
            printf("Error: %s is a file\n", dest.name);
        else
            move_into(shell, &source, &dest);
        return;
    }

    /* the root has no "." or ".." entries on disk */
    if (strcmp(dest_name, ".") == 0 || strcmp(dest_name, "..") == 0) {
        printf("Error: %s is already in that directory\n", source.name);
        return;
    }
    uint8_t new_name[DIR_NAME_LEN];
    if (!name_to_raw83(dest_name, new_name)) {
        printf("Error: %s is not a valid name\n", dest_name);
        return;
    }
    if (!rename_entry(shell, &source, new_name))
        printf("Error: could not rename %s\n", source.name);
}

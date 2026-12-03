/* Part 4: Read (open, close, lsof, lseek, read). Author: Arinze Abanah. */
#include "commands.h"
#include "dir.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Parses a non-negative decimal number that fits in 32 bits. */
static bool parse_u32(const char *text, uint32_t *out)
{
    if (*text == '\0')
        return false;
    for (const char *p = text; *p; p++)
        if (!isdigit((unsigned char)*p))
            return false;

    errno = 0;
    unsigned long long value = strtoull(text, NULL, 10);
    if (errno == ERANGE || value > 0xFFFFFFFFull)
        return false;
    *out = (uint32_t)value;
    return true;
}

/* Looks up name in the current directory as a regular file. Prints the error if not. */
static bool find_file(Shell *shell, const char *name, DirEntry *out)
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
    if (entry_is_dir(out)) {
        printf("Error: %s is a directory\n", name);
        return false;
    }
    return true;
}

int find_open_file(Shell *shell, const char *name, DirEntry *out)
{
    if (!find_file(shell, name, out))
        return -1;
    int index = open_file_find(shell->open_files, out);
    if (index < 0)
        printf("Error: %s is not open\n", name);
    return index;
}

bool file_read_bytes(FAT32 *fs, const DirEntry *file, uint32_t offset, uint32_t len,
                     uint8_t *buf)
{
    uint32_t cluster = file->first_cluster;

    /* skip to the cluster that holds `offset`, checking each link */
    for (uint32_t skip = offset / fs->bytes_per_cluster; skip > 0; skip--) {
        uint32_t next;
        if (!cluster_valid(fs, cluster) || !fat_read(fs, cluster, &next) || is_eoc(next))
            return false;
        cluster = next;
    }

    uint8_t *data = malloc(fs->bytes_per_cluster);
    if (data == NULL)
        return false;

    uint32_t done = 0;
    bool ok = true;
    while (done < len) {
        if (!read_cluster(fs, cluster, data)) {   /* also rejects invalid clusters */
            ok = false;
            break;
        }
        uint32_t start = (offset + done) % fs->bytes_per_cluster;
        uint32_t chunk = fs->bytes_per_cluster - start;
        if (chunk > len - done)
            chunk = len - done;
        memcpy(buf + done, data + start, chunk);
        done += chunk;

        if (done < len) {
            uint32_t next;
            if (!fat_read(fs, cluster, &next) || is_eoc(next)) {
                ok = false;   /* chain ends before the file size says it should */
                break;
            }
            cluster = next;
        }
    }
    free(data);
    return ok;
}

void cmd_open(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 3) {
        print_usage_error("open [FILENAME] [-r|-w|-rw|-wr]");
        return;
    }
    const char *name = tokens->items[1];
    const char *flag = tokens->items[2];
    DirEntry entry;

    int mode = parse_open_flag(flag);
    if (mode == 0) {
        printf("Error: %s is not a valid mode (use -r, -w, -rw or -wr)\n", flag);
        return;
    }
    if (!find_file(shell, name, &entry))
        return;
    if (open_file_find(shell->open_files, &entry) >= 0) {
        printf("Error: %s is already open\n", name);
        return;
    }

    char path[OPEN_PATH_LEN];
    join_path(shell->cwd_path, entry.name, path, sizeof(path));
    if (open_file_add(shell->open_files, &entry, flag, mode, path) < 0)
        printf("Error: cannot have more than %d files open\n", MAX_OPEN_FILES);
}

void cmd_close(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 2) {
        print_usage_error("close [FILENAME]");
        return;
    }
    DirEntry entry;
    int index = find_open_file(shell, tokens->items[1], &entry);
    if (index >= 0)
        open_file_remove(shell->open_files, index);
}

void cmd_lsof(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 1) {
        print_usage_error("lsof");
        return;
    }
    if (open_file_count(shell->open_files) == 0) {
        printf("No files are currently open.\n");
        return;
    }

    printf("%-6s %-13s %-5s %-10s %s\n", "INDEX", "NAME", "MODE", "OFFSET", "PATH");
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        const OpenFile *f = &shell->open_files[i];
        if (f->in_use)
            printf("%-6d %-13s %-5s %-10u %s/%s\n", i, f->name, f->flag, f->offset,
                   shell->fs->image_name, f->path);
    }
}

void cmd_lseek(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 3) {
        print_usage_error("lseek [FILENAME] [OFFSET]");
        return;
    }
    DirEntry entry;
    uint32_t offset;
    int index = find_open_file(shell, tokens->items[1], &entry);
    if (index < 0)
        return;

    if (!parse_u32(tokens->items[2], &offset)) {
        printf("Error: %s is not a valid offset\n", tokens->items[2]);
        return;
    }
    if (offset > entry.size) {
        printf("Error: offset %u is larger than the size of %s (%u bytes)\n", offset,
               entry.name, entry.size);
        return;
    }
    shell->open_files[index].offset = offset;
}

void cmd_read(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 3) {
        print_usage_error("read [FILENAME] [SIZE]");
        return;
    }
    DirEntry entry;
    uint32_t size;
    int index = find_open_file(shell, tokens->items[1], &entry);
    if (index < 0)
        return;

    OpenFile *f = &shell->open_files[index];
    if (!(f->mode & MODE_READ)) {
        printf("Error: %s is not open for reading\n", f->name);
        return;
    }
    if (!parse_u32(tokens->items[2], &size)) {
        printf("Error: %s is not a valid size\n", tokens->items[2]);
        return;
    }

    /* read from the offset, stopping at end of file if offset + SIZE runs past it */
    uint32_t start = f->offset > entry.size ? entry.size : f->offset;
    uint32_t count = entry.size - start < size ? entry.size - start : size;

    uint8_t *buf = malloc(count + 1);
    if (buf == NULL) {
        printf("Error: out of memory\n");
        return;
    }
    if (count > 0 && !file_read_bytes(shell->fs, &entry, start, count, buf)) {
        printf("Error: could not read %s (broken cluster chain)\n", f->name);
        free(buf);
        return;
    }

    fwrite(buf, 1, count, stdout);
    printf("\n");
    free(buf);
    f->offset = start + count;
}

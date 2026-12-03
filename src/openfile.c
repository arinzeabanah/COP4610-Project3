/* Part 4 (Read): the open-file table. Author: Arinze Abanah. */
#include "openfile.h"

#include <string.h>

int parse_open_flag(const char *flag)
{
    if (strcmp(flag, "-r") == 0)
        return MODE_READ;
    if (strcmp(flag, "-w") == 0)
        return MODE_WRITE;
    if (strcmp(flag, "-rw") == 0 || strcmp(flag, "-wr") == 0)
        return MODE_READ | MODE_WRITE;
    return 0;
}

int open_file_find(const OpenFile *files, const DirEntry *entry)
{
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (files[i].in_use && files[i].dir_cluster == entry->dir_cluster &&
            files[i].entry_offset == entry->entry_offset)
            return i;
    }
    return -1;
}

int open_file_add(OpenFile *files, const DirEntry *entry, const char *flag, int mode,
                  const char *path)
{
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        OpenFile *f = &files[i];
        if (f->in_use)
            continue;
        memset(f, 0, sizeof(*f));
        f->in_use = true;
        strncpy(f->name, entry->name, sizeof(f->name) - 1);
        strncpy(f->flag, flag, sizeof(f->flag) - 1);
        strncpy(f->path, path, sizeof(f->path) - 1);
        f->mode = mode;
        f->offset = 0;
        f->dir_cluster = entry->dir_cluster;
        f->entry_offset = entry->entry_offset;
        return i;
    }
    return -1;
}

void open_file_remove(OpenFile *files, int index)
{
    if (index >= 0 && index < MAX_OPEN_FILES)
        memset(&files[index], 0, sizeof(files[index]));
}

int open_file_count(const OpenFile *files)
{
    int count = 0;
    for (int i = 0; i < MAX_OPEN_FILES; i++)
        if (files[i].in_use)
            count++;
    return count;
}

bool open_file_any_under(const OpenFile *files, const char *dir_path)
{
    size_t len = strlen(dir_path);
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        const char *p = files[i].path;
        if (files[i].in_use && strncmp(p, dir_path, len) == 0 && p[len] == '/')
            return true;
    }
    return false;
}

void join_path(const char *dir_path, const char *name, char *out, size_t out_len)
{
    size_t dir_len = strlen(dir_path);
    size_t name_len = strlen(name);
    size_t sep = dir_len > 0 ? 1 : 0;

    if (out_len == 0)
        return;
    if (dir_len + sep + name_len + 1 > out_len) {   /* too long: keep what fits */
        out[0] = '\0';
        return;
    }
    memcpy(out, dir_path, dir_len);
    if (sep)
        out[dir_len] = '/';
    memcpy(out + dir_len + sep, name, name_len);
    out[dir_len + sep + name_len] = '\0';
}

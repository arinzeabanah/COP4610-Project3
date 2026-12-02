/* Part 1: Mounting the image file (info, exit). */
#include "commands.h"

#include <stdio.h>

void print_usage_error(const char *usage)
{
    printf("Error: invalid arguments. Usage: %s\n", usage);
}

void cmd_info(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 1) {
        print_usage_error("info");
        return;
    }
    const FAT32 *fs = shell->fs;
    printf("position of root cluster: %u\n", fs->root_cluster);
    printf("bytes per sector: %u\n", fs->bytes_per_sector);
    printf("sectors per cluster: %u\n", fs->sectors_per_cluster);
    printf("total # of clusters in data region: %u\n", fs->total_clusters);
    printf("# of entries in one FAT: %u\n", fat32_entries_per_fat(fs));
    printf("size of image (in bytes): %ld\n", fs->image_size);
}

void cmd_exit(Shell *shell, tokenlist *tokens)
{
    if (tokens->size != 1) {
        print_usage_error("exit");
        return;
    }
    shell->running = false;  /* main() frees resources after the loop ends */
}

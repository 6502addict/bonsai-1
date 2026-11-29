/*
 * hexcmp : compare two hex memory images, byte by byte.
 *
 * usage : hexcmp a.hex b.hex
 *
 * A file holds hex bytes separated by white space (one per line or many per
 * line).  "@addr" sets the load address (hex).  Comments start with "//"
 * or "#" and run to the end of the line.  Memory is 4096 bytes, all zero
 * before loading.
 *
 * Prints IDENTIQUE and returns 0 when the images are equal, otherwise prints
 * "DIFF @ addr:a/b ..." (the first 12 differences) and returns 1.
 * (Replaces cmp.py.)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEMORY_SIZE   4096
#define MAX_REPORTED  12

static int load_image (const char *name, unsigned char memory[MEMORY_SIZE])
{
    char  line[1024];
    FILE *file;
    int   address = 0;

    memset(memory, 0, MEMORY_SIZE);
    file = fopen(name, "r");
    if (file == NULL) {
        fprintf(stderr, "hexcmp: cannot read %s\n", name);
        return -1;
    }

    while (fgets(line, sizeof line, file) != NULL) {
        char *comment;
        char *token;

        comment = strstr(line, "//");
        if (comment != NULL) {
            *comment = '\0';
        }
        comment = strchr(line, '#');
        if (comment != NULL) {
            *comment = '\0';
        }

        for (token = strtok(line, " \t\r\n"); token != NULL; token = strtok(NULL, " \t\r\n")) {
            if (token[0] == '@') {
                address = (int)strtol(token + 1, NULL, 16);
            } else {
                if (address >= 0 && address < MEMORY_SIZE) {
                    memory[address] = (unsigned char)strtol(token, NULL, 16);
                }
                address++;
            }
        }
    }
    fclose(file);
    return 0;
}

int main (int argc, char *argv[])
{
    static unsigned char image_a[MEMORY_SIZE];
    static unsigned char image_b[MEMORY_SIZE];
    int address;
    int differences = 0;

    if (argc != 3) {
        fprintf(stderr, "usage: hexcmp a.hex b.hex\n");
        return 2;
    }
    if (load_image(argv[1], image_a) != 0 || load_image(argv[2], image_b) != 0) {
        return 2;
    }

    for (address = 0; address < MEMORY_SIZE; address++) {
        if (image_a[address] == image_b[address]) {
            continue;
        }
        if (differences == 0) {
            printf("DIFF @");
        }
        if (differences < MAX_REPORTED) {
            printf(" %03X:%02X/%02X", address, image_a[address], image_b[address]);
        }
        differences++;
    }

    if (differences == 0) {
        printf("IDENTIQUE\n");
        return 0;
    }
    printf("\n");
    return 1;
}

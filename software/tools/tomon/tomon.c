/* ----------------------------------------------------------------------------
 * tomon.c : turn the .hex image of cpu8asm into a text for the monitor
 *
 *   usage : tomon  program.hex  [program.mon]      (stdout when no output name)
 *
 * The output is what the monitor of the cpu8 reads from the serial line :
 *
 *     300: 0F F4 E0 40 F2 00 83 00        eight bytes per line, "ADDRESS:"
 *     308: ...
 *     300R                                 run from the first address
 *
 * Lines end with CR LF, the last one with CR only.  The part of the image sent
 * goes from the first byte that is not zero to the last byte that is not zero,
 * plus one more byte : a program can end with a zero byte that matters, for
 * example the low byte of  jmp 000  (80 00) when it returns to the monitor.
 * ------------------------------------------------------------------------- */
#include <stdio.h>
#include <stdlib.h>

#define IMAGE_SIZE 4096
#define PER_LINE   8

int main (int argc, char *argv[])
{
    static unsigned char image[IMAGE_SIZE];
    FILE *input;
    FILE *output;
    unsigned int value;
    int count = 0;
    int first = -1;
    int last  = -1;
    int address;
    int index;

    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: %s program.hex [program.mon]\n", argv[0]);
        return 2;
    }

    input = fopen(argv[1], "r");
    if (input == NULL) {
        fprintf(stderr, "%s: cannot open %s\n", argv[0], argv[1]);
        return 1;
    }
    while (count < IMAGE_SIZE && fscanf(input, "%x", &value) == 1) {
        image[count++] = (unsigned char)value;
    }
    fclose(input);

    for (index = 0; index < count; index++) {
        if (image[index] != 0) {
            if (first < 0) {
                first = index;
            }
            last = index;
        }
    }
    if (first < 0) {
        fprintf(stderr, "%s: %s is empty\n", argv[0], argv[1]);
        return 1;
    }
    if (last + 1 < count) {
        last++;                          /* one more byte, it may be a real 00 */
    }

    output = (argc == 3) ? fopen(argv[2], "wb") : stdout;
    if (output == NULL) {
        fprintf(stderr, "%s: cannot write %s\n", argv[0], argv[2]);
        return 1;
    }

    for (address = first; address <= last; address += PER_LINE) {
        fprintf(output, "%03X:", address);
        for (index = address; index < address + PER_LINE && index <= last; index++) {
            fprintf(output, " %02X", image[index]);
        }
        fputs("\r\n", output);
    }
    fprintf(output, "%03XR\r", first);

    if (output != stdout) {
        fclose(output);
    }
    return 0;
}

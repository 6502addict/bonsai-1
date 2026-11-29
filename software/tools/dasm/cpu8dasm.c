/* ----------------------------------------------------------------------------
 * cpu8dasm.c : disassembler of the cpu8
 *
 *   cpu8dasm [options] image.hex
 *   cpu8dasm [options] image.mon
 *
 *   image.hex  one hexadecimal byte per line, 4096 lines (output of cpu8asm)
 *   image.mon  text for the monitor, "ADDR: bb bb bb ..." (output of tomon)
 *
 * Two forms of output :
 *   listing (default)   address, the bytes, the instruction
 *       0300: 0F F0        lda 0FF0
 *   source  (-r)        a text that cpu8asm assembles to the same image,
 *                       with a label on each jump and subroutine target
 *
 * Options
 *   -r          source form, to be assembled again
 *   -a address  first address to look at (hexadecimal, default 000)
 *   -e address  last address to look at  (hexadecimal, default FFF)
 *
 * The zero bytes between the programs are skipped, as the assembler fills
 * the memory with zeros.  The disassembler cannot tell code from data : a
 * text or a table is shown as instructions.  Such a word is still correct
 * in the source form, as each word is written back as it was found.
 * ------------------------------------------------------------------------- */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEM_SIZE   4096
#define ADDR_MASK  0xFFF

typedef enum { ITEM_INSTRUCTION, ITEM_BYTES } item_kind;

typedef struct {
    int       address;
    int       length;          /* 1 or 2 bytes */
    item_kind kind;
    int       word;            /* the 16 bit word, or the single byte */
} item;

static unsigned char memory[MEM_SIZE];
static item          items[MEM_SIZE];
static int           item_count = 0;
static int           is_start[MEM_SIZE];        /* an item starts at this address */
static int           is_target[MEM_SIZE];       /* a jump or a call goes to this address */
static int           source_form = 0;

/* ---- reading the image ------------------------------------------------- */

static int load_hex (const char *path)
{
    FILE        *file = fopen(path, "r");
    unsigned int value;
    int          index = 0;

    if (file == NULL) {
        return -1;
    }
    while (index < MEM_SIZE && fscanf(file, "%x", &value) == 1) {
        memory[index++] = (unsigned char)value;
    }
    fclose(file);
    return 0;
}

/* The text of the monitor : "ADDR: bb bb ..." ; a line "ADDR R" ends it. */
static int load_mon (const char *path)
{
    FILE *file = fopen(path, "r");
    char  line[512];

    if (file == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, file) != NULL) {
        char *colon = strchr(line, ':');
        char *token;
        int   address;

        if (colon == NULL) {
            continue;                          /* "ADDR R" or an empty line */
        }
        *colon  = '\0';
        address = (int)strtol(line, NULL, 16) & ADDR_MASK;
        for (token = strtok(colon + 1, " \t\r\n"); token != NULL;
             token = strtok(NULL, " \t\r\n")) {
            memory[address] = (unsigned char)strtol(token, NULL, 16);
            address = (address + 1) & ADDR_MASK;
        }
    }
    fclose(file);
    return 0;
}

static int has_suffix (const char *name, const char *suffix)
{
    size_t name_length   = strlen(name);
    size_t suffix_length = strlen(suffix);

    return name_length >= suffix_length &&
           strcmp(name + name_length - suffix_length, suffix) == 0;
}

/* ---- the instructions -------------------------------------------------- */

static const char *memory_name[] = { "lda", "sta", "adc", "nor", "jmp", NULL, "jsr" };

/* The names of the operate group (indirect bit = 0), from the table of cpu8asm. */
static const struct { int mask; const char *name; } operate_names[] = {
    { 0x000, "nop"  }, { 0x800, "cla" }, { 0x400, "clc" }, { 0x200, "cma" },
    { 0x100, "cmc"  }, { 0x080, "inc" }, { 0x040, "rar" }, { 0x020, "ral" },
    { 0x500, "sec"  }, { 0x280, "neg" }, { 0xA00, "ldm1" },
};

/* The skip group (indirect bit = 1). */
static const struct { int mask; const char *name; } skip_names[] = {
    { 0x800, "skz"  }, { 0x400, "skn" }, { 0x200, "skc" }, { 0x100, "skp" },
    { 0x080, "hlt"  }, { 0x900, "snz" }, { 0x300, "snc" }, { 0x500, "spa" },
};

/* The bits, when no name covers the whole mask : the assembler ORs them. */
static const struct { int mask; const char *name; } operate_bits[] = {
    { 0x800, "cla" }, { 0x400, "clc" }, { 0x200, "cma" }, { 0x100, "cmc" },
    { 0x080, "inc" }, { 0x040, "rar" }, { 0x020, "ral" },
};
static const struct { int mask; const char *name; } skip_bits[] = {
    { 0x800, "skz" }, { 0x400, "skn" }, { 0x200, "skc" }, { 0x100, "rev" },
    { 0x080, "hlt" },
};

#define COUNT(table) ((int)(sizeof(table) / sizeof((table)[0])))

/* Write the name of an operate or skip instruction.  Return 0 when the word
 * has bits that no instruction uses. */
static int format_operate (char *text, int word)
{
    int mask     = word & 0xFFF;
    int indirect = (word >> 12) & 1;
    int i, covered = 0;

    text[0] = '\0';
    if (!indirect) {
        if ((mask & 0x01F) != 0) {
            return 0;
        }
        for (i = 0; i < COUNT(operate_names); i++) {
            if (operate_names[i].mask == mask) {
                strcpy(text, operate_names[i].name);
                return 1;
            }
        }
        for (i = 0; i < COUNT(operate_bits); i++) {
            if (mask & operate_bits[i].mask) {
                strcat(text, text[0] ? " " : "");
                strcat(text, operate_bits[i].name);
                covered |= operate_bits[i].mask;
            }
        }
    } else {
        if ((mask & 0x07F) != 0) {
            return 0;
        }
        for (i = 0; i < COUNT(skip_names); i++) {
            if (skip_names[i].mask == mask) {
                strcpy(text, skip_names[i].name);
                return 1;
            }
        }
        for (i = 0; i < COUNT(skip_bits); i++) {
            if (mask & skip_bits[i].mask) {
                strcat(text, text[0] ? " " : "");
                strcat(text, skip_bits[i].name);
                covered |= skip_bits[i].mask;
            }
        }
    }
    return covered == mask;
}

/* Is this word an instruction that the assembler can write back ?
 * (the reserved opcode 5 and unused bits of the operate group are not) */
static int is_instruction (int word)
{
    int op = word >> 13;
    char text[64];

    if (op == 5) {
        return 0;
    }
    if (op == 7) {
        return format_operate(text, word);
    }
    return 1;
}

/* ---- looking at the image ---------------------------------------------- */

static void collect_items (int first, int last)
{
    int address = first;

    item_count = 0;
    while (address <= last) {
        item *it;

        /* a gap : two zero bytes, or a lone zero byte at the end */
        if (memory[address] == 0 && (address == last || memory[address + 1] == 0)) {
            address++;
            continue;
        }
        it = &items[item_count++];
        it->address = address;
        if (address == last) {
            it->length = 1;
            it->kind   = ITEM_BYTES;
            it->word   = memory[address];
        } else {
            it->length = 2;
            it->word   = (memory[address] << 8) | memory[address + 1];
            it->kind   = is_instruction(it->word) ? ITEM_INSTRUCTION : ITEM_BYTES;
        }
        address += it->length;
    }
}

/* The target of a direct jump or subroutine call, or -1. */
static int jump_target (const item *it)
{
    int op = it->word >> 13;

    if (it->kind == ITEM_INSTRUCTION && (op == 4 || op == 6) && !((it->word >> 12) & 1)) {
        return it->word & 0xFFF;
    }
    return -1;
}

static int compare_items (const void *left, const void *right)
{
    return ((const item *)left)->address - ((const item *)right)->address;
}

/* A subroutine starts with two bytes for the return address (the JSR stores
 * it there).  They are zero in the image, so they are shown as a word of
 * their own, which gives the call its label. */
static void add_return_slots (void)
{
    int n, count = item_count;

    for (n = 0; n < count; n++) {
        int op = items[n].word >> 13;
        int target = jump_target(&items[n]);
        int j, known = 0;

        if (target < 0 || op != 6 || target + 1 >= MEM_SIZE) {
            continue;
        }
        if (memory[target] != 0 || memory[target + 1] != 0) {
            continue;
        }
        for (j = 0; j < item_count; j++) {
            if (items[j].address == target) {
                known = 1;
            }
        }
        if (!known) {
            items[item_count].address = target;
            items[item_count].length  = 2;
            items[item_count].kind    = ITEM_BYTES;
            items[item_count].word    = 0;
            item_count++;
        }
    }
    qsort(items, (size_t)item_count, sizeof(item), compare_items);
}

/* Which addresses begin an item, and which of them are jump or call targets. */
static void mark_targets (void)
{
    int n;

    add_return_slots();
    for (n = 0; n < item_count; n++) {
        is_start[items[n].address] = 1;
    }
    for (n = 0; n < item_count; n++) {
        int target = jump_target(&items[n]);

        if (target >= 0 && is_start[target]) {
            is_target[target] = 1;
        }
    }
}

/* The text of the instruction, without the address. */
static void format_item (char *text, const item *it, int with_labels)
{
    int op = it->word >> 13;
    int address, target;

    if (it->kind == ITEM_BYTES) {
        if (it->length == 1) {
            sprintf(text, "byte 0%02X", it->word & 0xFF);
        } else {
            sprintf(text, "byte 0%02X 0%02X", (it->word >> 8) & 0xFF, it->word & 0xFF);
        }
        return;
    }
    if (op == 7) {
        format_operate(text, it->word);
        return;
    }
    address = it->word & 0xFFF;
    target  = jump_target(it);
    if (with_labels && target >= 0 && is_start[target]) {
        sprintf(text, "%s l%03X", memory_name[op], target);
    } else {
        sprintf(text, "%s%s 0%03X", memory_name[op], ((it->word >> 12) & 1) ? " i" : "", address);
    }
}

/* ---- the two outputs ---------------------------------------------------- */

static void print_listing (void)
{
    int n;

    for (n = 0; n < item_count; n++) {
        const item *it = &items[n];
        char        text[96];

        format_item(text, it, 0);
        if (it->length == 2) {
            printf("%04X: %02X %02X  %s\n", it->address, (it->word >> 8) & 0xFF, it->word & 0xFF, text);
        } else {
            printf("%04X: %02X     %s\n", it->address, it->word & 0xFF, text);
        }
    }
}

static void print_source (const char *name)
{
    int expected = -1;
    int n;

    printf("/ cpu8dasm : %s\n", name);
    for (n = 0; n < item_count; n++) {
        const item *it = &items[n];
        char        text[96];

        if (it->address != expected) {
            printf("\n0%03X/\n", it->address);
        }
        format_item(text, it, 1);
        if (is_target[it->address]) {
            printf("l%03X,   %s\n", it->address, text);
        } else {
            printf("        %s\n", text);
        }
        expected = it->address + it->length;
    }
    printf("\n/ end of the disassembly\n");
}

int main (int argc, char *argv[])
{
    int first = 0, last = MEM_SIZE - 1;
    int i, status;
    const char *path = NULL;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-r") == 0) {
            source_form = 1;
        } else if (strcmp(argv[i], "-a") == 0 && i + 1 < argc) {
            first = (int)strtol(argv[++i], NULL, 16) & ADDR_MASK;
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            last = (int)strtol(argv[++i], NULL, 16) & ADDR_MASK;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "usage: cpu8dasm [-r] [-a first] [-e last] image.hex|image.mon\n");
            return 2;
        } else {
            path = argv[i];
        }
    }
    if (path == NULL || first > last) {
        fprintf(stderr, "usage: cpu8dasm [-r] [-a first] [-e last] image.hex|image.mon\n");
        return 2;
    }
    status = has_suffix(path, ".mon") ? load_mon(path) : load_hex(path);
    if (status != 0) {
        fprintf(stderr, "cpu8dasm: cannot read %s\n", path);
        return 2;
    }
    collect_items(first, last);
    mark_targets();
    if (source_form) {
        print_source(path);
    } else {
        print_listing();
    }
    return 0;
}

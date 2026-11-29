/* cpu8opt.c : an optimiser for the cpu8 assembly text written by plm8
 *
 *     cpu8opt [-v] [-k] [file.asm]  >  better.asm
 *
 * It reads assembly text (a file, or the standard input) and writes assembly text.
 * What it changes is only the code of the program, between the origin line
 * ("0000/") and the line "/ ---- data ----" that plm8 writes before the variables.
 * Everything else is copied as it is.
 *
 *   -v   say on the standard error what was done
 *   -k   keep the procedures : do not put them in line
 *
 * What it does, again and again until nothing changes :
 *
 *   1. thread jumps        a jump to a "jmp" goes to the target of that "jmp"
 *   2. unused labels       a label made by plm8 (l12, l5c2 ...) that nobody uses is removed
 *   3. dead code           what follows "jmp" up to the next label can never run
 *   4. jump to next        "jmp l7" (or beq, bne ...) just before the label l7 does nothing
 *   5. known accumulator   "lda x" when the accumulator holds x already, "sta x" when
 *                          x holds the accumulator, "cla" when it is 0 already,
 *                          and "lda (0)" is written "cla"
 *   6. procedures in line  a procedure called once is put in place of its "jsr" ; one
 *                          called a few times too, when that makes the program shorter
 *
 * The rules that keep the program right :
 *   - Nothing is known after a label that someone can jump to, after a "jsr",
 *     and after an instruction that changes the accumulator.
 *   - A variable that is a device (a name set with "name=0FF1" at the top of the
 *     file) is never taken as a memory cell : reading it can change it.
 *   - "lda i ap" and "sta i ap" (through a pointer) make everything unknown.
 *   - The carry is never used : lda, sta and cla do not change it.
 *   - The instruction after a skip (skz, snc ...) is never removed.
 *
 * Words of the code : the size of an instruction is counted in words of 16 bits
 * (see words_of), only to decide when a procedure is worth putting in line. */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TEXT   400           /* the longest line */
#define MAX_NAME    64
#define MAX_FACTS   16           /* memory cells known to hold the accumulator */
#define MAX_DEVICES 64

enum kind {
    K_BLANK,                     /* an empty line or a comment */
    K_LABEL,                     /* "l12,"  */
    K_CELL,                      /* "p3,   0"  the return cell of a procedure */
    K_INSTR,                     /* an instruction (or a macro) */
    K_OTHER,                     /* equates, INCLUDE, the origin ... */
    K_DATA                       /* from "/ ---- data ----" to the end */
};

struct line {
    char text[MAX_TEXT];
    enum kind kind;
    char label[MAX_NAME];        /* K_LABEL, K_CELL */
    char op[16];                 /* K_INSTR : the mnemonic, in lower case */
    char arg[MAX_TEXT];          /* K_INSTR : what follows the mnemonic */
    int  deleted;
};

static struct line *lines;
static int count;
static int verbose = 0;
static int keep_procedures = 0;

static char devices[MAX_DEVICES][MAX_NAME];
static int  device_count = 0;

/* what has been done, for the report */
static int n_threaded, n_labels, n_dead, n_next, n_loads, n_stores, n_clears, n_inlined;

/* ----------------------------------------------------------------------------
 * reading lines
 * ------------------------------------------------------------------------- */

static void fail (const char *message)
{
    fprintf(stderr, "cpu8opt: %s\n", message);
    exit(1);
}

static void cut_comment (char *s)
{
    char *slash = strchr(s, '/');

    if (slash != NULL) {
        *slash = '\0';
    }
}

static void trim (char *s)
{
    int length = (int)strlen(s);
    char *start = s;

    while (length > 0 && isspace((unsigned char)s[length - 1])) {
        s[--length] = '\0';
    }
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    if (start != s) {
        memmove(s, start, strlen(start) + 1);
    }
}

static int is_device (const char *name)
{
    int i;

    for (i = 0; i < device_count; i++) {
        if (strcmp(devices[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* Set kind, label, op and arg from text.  in_data is true after the data marker. */
static void parse_line (struct line *l, int in_data)
{
    char work[MAX_TEXT];
    char *p;
    int i;

    l->label[0] = l->op[0] = l->arg[0] = '\0';
    l->deleted = 0;

    strcpy(work, l->text);
    trim(work);

    if (strstr(l->text, "/ ---- data ----") != NULL || in_data) {
        l->kind = K_DATA;
        return;
    }
    if (work[0] == '\0' || work[0] == '/') {
        l->kind = K_BLANK;
        return;
    }
    if (!isspace((unsigned char)l->text[0])) {
        /* the origin "0000/", an equate "g1=0FF0", INCLUDE, or a label */
        char code[MAX_TEXT];

        l->kind = K_OTHER;
        strcpy(code, work);
        cut_comment(code);
        trim(code);
        p = strchr(code, '=');
        if (p != NULL && strchr(code, ',') == NULL) {
            char name[MAX_NAME];
            int length = (int)(p - code);

            if (length < MAX_NAME) {
                memcpy(name, code, length);
                name[length] = '\0';
                if (!is_device(name) && device_count < MAX_DEVICES) {
                    strcpy(devices[device_count++], name);
                }
            }
            return;
        }
        p = strchr(code, ',');
        if (p != NULL && p - code < MAX_NAME && strncmp(code, "INCLUDE", 7) != 0) {
            char rest[MAX_TEXT];
            int length = (int)(p - code);

            memcpy(l->label, code, length);
            l->label[length] = '\0';
            strcpy(rest, p + 1);
            trim(rest);
            if (rest[0] == '\0') {
                l->kind = K_LABEL;
            } else if (strcmp(rest, "0") == 0) {
                l->kind = K_CELL;
            } else {
                l->label[0] = '\0';
            }
        }
        return;
    }

    /* an instruction */
    cut_comment(work);
    trim(work);
    l->kind = K_INSTR;
    for (i = 0; work[i] != '\0' && !isspace((unsigned char)work[i]) && i < 15; i++) {
        l->op[i] = (char)tolower((unsigned char)work[i]);
    }
    l->op[i] = '\0';
    p = work + i;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    strcpy(l->arg, p);
}

static void add_line (const char *text, int in_data)
{
    if ((count & 255) == 0) {
        lines = realloc(lines, (count + 256) * sizeof(struct line));
        if (lines == NULL) {
            fail("out of memory");
        }
    }
    strncpy(lines[count].text, text, MAX_TEXT - 1);
    lines[count].text[MAX_TEXT - 1] = '\0';
    parse_line(&lines[count], in_data);
    count++;
}

static void read_file (FILE *file)
{
    char text[MAX_TEXT];
    int in_data = 0;

    while (fgets(text, sizeof text, file) != NULL) {
        text[strcspn(text, "\r\n")] = '\0';
        add_line(text, in_data);
        if (lines[count - 1].kind == K_DATA) {
            in_data = 1;
        }
    }
}

/* remove the lines marked deleted */
static void compact (void)
{
    int from, to = 0;

    for (from = 0; from < count; from++) {
        if (!lines[from].deleted) {
            if (to != from) {
                lines[to] = lines[from];
            }
            to++;
        }
    }
    count = to;
}

/* ----------------------------------------------------------------------------
 * names
 * ------------------------------------------------------------------------- */

static int is_name_char (int c)
{
    return isalnum(c) || c == '_' || c == '$' || c == '.';
}

/* How many times the name is used in the program, not counting its own definition. */
static int count_uses (const char *name)
{
    int uses = 0;
    int i;
    size_t length = strlen(name);

    for (i = 0; i < count; i++) {
        char work[MAX_TEXT];
        char *p;

        if (lines[i].deleted || lines[i].kind == K_BLANK) {
            continue;
        }
        if ((lines[i].kind == K_LABEL || lines[i].kind == K_CELL) &&
            strcmp(lines[i].label, name) == 0) {
            continue;
        }
        strcpy(work, lines[i].text);
        if (lines[i].kind != K_OTHER) {
            cut_comment(work);
        } else if (strchr(work, '=') != NULL) {
            continue;
        }
        for (p = work; *p != '\0'; ) {
            if (is_name_char((unsigned char)*p)) {
                char *start = p;

                while (is_name_char((unsigned char)*p)) {
                    p++;
                }
                if ((size_t)(p - start) == length && strncmp(start, name, length) == 0) {
                    uses++;
                }
            } else {
                p++;
            }
        }
    }
    return uses;
}

/* the name of a memory operand without its offset : "g3+1" gives "g3" */
static void base_name (const char *operand, char *base)
{
    int i = 0;

    while (operand[i] != '\0' && operand[i] != '+' && operand[i] != '-' &&
           !isspace((unsigned char)operand[i]) && i < MAX_NAME - 1) {
        base[i] = operand[i];
        i++;
    }
    base[i] = '\0';
}

/* a label that plm8 makes (l12) or that this program makes (l12c2, l0e5c1) */
static int is_made_label (const char *name)
{
    const char *p = name;

    if (*p++ != 'l' || !isdigit((unsigned char)*p)) {
        return 0;
    }
    while (*p != '\0') {
        while (isdigit((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (!isalpha((unsigned char)*p) || !isdigit((unsigned char)p[1])) {
            return 0;
        }
        p++;
    }
    return 1;
}

static int find_label (const char *name)
{
    int i;

    for (i = 0; i < count; i++) {
        if (!lines[i].deleted && lines[i].kind == K_LABEL && strcmp(lines[i].label, name) == 0) {
            return i;
        }
    }
    return -1;
}

static void set_instruction (struct line *l, const char *op, const char *arg)
{
    char new_op[16], new_arg[MAX_TEXT];

    snprintf(new_op, sizeof new_op, "%s", op);          /* op or arg may be inside l itself */
    snprintf(new_arg, sizeof new_arg, "%s", arg);
    snprintf(l->text, MAX_TEXT, "        %.15s%s%.300s", new_op, new_arg[0] ? " " : "", new_arg);
    strcpy(l->op, new_op);
    strcpy(l->arg, new_arg);
}

/* ----------------------------------------------------------------------------
 * the instructions
 * ------------------------------------------------------------------------- */

static int is_branch (const char *op)
{
    return strcmp(op, "beq") == 0 || strcmp(op, "bne") == 0 || strcmp(op, "bcc") == 0 ||
           strcmp(op, "bcs") == 0 || strcmp(op, "bmi") == 0 || strcmp(op, "bpl") == 0;
}

/* the raw skip instructions : the next instruction runs or not */
static int is_skip (const char *op)
{
    static const char *skips[] = { "skz", "snz", "skc", "snc", "spa", "skn", "skp", NULL };
    int i;

    for (i = 0; skips[i] != NULL; i++) {
        if (strcmp(op, skips[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_jump (const struct line *l)           /* jmp or bra, whatever the target */
{
    return l->kind == K_INSTR && (strcmp(l->op, "jmp") == 0 || strcmp(l->op, "bra") == 0);
}

static int is_indirect (const char *arg)
{
    return (arg[0] == 'i' || arg[0] == 'I') && isspace((unsigned char)arg[1]);
}

/* the size of an instruction in words of 16 bits (the macros of branch.inc and ops.inc) */
static int words_of (const struct line *l)
{
    const char *op = l->op;

    if (is_branch(op) || strcmp(op, "add") == 0 || strcmp(op, "clr") == 0 ||
        strcmp(op, "ldi") == 0 || strcmp(op, "mov") == 0) {
        return 2;
    }
    if (strcmp(op, "sbc") == 0 || strcmp(op, "incm") == 0) {
        return 3;
    }
    if (strcmp(op, "sub") == 0 || strcmp(op, "dec") == 0) {
        return 4;
    }
    if (strcmp(op, "djnz") == 0) {
        return 6;
    }
    return 1;
}

/* ----------------------------------------------------------------------------
 * pass 1 : thread the jumps
 * ------------------------------------------------------------------------- */

static int has_label_target (const struct line *l)
{
    return l->kind == K_INSTR && (is_jump(l) || is_branch(l->op)) &&
           !is_indirect(l->arg) && l->arg[0] == 'l';
}

static int pass_thread (void)
{
    int changed = 0;
    int i;

    for (i = 0; i < count; i++) {
        int round;

        if (lines[i].deleted || !has_label_target(&lines[i])) {
            continue;
        }
        for (round = 0; round < 8; round++) {
            int at = find_label(lines[i].arg);
            int j;

            if (at < 0) {
                break;
            }
            for (j = at + 1; j < count; j++) {
                if (lines[j].deleted) {
                    continue;
                }
                if (lines[j].kind != K_BLANK && lines[j].kind != K_LABEL) {
                    break;
                }
            }
            if (j >= count || lines[j].kind != K_INSTR || strcmp(lines[j].op, "jmp") != 0 ||
                is_indirect(lines[j].arg) || strcmp(lines[j].arg, lines[i].arg) == 0) {
                break;
            }
            set_instruction(&lines[i], lines[i].op, lines[j].arg);
            n_threaded++;
            changed = 1;
        }
    }
    return changed;
}

/* ----------------------------------------------------------------------------
 * pass 2 : labels that nobody uses
 * ------------------------------------------------------------------------- */

static int pass_unused_labels (void)
{
    int changed = 0;
    int i;

    for (i = 0; i < count; i++) {
        if (!lines[i].deleted && lines[i].kind == K_LABEL && is_made_label(lines[i].label) &&
            count_uses(lines[i].label) == 0) {
            lines[i].deleted = 1;
            n_labels++;
            changed = 1;
        }
    }
    compact();
    return changed;
}

/* ----------------------------------------------------------------------------
 * pass 3 : code that cannot run
 * ------------------------------------------------------------------------- */

static int pass_dead_code (void)
{
    int changed = 0;
    int dead = 0;
    int after_skip = 0;
    int i;

    for (i = 0; i < count; i++) {
        struct line *l = &lines[i];

        if (l->deleted) {
            continue;
        }
        if (l->kind == K_INSTR) {
            if (dead) {
                l->deleted = 1;
                n_dead++;
                changed = 1;
                continue;
            }
            if (is_jump(l) && !after_skip) {
                dead = 1;
            }
            after_skip = is_skip(l->op);
        } else if (l->kind != K_BLANK) {
            dead = 0;
            after_skip = 0;
        }
    }
    compact();
    return changed;
}

/* ----------------------------------------------------------------------------
 * pass 4 : a jump to the next instruction
 * ------------------------------------------------------------------------- */

static int pass_jump_to_next (void)
{
    int changed = 0;
    int i;

    for (i = 0; i < count; i++) {
        int j;

        if (lines[i].deleted || !has_label_target(&lines[i])) {
            continue;
        }
        for (j = i + 1; j < count; j++) {
            if (lines[j].deleted) {
                continue;
            }
            if (lines[j].kind == K_LABEL) {
                if (strcmp(lines[j].label, lines[i].arg) == 0) {
                    lines[i].deleted = 1;
                    n_next++;
                    changed = 1;
                    break;
                }
            } else if (lines[j].kind != K_BLANK) {
                break;
            }
        }
    }
    compact();
    return changed;
}

/* ----------------------------------------------------------------------------
 * pass 5 : what the accumulator holds
 *
 * The accumulator is known to be equal to a constant (imm, or -1), and to some
 * memory cells (facts).  Anything that is not understood makes it all unknown.
 * ------------------------------------------------------------------------- */

static int imm;
static char facts[MAX_FACTS][MAX_NAME];
static int fact_count;

static void forget_all (void)
{
    imm = -1;
    fact_count = 0;
}

static int has_fact (const char *name)
{
    int i;

    for (i = 0; i < fact_count; i++) {
        if (strcmp(facts[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* forget the cells that could be the same place as name (the same base) */
static void forget_base (const char *name)
{
    char base[MAX_NAME], other[MAX_NAME];
    int i, to = 0;

    base_name(name, base);
    for (i = 0; i < fact_count; i++) {
        base_name(facts[i], other);
        if (strcmp(base, other) != 0) {
            if (to != i) {
                strcpy(facts[to], facts[i]);
            }
            to++;
        }
    }
    fact_count = to;
}

static void add_fact (const char *name)
{
    if (fact_count < MAX_FACTS && !has_fact(name)) {
        strcpy(facts[fact_count++], name);
    }
}

/* a plain memory operand : a name (maybe with + or - an offset), not a device, not indirect */
static int is_memory (const char *arg)
{
    char base[MAX_NAME];

    if (arg[0] == '\0' || arg[0] == '(' || is_indirect(arg) || !(isalpha((unsigned char)arg[0]) || arg[0] == '_')) {
        return 0;
    }
    base_name(arg, base);
    return !is_device(base);
}

/* the value of a literal "(0F2)" : 0 to 255, or -1 when it is not a plain number */
static int literal_value (const char *arg)
{
    char *end;
    long value;

    if (arg[0] != '(') {
        return -1;
    }
    value = strtol(arg + 1, &end, 16);
    if (end == arg + 1 || *end != ')' || end[1] != '\0') {
        return -1;
    }
    return (int)(value & 0xFF);
}

static int pass_accumulator (void)
{
    int changed = 0;
    int protect = 0;               /* the instruction follows a skip : leave it alone */
    int i;

    forget_all();
    for (i = 0; i < count; i++) {
        struct line *l = &lines[i];
        const char *op = l->op;

        if (l->deleted) {
            continue;
        }
        if (l->kind == K_LABEL || l->kind == K_CELL || l->kind == K_OTHER || l->kind == K_DATA) {
            forget_all();
            protect = 0;
            continue;
        }
        if (l->kind != K_INSTR) {
            continue;
        }
        if (protect) {
            protect = 0;
            forget_all();
            continue;
        }
        if (is_skip(op)) {
            forget_all();
            protect = 1;
            continue;
        }

        if (strcmp(op, "lda") == 0 && literal_value(l->arg) == 0) {
            set_instruction(l, "cla", "");             /* lda (0) is cla, and needs no literal */
            op = l->op;
            n_clears++;
            changed = 1;
        }

        if (strcmp(op, "lda") == 0) {
            int value = literal_value(l->arg);

            if (value > 0) {
                if (imm == value) {
                    l->deleted = 1;
                    n_loads++;
                    changed = 1;
                } else {
                    forget_all();
                    imm = value;
                }
            } else if (is_memory(l->arg)) {
                if (has_fact(l->arg)) {
                    l->deleted = 1;
                    n_loads++;
                    changed = 1;
                } else {
                    forget_all();
                    add_fact(l->arg);
                }
            } else {
                forget_all();
            }
        } else if (strcmp(op, "sta") == 0) {
            if (is_indirect(l->arg)) {
                forget_all();                          /* it can change any cell */
            } else if (is_memory(l->arg)) {
                if (has_fact(l->arg)) {
                    l->deleted = 1;
                    n_stores++;
                    changed = 1;
                } else {
                    forget_base(l->arg);
                    add_fact(l->arg);
                }
            }                                          /* a device : nothing changes in memory */
        } else if (strcmp(op, "cla") == 0) {
            if (imm == 0) {
                l->deleted = 1;
                n_clears++;
                changed = 1;
            } else {
                forget_all();
                imm = 0;
            }
        } else if (strcmp(op, "clc") == 0 || strcmp(op, "sec") == 0 || strcmp(op, "cmc") == 0 ||
                   is_branch(op)) {
            /* the accumulator is not touched */
        } else if (strcmp(op, "incm") == 0 || strcmp(op, "dec") == 0) {
            forget_all();
            if (is_memory(l->arg)) {
                add_fact(l->arg);
            }
        } else if (strcmp(op, "clr") == 0) {
            forget_all();
            imm = 0;
            if (is_memory(l->arg)) {
                add_fact(l->arg);
            }
        } else if (strcmp(op, "tst") == 0 && is_memory(l->arg)) {
            forget_all();
            add_fact(l->arg);
        } else {
            forget_all();                              /* adc, nor, cma, inc, rar, jsr, jmp ... */
        }
    }
    compact();
    return changed;
}

/* ----------------------------------------------------------------------------
 * pass 6 : procedures in line
 *
 * A procedure made by plm8 looks like :
 *
 *     / ---- name ----
 *     p3,   0                 the return address is written here by jsr
 *         ... the body ...    (a RETURN in the middle is "jmp i p3")
 *         jmp i p3
 * ------------------------------------------------------------------------- */

struct procedure {
    int start;                  /* the line "p3,   0" */
    int first;                  /* first line to remove (the banner above, when there is one) */
    int last;                   /* the line "jmp i p3" at the end */
    int body_words;             /* the instructions between, without the last jmp */
    int calls;                  /* the number of "jsr p3" */
};

/* Find the procedure that begins at line start, and check that it can be put in line. */
static int examine (int start, struct procedure *p)
{
    char jump_back[MAX_TEXT];
    int j, last = -1;
    int returns = 0;

    p->start = start;
    p->first = start;
    if (start > 0 && lines[start - 1].kind == K_BLANK && strncmp(lines[start - 1].text, "/ ---- ", 7) == 0) {
        p->first = start - 1;
    }
    for (j = start + 1; j < count; j++) {
        if (lines[j].kind == K_BLANK || lines[j].kind == K_LABEL) {
            continue;
        }
        if (lines[j].kind == K_INSTR) {
            last = j;
            continue;
        }
        break;
    }
    if (last < 0) {
        return 0;
    }
    snprintf(jump_back, sizeof jump_back, "i %s", lines[start].label);
    if (strcmp(lines[last].op, "jmp") != 0 || strcmp(lines[last].arg, jump_back) != 0) {
        return 0;
    }
    p->last = last;

    p->body_words = 0;
    for (j = start + 1; j < last; j++) {
        if (lines[j].kind == K_INSTR) {
            p->body_words += words_of(&lines[j]);
            if (strcmp(lines[j].arg, jump_back) == 0) {
                returns++;
            }
        }
    }

    /* every use of the name must be a "jsr", or a return inside the procedure */
    p->calls = 0;
    for (j = 0; j < count; j++) {
        char name[MAX_NAME];

        if (lines[j].deleted || lines[j].kind == K_BLANK) {
            continue;
        }
        strcpy(name, lines[start].label);
        if (j >= start && j <= last) {
            continue;
        }
        if (lines[j].kind == K_INSTR && strcmp(lines[j].op, "jsr") == 0 && strcmp(lines[j].arg, name) == 0) {
            p->calls++;
        }
    }
    if (count_uses(lines[start].label) != p->calls + returns + 1) {
        return 0;                          /* used in some other way (an address, a JUMP) */
    }
    return p->calls > 0;
}

/* a name used inside the body, with a suffix when more than one copy is made */
static void rename_labels (char *text, int copy, int copies)
{
    char out[MAX_TEXT * 2];
    char *p = text;
    int o = 0;

    if (copies < 2) {
        return;
    }
    while (*p != '\0') {
        if (is_name_char((unsigned char)*p)) {
            char name[MAX_NAME];
            int n = 0;

            while (is_name_char((unsigned char)*p) && n < MAX_NAME - 1) {
                name[n++] = *p++;
            }
            name[n] = '\0';
            while (is_name_char((unsigned char)*p)) {
                p++;
            }
            o += snprintf(out + o, sizeof out - o, "%s", name);
            if (is_made_label(name) && find_label(name) >= 0) {
                o += snprintf(out + o, sizeof out - o, "c%d", copy);
            }
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = '\0';
    strncpy(text, out, MAX_TEXT - 1);
    text[MAX_TEXT - 1] = '\0';
}

static int uid_counter = 0;

static int pass_inline (void)
{
    int i;

    if (keep_procedures) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        struct procedure p;
        struct line *out;
        int out_count = 0, capacity;
        char jump_back[MAX_TEXT], name[MAX_NAME];
        int gain, j, k, copy = 0;
        int uid = ++uid_counter;

        if (lines[i].deleted || lines[i].kind != K_CELL || lines[i].label[0] != 'p' || !examine(i, &p)) {
            continue;
        }
        /* words now : the cell, the body, the jump back, one jsr per call
           words after : one body per call */
        gain = (1 + p.body_words + 1 + p.calls) - p.calls * p.body_words;
        if (gain <= 0) {
            continue;
        }

        strcpy(name, lines[i].label);
        snprintf(jump_back, sizeof jump_back, "i %s", name);
        capacity = count + p.calls * (p.last - p.start + 4) + 16;
        out = malloc(capacity * sizeof(struct line));
        if (out == NULL) {
            fail("out of memory");
        }

        for (j = 0; j < count; j++) {
            if (j >= p.first && j <= p.last) {
                continue;                              /* the procedure itself goes away */
            }
            if (lines[j].kind == K_INSTR && strcmp(lines[j].op, "jsr") == 0 && strcmp(lines[j].arg, name) == 0) {
                char end_label[MAX_NAME];

                copy++;
                snprintf(end_label, sizeof end_label, "l0e%dc%d", uid, copy);
                for (k = p.start + 1; k < p.last; k++) {
                    struct line *o = &out[out_count];

                    if (lines[k].kind == K_BLANK) {
                        continue;
                    }
                    *o = lines[k];
                    if (o->kind == K_LABEL) {
                        char renamed[MAX_TEXT];

                        snprintf(renamed, sizeof renamed, "%s,", o->label);
                        rename_labels(renamed, copy, p.calls);
                        strcpy(o->text, renamed);
                    } else if (o->kind == K_INSTR) {
                        if (strcmp(o->arg, jump_back) == 0) {
                            snprintf(o->text, MAX_TEXT, "        jmp %s", end_label);
                        } else {
                            char renamed[MAX_TEXT];

                            snprintf(renamed, sizeof renamed, "        %.15s %.300s", o->op, o->arg);
                            rename_labels(renamed, copy, p.calls);
                            strcpy(o->text, renamed);
                        }
                    }
                    out_count++;
                }
                snprintf(out[out_count].text, MAX_TEXT, "%s,", end_label);
                out_count++;
            } else {
                out[out_count++] = lines[j];
            }
        }
        for (j = 0; j < out_count; j++) {
            char text[MAX_TEXT];
            int in_data = out[j].kind == K_DATA;

            strcpy(text, out[j].text);
            strcpy(out[j].text, text);
            parse_line(&out[j], in_data);
        }
        free(lines);
        lines = out;
        count = out_count;
        n_inlined++;
        if (verbose) {
            fprintf(stderr, "cpu8opt: %s in line (%d call%s, %d words saved)\n",
                    name, p.calls, p.calls == 1 ? "" : "s", gain);
        }
        return 1;
    }
    return 0;
}

/* ----------------------------------------------------------------------------
 * main
 * ------------------------------------------------------------------------- */

int main (int argc, char *argv[])
{
    FILE *input = stdin;
    int i, rounds = 0;
    int changed;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0) {
            verbose = 1;
        } else if (strcmp(argv[i], "-k") == 0) {
            keep_procedures = 1;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "usage : cpu8opt [-v] [-k] [file.asm] > better.asm\n");
            return 2;
        } else {
            input = fopen(argv[i], "r");
            if (input == NULL) {
                perror(argv[i]);
                return 1;
            }
        }
    }
    read_file(input);

    do {
        changed = 0;
        changed |= pass_thread();
        changed |= pass_unused_labels();
        changed |= pass_dead_code();
        changed |= pass_jump_to_next();
        changed |= pass_accumulator();
        changed |= pass_inline();
        rounds++;
    } while (changed && rounds < 200);

    for (i = 0; i < count; i++) {
        puts(lines[i].text);
    }
    if (verbose) {
        fprintf(stderr, "cpu8opt: %d jumps threaded, %d labels, %d dead, %d jumps to next, "
                        "%d loads, %d stores, %d clears, %d procedures in line (%d rounds)\n",
                n_threaded, n_labels, n_dead, n_next, n_loads, n_stores, n_clears, n_inlined, rounds);
    }
    return 0;
}

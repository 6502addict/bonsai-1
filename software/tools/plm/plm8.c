/* ----------------------------------------------------------------------------
 * plm8.c : a PL/M subset compiler for the cpu8  (version 0.4, BYTE, ADDRESS, BASED, DO CASE)
 *
 *   plm8 [-s] [-o origin] program.plm > program.asm
 *
 *   -s          size report on the standard error (words of code per procedure)
 *   -o origin   address of the program, in hexadecimal (default 300)
 *
 * The compiler reads the program once (recursive descent) and writes assembler
 * text for cpu8asm.  See SPEC.md for the language and the code patterns.
 *
 * What it does not know yet : GOTO, arrays as parameters, a listing.
 * Variables and parameters are static, so a procedure cannot call itself.
 * ------------------------------------------------------------------------- */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_NAME      48
#define MAX_SYMBOLS   512
#define MAX_PARAMS    8
#define MAX_NODES     512
#define OUTPUT_SIZE   (1 << 18)
#define MAX_PROCS     64
#define MAX_CASES     64         /* statements in one DO CASE */

/* ---- tokens ------------------------------------------------------------ */

typedef enum {
    T_EOF, T_NAME, T_NUMBER,
    T_PLUS, T_MINUS, T_STAR, T_SLASH,
    T_STRING,
    T_EQ, T_NE, T_LT, T_GT, T_LE, T_GE,
    T_LPAREN, T_RPAREN, T_COMMA, T_SEMI, T_COLON,
    K_DECLARE, K_BYTE, K_AT, K_INITIAL, K_DATA, K_LENGTH, K_PROCEDURE, K_END,
    K_IF, K_THEN, K_ELSE, K_DO, K_WHILE, K_TO, K_BY,
    K_CALL, K_RETURN, K_HALT,
    K_AND, K_OR, K_XOR, K_NOT, K_SHR, K_SHL,
    K_ADDRESS, K_MOD, K_LOW, K_HIGH, K_DOUBLE,
    K_LITERALLY, K_BASED, K_JUMP, K_CASE, T_DOT
} token_type;

static const struct { const char *text; token_type type; } keywords[] = {
    { "declare", K_DECLARE }, { "byte", K_BYTE }, { "at", K_AT },
    { "initial", K_INITIAL }, { "data", K_DATA }, { "length", K_LENGTH }, { "procedure", K_PROCEDURE }, { "end", K_END },
    { "if", K_IF }, { "then", K_THEN }, { "else", K_ELSE }, { "do", K_DO },
    { "while", K_WHILE }, { "to", K_TO }, { "by", K_BY }, { "call", K_CALL },
    { "return", K_RETURN }, { "halt", K_HALT }, { "and", K_AND }, { "or", K_OR },
    { "xor", K_XOR }, { "not", K_NOT }, { "shr", K_SHR }, { "shl", K_SHL },
    { "address", K_ADDRESS }, { "mod", K_MOD }, { "low", K_LOW }, { "high", K_HIGH },
    { "double", K_DOUBLE }, { "literally", K_LITERALLY }, { "based", K_BASED }, { "jump", K_JUMP }, { "case", K_CASE },
};

/* ---- the source and the lexer ------------------------------------------ */

static const char *file_name;            /* the main source file */
static char       *source;               /* the program with its included files */
static const char *position;             /* next character to read */
static int         line = 1;             /* a line of the program with its included files */

static token_type token;                 /* the current token */
static char       token_text[MAX_NAME];  /* its name, in lower case */
static int        token_value;           /* its value, for a number */
static int        token_line;
static unsigned char token_string[256];  /* the bytes of a string, for T_STRING */
static int        token_length;          /* and their number */

static char *read_file (const char *path);

/* ---- $INCLUDE ------------------------------------------------------------
 * Before the lexer starts, every   $INCLUDE ('file')   line is replaced by the
 * text of the file, so the rest of the compiler sees one program.  A file is
 * included once : a second $INCLUDE of the same file does nothing, which also
 * stops a file that includes itself.  The segments remember where each part of
 * the long text comes from, to give an error as  file:line  of the right file. */

#define MAX_SEGMENTS      512
#define MAX_INCLUDE_DIRS  8
#define MAX_INCLUDED      64
#define MAX_INCLUDE_DEPTH 8

typedef struct { int line; const char *file; int file_line; } segment;

static char       *expanded;
static size_t      expanded_length = 0, expanded_capacity = 0;
static int         expanded_line = 1;
static segment     segments[MAX_SEGMENTS];
static int         segment_count = 0;
static const char *include_dirs[MAX_INCLUDE_DIRS];
static int         include_dir_count = 0;
static char       *included[MAX_INCLUDED];
static int         included_count = 0;

static void locate (int expanded_line_number, const char **file, int *file_line)
{
    int i, best = 0;

    if (segment_count == 0) {                              /* an error before the expansion is done */
        *file = file_name;
        *file_line = expanded_line_number;
        return;
    }
    for (i = 0; i < segment_count; i++) {
        if (segments[i].line <= expanded_line_number) {
            best = i;
        }
    }
    *file = segments[best].file;
    *file_line = segments[best].file_line + expanded_line_number - segments[best].line;
}

static void fail (const char *format, ...)
{
    va_list     arguments;
    const char *file;
    int         file_line;

    locate(token_line ? token_line : line, &file, &file_line);
    fprintf(stderr, "plm8: %s:%d: error: ", file, file_line);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fprintf(stderr, "\n");
    exit(1);
}

static void include_error (const char *file, int file_line, const char *format, ...)
{
    va_list arguments;

    fprintf(stderr, "plm8: %s:%d: error: ", file, file_line);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fprintf(stderr, "\n");
    exit(1);
}

static void add_char (char c)
{
    if (expanded_length + 2 > expanded_capacity) {
        expanded_capacity = expanded_capacity ? expanded_capacity * 2 : 65536;
        expanded = realloc(expanded, expanded_capacity);
        if (expanded == NULL) {
            fprintf(stderr, "plm8: out of memory\n");
            exit(1);
        }
    }
    expanded[expanded_length++] = c;
    expanded[expanded_length] = '\0';
    if (c == '\n') {
        expanded_line++;
    }
}

static void add_segment (const char *file, int file_line)
{
    if (segment_count >= MAX_SEGMENTS) {
        fprintf(stderr, "plm8: too many included files\n");
        exit(1);
    }
    segments[segment_count].line = expanded_line;
    segments[segment_count].file = file;
    segments[segment_count].file_line = file_line;
    segment_count++;
}

static char *copy_text (const char *text)
{
    char *copy = malloc(strlen(text) + 1);

    if (copy == NULL) {
        fprintf(stderr, "plm8: out of memory\n");
        exit(1);
    }
    strcpy(copy, text);
    return copy;
}

/* the path of an include file : next to the file that includes it, then in the -I directories */
static char *find_include (const char *from_file, const char *name)
{
    char  path[1024];
    const char *slash = strrchr(from_file, '/');
    int   i;
    FILE *file;

    if (name[0] != '/') {
        if (slash != NULL) {
            snprintf(path, sizeof path, "%.*s/%s", (int)(slash - from_file), from_file, name);
        } else {
            snprintf(path, sizeof path, "%s", name);
        }
        if ((file = fopen(path, "rb")) != NULL) {
            fclose(file);
            return copy_text(path);
        }
        for (i = 0; i < include_dir_count; i++) {
            snprintf(path, sizeof path, "%s/%s", include_dirs[i], name);
            if ((file = fopen(path, "rb")) != NULL) {
                fclose(file);
                return copy_text(path);
            }
        }
        return NULL;
    }
    if ((file = fopen(name, "rb")) != NULL) {
        fclose(file);
        return copy_text(name);
    }
    return NULL;
}

static int already_included (const char *path)
{
    char *real = realpath(path, NULL);
    int   i;

    if (real == NULL) {
        real = copy_text(path);
    }
    for (i = 0; i < included_count; i++) {
        if (strcmp(included[i], real) == 0) {
            free(real);
            return 1;
        }
    }
    if (included_count >= MAX_INCLUDED) {
        fprintf(stderr, "plm8: too many included files\n");
        exit(1);
    }
    included[included_count++] = real;
    return 0;
}

static void expand_file (const char *path, int depth)
{
    char       *text = read_file(path);
    const char *p;
    int         file_line = 1, in_comment = 0, in_string = 0, at_line_start = 1;

    if (text == NULL) {
        fprintf(stderr, "plm8: cannot read %s\n", path);
        exit(2);
    }
    add_segment(path, 1);
    for (p = text; *p != '\0'; ) {
        if (!in_comment && !in_string && at_line_start && *p == '$') {   /* a control line */
            const char *q = p + 1;
            char        word[16], name[512], quote;
            int         length = 0, name_length = 0;
            char       *found;

            while (*q == ' ' || *q == '\t') {
                q++;
            }
            while (isalpha((unsigned char)*q) && length < 15) {
                word[length++] = (char)tolower((unsigned char)*q++);
            }
            word[length] = '\0';
            if (strcmp(word, "include") != 0) {
                include_error(path, file_line, "unknown control line $%s (only $INCLUDE exists)", word);
            }
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            if (*q++ != '(') {
                include_error(path, file_line, "$INCLUDE ('file') : '(' expected");
            }
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            quote = *q++;
            if (quote != '\'' && quote != '"') {
                include_error(path, file_line, "$INCLUDE ('file') : the name of the file is between quotes");
            }
            while (*q != quote && *q != '\0' && *q != '\n' && name_length < 511) {
                name[name_length++] = *q++;
            }
            name[name_length] = '\0';
            if (*q++ != quote) {
                include_error(path, file_line, "$INCLUDE ('file') : closing quote expected");
            }
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            if (*q++ != ')') {
                include_error(path, file_line, "$INCLUDE ('file') : ')' expected");
            }
            while (*q != '\0' && *q != '\n') {
                q++;
            }
            if (*q == '\n') {
                q++;
            }
            found = find_include(path, name);
            if (found == NULL) {
                include_error(path, file_line, "cannot find the include file %s", name);
            }
            if (!already_included(found)) {
                if (depth + 1 >= MAX_INCLUDE_DEPTH) {
                    include_error(path, file_line, "$INCLUDE nested too deep");
                }
                expand_file(found, depth + 1);
            }
            file_line++;                                     /* the control line itself */
            add_segment(path, file_line);
            p = q;
            continue;
        }
        if (!in_comment && !in_string && p[0] == '/' && p[1] == '*') {
            in_comment = 1;
            add_char(*p++);
            add_char(*p++);
            at_line_start = 0;
            continue;
        }
        if (in_comment && p[0] == '*' && p[1] == '/') {
            in_comment = 0;
            add_char(*p++);
            add_char(*p++);
            continue;
        }
        if (!in_comment && *p == '\'') {
            in_string = !in_string;
        }
        if (*p == '\n') {
            file_line++;
            at_line_start = 1;
            in_string = 0;
        } else if (*p != ' ' && *p != '\t' && *p != '\r') {
            at_line_start = 0;
        }
        add_char(*p++);
    }
    add_char('\n');                                          /* a file never glues to the next text */
    free(text);
}

/* ---- LITERALLY : a name that stands for a text -------------------------------
 *   DECLARE cr LITERALLY '0DH';
 * The lexer puts the text in place of the name, like a #define.  A text may
 * contain names that are themselves literals (up to 8 levels). */

#define MAX_LITERALS   256
#define MAX_MACRO_DEPTH 8

typedef struct { char name[MAX_NAME]; char *text; } literal;

static literal     literals[MAX_LITERALS];
static int         literal_count = 0;
static const char *macro_return[MAX_MACRO_DEPTH];       /* where to go on after the text of a literal */
static int         macro_depth = 0;

static void define_literal (const char *name, const char *text)
{
    int i;

    for (i = 0; i < literal_count; i++) {
        if (strcmp(literals[i].name, name) == 0) {
            fail("%s is already declared", name);
        }
    }
    if (literal_count >= MAX_LITERALS) {
        fail("too many LITERALLY names");
    }
    strcpy(literals[literal_count].name, name);
    literals[literal_count].text = copy_text(text);
    literal_count++;
}

static void skip_blanks_and_comments (void)
{
    for (;;) {
        if (*position == '\n') {
            line++;
            position++;
        } else if (isspace((unsigned char)*position)) {
            position++;
        } else if (*position == '\0' && macro_depth > 0) {   /* the end of the text of a literal */
            position = macro_return[--macro_depth];
        } else if (position[0] == '/' && position[1] == '*') {
            position += 2;
            while (*position != '\0' && !(position[0] == '*' && position[1] == '/')) {
                if (*position == '\n') {
                    line++;
                }
                position++;
            }
            if (*position == '\0') {
                fail("comment not closed");
            }
            position += 2;
        } else {
            return;
        }
    }
}

/* 10   0FFH   101B   with an optional D for decimal */
static int convert_number (const char *text)
{
    int length = (int)strlen(text);
    char last  = text[length - 1];
    int base, i, value = 0;

    if (last == 'h') {
        base = 16;
        length--;
    } else if (last == 'b' && strspn(text, "01") == (size_t)(length - 1)) {
        base = 2;
        length--;
    } else if (last == 'd') {
        base = 10;
        length--;
    } else {
        base = 10;
    }
    if (length == 0) {
        fail("bad number %s", text);
    }
    for (i = 0; i < length; i++) {
        int digit = isdigit((unsigned char)text[i]) ? text[i] - '0'
                  : (text[i] >= 'a' && text[i] <= 'f') ? text[i] - 'a' + 10 : 99;

        if (digit >= base) {
            fail("bad number %s", text);
        }
        value = value * base + digit;
        if (value > 65535) {
            fail("number too large : %s", text);
        }
    }
    return value;
}

static void next_token (void)
{
    int i;

    skip_blanks_and_comments();
    token_line = line;
    token_text[0] = '\0';

    if (*position == '\0') {
        token = T_EOF;
        return;
    }
    if (isalpha((unsigned char)*position)) {              /* a name or a keyword */
        int length = 0;

        while (isalnum((unsigned char)*position) || *position == '$') {
            if (length < MAX_NAME - 1) {
                token_text[length++] = (char)tolower((unsigned char)*position);
            }
            position++;
        }
        token_text[length] = '\0';
        token = T_NAME;
        for (i = 0; i < (int)(sizeof keywords / sizeof keywords[0]); i++) {
            if (strcmp(token_text, keywords[i].text) == 0) {
                token = keywords[i].type;
            }
        }
        if (token == T_NAME) {                            /* a LITERALLY name : its text is read instead */
            for (i = 0; i < literal_count; i++) {
                if (strcmp(token_text, literals[i].name) == 0) {
                    if (macro_depth >= MAX_MACRO_DEPTH) {
                        fail("LITERALLY %s is used inside itself", token_text);
                    }
                    macro_return[macro_depth++] = position;
                    position = literals[i].text;
                    next_token();
                    return;
                }
            }
        }
        return;
    }
    if (isdigit((unsigned char)*position)) {              /* a number */
        int length = 0;

        while (isalnum((unsigned char)*position) || *position == '$') {
            if (*position != '$' && length < MAX_NAME - 1) {
                token_text[length++] = (char)tolower((unsigned char)*position);
            }
            position++;
        }
        token_text[length] = '\0';
        token_value = convert_number(token_text);
        token_length = 0;                                 /* a number is not a string */
        token = T_NUMBER;
        return;
    }
    if (*position == '\'') {                              /* 'A' is a number, 'ABC' a string */
        position++;
        token_length = 0;
        for (;;) {
            if (*position == '\0' || *position == '\n') {
                fail("string not closed");
            }
            if (*position == '\'') {
                if (position[1] == '\'') {                /* '' is a quote inside the string */
                    position++;
                } else {
                    break;
                }
            }
            if (token_length >= 255) {
                fail("string too long (255 characters at most)");
            }
            token_string[token_length++] = (unsigned char)*position++;
        }
        position++;                                       /* the closing quote */
        if (token_length == 0) {
            fail("empty string");
        }
        if (token_length == 1) {
            token_value = token_string[0];
            token = T_NUMBER;
        } else {
            token = T_STRING;
        }
        return;
    }
    switch (*position++) {
    case '+': token = T_PLUS;   break;
    case '-': token = T_MINUS;  break;
    case '*': token = T_STAR;   break;
    case '/': token = T_SLASH;  break;
    case '=': token = T_EQ;     break;
    case '(': token = T_LPAREN; break;
    case ')': token = T_RPAREN; break;
    case ',': token = T_COMMA;  break;
    case ';': token = T_SEMI;   break;
    case ':': token = T_COLON;  break;
    case '.': token = T_DOT;    break;
    case '<':
        if (*position == '>')      { position++; token = T_NE; }
        else if (*position == '=') { position++; token = T_LE; }
        else                       { token = T_LT; }
        break;
    case '>':
        if (*position == '=')      { position++; token = T_GE; }
        else                       { token = T_GT; }
        break;
    default:
        fail("unexpected character '%c'", position[-1]);
    }
}

/* The type of the token after the current one, without moving. */
static token_type peek_token (void)
{
    const char *saved_position = position;
    int         saved_line     = line;
    token_type  saved_token    = token;
    char        saved_text[MAX_NAME];
    int         saved_value    = token_value;
    int         saved_tline    = token_line;
    int         saved_depth    = macro_depth;
    const char *saved_return[MAX_MACRO_DEPTH];
    token_type  result;

    memcpy(saved_return, macro_return, sizeof saved_return);
    strcpy(saved_text, token_text);
    next_token();
    result = token;
    macro_depth = saved_depth;
    memcpy(macro_return, saved_return, sizeof macro_return);
    position = saved_position;
    line = saved_line;
    token = saved_token;
    strcpy(token_text, saved_text);
    token_value = saved_value;
    token_line = saved_tline;
    return result;
}

static void expect (token_type wanted, const char *what)
{
    if (token != wanted) {
        fail("%s expected", what);
    }
    next_token();
}

/* ---- symbols ----------------------------------------------------------- */

typedef enum { SYM_VAR, SYM_PROC } symbol_kind;

typedef struct {
    char        name[MAX_NAME];
    symbol_kind kind;
    int         owner;               /* 0 = global, else the number of the procedure */
    char        asm_name[16];
    int         has_address;         /* AT (address) */
    int         address;
    int         initial;             /* INITIAL (value) */
    int         size;                /* 0 for a simple variable, else the number of bytes of the array */
    unsigned char *data;                 /* DATA (...) : the initial bytes of an array */
    int         data_count;
    int         declared;            /* a parameter is declared when its DECLARE is seen */
    int         type16;              /* 1 : ADDRESS (16 bits), 0 : BYTE */
    int         result16;            /* a procedure : its result is an ADDRESS */
    int         based_on;            /* BASED : 1 + the symbol of the ADDRESS pointer, 0 if not based */
    /* a procedure */
    int         number;
    int         param_count;
    int         params[MAX_PARAMS];  /* symbol indexes */
    int         has_result;
} symbol;

static symbol symbols[MAX_SYMBOLS];
static int    symbol_count = 0;
static int    global_count = 0;      /* for the names g1, g2 ... */
static int    proc_count   = 0;      /* the procedures are numbered from 1 */

/* The procedure being compiled : 0 is the main program. */
static int    current_proc = 0;
static int    current_proc_symbol = -1;
static int    local_count = 0;       /* variables of the current procedure */

static int find_symbol (const char *name)
{
    int i;

    for (i = symbol_count - 1; i >= 0; i--) {              /* the locals first */
        if (symbols[i].owner == current_proc && current_proc != 0 &&
            strcmp(symbols[i].name, name) == 0) {
            return i;
        }
    }
    for (i = 0; i < symbol_count; i++) {
        if (symbols[i].owner == 0 && strcmp(symbols[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static int new_symbol (const char *name, symbol_kind kind)
{
    symbol *sym;
    int     i;

    for (i = 0; i < symbol_count; i++) {
        if (symbols[i].owner == (kind == SYM_PROC ? 0 : current_proc) &&
            strcmp(symbols[i].name, name) == 0) {
            fail("%s is already declared", name);
        }
    }
    if (symbol_count >= MAX_SYMBOLS) {
        fail("too many names");
    }
    sym = &symbols[symbol_count];
    memset(sym, 0, sizeof *sym);
    strcpy(sym->name, name);
    sym->kind  = kind;
    sym->owner = (kind == SYM_PROC) ? 0 : current_proc;
    sym->declared = 1;
    return symbol_count++;
}

static int new_variable (const char *name)
{
    int index = new_symbol(name, SYM_VAR);

    if (current_proc == 0) {
        sprintf(symbols[index].asm_name, "g%d", ++global_count);
    } else {
        sprintf(symbols[index].asm_name, "p%dv%d", current_proc, local_count++);
    }
    return index;
}

/* ---- the output ---------------------------------------------------------- */

static char  main_text[OUTPUT_SIZE], proc_text[OUTPUT_SIZE];
static int   main_length = 0, proc_length = 0;
static int   in_procedure = 0;
static int   label_count = 0;
static long  words_of[MAX_PROCS];        /* code words of the main program and of each procedure */
static int   temp_top[MAX_PROCS], temp_max[MAX_PROCS];
static int   proc_start[MAX_PROCS], proc_end[MAX_PROCS];   /* the text of each procedure in proc_text */
static char  calls[MAX_PROCS][MAX_PROCS];                  /* calls[a][b] : the procedure a calls b (0 is the main program) */
static int   proc_needs[MAX_PROCS];                        /* run time pieces used by each procedure : NEED_* bits */
#define NEED_POINTER 1
#define NEED_RH      2
#define NEED_MUL     4
#define NEED_DIV     8

static void put (const char *format, ...)
{
    char    *buffer = in_procedure ? proc_text : main_text;
    int     *length = in_procedure ? &proc_length : &main_length;
    va_list  arguments;
    int      written;

    va_start(arguments, format);
    written = vsnprintf(buffer + *length, (size_t)(OUTPUT_SIZE - *length), format, arguments);
    va_end(arguments);
    if (written < 0 || *length + written >= OUTPUT_SIZE) {
        fail("the program is too large");
    }
    *length += written;
}

/* The last instruction written, to drop a  lda x  that follows  sta x  (the accumulator
 * already holds x).  Not for the cells at a fixed address (AT) : they are registers of
 * a device, and what is read is not what was written. */
static char previous_store[64] = "";

static int is_device_cell (const char *name)
{
    int i;

    for (i = 0; i < symbol_count; i++) {
        if (symbols[i].kind == SYM_VAR && symbols[i].has_address &&
            strncmp(name, symbols[i].asm_name, strlen(symbols[i].asm_name)) == 0) {
            return 1;
        }
    }
    return 0;
}

/* One instruction, or a macro of the given number of words. */
static void code (int words, const char *format, ...)
{
    char    text[128];
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    if (strncmp(text, "lda ", 4) == 0 && previous_store[0] != '\0' &&
        strcmp(text + 4, previous_store) == 0) {
        return;                                              /* sta x ; lda x : the accumulator has it */
    }
    previous_store[0] = '\0';
    if (strncmp(text, "sta ", 4) == 0 && strlen(text + 4) < sizeof previous_store &&
        strncmp(text + 4, "i ", 2) != 0 && !is_device_cell(text + 4)) {
        strcpy(previous_store, text + 4);
    }
    put("        %s\n", text);
    words_of[current_proc] += words;
}

static void label (int number)
{
    previous_store[0] = '\0';
    put("l%d,\n", number);
}

static int new_label (void)
{
    return ++label_count;
}

/* ---- expressions as a tree --------------------------------------------- */

typedef enum { N_NUMBER, N_VARIABLE, N_INDEX, N_NEGATE, N_NOT, N_SHIFT, N_CALL, N_BINARY, N_COMPARE,
               N_LOW, N_HIGH, N_DOUBLE, N_ADDR } node_type;

typedef struct node {
    node_type    type;
    token_type   op;                     /* the operator, for N_BINARY and N_COMPARE ; K_SHR / K_SHL */
    int          value;                  /* a number, or the shift count */
    int          is16;                   /* the value is an ADDRESS (16 bits), else a BYTE */
    int          symbol;                 /* a variable, an array or a procedure */
    struct node *left, *right;           /* the operands, or the only operand in left */
    struct node *args[MAX_PARAMS];
    int          arg_count;
} node;

static node nodes[MAX_NODES];
static int  node_count = 0;

static node *new_node (node_type type)
{
    node *n;

    if (node_count >= MAX_NODES) {
        fail("expression too large");
    }
    n = &nodes[node_count++];
    memset(n, 0, sizeof *n);
    n->type = type;
    return n;
}

/* A constant is a BYTE up to 255, and an ADDRESS above.  A constant expression
 * is computed on 8 bits (it wraps as a BYTE does) unless one of its constants
 * is above 255 : then it is computed on 16 bits. */
static node *number_node_wide (int value, int wide)
{
    node *n = new_node(N_NUMBER);

    n->value = value & (wide ? 0xFFFF : 0xFF);
    n->is16  = n->value > 255;
    return n;
}


/* k when value is 2 to the power k (k from 1 to 15), else -1 */
static int power_of_two (int value)
{
    int k;

    for (k = 1; k < 16; k++) {
        if (value == (1 << k)) {
            return k;
        }
    }
    return -1;
}

static node *binary_node (token_type op, node *left, node *right)
{
    node *n;
    int   wide = left->is16 || right->is16;

    if (left->type == N_NUMBER && right->type == N_NUMBER) {       /* constant folding */
        switch (op) {
        case T_PLUS:  return number_node_wide(left->value + right->value, wide);
        case T_MINUS: return number_node_wide(left->value - right->value, wide);
        case K_AND:   return number_node_wide(left->value & right->value, wide);
        case K_OR:    return number_node_wide(left->value | right->value, wide);
        case K_XOR:   return number_node_wide(left->value ^ right->value, wide);
        case T_STAR:  return number_node_wide(left->value * right->value, wide);
        case T_SLASH:
        case K_MOD:
            if (right->value == 0) {
                fail("division by zero");
            }
            return number_node_wide(op == T_SLASH ? left->value / right->value
                                                  : left->value % right->value, wide);
        default:      break;
        }
    }
    if (op == T_STAR || op == T_SLASH || op == K_MOD) {      /* a power of two : no library call */
        node *constant = (right->type == N_NUMBER) ? right : (op == T_STAR && left->type == N_NUMBER) ? left : NULL;
        node *other    = (constant == right) ? left : right;
        int   k        = constant ? power_of_two(constant->value) : -1;

        if (k > 0 && (wide ? k <= 15 : k <= 7)) {
            if (op == K_MOD) {
                node *mask = number_node_wide(constant->value - 1, wide);

                return binary_node(K_AND, other, mask);
            }
            n = new_node(N_SHIFT);
            n->op    = (op == T_STAR) ? K_SHL : K_SHR;
            n->left  = other;
            n->value = k;
            n->is16  = wide;
            return n;
        }
    }
    n = new_node(N_BINARY);
    n->op = op;
    n->left = left;
    n->right = right;
    n->is16 = wide;
    return n;
}

static node *parse_or (void);

static node *parse_primary (void)
{
    node *n;

    if (token == T_NUMBER) {
        n = new_node(N_NUMBER);
        n->value = token_value;                /* above 255 : an ADDRESS constant */
        n->is16  = token_value > 255;
        next_token();
        return n;
    }
    if (token == T_LPAREN) {
        next_token();
        n = parse_or();
        expect(T_RPAREN, "')'");
        return n;
    }
    if (token == K_SHR || token == K_SHL) {
        n = new_node(N_SHIFT);
        n->op = token;
        next_token();
        expect(T_LPAREN, "'('");
        n->left = parse_or();
        n->is16 = n->left->is16;
        expect(T_COMMA, "','");
        if (token != T_NUMBER || token_value > (n->is16 ? 16 : 8)) {
            fail("the shift count must be a constant from 0 to %d", n->is16 ? 16 : 8);
        }
        n->value = token_value;
        next_token();
        expect(T_RPAREN, "')'");
        return n;
    }
    if (token == K_LOW || token == K_HIGH || token == K_DOUBLE) {   /* LOW (x)  HIGH (x)  DOUBLE (x) */
        n = new_node(token == K_LOW ? N_LOW : token == K_HIGH ? N_HIGH : N_DOUBLE);
        next_token();
        expect(T_LPAREN, "'('");
        n->left = parse_or();
        expect(T_RPAREN, "')'");
        n->is16 = (n->type == N_DOUBLE);
        return n;
    }
    if (token == T_DOT) {                                  /* .name  .name (k)  .procedure : an ADDRESS */
        int index;

        next_token();
        if (token != T_NAME) {
            fail("a name is expected after '.'");
        }
        index = find_symbol(token_text);
        if (index < 0) {
            fail("%s is not declared", token_text);
        }
        if (symbols[index].based_on > 0) {
            fail("%s is BASED : its address is the value of its pointer", symbols[index].name);
        }
        next_token();
        if (symbols[index].kind == SYM_PROC) {
            calls[current_proc][symbols[index].number] = 1;   /* its address is taken : keep the procedure */
        }
        n = new_node(N_ADDR);
        n->symbol = index;
        n->is16 = 1;
        if (symbols[index].kind == SYM_VAR && symbols[index].size > 0 && token == T_LPAREN) {
            next_token();                                  /* .array (k) : the address of an element */
            if (token != T_NUMBER || token_value >= symbols[index].size) {
                fail("a constant inside %s (0 to %d) is expected", symbols[index].name, symbols[index].size - 1);
            }
            n->value = token_value * (symbols[index].type16 ? 2 : 1);   /* an ADDRESS is two bytes */
            next_token();
            expect(T_RPAREN, "')'");
        }
        return n;
    }
    if (token == K_LENGTH) {                               /* LENGTH (array) : a constant */
        int index;

        next_token();
        expect(T_LPAREN, "'('");
        if (token != T_NAME) {
            fail("the name of an array is expected");
        }
        index = find_symbol(token_text);
        if (index < 0 || symbols[index].kind != SYM_VAR || symbols[index].size == 0) {
            fail("%s is not an array", token_text);
        }
        next_token();
        expect(T_RPAREN, "')'");
        return number_node_wide(symbols[index].size, 1);
    }
    if (token == T_STRING) {
        fail("a string can only be used in DATA ( ... )");
    }
    if (token == T_NAME) {
        int index = find_symbol(token_text);

        if (index < 0) {
            fail("%s is not declared", token_text);
        }
        next_token();
        if (symbols[index].kind == SYM_VAR) {
            if (symbols[index].size > 0) {                 /* an element : name (index) */
                n = new_node(N_INDEX);
                n->symbol = index;
                n->is16 = symbols[index].type16;           /* an array of ADDRESS */
                expect(T_LPAREN, "'(' : an array needs an index");
                n->left = parse_or();
                expect(T_RPAREN, "')'");
                if (n->left->type == N_NUMBER && n->left->value >= symbols[index].size) {
                    fail("the index %d is outside %s (0 to %d)", n->left->value,
                         symbols[index].name, symbols[index].size - 1);
                }
                return n;
            }
            if (symbols[index].based_on > 0) {             /* a based scalar : element 0 of the pointer */
                n = new_node(N_INDEX);
                n->symbol = index;
                n->is16 = symbols[index].type16;           /* a based ADDRESS */
                n->left = number_node_wide(0, 0);
                return n;
            }
            n = new_node(N_VARIABLE);
            n->symbol = index;
            n->is16 = symbols[index].type16;
            return n;
        }
        n = new_node(N_CALL);
        n->symbol = index;
        n->is16 = symbols[index].result16;
        if (!symbols[index].has_result) {
            fail("%s has no result, it cannot be used in an expression", symbols[index].name);
        }
        if (token == T_LPAREN) {
            next_token();
            if (token != T_RPAREN) {
                for (;;) {
                    if (n->arg_count >= MAX_PARAMS) {
                        fail("too many arguments");
                    }
                    n->args[n->arg_count++] = parse_or();
                    if (token != T_COMMA) {
                        break;
                    }
                    next_token();
                }
            }
            expect(T_RPAREN, "')'");
        }
        if (n->arg_count != symbols[index].param_count) {
            fail("%s takes %d argument(s)", symbols[index].name, symbols[index].param_count);
        }
        return n;
    }
    fail("an expression is expected");
    return NULL;
}

static node *parse_unary (void)
{
    node *n;

    if (token == T_MINUS) {
        next_token();
        n = parse_unary();
        if (n->type == N_NUMBER) {
            return number_node_wide(-n->value, n->is16);
        }
        {
            node *negate = new_node(N_NEGATE);

            negate->left = n;
            negate->is16 = n->is16;
            return negate;
        }
    }
    if (token == T_PLUS) {
        next_token();
    }
    return parse_primary();
}

/* * / MOD bind tighter than + - */
static node *parse_term (void)
{
    node *left = parse_unary();

    while (token == T_STAR || token == T_SLASH || token == K_MOD) {
        token_type op = token;

        next_token();
        left = binary_node(op, left, parse_unary());
    }
    return left;
}

static node *parse_additive (void)
{
    node *left = parse_term();

    while (token == T_PLUS || token == T_MINUS) {
        token_type op = token;

        next_token();
        left = binary_node(op, left, parse_term());
    }
    return left;
}

static node *parse_relation (void)
{
    node *left = parse_additive();

    if (token == T_EQ || token == T_NE || token == T_LT || token == T_GT ||
        token == T_LE || token == T_GE) {
        node *compare = new_node(N_COMPARE);

        compare->op = token;
        next_token();
        compare->left = left;
        compare->right = parse_additive();
        return compare;
    }
    return left;
}

static node *parse_not (void)
{
    if (token == K_NOT) {
        node *n = new_node(N_NOT);

        next_token();
        n->left = parse_not();
        n->is16 = n->left->is16;
        if (n->left->type == N_NUMBER) {
            return number_node_wide(~n->left->value, n->left->is16);
        }
        return n;
    }
    return parse_relation();
}

static node *parse_and (void)
{
    node *left = parse_not();

    while (token == K_AND) {
        next_token();
        left = binary_node(K_AND, left, parse_not());
    }
    return left;
}

static node *parse_or (void)
{
    node *left = parse_and();

    while (token == K_OR || token == K_XOR) {
        token_type op = token;

        next_token();
        left = binary_node(op, left, parse_and());
    }
    return left;
}

/* A new expression : the nodes of the previous one are not needed any more. */
static node *parse_expression (void)
{
    node_count = 0;
    return parse_or();
}

/* ---- code for expressions ---------------------------------------------- */

static void gen_expression (const node *n);

/* a 16-bit operand : the text of its two bytes (see the section on ADDRESS) */
typedef struct {
    char lo[48], hi[48];                 /* the text of the two bytes */
    int  is_const;                       /* a constant : lo and hi are literals */
    int  value;                          /* its value, when is_const */
} operand16;

static void gen16 (const node *n, const operand16 *dst);
static void gen_word_element (int symbol, const node *index, const operand16 *value, int store);
static void gen_compare16_jump (const node *n, int target, int jump_if_true);
static void gen_muldiv (const node *n, const operand16 *dst);
static void new_pair (operand16 *p);
static void fixed_pair (operand16 *p, const char *name);

static void temp_name (char *text, int number)
{
    sprintf(text, "p%dt%d", current_proc, number);
}

static int allocate_temp (void)
{
    int number = temp_top[current_proc]++;

    if (temp_top[current_proc] > temp_max[current_proc]) {
        temp_max[current_proc] = temp_top[current_proc];
    }
    return number;
}

/* BASED variables are reached through the ADDRESS pointer they are based on :
 * a scalar is element 0, an array is indexed from the pointer. */
static int is_based (int symbol_index)
{
    return symbols[symbol_index].based_on > 0;
}

static const char *base_name (int symbol_index)
{
    return symbols[symbols[symbol_index].based_on - 1].asm_name;
}

static int is_simple (const node *n)
{
    return n->type == N_NUMBER || n->type == N_VARIABLE;
}

static void check_byte (int value)
{
    if (value < 0 || value > 255) {
        fail("the constant %d does not fit in a BYTE", value);
    }
}

/* The text that names a number or a variable as the operand of an instruction. */
static void simple_operand (char *text, const node *n)
{
    if (n->type == N_NUMBER) {
        check_byte(n->value);
        sprintf(text, "(0%02X)", n->value & 0xFF);
    } else {
        strcpy(text, symbols[n->symbol].asm_name);
    }
}

/* An operand in memory : a number or a variable as it is, any other
 * expression is computed and kept in a temporary. */
static void memory_operand (char *text, const node *n)
{
    if (is_simple(n)) {
        simple_operand(text, n);
    } else {
        int number = allocate_temp();

        gen_expression(n);
        temp_name(text, number);
        code(1, "sta %s", text);
    }
}

static int contains_call_to (const node *n, int proc_symbol)
{
    int i;

    if (n == NULL) {
        return 0;
    }
    if (n->type == N_CALL) {
        if (n->symbol == proc_symbol) {
            return 1;
        }
        for (i = 0; i < n->arg_count; i++) {
            if (contains_call_to(n->args[i], proc_symbol)) {
                return 1;
            }
        }
    }
    return contains_call_to(n->left, proc_symbol) || contains_call_to(n->right, proc_symbol);
}

static void gen_call (const node *n)
{
    const symbol *proc = &symbols[n->symbol];
    int i;

    if (n->symbol == current_proc_symbol) {
        fail("%s calls itself : the variables are static, recursion is not possible", proc->name);
    }
    for (i = 0; i < n->arg_count; i++) {
        if (contains_call_to(n->args[i], n->symbol)) {
            fail("%s is used inside its own arguments, its variables are static", proc->name);
        }
        if (symbols[proc->params[i]].type16) {               /* an ADDRESS parameter : two bytes */
            operand16 cell;

            fixed_pair(&cell, symbols[proc->params[i]].asm_name);
            gen16(n->args[i], &cell);
        } else {
            gen_expression(n->args[i]);
            code(1, "sta %s", symbols[proc->params[i]].asm_name);
        }
    }
    calls[current_proc][proc->number] = 1;
    code(1, "jsr %s", proc->asm_name);
}

/* acc = left - right, and the carry is set when left >= right (no borrow) */
static void gen_subtract (const node *left, const node *right)
{
    char text[32];

    if (right->type == N_NUMBER) {
        check_byte(right->value);
        gen_expression(left);
        code(1, "sec");
        code(1, "adc (0%02X)", (~right->value) & 0xFF);
        return;
    }
    {
        int mark = temp_top[current_proc];
        int number = allocate_temp();

        gen_expression(right);
        code(1, "cma");
        temp_name(text, number);
        code(1, "sta %s", text);
        gen_expression(left);
        code(1, "sec");
        code(1, "adc %s", text);
        temp_top[current_proc] = mark;
    }
}

/* Put in the accumulator "first" and give the text of the second operand, the
 * first one being the one that is computed (for the operations that commute). */
static void gen_commutative (const node *left, const node *right, char *operand)
{
    if (is_simple(right)) {
        gen_expression(left);
        simple_operand(operand, right);
    } else if (is_simple(left)) {
        gen_expression(right);
        simple_operand(operand, left);
    } else {
        memory_operand(operand, right);
        gen_expression(left);
    }
}

static void gen_and (const node *left, const node *right)
{
    char text[32];

    if (left->type == N_NUMBER) {            /* a constant is always on the right */
        const node *swap = left;

        left = right;
        right = swap;
    }
    if (right->type == N_NUMBER) {
        check_byte(right->value);
        gen_expression(left);
        code(1, "cma");
        code(1, "nor (0%02X)", (~right->value) & 0xFF);
    } else {
        int mark = temp_top[current_proc];
        int number = allocate_temp();

        gen_expression(right);
        code(1, "cma");
        temp_name(text, number);
        code(1, "sta %s", text);
        gen_expression(left);
        code(1, "cma");
        code(1, "nor %s", text);
        temp_top[current_proc] = mark;
    }
}

static void gen_xor (const node *left, const node *right)
{
    char a[32], b[32], work[32];
    int  mark = temp_top[current_proc];

    memory_operand(b, right);
    memory_operand(a, left);
    temp_name(work, allocate_temp());
    code(1, "lda %s", a);                    /* work = a AND b */
    code(1, "cma");
    code(1, "sta %s", work);
    code(1, "lda %s", b);
    code(1, "cma");
    code(1, "nor %s", work);
    code(1, "sta %s", work);
    code(1, "lda %s", a);                    /* NOR(a, b) NOR work = a XOR b */
    code(1, "nor %s", b);
    code(1, "nor %s", work);
    temp_top[current_proc] = mark;
}

static void gen_binary (const node *n)
{
    char operand[32];
    int  mark = temp_top[current_proc];

    switch (n->op) {
    case T_PLUS:
        gen_commutative(n->left, n->right, operand);
        code(2, "add %s", operand);
        break;
    case T_MINUS:
        if (n->right->type == N_NUMBER) {
            check_byte(n->right->value);
            gen_expression(n->left);
            code(2, "add (0%02X)", (-n->right->value) & 0xFF);
        } else {
            gen_subtract(n->left, n->right);
        }
        break;
    case K_AND:
        gen_and(n->left, n->right);
        break;
    case K_OR:
        gen_commutative(n->left, n->right, operand);
        code(1, "nor %s", operand);
        code(1, "cma");
        break;
    case T_STAR:
    case T_SLASH:
    case K_MOD: {                            /* BYTE operands : the result is a BYTE */
        operand16 result;

        new_pair(&result);
        gen_muldiv(n, &result);
        code(1, "lda %s", result.lo);
        break;
    }
    default:
        gen_xor(n->left, n->right);
        break;
    }
    temp_top[current_proc] = mark;
}

/* ---- conditions -------------------------------------------------------- */

/* Branch to the label when the zero test of the accumulator is as asked. */
static void branch_on_zero (int zero, int target)
{
    code(2, "%s l%d", zero ? "beq" : "bne", target);
}

static void branch_on_carry (int carry, int target)
{
    code(2, "%s l%d", carry ? "bcs" : "bcc", target);
}

/* Jump to the label when the comparison is true (jump_if_true = 1) or false. */
static void gen_compare_jump (const node *n, int target, int jump_if_true)
{
    const node *left = n->left, *right = n->right;
    int mark = temp_top[current_proc];

    if (left->is16 || right->is16) {
        gen_compare16_jump(n, target, jump_if_true);
        return;
    }

    if (n->op == T_EQ || n->op == T_NE) {
        int equal_jumps = (n->op == T_EQ) == (jump_if_true != 0);   /* jump when acc is zero ? */

        if (right->type == N_NUMBER && right->value == 0) {
            gen_expression(left);
        } else if (left->type == N_NUMBER && left->value == 0) {
            gen_expression(right);
        } else {
            gen_subtract(left, right);
        }
        branch_on_zero(equal_jumps, target);
    } else {
        int   swap = (n->op == T_GT || n->op == T_LE);         /* a > b is b < a */
        int   true_when_carry = (n->op == T_GE || n->op == T_LE);

        if (swap) {
            gen_subtract(right, left);
        } else {
            gen_subtract(left, right);
        }
        branch_on_carry(jump_if_true ? true_when_carry : !true_when_carry, target);
    }
    temp_top[current_proc] = mark;
}

static void gen_condition (const node *n, int target, int jump_if_true)
{
    if (n->type == N_NUMBER) {               /* a constant condition : DO WHILE 1 needs no test */
        if (((n->value & 1) != 0) == (jump_if_true != 0)) {
            code(1, "jmp l%d", target);
        }
        return;
    }
    if (n->type == N_COMPARE) {
        gen_compare_jump(n, target, jump_if_true);
        return;
    }
    gen_expression(n);                       /* true when bit 0 is 1, as in PL/M-80 */
    code(1, "clc");
    code(1, "rar");
    branch_on_carry(jump_if_true, target);
}

/* ---- arrays ---------------------------------------------------------------
 * An element is reached through one pointer cell "ap" (two bytes, the high
 * byte first, as lda i / sta i want it) :
 *     ap = address of the array + index        (16 bits)
 * then  lda i ap  or  sta i ap.  A constant index needs no pointer : the
 * assembler computes the address (name+3).  The accumulator holds the index
 * when gen_pointer is called, and the pointer is used at once, so an index
 * that itself reads an array is no problem. */

static int uses_pointer = 0;

static void gen_pointer (int array_symbol)
{
    const char *name = symbols[array_symbol].asm_name;

    uses_pointer = 1;
    if (is_based(array_symbol)) {            /* ap = pointer + index : the pointer is low byte first */
        code(1, "clc");
        code(1, "adc %s", base_name(array_symbol));
        code(1, "sta ap+1");
        code(1, "lda %s+1", base_name(array_symbol));
        code(1, "adc (0)");
        code(1, "sta ap");
        return;
    }
    code(1, "clc");
    code(1, "adc (%s&0FF)", name);           /* the low byte, and a carry */
    code(1, "sta ap+1");
    code(1, "lda (%s%%100)", name);          /* the high byte : lda does not change the carry */
    code(1, "adc (0)");
    code(1, "sta ap");
}

/* ---- 16-bit values (ADDRESS) ----------------------------------------------
 * An ADDRESS is two bytes in memory, the low one first : "name" and "name+1".
 * A 16-bit operand is described by the text of its two bytes.  The result of an
 * expression is stored in such a pair of cells (gen16), so there is no 16-bit
 * accumulator : the carry runs from the low byte to the high byte through
 * ADD / ADC (a sum) and through SUB / SBC (a difference), see ops.inc.
 *
 * A BYTE used where an ADDRESS is wanted is zero extended.  An ADDRESS used
 * where a BYTE is wanted loses its high byte, as in PL/M-80. */


/* the pieces of run time needed by the program (see write_program) */
static int uses_rh = 0;                  /* high byte of an ADDRESS function result */
static int uses_mul = 0, uses_div = 0;

static void new_pair (operand16 *p)
{
    temp_name(p->lo, allocate_temp());
    temp_name(p->hi, allocate_temp());
    p->is_const = 0;
    p->value = 0;
}

static void fixed_pair (operand16 *p, const char *name)
{
    strcpy(p->lo, name);
    sprintf(p->hi, "%s+1", name);
    p->is_const = 0;
    p->value = 0;
}

/* a number, a variable, or DOUBLE of one of them : no code is needed to name it */
static int is_simple16 (const node *n)
{
    return n->type == N_NUMBER || n->type == N_VARIABLE || n->type == N_ADDR ||
           (n->type == N_DOUBLE && is_simple16(n->left));
}

static void make_operand16 (operand16 *o, const node *n)
{
    if (n->type == N_DOUBLE) {
        make_operand16(o, n->left);
        return;
    }
    o->is_const = (n->type == N_NUMBER);
    o->value = 0;
    if (n->type == N_ADDR) {                                 /* the address of a variable, an array element, a procedure */
        char where[40];

        strcpy(where, symbols[n->symbol].asm_name);
        if (symbols[n->symbol].kind == SYM_PROC) {
            strcat(where, "+2");                             /* after the return address cell */
        }
        if (n->value > 0) {
            sprintf(where + strlen(where), "+0%X", n->value);
        }
        sprintf(o->lo, "(%s&0FF)", where);
        sprintf(o->hi, "(%s%%100)", where);
        return;
    }
    if (n->type == N_NUMBER) {
        o->value = n->value & 0xFFFF;
        sprintf(o->lo, "(0%02X)", o->value & 0xFF);
        sprintf(o->hi, "(0%02X)", o->value >> 8);
    } else if (symbols[n->symbol].type16) {
        fixed_pair(o, symbols[n->symbol].asm_name);
    } else {
        strcpy(o->lo, symbols[n->symbol].asm_name);
        strcpy(o->hi, "(0)");
    }
}

static void copy_pair (const operand16 *to, const operand16 *from)
{
    if (strcmp(to->lo, from->lo) == 0) {
        return;                          /* the same cells */
    }
    code(1, "lda %s", from->lo);
    code(1, "sta %s", to->lo);
    code(1, "lda %s", from->hi);
    code(1, "sta %s", to->hi);
}


/* The operand as it is when it is simple, else computed into a pair of temporaries. */
static void get16 (const node *n, operand16 *o)
{
    if (is_simple16(n)) {
        make_operand16(o, n);
    } else {
        new_pair(o);
        gen16(n, o);
    }
}

/* ADDRESS add or subtract : dst = dst +- r */
static void gen_sum16 (int subtract, const operand16 *dst, const operand16 *r)
{
    code(1, "lda %s", dst->lo);
    code(subtract ? 4 : 2, "%s %s", subtract ? "sub" : "add", r->lo);
    code(1, "sta %s", dst->lo);
    code(1, "lda %s", dst->hi);
    code(subtract ? 3 : 1, "%s %s", subtract ? "sbc" : "adc", r->hi);
    code(1, "sta %s", dst->hi);
}

/* AND, OR, XOR of one byte : d = d op r */
static void gen_logic_byte (token_type op, const char *d, const char *r, int r_is_const, int r_value)
{
    int  mark = temp_top[current_proc];
    char work[32];

    if (op == K_AND) {
        if (r_is_const && r_value == 0xFF) {
            return;                                          /* nothing to do */
        }
        if (r_is_const && r_value == 0) {
            code(1, "cla");
            code(1, "sta %s", d);
            return;
        }
        if (r_is_const) {
            code(1, "lda %s", d);
            code(1, "cma");
            code(1, "nor (0%02X)", (~r_value) & 0xFF);
        } else {
            temp_name(work, allocate_temp());
            code(1, "lda %s", r);
            code(1, "cma");
            code(1, "sta %s", work);
            code(1, "lda %s", d);
            code(1, "cma");
            code(1, "nor %s", work);
        }
        code(1, "sta %s", d);
    } else if (op == K_OR) {
        if (r_is_const && r_value == 0) {
            return;
        }
        if (r_is_const && r_value == 0xFF) {
            code(1, "lda (0FF)");
        } else {
            code(1, "lda %s", d);
            code(1, "nor %s", r);
            code(1, "cma");
        }
        code(1, "sta %s", d);
    } else {                                                 /* XOR, as gen_xor does */
        if (r_is_const && r_value == 0) {
            return;
        }
        temp_name(work, allocate_temp());
        code(1, "lda %s", d);
        code(1, "cma");
        code(1, "sta %s", work);
        code(1, "lda %s", r);
        code(1, "cma");
        code(1, "nor %s", work);
        code(1, "sta %s", work);
        code(1, "lda %s", d);
        code(1, "nor %s", r);
        code(1, "nor %s", work);
        code(1, "sta %s", d);
    }
    temp_top[current_proc] = mark;
}

static void gen_shift16 (token_type op, int count, const operand16 *dst)
{
    while (count >= 8) {                                     /* a whole byte at once */
        if (op == K_SHR) {
            code(1, "lda %s", dst->hi);
            code(1, "sta %s", dst->lo);
            code(1, "cla");
            code(1, "sta %s", dst->hi);
        } else {
            code(1, "lda %s", dst->lo);
            code(1, "sta %s", dst->hi);
            code(1, "cla");
            code(1, "sta %s", dst->lo);
        }
        count -= 8;
    }
    while (count-- > 0) {
        if (op == K_SHR) {                                   /* the bit goes from the high byte to the low one */
            code(1, "lda %s", dst->hi);
            code(1, "clc");
            code(1, "rar");
            code(1, "sta %s", dst->hi);
            code(1, "lda %s", dst->lo);
            code(1, "rar");
            code(1, "sta %s", dst->lo);
        } else {
            code(1, "lda %s", dst->lo);
            code(1, "clc");
            code(1, "ral");
            code(1, "sta %s", dst->lo);
            code(1, "lda %s", dst->hi);
            code(1, "ral");
            code(1, "sta %s", dst->hi);
        }
    }
}

/* dst = left * right, left / right or left MOD right, by the run time routines.
 * The arguments go in rta (the left one) and rtb ; mul16 leaves the product in
 * rta, div16 the quotient in rta and the remainder in rtc. */
static void gen_muldiv (const node *n, const operand16 *dst)
{
    operand16 a, b, result;
    int       mark = temp_top[current_proc];

    fixed_pair(&a, "rta");
    fixed_pair(&b, "rtb");
    if (is_simple16(n->right)) {
        make_operand16(&b, n->right);
    } else {
        new_pair(&b);
        gen16(n->right, &b);                                 /* first : it may use the run time itself */
    }
    gen16(n->left, &a);
    {
        operand16 rb;

        fixed_pair(&rb, "rtb");
        copy_pair(&rb, &b);
    }
    if (n->op == T_STAR) {
        uses_mul = 1;
        code(1, "jsr mul16");
        fixed_pair(&result, "rta");
    } else {
        uses_div = 1;
        code(1, "jsr div16");
        fixed_pair(&result, n->op == T_SLASH ? "rta" : "rtc");
    }
    copy_pair(dst, &result);
    temp_top[current_proc] = mark;
}

static void gen16_binary (const node *n, const operand16 *dst)
{
    operand16  r;
    token_type op = n->op;
    int        commutes = (op == T_PLUS || op == K_AND || op == K_OR || op == K_XOR);

    if (op == T_STAR || op == T_SLASH || op == K_MOD) {
        gen_muldiv(n, dst);
        return;
    }
    if (is_simple16(n->right)) {
        gen16(n->left, dst);
        make_operand16(&r, n->right);
    } else if (commutes && is_simple16(n->left)) {
        gen16(n->right, dst);
        make_operand16(&r, n->left);
    } else {
        new_pair(&r);
        gen16(n->right, &r);
        gen16(n->left, dst);
    }
    if (op == T_PLUS || op == T_MINUS) {
        gen_sum16(op == T_MINUS, dst, &r);
    } else {
        gen_logic_byte(op, dst->lo, r.lo, r.is_const, r.value & 0xFF);
        gen_logic_byte(op, dst->hi, r.hi, r.is_const, r.value >> 8);
    }
}

/* dst = the value of the expression, on 16 bits */
static void gen16 (const node *n, const operand16 *dst)
{
    int       mark = temp_top[current_proc];
    operand16 r;

    if (!n->is16) {                                          /* a BYTE : zero extended */
        gen_expression(n);
        code(1, "sta %s", dst->lo);
        code(1, "cla");
        code(1, "sta %s", dst->hi);
        return;
    }
    switch (n->type) {
    case N_NUMBER:
        code(1, "lda (0%02X)", n->value & 0xFF);
        code(1, "sta %s", dst->lo);
        code(1, "lda (0%02X)", (n->value >> 8) & 0xFF);
        code(1, "sta %s", dst->hi);
        break;
    case N_ADDR:
    case N_VARIABLE:
        make_operand16(&r, n);
        copy_pair(dst, &r);
        break;
    case N_DOUBLE:
        gen16(n->left, dst);
        break;
    case N_INDEX:                                            /* an element of ADDRESS */
        gen_word_element(n->symbol, n->left, dst, 0);
        break;
    case N_CALL:
        gen_call(n);
        code(1, "sta %s", dst->lo);
        code(1, "lda rh");
        code(1, "sta %s", dst->hi);
        uses_rh = 1;
        break;
    case N_NEGATE:                                           /* -x = NOT x + 1 */
        gen16(n->left, dst);
        code(1, "lda %s", dst->lo);
        code(1, "neg");
        code(1, "sta %s", dst->lo);
        code(1, "lda %s", dst->hi);
        code(1, "cma");
        code(1, "adc (0)");
        code(1, "sta %s", dst->hi);
        break;
    case N_NOT:
        gen16(n->left, dst);
        code(1, "lda %s", dst->lo);
        code(1, "cma");
        code(1, "sta %s", dst->lo);
        code(1, "lda %s", dst->hi);
        code(1, "cma");
        code(1, "sta %s", dst->hi);
        break;
    case N_SHIFT:
        gen16(n->left, dst);
        gen_shift16(n->op, n->value, dst);
        break;
    case N_BINARY:
        gen16_binary(n, dst);
        break;
    default:
        fail("internal error : an expression cannot be an ADDRESS");
    }
    temp_top[current_proc] = mark;
}

/* The jump of a comparison when one of the two sides is an ADDRESS.
 * x < y is found from the carry of  NOT(x) + y  (a borrow chain on two bytes). */
static void gen_compare16_jump (const node *n, int target, int jump_if_true)
{
    operand16 l, r;
    int       mark = temp_top[current_proc];

    get16(n->right, &r);
    get16(n->left, &l);
    if (n->op == T_EQ || n->op == T_NE) {
        int equal_jumps = (n->op == T_EQ) == (jump_if_true != 0);

        if ((r.is_const && r.value == 0) || (l.is_const && l.value == 0)) {
            const operand16 *v = (r.is_const && r.value == 0) ? &l : &r;

            code(1, "lda %s", v->lo);                        /* low OR high is zero when both are */
            code(1, "nor %s", v->hi);
            code(1, "cma");
        } else {
            char work[32];

            temp_name(work, allocate_temp());
            code(1, "lda %s", l.lo);
            code(4, "sub %s", r.lo);
            code(1, "sta %s", work);
            code(1, "lda %s", l.hi);
            code(3, "sbc %s", r.hi);
            code(1, "nor %s", work);
            code(1, "cma");
        }
        branch_on_zero(equal_jumps, target);
    } else {
        int swap = (n->op == T_GT || n->op == T_LE);          /* a > b is b < a */
        int true_when_carry = (n->op == T_LT || n->op == T_GT);
        const operand16 *x = swap ? &r : &l, *y = swap ? &l : &r;

        code(1, "lda %s", x->lo);
        code(1, "cma");
        code(1, "clc");
        code(1, "adc %s", y->lo);
        code(1, "lda %s", x->hi);
        code(1, "cma");
        code(1, "adc %s", y->hi);                            /* carry set : x < y */
        branch_on_carry(jump_if_true ? true_when_carry : !true_when_carry, target);
    }
    temp_top[current_proc] = mark;
}

/* A based scalar, or element 0 : ap = the pointer itself (the pointer is low byte first, ap high first) */
static void gen_based_pointer0 (int based_symbol)
{
    uses_pointer = 1;
    code(1, "lda %s", base_name(based_symbol));
    code(1, "sta ap+1");
    code(1, "lda %s+1", base_name(based_symbol));
    code(1, "sta ap");
}

/* An array element reached by an ADDRESS index : ap = array + index (16 bits) */
static void gen_pointer16 (int array_symbol, const operand16 *index, int carry_in)
{
    const char *name = symbols[array_symbol].asm_name;

    uses_pointer = 1;
    if (is_based(array_symbol)) {
        code(1, "lda %s", index->lo);
        code(1, carry_in ? "sec" : "clc");
        code(1, "adc %s", base_name(array_symbol));
        code(1, "sta ap+1");
        code(1, "lda %s", index->hi);
        code(1, "adc %s+1", base_name(array_symbol));
        code(1, "sta ap");
        return;
    }
    code(1, "lda %s", index->lo);
    code(1, carry_in ? "sec" : "clc");
    code(1, "adc (%s&0FF)", name);
    code(1, "sta ap+1");
    code(1, "lda %s", index->hi);
    code(1, "adc (%s%%100)", name);
    code(1, "sta ap");
}

/* A based ADDRESS (or element 0 of one) : ap = the pointer + 1, for the high byte */
static void gen_based_pointer0_high (int based_symbol)
{
    uses_pointer = 1;
    code(1, "lda %s", base_name(based_symbol));
    code(1, "sec");
    code(1, "adc (0)");
    code(1, "sta ap+1");
    code(1, "lda %s+1", base_name(based_symbol));
    code(1, "adc (0)");
    code(1, "sta ap");
}

/* The two bytes of an ADDRESS element : an element of an array of ADDRESS, or a
 * BASED ADDRESS (element 0).  The element is two bytes in memory, low byte first, so
 * its offset is 2 * index.  store = 0 : the element goes to the pair value ;
 * store = 1 : the pair value goes to the element.  The pointer ap is set once
 * for each byte (the second time with a carry of 1, which adds the 1). */
static void gen_word_element (int symbol, const node *index, const operand16 *value, int store)
{
    const char *name = symbols[symbol].asm_name;
    int         k;

    if (index->type == N_NUMBER && !is_based(symbol)) {      /* a constant index, an array : no pointer */
        for (k = 0; k < 2; k++) {
            const char *cell = k == 0 ? value->lo : value->hi;

            if (store) {
                code(1, "lda %s", cell);
                code(1, "sta %s+0%X", name, index->value * 2 + k);
            } else {
                code(1, "lda %s+0%X", name, index->value * 2 + k);
                code(1, "sta %s", cell);
            }
        }
        return;
    }
    if (is_based(symbol) && index->type == N_NUMBER && index->value == 0) {   /* a based scalar */
        for (k = 0; k < 2; k++) {
            const char *cell = k == 0 ? value->lo : value->hi;

            if (k == 0) {
                gen_based_pointer0(symbol);
            } else {
                gen_based_pointer0_high(symbol);
            }
            if (store) {
                code(1, "lda %s", cell);
                code(1, "sta i ap");
            } else {
                code(1, "lda i ap");
                code(1, "sta %s", cell);
            }
        }
        return;
    }
    {
        int       mark = temp_top[current_proc];
        operand16 position, doubled;

        get16(index, &position);                             /* the index, on 16 bits */
        new_pair(&doubled);
        copy_pair(&doubled, &position);
        gen_shift16(K_SHL, 1, &doubled);                     /* 2 * index */
        for (k = 0; k < 2; k++) {
            const char *cell = k == 0 ? value->lo : value->hi;

            gen_pointer16(symbol, &doubled, k);
            if (store) {
                code(1, "lda %s", cell);
                code(1, "sta i ap");
            } else {
                code(1, "lda i ap");
                code(1, "sta %s", cell);
            }
        }
        temp_top[current_proc] = mark;
    }
}

static void gen_expression (const node *n)
{
    int i;

    /* An ADDRESS expression used as a BYTE : computed on 16 bits, the high byte is dropped.
     * (A variable is read at once, a call already leaves its low byte in the accumulator.) */
    if (n->is16 && n->type != N_NUMBER && n->type != N_VARIABLE && n->type != N_CALL) {
        int       mark = temp_top[current_proc];
        operand16 result;

        new_pair(&result);
        gen16(n, &result);
        code(1, "lda %s", result.lo);
        temp_top[current_proc] = mark;
        return;
    }
    switch (n->type) {
    case N_NUMBER:
        check_byte(n->value);
        code(1, "lda (0%02X)", n->value & 0xFF);
        break;
    case N_VARIABLE:
        code(1, "lda %s", symbols[n->symbol].asm_name);
        break;
    case N_LOW:
    case N_HIGH: {                           /* LOW (x), HIGH (x) : a byte of an ADDRESS */
        int       mark = temp_top[current_proc];
        operand16 operand;

        get16(n->left, &operand);
        code(1, "lda %s", n->type == N_LOW ? operand.lo : operand.hi);
        temp_top[current_proc] = mark;
        break;
    }
    case N_ADDR:
    case N_DOUBLE:                           /* never here : DOUBLE is an ADDRESS */
        gen_expression(n->left);
        break;
    case N_INDEX:
        if (is_based(n->symbol) && n->left->type == N_NUMBER && n->left->value == 0) {
            gen_based_pointer0(n->symbol);
            code(1, "lda i ap");
        } else if (n->left->type == N_NUMBER && !is_based(n->symbol)) {
            code(1, "lda %s+0%X", symbols[n->symbol].asm_name, n->left->value);
        } else if (n->left->is16) {          /* an ADDRESS index : an array may have up to 4095 elements */
            int       mark = temp_top[current_proc];
            operand16 index;

            get16(n->left, &index);
            gen_pointer16(n->symbol, &index, 0);
            code(1, "lda i ap");
            temp_top[current_proc] = mark;
        } else {
            gen_expression(n->left);
            gen_pointer(n->symbol);
            code(1, "lda i ap");
        }
        break;
    case N_NEGATE:
        gen_expression(n->left);
        code(1, "neg");
        break;
    case N_NOT:
        gen_expression(n->left);
        code(1, "cma");
        break;
    case N_SHIFT:
        gen_expression(n->left);
        for (i = 0; i < n->value; i++) {
            code(1, "clc");
            code(1, n->op == K_SHR ? "rar" : "ral");
        }
        break;
    case N_CALL:
        gen_call(n);
        break;
    case N_BINARY:
        gen_binary(n);
        break;
    case N_COMPARE: {                        /* a comparison used as a value : 0FFH or 0 */
        int is_false = new_label(), end = new_label();

        gen_compare_jump(n, is_false, 0);
        code(1, "lda (0FF)");
        code(1, "jmp l%d", end);
        label(is_false);
        code(1, "lda (00)");
        label(end);
        break;
    }
    }
}

/* Does the expression read the variable, or call a procedure (which may change it) ? */
static int reads_or_calls (const node *n, int variable)
{
    if (n == NULL) {
        return 0;
    }
    if (n->type == N_CALL) {
        return 1;
    }
    if (n->type == N_VARIABLE && n->symbol == variable) {
        return 1;
    }
    return reads_or_calls(n->left, variable) || reads_or_calls(n->right, variable);
}

/* variable = expression.  An ADDRESS is computed straight into the variable when
 * that cannot spoil an operand ; else in a pair of temporaries, then copied. */
static void store_in_variable (int index, const node *value)
{
    const symbol *sym = &symbols[index];
    operand16     cell;
    int           safe;

    if (!sym->type16) {
        gen_expression(value);
        code(1, "sta %s", sym->asm_name);
        return;
    }
    fixed_pair(&cell, sym->asm_name);
    safe = value->type == N_CALL || !reads_or_calls(value, index) ||
           (value->type == N_SHIFT && value->left->type == N_VARIABLE && value->left->symbol == index) ||
           (value->type == N_BINARY && value->left->type == N_VARIABLE &&
            value->left->symbol == index && is_simple16(value->right) &&
            (value->op == T_PLUS || value->op == T_MINUS || value->op == K_AND ||
             value->op == K_OR || value->op == K_XOR));
    if (safe) {
        gen16(value, &cell);
    } else {
        int       mark = temp_top[current_proc];
        operand16 work;

        new_pair(&work);
        gen16(value, &work);
        copy_pair(&cell, &work);
        temp_top[current_proc] = mark;
    }
}

/* ---- statements -------------------------------------------------------- */

static void parse_statement (void);

static void parse_block_until_end (void)
{
    while (token != K_END) {
        if (token == T_EOF) {
            fail("END expected");
        }
        parse_statement();
    }
}

static void expect_semicolon (void)
{
    expect(T_SEMI, "';'");
}

static int ended_with_halt = 0;
static int endless_loop = 0;             /* the statement just read is  DO WHILE 1 ... END  : it never ends */

static void parse_do (void)
{
    next_token();                                            /* DO */
    if (token == K_WHILE) {
        node *condition;
        int   top = new_label(), is_endless;

        next_token();
        condition = parse_expression();
        expect_semicolon();
        is_endless = (condition->type == N_NUMBER && (condition->value & 1) != 0);
        if (token == K_END) {                                /* DO WHILE e; END; : a waiting loop */
            label(top);
            gen_condition(condition, top, 1);
        } else {
            int exit_label = new_label();

            label(top);
            gen_condition(condition, exit_label, 0);
            parse_block_until_end();
            code(1, "jmp l%d", top);
            label(exit_label);
        }
        endless_loop = is_endless;                           /* DO WHILE 1 : the code after it is never reached */
    } else if (token == T_NAME && peek_token() == T_EQ) {    /* DO i = a TO b [BY c]; */
        int   index = find_symbol(token_text);
        node *start, *limit, *compare;
        int   step = 1, top, exit_label;

        if (index < 0 || symbols[index].kind != SYM_VAR) {
            fail("%s is not a variable", token_text);
        }
        if (symbols[index].based_on > 0) {
            fail("a BASED variable cannot be the counter of a loop");
        }
        next_token();
        next_token();                                        /* the '=' */
        start = parse_expression();
        store_in_variable(index, start);
        expect(K_TO, "TO");
        limit = parse_or();
        if (token == K_BY) {
            int max_step = symbols[index].type16 ? 65535 : 255;

            next_token();
            if (token != T_NUMBER || token_value < 1 || token_value > max_step) {
                fail("BY must be a constant from 1 to %d", max_step);
            }
            step = token_value;
            next_token();
        }
        expect_semicolon();
        compare = new_node(N_COMPARE);                       /* i <= limit */
        compare->op = T_LE;
        compare->left = new_node(N_VARIABLE);
        compare->left->symbol = index;
        compare->left->is16 = symbols[index].type16;
        compare->right = limit;
        top = new_label();
        exit_label = new_label();
        label(top);
        gen_condition(compare, exit_label, 0);
        parse_block_until_end();
        if (symbols[index].type16) {                         /* an ADDRESS counter : i = i + step on 16 bits */
            operand16 counter, increment;

            fixed_pair(&counter, symbols[index].asm_name);
            increment.is_const = 1;
            increment.value = step;
            sprintf(increment.lo, "(0%02X)", step & 0xFF);
            sprintf(increment.hi, "(0%02X)", step >> 8);
            gen_sum16(0, &counter, &increment);
        } else if (step == 1) {
            code(3, "incm %s", symbols[index].asm_name);
        } else {
            code(1, "lda %s", symbols[index].asm_name);
            code(2, "add (0%02X)", step);
            code(1, "sta %s", symbols[index].asm_name);
        }
        code(1, "jmp l%d", top);
        label(exit_label);
    } else if (token == K_CASE) {                            /* DO CASE e; s0; s1; ... END; */
        static int case_count = 0;
        char       case_name[MAX_NAME];
        int        selector, dispatch_label, end_label, count = 0, k;
        int        case_labels[MAX_CASES];
        node      *selector_value, *compare;

        next_token();                                        /* CASE */
        selector_value = parse_expression();
        expect_semicolon();
        /* The selector is kept in a hidden BYTE variable : the statements below
         * may use every temporary cell, and the tests come after them. */
        sprintf(case_name, "case$%d", ++case_count);
        selector = new_variable(case_name);
        store_in_variable(selector, selector_value);
        dispatch_label = new_label();
        end_label = new_label();
        code(1, "jmp l%d", dispatch_label);                  /* the tests are after the statements */
        while (token != K_END) {
            if (token == T_EOF) {
                fail("END expected");
            }
            if (count >= MAX_CASES) {
                fail("too many statements in a DO CASE (%d at most)", MAX_CASES);
            }
            case_labels[count] = new_label();
            label(case_labels[count]);
            parse_statement();
            code(1, "jmp l%d", end_label);
            count++;
        }
        if (count == 0) {
            fail("DO CASE needs at least one statement");
        }
        label(dispatch_label);
        for (k = 0; k < count; k++) {                        /* selector = k : go to statement k */
            compare = new_node(N_COMPARE);
            compare->op = T_EQ;
            compare->left = new_node(N_VARIABLE);
            compare->left->symbol = selector;
            compare->right = number_node_wide(k, 0);
            gen_condition(compare, case_labels[k], 1);
        }
        label(end_label);                                    /* a selector out of range : nothing is done */
        endless_loop = 0;
    } else {                                                 /* DO; ... END; */
        expect_semicolon();
        parse_block_until_end();
    }
    expect(K_END, "END");
    expect_semicolon();
}

static void parse_if (void)
{
    node *condition;
    int   else_label = new_label();

    next_token();                                            /* IF */
    condition = parse_expression();
    expect(K_THEN, "THEN");
    gen_condition(condition, else_label, 0);
    parse_statement();
    if (token == K_ELSE) {
        int end_label = new_label();

        next_token();
        code(1, "jmp l%d", end_label);
        label(else_label);
        parse_statement();
        label(end_label);
    } else {
        label(else_label);
    }
}

static void parse_call (void)
{
    node *call;
    int   index;

    next_token();                                            /* CALL */
    if (token != T_NAME) {
        fail("the name of a procedure is expected");
    }
    index = find_symbol(token_text);
    if (index < 0 || symbols[index].kind != SYM_PROC) {
        fail("%s is not a procedure", token_text);
    }
    next_token();
    node_count = 0;
    call = new_node(N_CALL);
    call->symbol = index;
    if (token == T_LPAREN) {
        next_token();
        if (token != T_RPAREN) {
            for (;;) {
                if (call->arg_count >= MAX_PARAMS) {
                    fail("too many arguments");
                }
                call->args[call->arg_count++] = parse_or();
                if (token != T_COMMA) {
                    break;
                }
                next_token();
            }
        }
        expect(T_RPAREN, "')'");
    }
    if (call->arg_count != symbols[index].param_count) {
        fail("%s takes %d argument(s)", symbols[index].name, symbols[index].param_count);
    }
    gen_call(call);
    expect_semicolon();
}

static void parse_return (void)
{
    next_token();                                            /* RETURN */
    if (current_proc == 0) {
        fail("RETURN is only possible in a procedure");
    }
    if (token != T_SEMI) {
        if (!symbols[current_proc_symbol].has_result) {
            fail("this procedure has no result");
        }
        if (symbols[current_proc_symbol].result16) {         /* low byte in A, high byte in rh */
            int       mark = temp_top[current_proc];
            operand16 result;

            new_pair(&result);
            gen16(parse_expression(), &result);
            code(1, "lda %s", result.hi);
            code(1, "sta rh");
            code(1, "lda %s", result.lo);
            uses_rh = 1;
            temp_top[current_proc] = mark;
        } else {
            gen_expression(parse_expression());
        }
    } else if (symbols[current_proc_symbol].has_result) {
        fail("this procedure must return a value");
    }
    code(1, "jmp i %s", symbols[current_proc_symbol].asm_name);
    expect_semicolon();
}

static void parse_assignment (void)
{
    int index = find_symbol(token_text);

    if (index < 0) {
        fail("%s is not declared", token_text);
    }
    if (symbols[index].kind != SYM_VAR) {
        fail("%s is a procedure : use CALL", token_text);
    }
    next_token();
    if (symbols[index].size > 0 || is_based(index)) {         /* name (index) = expression; */
        node *element, *value;
        int   mark = temp_top[current_proc];

        node_count = 0;
        if (symbols[index].size == 0) {                      /* a based scalar : no index */
            element = number_node_wide(0, 0);
        } else {
            expect(T_LPAREN, "'(' : an array needs an index");
            element = parse_or();
            expect(T_RPAREN, "')'");
        }
        expect(T_EQ, "'='");
        value = parse_or();
        if (symbols[index].type16) {                         /* an element of ADDRESS : the value first, on 16 bits */
            operand16 pair;

            if (element->type == N_NUMBER && !is_based(index) && element->value >= symbols[index].size) {
                fail("the index %d is outside %s (0 to %d)", element->value,
                     symbols[index].name, symbols[index].size - 1);
            }
            new_pair(&pair);
            gen16(value, &pair);
            gen_word_element(index, element, &pair, 1);
        } else if (element->type == N_NUMBER && !is_based(index)) {
            if (element->value >= symbols[index].size) {
                fail("the index %d is outside %s (0 to %d)", element->value,
                     symbols[index].name, symbols[index].size - 1);
            }
            gen_expression(value);
            code(1, "sta %s+0%X", symbols[index].asm_name, element->value);
        } else {
            char text[32];
            int  number = allocate_temp();

            gen_expression(value);                           /* the value first : it may use ap */
            temp_name(text, number);
            code(1, "sta %s", text);
            if (is_based(index) && element->type == N_NUMBER && element->value == 0) {
                gen_based_pointer0(index);
            } else if (element->is16) {                      /* an ADDRESS index */
                operand16 position;

                get16(element, &position);
                gen_pointer16(index, &position, 0);
            } else {
                gen_expression(element);
                gen_pointer(index);
            }
            code(1, "lda %s", text);
            code(1, "sta i ap");
        }
        temp_top[current_proc] = mark;
        expect_semicolon();
        return;
    }
    expect(T_EQ, "'='");
    store_in_variable(index, parse_expression());
    expect_semicolon();
}

/* JUMP address; : go to an address (a program, a routine of the monitor), without return */
static void parse_jump (void)
{
    node     *target;
    operand16 where;
    int       mark = temp_top[current_proc];

    next_token();                                            /* JUMP */
    node_count = 0;
    target = parse_expression();
    get16(target, &where);
    uses_pointer = 1;
    code(1, "lda %s", where.lo);                              /* ap is a pointer, high byte first */
    code(1, "sta ap+1");
    code(1, "lda %s", where.hi);
    code(1, "sta ap");
    code(1, "jmp i ap");
    temp_top[current_proc] = mark;
    expect_semicolon();
}

static void parse_statement (void)
{
    token_type first = token;

    endless_loop = 0;

    switch (token) {
    case K_IF:     parse_if();                                break;
    case K_DO:     parse_do();                                break;
    case K_CALL:   parse_call();                              break;
    case K_RETURN: parse_return();                            break;
    case K_HALT:
        next_token();
        code(1, "hlt");
        expect_semicolon();
        break;
    case K_JUMP:   parse_jump();                              break;
    case T_SEMI:   next_token();                              break;
    case T_NAME:
        if (peek_token() == T_COLON) {
            fail("labels and GOTO are not in version 0.1");
        }
        parse_assignment();
        break;
    case K_DECLARE:
        fail("DECLARE must come before the statements of the procedure");
        break;
    default:
        fail("a statement is expected");
    }
    if (first != K_DO) {
        endless_loop = 0;
    }
    if (current_proc == 0) {
        ended_with_halt = (first == K_HALT || first == K_JUMP || (first == K_DO && endless_loop));       /* then no jump back to the monitor is needed */
    }
}

/* ---- declarations ------------------------------------------------------ */

static int constant_in_parentheses (int limit)
{
    int value;

    expect(T_LPAREN, "'('");
    if (token != T_NUMBER || token_value > limit) {
        fail("a constant from 0 to %d is expected", limit);
    }
    value = token_value;
    next_token();
    expect(T_RPAREN, "')'");
    return value;
}

/* Create the variable, or accept the DECLARE of a parameter. */
static int define_variable (const char *name)
{
    int index = find_symbol(name);

    if (current_proc != 0 && index >= 0 && symbols[index].owner == current_proc &&
        symbols[index].kind == SYM_VAR && !symbols[index].declared) {
        symbols[index].declared = 1;                         /* a parameter */
        return index;
    }
    return new_variable(name);
}

/* DATA ( 'text', 0DH, 0 ) : the initial bytes of an array */
static void parse_data (int index)
{
    unsigned char bytes[512];
    int           count = 0, i;
    int           wide = symbols[index].type16;              /* an array of ADDRESS : each constant is two bytes, low first */

    expect(T_LPAREN, "'('");
    for (;;) {
        if (wide) {
            if (token != T_NUMBER || token_value > 65535) {
                fail("a constant from 0 to 65535 is expected (an array of ADDRESS)");
            }
            if (count >= 510) {
                fail("too much data (255 ADDRESS values at most)");
            }
            bytes[count++] = (unsigned char)(token_value & 0xFF);
            bytes[count++] = (unsigned char)(token_value >> 8);
        } else if (token == T_STRING) {
            for (i = 0; i < token_length; i++) {
                if (count >= 255) {
                    fail("too much data (255 bytes at most)");
                }
                bytes[count++] = token_string[i];
            }
        } else if (token == T_NUMBER && token_value <= 255) {
            if (count >= 255) {
                fail("too much data (255 bytes at most)");
            }
            bytes[count++] = (unsigned char)token_value;
        } else {
            fail("a string or a constant from 0 to 255 is expected");
        }
        next_token();
        if (token != T_COMMA) {
            break;
        }
        next_token();
    }
    expect(T_RPAREN, "')'");
    symbols[index].data = malloc((size_t)count);
    memcpy(symbols[index].data, bytes, (size_t)count);
    symbols[index].data_count = count;
}

/* AT (address), INITIAL (value) for a variable, DATA (...) for an array */
static void parse_options (int index)
{
    if (symbols[index].based_on > 0 && (token == K_AT || token == K_INITIAL || token == K_DATA)) {
        fail("%s is BASED : it has no AT, INITIAL or DATA", symbols[index].name);
    }
    for (;;) {
        if (token == K_AT) {
            next_token();
            symbols[index].has_address = 1;
            symbols[index].address = constant_in_parentheses(4095);
        } else if (token == K_INITIAL) {
            if (symbols[index].size > 0) {
                fail("INITIAL is for a variable : use DATA (...) for an array");
            }
            next_token();
            symbols[index].initial = constant_in_parentheses(symbols[index].type16 ? 65535 : 255);
        } else if (token == K_DATA) {
            if (symbols[index].size == 0) {
                fail("DATA is for an array : use INITIAL (value) for a variable");
            }
            next_token();
            parse_data(index);
        } else {
            return;
        }
    }
}

/* BYTE (0) or ADDRESS (1) */
static int parse_type (void)
{
    if (token == K_ADDRESS) {
        next_token();
        return 1;
    }
    expect(K_BYTE, "BYTE or ADDRESS");
    return 0;
}

/* BASED pointer : the pointer is a variable of type ADDRESS declared before.  Returns 1 + its symbol, or 0. */
static int parse_based_clause (void)
{
    int pointer;

    if (token != K_BASED) {
        return 0;
    }
    next_token();
    if (token != T_NAME) {
        fail("the name of an ADDRESS variable is expected after BASED");
    }
    pointer = find_symbol(token_text);
    if (pointer < 0) {
        fail("%s is not declared", token_text);
    }
    if (symbols[pointer].kind != SYM_VAR || !symbols[pointer].type16 ||
        symbols[pointer].size > 0 || symbols[pointer].based_on > 0) {
        fail("%s cannot be a base : it must be a simple ADDRESS variable", token_text);
    }
    next_token();
    return pointer + 1;
}

static void parse_declare (void)
{
    next_token();                                            /* DECLARE */
    if (token == T_LPAREN) {                                 /* DECLARE (a, b, c) BYTE; */
        char names[16][MAX_NAME];
        int  count = 0, i, type, based;

        next_token();
        for (;;) {
            if (token != T_NAME) {
                fail("a name is expected");
            }
            if (count >= 16) {
                fail("too many names in the list");
            }
            strcpy(names[count++], token_text);
            next_token();
            if (token != T_COMMA) {
                break;
            }
            next_token();
        }
        expect(T_RPAREN, "')'");
        based = parse_based_clause();
        type = parse_type();
        for (i = 0; i < count; i++) {
            int variable = define_variable(names[i]);

            symbols[variable].type16 = type;
            symbols[variable].based_on = based;
        }
    } else {
        for (;;) {                                           /* DECLARE a BYTE, b BYTE AT (...); */
            char name[MAX_NAME];
            int  index;

            if (token != T_NAME) {
                fail("a name is expected");
            }
            int  size = 0, star = 0, type, based;

            strcpy(name, token_text);
            next_token();
            if (token == K_LITERALLY) {                      /* DECLARE name LITERALLY 'text'; */
                char text[256];

                next_token();
                if (token == T_STRING) {
                    memcpy(text, token_string, (size_t)token_length);
                    text[token_length] = '\0';
                } else if (token == T_NUMBER && token_length == 1) {
                    text[0] = (char)token_value;              /* a one character string */
                    text[1] = '\0';
                } else {
                    fail("a string 'text' is expected after LITERALLY");
                }
                define_literal(name, text);
                next_token();
                if (token != T_COMMA) {
                    break;
                }
                next_token();
                continue;
            }
            based = parse_based_clause();
            if (token == T_LPAREN) {                         /* an array : name (size) BYTE */
                next_token();
                if (token == T_STAR) {
                    star = 1;                                /* the size comes from DATA */
                    next_token();
                } else if (token == T_NUMBER && token_value >= 1 && token_value <= 4095) {
                    size = token_value;
                    next_token();
                } else {
                    fail("the size of an array is a constant from 1 to 4095, or *");
                }
                expect(T_RPAREN, "')'");
            }
            if (token == K_BASED) {                          /* name (size) BASED p BYTE */
                if (based > 0) {
                    fail("%s has two BASED clauses", name);
                }
                based = parse_based_clause();
            }
            type = parse_type();
            if (based > 0 && star) {
                fail("a BASED array has a fixed size");
            }
            if (type && size > 2047) {
                fail("an array of ADDRESS has 2047 elements at most");
            }
            index = define_variable(name);
            symbols[index].type16 = type;
            symbols[index].based_on = based;
            if (size > 0 || star) {
                if (!symbols[index].declared) {
                    fail("%s cannot be an array", name);
                }
                symbols[index].size = size > 0 ? size : 1;   /* set now : DATA may follow */
            }
            parse_options(index);
            if (star) {
                if (symbols[index].data_count == 0) {
                    fail("%s(*) needs DATA (...) to give its size", name);
                }
                symbols[index].size = symbols[index].data_count / (type ? 2 : 1);
            } else if (symbols[index].data_count > symbols[index].size * (type ? 2 : 1) && symbols[index].size > 0) {
                fail("DATA of %s has %d bytes, the array has %d", name,
                     symbols[index].data_count, symbols[index].size * (type ? 2 : 1));
            }
            if (token != T_COMMA) {
                break;
            }
            next_token();
        }
    }
    expect_semicolon();
}

/* ---- procedures -------------------------------------------------------- */

static void parse_procedure (void)
{
    char name[MAX_NAME];
    int  index, i, saved_needs;

    if (in_procedure) {
        fail("a procedure cannot contain another one");
    }
    strcpy(name, token_text);
    next_token();
    next_token();                                            /* the ':' */
    expect(K_PROCEDURE, "PROCEDURE");

    index = new_symbol(name, SYM_PROC);
    symbols[index].number = ++proc_count;
    if (proc_count >= MAX_PROCS) {
        fail("too many procedures");
    }
    sprintf(symbols[index].asm_name, "p%d", symbols[index].number);
    current_proc = symbols[index].number;
    current_proc_symbol = index;
    local_count = 0;
    in_procedure = 1;
    proc_start[current_proc] = proc_length;
    saved_needs = (uses_pointer ? NEED_POINTER : 0) | (uses_rh ? NEED_RH : 0) |
                  (uses_mul ? NEED_MUL : 0) | (uses_div ? NEED_DIV : 0);
    uses_pointer = uses_rh = uses_mul = uses_div = 0;      /* what this procedure needs, alone */

    if (token == T_LPAREN) {                                 /* the parameters */
        next_token();
        for (;;) {
            int param;

            if (token != T_NAME) {
                fail("the name of a parameter is expected");
            }
            if (symbols[index].param_count >= MAX_PARAMS) {
                fail("too many parameters");
            }
            param = new_variable(token_text);
            symbols[param].declared = 0;
            symbols[index].params[symbols[index].param_count++] = param;
            next_token();
            if (token != T_COMMA) {
                break;
            }
            next_token();
        }
        expect(T_RPAREN, "')'");
    }
    if (token == K_BYTE || token == K_ADDRESS) {
        symbols[index].has_result = 1;
        symbols[index].result16 = (token == K_ADDRESS);
        next_token();
    }
    expect_semicolon();

    put("\n/ ---- %s ----\n", name);
    put("%s,   0\n", symbols[index].asm_name);               /* the return address */

    while (token == K_DECLARE) {
        parse_declare();
    }
    for (i = 0; i < symbols[index].param_count; i++) {
        symbols[symbols[index].params[i]].declared = 1;      /* a parameter is a BYTE */
    }
    parse_block_until_end();
    expect(K_END, "END");
    if (token == T_NAME) {
        if (strcmp(token_text, name) != 0) {
            fail("END %s does not match the procedure %s", token_text, name);
        }
        next_token();
    }
    expect_semicolon();
    code(1, "jmp i %s", symbols[index].asm_name);
    proc_end[current_proc] = proc_length;
    proc_needs[current_proc] = (uses_pointer ? NEED_POINTER : 0) | (uses_rh ? NEED_RH : 0) |
                               (uses_mul ? NEED_MUL : 0) | (uses_div ? NEED_DIV : 0);
    uses_pointer = (saved_needs & NEED_POINTER) != 0;
    uses_rh      = (saved_needs & NEED_RH) != 0;
    uses_mul     = (saved_needs & NEED_MUL) != 0;
    uses_div     = (saved_needs & NEED_DIV) != 0;

    in_procedure = 0;
    current_proc = 0;
    current_proc_symbol = -1;
}

/* ---- the run time : * and / for ADDRESS ------------------------------------
 * The arguments are in rta (left) and rtb (right), two bytes each, the low one
 * first.  mul16 leaves the product in rta (the low 16 bits).  div16 leaves the
 * quotient in rta and the remainder in rtc ; a division by zero gives a quotient
 * of 0FFFFH and the dividend as remainder.  Both destroy rtb.  Like a procedure,
 * each one has its return address in its first word. */

typedef struct { int words; const char *text; } runtime_line;

static const runtime_line mul16_text[] = {
    { 1, "mul16,   0                       / rta = rta * rtb" },
    { 4, "        lda rta\n        sta rtc\n        lda rta+1\n        sta rtc+1       / rtc : the multiplicand" },
    { 3, "        cla\n        sta rta\n        sta rta+1       / rta : the product" },
    { 4, "mulp,   lda rtb+1\n        clc\n        rar\n        sta rtb+1" },
    { 3, "        lda rtb\n        rar\n        sta rtb         / the carry is the lowest bit of rtb" },
    { 2, "        bcc mulns" },
    { 4, "        lda rta\n        add rtc\n        sta rta" },
    { 3, "        lda rta+1\n        adc rtc+1\n        sta rta+1" },
    { 4, "mulns,  lda rtc\n        clc\n        ral\n        sta rtc" },
    { 3, "        lda rtc+1\n        ral\n        sta rtc+1" },
    { 3, "        lda rtb\n        nor rtb+1\n        cma             / rtb OR rtb+1" },
    { 2, "        bne mulp        / until the multiplier is zero" },
    { 1, "        jmp i mul16" },
};

static const runtime_line div16_text[] = {
    { 1, "div16,   0                       / rta = rta / rtb, rtc = rta mod rtb" },
    { 3, "        cla\n        sta rtc\n        sta rtc+1       / rtc : the remainder" },
    { 2, "        lda (010)\n        sta rtn         / 16 bits to do" },
    { 4, "divlp,  lda rta\n        clc\n        ral\n        sta rta   / rta : the dividend, the quotient comes in" },
    { 3, "        lda rta+1\n        ral\n        sta rta+1" },
    { 3, "        lda rtc\n        ral\n        sta rtc         / the top bit of rta enters the remainder" },
    { 3, "        lda rtc+1\n        ral\n        sta rtc+1" },
    { 2, "        bcs divsub      / a 17th bit : the remainder is above rtb" },
    { 4, "        lda rtc\n        cma\n        clc\n        adc rtb" },
    { 3, "        lda rtc+1\n        cma\n        adc rtb+1       / carry : remainder < rtb" },
    { 2, "        bcs divnx" },
    { 6, "divsub, lda rtc\n        sub rtb\n        sta rtc" },
    { 5, "        lda rtc+1\n        sbc rtb+1\n        sta rtc+1" },
    { 3, "        incm rta        / the quotient bit" },
    { 6, "divnx,  djnz rtn,divlp" },
    { 1, "        jmp i div16" },
};

static long runtime_words = 0;           /* words used by the run time pieces of this program */

static void write_runtime (const char *title, const runtime_line *lines, int count)
{
    int i;

    printf("\n/ ---- run time : %s ----\n", title);
    for (i = 0; i < count; i++) {
        printf("%s\n", lines[i].text);
        runtime_words += lines[i].words;
    }
}

/* ---- the program and the output ---------------------------------------- */

static void write_program (int origin, int size_report)
{
    int i, t;
    int data_bytes = 0;
    char reached[MAX_PROCS];
    int  changed;

    /* Only the procedures that the main program can reach are generated. */
    memset(reached, 0, sizeof reached);
    reached[0] = 1;
    do {
        int a, b;

        changed = 0;
        for (a = 0; a <= proc_count; a++) {
            for (b = 1; b <= proc_count; b++) {
                if (reached[a] && calls[a][b] && !reached[b]) {
                    reached[b] = 1;
                    changed = 1;
                }
            }
        }
    } while (changed);
    for (t = 1; t <= proc_count; t++) {
        if (reached[t]) {
            uses_pointer |= (proc_needs[t] & NEED_POINTER) != 0;
            uses_rh      |= (proc_needs[t] & NEED_RH) != 0;
            uses_mul     |= (proc_needs[t] & NEED_MUL) != 0;
            uses_div     |= (proc_needs[t] & NEED_DIV) != 0;
        }
    }

    printf("/ generated by plm8 from %s : do not edit\n", file_name);
    printf("INCLUDE \"branch.inc\"\n");
    printf("INCLUDE \"ops.inc\"\n\n");
    printf("monit=0\n");
    for (i = 0; i < symbol_count; i++) {
        if (symbols[i].kind == SYM_VAR && symbols[i].has_address) {
            printf("%s=0%03X        / %s\n", symbols[i].asm_name, symbols[i].address, symbols[i].name);
        }
    }
    printf("\n0%03X/\n", origin);
    printf("%s", main_text);
    if (!ended_with_halt) {
        printf("        jmp monit\n");
        words_of[0] += 2;
    }
    for (t = 1; t <= proc_count; t++) {
        if (reached[t]) {
            fwrite(proc_text + proc_start[t], 1, (size_t)(proc_end[t] - proc_start[t]), stdout);
        }
    }
    if (uses_mul) {
        write_runtime("mul16", mul16_text, (int)(sizeof mul16_text / sizeof mul16_text[0]));
    }
    if (uses_div) {
        write_runtime("div16", div16_text, (int)(sizeof div16_text / sizeof div16_text[0]));
    }

    printf("\n/ ---- data ----\n");
    if (uses_pointer) {
        printf("ap,   0                / pointer for the arrays, two bytes (a word : kept first)\n");
        data_bytes += 2;
    }
    if (uses_rh) {
        printf("rh,   byte 0           / high byte of the result of an ADDRESS function\n");
        data_bytes++;
    }
    if (uses_mul || uses_div) {
        printf("rta,   byte 0 0        / run time : left argument, result\n");
        printf("rtb,   byte 0 0        / run time : right argument\n");
        printf("rtc,   byte 0 0        / run time : remainder (mul16 : the multiplicand)\n");
        data_bytes += 6;
    }
    if (uses_div) {
        printf("rtn,   byte 0          / run time : counter\n");
        data_bytes += 1;
    }
    for (i = 0; i < symbol_count; i++) {
        if (symbols[i].kind == SYM_VAR && symbols[i].owner > 0 && !reached[symbols[i].owner]) {
            continue;                                        /* a variable of a procedure that is not generated */
        }
        if (symbols[i].kind == SYM_VAR && !symbols[i].has_address && symbols[i].size == 0 &&
            !symbols[i].based_on) {
            if (symbols[i].type16) {
                printf("%s,   byte 0%02X 0%02X   / %s (ADDRESS)\n", symbols[i].asm_name,
                       symbols[i].initial & 0xFF, symbols[i].initial >> 8, symbols[i].name);
                data_bytes += 2;
            } else {
                printf("%s,   byte 0%02X       / %s\n", symbols[i].asm_name, symbols[i].initial, symbols[i].name);
                data_bytes++;
            }
        }
    }
    for (i = 0; i < symbol_count; i++) {
        int k;

        if (symbols[i].kind != SYM_VAR || symbols[i].has_address || symbols[i].size == 0 ||
            symbols[i].based_on) {
            continue;
        }
        if (symbols[i].owner > 0 && !reached[symbols[i].owner]) {
            continue;
        }
        /* the comment goes first : cpu8asm takes it for a 17th operand after a full line of 16 */
        printf("/ %s (%d%s)\n", symbols[i].name, symbols[i].size, symbols[i].type16 ? ", ADDRESS" : "");
        printf("%s,", symbols[i].asm_name);                  /* the array, 16 bytes a line */
        for (k = 0; k < symbols[i].size * (symbols[i].type16 ? 2 : 1); k++) {
            int value = k < symbols[i].data_count ? symbols[i].data[k] : 0;

            if (k > 0 && k % 16 == 0) {
                printf("\n       ");
            }
            printf("%s0%02X", (k % 16 == 0) ? "   byte " : " ", value);
        }
        printf("\n");
        data_bytes += symbols[i].size * (symbols[i].type16 ? 2 : 1);
    }
    for (t = 0; t < MAX_PROCS; t++) {
        int k;

        if (t > 0 && !reached[t]) {
            continue;
        }
        for (k = 0; k < temp_max[t]; k++) {
            printf("p%dt%d,   byte 0\n", t, k);
            data_bytes++;
        }
    }
    printf("/ end of the program\n");

    if (size_report) {
        long total = 0;

        if (runtime_words > 0) {
            fprintf(stderr, "plm8: %-20s %4ld words = %4ld bytes\n", "run time (mul/div)", runtime_words, runtime_words * 2);
            total += runtime_words;
        }
        for (t = 0; t < MAX_PROCS; t++) {
            if (words_of[t] > 0 && t <= proc_count && !reached[t]) {
                for (i = 0; i < symbol_count; i++) {
                    if (symbols[i].kind == SYM_PROC && symbols[i].number == t) {
                        fprintf(stderr, "plm8: %-20s not generated (never called)\n", symbols[i].name);
                    }
                }
            } else if (words_of[t] > 0) {
                const char *name = "main program";

                if (t > 0) {
                    for (i = 0; i < symbol_count; i++) {
                        if (symbols[i].kind == SYM_PROC && symbols[i].number == t) {
                            name = symbols[i].name;
                        }
                    }
                }
                fprintf(stderr, "plm8: %-20s %4ld words = %4ld bytes\n", name, words_of[t], words_of[t] * 2);
                total += words_of[t];
            }
        }
        fprintf(stderr, "plm8: code %ld bytes, data %d bytes (literals not counted)\n", total * 2, data_bytes);
    }
}

static char *read_file (const char *path)
{
    FILE  *file = fopen(path, "rb");
    long   size;
    char  *text;

    if (file == NULL) {
        return NULL;
    }
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    text = malloc((size_t)size + 1);
    if (text == NULL || fread(text, 1, (size_t)size, file) != (size_t)size) {
        fclose(file);
        return NULL;
    }
    text[size] = '\0';
    fclose(file);
    return text;
}

int main (int argc, char *argv[])
{
    int size_report = 0;
    int origin = 0x300;
    int i;

    file_name = NULL;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-s") == 0) {
            size_report = 1;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            origin = (int)strtol(argv[++i], NULL, 16) & 0xFFF;
        } else if (strncmp(argv[i], "-I", 2) == 0) {            /* -I dir  or  -Idir : include files */
            const char *directory = argv[i][2] != '\0' ? argv[i] + 2 : (i + 1 < argc ? argv[++i] : NULL);

            if (directory == NULL || include_dir_count >= MAX_INCLUDE_DIRS) {
                fprintf(stderr, "plm8: bad -I\n");
                return 2;
            }
            include_dirs[include_dir_count++] = directory;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "usage: plm8 [-s] [-o origin] [-I dir] program.plm > program.asm\n");
            return 2;
        } else {
            file_name = argv[i];
        }
    }
    if (file_name == NULL) {
        fprintf(stderr, "usage: plm8 [-s] [-o origin] [-I dir] program.plm > program.asm\n");
        return 2;
    }
    already_included(file_name);                             /* so that a file cannot include the main one */
    expand_file(file_name, 0);                               /* the $INCLUDE lines are replaced by the files */
    source = expanded;
    position = source;
    next_token();

    while (token != T_EOF) {
        if (token == K_DECLARE) {
            parse_declare();
        } else if (token == T_NAME && peek_token() == T_COLON) {
            parse_procedure();
        } else {
            parse_statement();
        }
    }
    write_program(origin, size_report);
    return 0;
}

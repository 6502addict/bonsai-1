/* ----------------------------------------------------------------------------
 * cpu8sim.c : the cpu8 simulator as a program
 *
 *   cpu8sim [options] program.hex
 *   cpu8sim [options] program.mon        (the monitor is needed : -m)
 *
 *   A .hex file is the memory image : it is loaded and run.
 *   A .mon file is the text for the monitor (tomon output) : the monitor image
 *   is loaded, the text is typed into it, then the keyboard goes on.
 *
 * The machine :
 *   UART  FF0 status (bit 0 = key waiting, bit 1 = can send)   FF1 data
 *         the console : keys in, characters out.
 *   LPT   FF2 status (bit 0 = can take a byte)                 FF3 data
 *         the bytes go to file descriptor 3, or to the file given with -l,
 *         so   cpu8sim prog.mon 3>out.lpt   works.
 *   The other addresses are plain memory.
 *
 * Options
 *   -m image.hex   monitor image, needed for a .mon file
 *   -n count       stop after count instructions (default : no limit)
 *   -l file        the LPT bytes go to this file (instead of descriptor 3)
 *   -s address     start address, in hexadecimal
 *                  (default 000 when the image has code there, else 300)
 *
 * Control-] leaves the simulator when the console is a terminal.
 * With a pipe or a file as input, the simulator leaves by itself when the
 * input is finished and the program waits for a key.
 * ------------------------------------------------------------------------- */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "cpu8core.h"

#define QUIT_KEY          0x1D        /* Control-] */
#define LPT_DESCRIPTOR    3
#define IDLE_POLLS_BATCH  50000       /* polls without a key before a batch run stops */
#define IDLE_POLLS_SLEEP  2000        /* polls without a key before a short sleep */

typedef struct {
    cpu8 cpu;                         /* first member : a cpu8 * is a simulator * */

    /* the console */
    int            is_terminal;
    int            input_finished;    /* nothing more will come from the input */
    long           empty_polls;       /* UART status read in a row without a key */
    int            quit;

    /* the text of a .mon file, typed before the keyboard */
    char          *typed;
    size_t         typed_length;
    size_t         typed_next;

    /* a key read from the console, waiting for the program */
    int            key;               /* -1 when there is none */

    /* the LPT port */
    int            lpt_descriptor;    /* -1 : the bytes are dropped */
    long           lpt_count;
} simulator;

static struct termios saved_mode;
static int            mode_saved = 0;

/* ---- the terminal ------------------------------------------------------ */

static void restore_terminal (void)
{
    if (mode_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_mode);
        mode_saved = 0;
    }
}

static void on_signal (int number)
{
    (void)number;
    restore_terminal();
    _exit(1);
}

/* Characters at once, no echo : the program does the echo itself. */
static void set_raw_terminal (void)
{
    struct termios raw;

    if (tcgetattr(STDIN_FILENO, &saved_mode) != 0) {
        return;
    }
    mode_saved = 1;
    atexit(restore_terminal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);

    raw = saved_mode;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(tcflag_t)(ICRNL | INLCR | IXON);
    raw.c_cc[VMIN]  = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

/* ---- the keys ---------------------------------------------------------- */

/* Look for a key : first the text of the .mon file, then the console. */
static void poll_key (simulator *s)
{
    unsigned char byte;
    fd_set        readable;
    struct timeval no_wait = {0, 0};

    if (s->key >= 0) {
        return;
    }
    if (s->typed_next < s->typed_length) {
        s->key = (unsigned char)s->typed[s->typed_next++];
        return;
    }
    if (s->input_finished) {
        return;
    }
    FD_ZERO(&readable);
    FD_SET(STDIN_FILENO, &readable);
    if (select(STDIN_FILENO + 1, &readable, NULL, NULL, &no_wait) <= 0) {
        return;
    }
    if (read(STDIN_FILENO, &byte, 1) != 1) {
        s->input_finished = 1;               /* end of file */
        return;
    }
    if (s->is_terminal && byte == QUIT_KEY) {
        s->quit = 1;
        return;
    }
    s->key = (byte == '\n') ? '\r' : byte;   /* the monitor wants CR */
}

/* No key for a long time : do not burn the processor of the host. */
static void wait_a_little (void)
{
    struct timespec pause = {0, 1000000};    /* 1 ms */

    nanosleep(&pause, NULL);
}

/* ---- the machine ------------------------------------------------------- */

static int machine_read (cpu8 *cpu, int address)
{
    simulator *s = (simulator *)cpu;
    int        key;

    address &= 0xFFF;
    switch (address) {
    case 0xFF0:                                   /* UART status */
        poll_key(s);
        if (s->key >= 0) {
            s->empty_polls = 0;
            return 0x03;
        }
        s->empty_polls++;
        if (s->is_terminal && s->empty_polls % IDLE_POLLS_SLEEP == 0) {
            wait_a_little();
        }
        if (!s->is_terminal && s->input_finished && s->empty_polls > IDLE_POLLS_BATCH) {
            s->quit = 1;                          /* nobody will type any more */
        }
        return 0x02;
    case 0xFF1:                                   /* UART data */
        poll_key(s);
        key = (s->key >= 0) ? s->key : 0;
        s->key = -1;
        return key;
    case 0xFF2:                                   /* LPT status : always ready */
        return 0x03;
    case 0xFF3:
        return 0;
    default:
        return cpu8_plain_read(cpu, address);
    }
}

static void machine_write (cpu8 *cpu, int address, int value)
{
    simulator    *s = (simulator *)cpu;
    unsigned char byte;

    address &= 0xFFF;
    switch (address) {
    case 0xFF1:                                   /* UART data : to the console */
        byte = (unsigned char)(value & 0x7F);
        if (byte != 0) {
            if (write(STDOUT_FILENO, &byte, 1) < 0) {
                s->quit = 1;
            }
        }
        break;
    case 0xFF3:                                   /* LPT data */
        byte = (unsigned char)value;
        if (s->lpt_descriptor >= 0) {
            if (write(s->lpt_descriptor, &byte, 1) < 0) {
                s->lpt_descriptor = -1;
            }
        }
        s->lpt_count++;
        break;
    case 0xFF0:
    case 0xFF2:
        break;                                    /* status registers : read only */
    default:
        cpu8_plain_write(cpu, address, value);
        break;
    }
}

/* ---- files ------------------------------------------------------------- */

static int has_suffix (const char *name, const char *suffix)
{
    size_t name_length   = strlen(name);
    size_t suffix_length = strlen(suffix);

    return name_length >= suffix_length &&
           strcmp(name + name_length - suffix_length, suffix) == 0;
}

/* Read the text of a .mon file.  A line end becomes a CR, which is the key
 * "return" of the monitor. */
static int load_typed_text (simulator *s, const char *path)
{
    FILE *file = fopen(path, "r");
    char  line[512];
    size_t used = 0, size = 4096;

    if (file == NULL) {
        return -1;
    }
    s->typed = malloc(size);
    if (s->typed == NULL) {
        fclose(file);
        return -1;
    }
    while (fgets(line, sizeof line, file) != NULL) {
        size_t i;

        for (i = 0; line[i] != '\0'; i++) {
            if (line[i] == '\r') {
                continue;
            }
            if (used + 2 > size) {
                size *= 2;
                s->typed = realloc(s->typed, size);
                if (s->typed == NULL) {
                    fclose(file);
                    return -1;
                }
            }
            s->typed[used++] = (line[i] == '\n') ? '\r' : line[i];
        }
    }
    s->typed_length = used;
    fclose(file);
    return 0;
}

static void usage (void)
{
    fprintf(stderr,
        "usage: cpu8sim [-m monitor.hex] [-n count] [-l lptfile] [-s start] [-d from[-to]] program.hex|program.mon\n"
        "  UART = the console, LPT = descriptor 3 (cpu8sim prog.mon 3>out.lpt)\n"
        "  -d prints memory (hex addresses) as \"ADDR: BB\" lines on stderr when the run ends\n  Control-] leaves when the console is a terminal\n");
}

/* ---- main -------------------------------------------------------------- */

int main (int argc, char *argv[])
{
    static simulator s;
    const char *monitor_path = NULL;
    const char *lpt_path     = NULL;
    const char *program      = NULL;
    long        limit        = -1;
    int         start        = -1;
    int         dump_from    = -1, dump_to = -1;
    int         option;
    int         is_mon_file;
    const char *image;

    while ((option = getopt(argc, argv, "m:n:l:s:d:h")) != -1) {
        switch (option) {
        case 'm': monitor_path = optarg;               break;
        case 'n': limit = strtol(optarg, NULL, 10);    break;
        case 'l': lpt_path = optarg;                   break;
        case 'd': dump_from = (int)strtol(optarg, NULL, 16) & 0xFFF;
                  dump_to   = strchr(optarg, '-') ? (int)strtol(strchr(optarg, '-') + 1, NULL, 16) & 0xFFF : dump_from;
                  break;
        case 's': start = (int)strtol(optarg, NULL, 16) & 0xFFF; break;
        default:  usage(); return 2;
        }
    }
    if (optind != argc - 1) {
        usage();
        return 2;
    }
    program     = argv[optind];
    is_mon_file = has_suffix(program, ".mon");

    cpu8_init(&s.cpu, machine_read, machine_write);
    s.key            = -1;
    s.is_terminal    = isatty(STDIN_FILENO);
    s.lpt_descriptor = -1;

    /* the image to load */
    if (is_mon_file) {
        if (monitor_path == NULL) {
            fprintf(stderr, "cpu8sim: a .mon file needs the monitor image : -m cmon.hex\n");
            return 2;
        }
        image = monitor_path;
    } else {
        image = program;
    }
    if (cpu8_load_hex(&s.cpu, image) != 0) {
        fprintf(stderr, "cpu8sim: cannot read %s\n", image);
        return 2;
    }
    if (is_mon_file && load_typed_text(&s, program) != 0) {
        fprintf(stderr, "cpu8sim: cannot read %s\n", program);
        return 2;
    }

    /* where to start */
    if (start >= 0) {
        s.cpu.pc = start;
    } else if (s.cpu.memory[0] != 0 || s.cpu.memory[1] != 0) {
        s.cpu.pc = 0;                      /* there is a monitor at the reset address */
    }

    /* the LPT port : a file, or descriptor 3 when the shell opened it */
    if (lpt_path != NULL) {
        s.lpt_descriptor = open(lpt_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (s.lpt_descriptor < 0) {
            fprintf(stderr, "cpu8sim: cannot write %s\n", lpt_path);
            return 2;
        }
    } else if (fcntl(LPT_DESCRIPTOR, F_GETFD) != -1) {
        s.lpt_descriptor = LPT_DESCRIPTOR;
    }

    if (s.is_terminal) {
        set_raw_terminal();
    }

    while (!s.cpu.halted && !s.quit && (limit < 0 || s.cpu.steps < limit)) {
        cpu8_step(&s.cpu);
    }
    restore_terminal();

    fprintf(stderr, "\ncpu8sim: %s after %ld instructions, %ld bytes on the LPT\n",
            s.cpu.halted ? "halted" : (s.quit ? "left" : "limit reached"),
            s.cpu.steps, s.lpt_count);
    for (option = dump_from; dump_from >= 0 && option <= dump_to; option++) {
        fprintf(stderr, "M[%03X]=%02X\n", option, s.cpu.memory[option]);
    }
    return 0;
}

/* ----------------------------------------------------------------------------
 * cpu8core.h : instruction set simulator of the cpu8 (8 bit accumulator CPU,
 *              12 bit address, 16 bit instructions)
 *
 * The core knows only the CPU and 4 KB of memory.  Every access goes through
 * two functions given by the caller, so each test builds the machine it needs
 * (UART, I2C, LPT, PS/2 ...) around it.
 * ------------------------------------------------------------------------- */
#ifndef CPU8CORE_H
#define CPU8CORE_H

#include <stdint.h>

#define CPU8_MEM_SIZE   4096
#define CPU8_START      0x300            /* the programs are started here */

typedef enum {
    CPU8_RESULT_MONITOR,                 /* the program jumped back to address 0 */
    CPU8_RESULT_HALT,                    /* HLT executed */
    CPU8_RESULT_LIMIT                    /* instruction limit reached */
} cpu8_result;

struct cpu8;

typedef int  (*cpu8_read_fn)  (struct cpu8 *cpu, int address);
typedef void (*cpu8_write_fn) (struct cpu8 *cpu, int address, int value);

typedef struct cpu8 {
    uint8_t       memory[CPU8_MEM_SIZE];
    int           pc;
    int           acc;
    int           carry;
    int           halted;
    long          steps;                 /* instructions executed */

    cpu8_read_fn  read;                  /* every memory read goes here  */
    cpu8_write_fn write;                 /* every memory write goes here */
} cpu8;

/* The default access functions : plain memory, nothing mapped. */
int  cpu8_plain_read  (cpu8 *cpu, int address);
void cpu8_plain_write (cpu8 *cpu, int address, int value);

/* Clear the CPU, install the access functions, set pc to CPU8_START. */
void cpu8_init (cpu8 *cpu, cpu8_read_fn read, cpu8_write_fn write);

/* Load a .hex file : one hexadecimal byte per line, 4096 lines.
 * Returns 0 when it is done, -1 when the file cannot be read. */
int  cpu8_load_hex (cpu8 *cpu, const char *path);

void        cpu8_step (cpu8 *cpu);
cpu8_result cpu8_run  (cpu8 *cpu, long limit);
const char *cpu8_result_name (cpu8_result result);

#endif

/* ----------------------------------------------------------------------------
 * cpu8core.c : instruction set simulator of the cpu8, see cpu8core.h
 *
 * Instruction word, 16 bits :  ooo i aaaaaaaaaaaa
 *   ooo = 0 LDA   1 STA   2 ADD (with the carry)   3 NOR   4 JMP
 *         5 reserved (acts as NOP)   6 JSR (PDP-8 style)   7 OPR
 *   i   = indirect : the address is read from two bytes at the address
 *   JSR stores the return address in the first two bytes of the subroutine.
 *
 *   OPR with i = 0 (operate) :  800 CLA  400 CLC  200 CMA  100 CMC  080 INC
 *                               040 RAR  020 RAL
 *   OPR with i = 1 (skip)    :  800 zero  400 negative  200 carry set
 *                               100 inverts the test  080 HLT
 * ------------------------------------------------------------------------- */
#include <stdio.h>
#include <string.h>

#include "cpu8core.h"

#define MASK12 0xFFF

int cpu8_plain_read (cpu8 *cpu, int address)
{
    return cpu->memory[address & MASK12];
}

void cpu8_plain_write (cpu8 *cpu, int address, int value)
{
    cpu->memory[address & MASK12] = (uint8_t)value;
}

void cpu8_init (cpu8 *cpu, cpu8_read_fn read, cpu8_write_fn write)
{
    memset(cpu, 0, sizeof(*cpu));
    cpu->read  = read  ? read  : cpu8_plain_read;
    cpu->write = write ? write : cpu8_plain_write;
    cpu->pc    = CPU8_START;
}

int cpu8_load_hex (cpu8 *cpu, const char *path)
{
    FILE *file = fopen(path, "r");
    unsigned int value;
    int index = 0;

    if (file == NULL) {
        return -1;
    }
    while (index < CPU8_MEM_SIZE && fscanf(file, "%x", &value) == 1) {
        cpu->memory[index++] = (uint8_t)value;
    }
    fclose(file);
    return 0;
}

/* The address of the operand, one level of indirection when the bit is set */
static int effective_address (cpu8 *cpu, int word)
{
    int address = word & MASK12;

    if ((word >> 12) & 1) {
        int high = cpu->read(cpu, address) & 0xF;
        int low  = cpu->read(cpu, address + 1);

        return (high << 8) | low;
    }
    return address;
}

void cpu8_step (cpu8 *cpu)
{
    int pc   = cpu->pc;
    int word = (cpu->memory[pc & MASK12] << 8) | cpu->memory[(pc + 1) & MASK12];
    int op   = word >> 13;
    int next = (pc + 2) & MASK12;

    cpu->steps++;

    switch (op) {
    case 0:                                              /* LDA */
        cpu->acc = cpu->read(cpu, effective_address(cpu, word));
        cpu->pc  = next;
        break;

    case 1:                                              /* STA */
        cpu->write(cpu, effective_address(cpu, word), cpu->acc);
        cpu->pc = next;
        break;

    case 2: {                                            /* ADD */
        int sum = cpu->acc + cpu->read(cpu, effective_address(cpu, word)) + cpu->carry;

        cpu->acc   = sum & 0xFF;
        cpu->carry = sum >> 8;
        cpu->pc    = next;
        break;
    }

    case 3:                                              /* NOR */
        cpu->acc = (~(cpu->acc | cpu->read(cpu, effective_address(cpu, word)))) & 0xFF;
        cpu->pc  = next;
        break;

    case 4:                                              /* JMP */
        cpu->pc = effective_address(cpu, word);
        break;

    case 5:                                              /* reserved : NOP */
        cpu->pc = next;
        break;

    case 6: {                                            /* JSR */
        int address = effective_address(cpu, word);

        cpu->write(cpu, address,     (next >> 8) & 0xF);
        cpu->write(cpu, address + 1, next & 0xFF);
        cpu->pc = (address + 2) & MASK12;
        break;
    }

    default: {                                           /* OPR */
        int mask     = word & MASK12;
        int indirect = (word >> 12) & 1;

        if (!indirect) {                                 /* operate */
            int rar = (mask & 0x040) != 0;
            int ral = (mask & 0x020) != 0;

            if (mask & 0x800) cpu->acc = 0;
            if (mask & 0x400) cpu->carry = 0;
            if (mask & 0x200) cpu->acc = (~cpu->acc) & 0xFF;
            if (mask & 0x100) cpu->carry ^= 1;
            if (mask & 0x080) {
                int sum = cpu->acc + 1;

                cpu->acc   = sum & 0xFF;
                cpu->carry = sum >> 8;
            }
            if (rar && !ral) {
                int new_carry = cpu->acc & 1;

                cpu->acc   = (cpu->carry << 7) | (cpu->acc >> 1);
                cpu->carry = new_carry;
            } else if (ral && !rar) {
                int new_carry = (cpu->acc >> 7) & 1;

                cpu->acc   = ((cpu->acc << 1) & 0xFF) | cpu->carry;
                cpu->carry = new_carry;
            }
            cpu->pc = next;
        } else {                                         /* skip */
            int test = ((mask & 0x800) && cpu->acc == 0)
                    || ((mask & 0x400) && (cpu->acc & 0x80) != 0)
                    || ((mask & 0x200) && cpu->carry == 1);
            int skip = (mask & 0x100) ? !test : test;

            cpu->pc = skip ? ((next + 2) & MASK12) : next;
            if (mask & 0x080) {
                cpu->halted = 1;
            }
        }
        break;
    }
    }
}

cpu8_result cpu8_run (cpu8 *cpu, long limit)
{
    while (!cpu->halted && cpu->steps < limit) {
        if (cpu->pc == 0 && cpu->steps > 0) {
            return CPU8_RESULT_MONITOR;
        }
        cpu8_step(cpu);
    }
    return cpu->halted ? CPU8_RESULT_HALT : CPU8_RESULT_LIMIT;
}

const char *cpu8_result_name (cpu8_result result)
{
    switch (result) {
    case CPU8_RESULT_MONITOR: return "monitor";
    case CPU8_RESULT_HALT:    return "halt";
    default:                  return "limit";
    }
}

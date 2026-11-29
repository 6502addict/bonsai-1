/* ----------------------------------------------------------------------------
 * board.c : the simulated machine around the cpu8 core, see board.h
 * ------------------------------------------------------------------------- */
#include <stdio.h>
#include <string.h>

#include "board.h"

/* ---- the font of the OLED text : the glyphs the test knows how to read ---- */
typedef struct { char character; uint8_t column[5]; } glyph;

static const glyph font[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}}, {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
    {'.', {0x00, 0x60, 0x60, 0x00, 0x00}}, {'=', {0x14, 0x14, 0x14, 0x14, 0x14}},
    {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}}, {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x42, 0x61, 0x51, 0x49, 0x46}}, {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
    {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}}, {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
    {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}}, {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}}, {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}}, {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}}, {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'m', {0x7C, 0x04, 0x18, 0x04, 0x78}}, {'g', {0x0C, 0x52, 0x52, 0x52, 0x3E}},
    {'h', {0x7F, 0x08, 0x04, 0x04, 0x78}}, {'a', {0x20, 0x54, 0x54, 0x54, 0x78}},
};
#define FONT_SIZE ((int)(sizeof(font) / sizeof(font[0])))

/* ---- SSD1306 commands : how many argument bytes follow --------------------- */
static int oled_argument_count (int command)
{
    switch (command) {
    case 0xD5: case 0xA8: case 0xD3: case 0x8D: case 0x20: case 0xDA:
    case 0x81: case 0xD9: case 0xDB:
        return 1;
    case 0x21: case 0x22:
        return 2;
    default:
        return 0;
    }
}

static void oled_do_command (board *b, int command, const int *args, int count)
{
    if (b->command_count < OLED_CMDS_MAX) {
        oled_command *entry = &b->commands[b->command_count++];

        entry->command = command;
        entry->count   = count;
        entry->args[0] = count > 0 ? args[0] : 0;
        entry->args[1] = count > 1 ? args[1] : 0;
    }
    if (command == 0x21) {
        b->col_start = args[0];
        b->col_end   = args[1];
        b->column    = b->col_start;
    } else if (command == 0x22) {
        b->page_start = args[0];
        b->page_end   = args[1];
        b->page       = b->page_start;
    } else if (command == 0xAF) {
        b->display_on = 1;
    }
}

static void oled_byte (board *b, int value)
{
    if (b->stream_is_data) {
        b->gram[b->page][b->column] = (uint8_t)value;
        b->column++;
        if (b->column > b->col_end) {
            b->column = b->col_start;
            b->page++;
            if (b->page > b->page_end) {
                b->page = b->page_start;
            }
        }
        return;
    }

    if (b->need > 0) {
        b->pending[b->pending_count++] = value;
        b->need--;
        if (b->need == 0) {
            oled_do_command(b, b->pending[0], &b->pending[1], b->pending_count - 1);
        }
        return;
    }

    {
        int command = value;
        int wanted;

        if (command >= 0x40 && command <= 0x7F) {
            command = 0x40;                              /* start line */
        }
        wanted = oled_argument_count(command);
        if (wanted > 0) {
            b->pending[0]    = value;
            b->pending_count = 1;
            b->need          = wanted;
        } else {
            oled_do_command(b, value, NULL, 0);
        }
    }
}

/* ---- the I2C bus : what the master does when the CPU writes a command ------ */
static void i2c_bus (board *b, int command)
{
    int ack = 1;

    if (command & 0x01) {                                /* START */
        b->mode   = I2C_ADDRESS;
        b->device = DEVICE_NONE;
    }

    if (command & 0x08) {                                /* WRITE one byte */
        int value = b->i2c_data;

        if (b->mode == I2C_ADDRESS) {
            if (b->has_bme && (value >> 1) == b->sensor_address) {
                b->device  = DEVICE_BME;
                b->reading = value & 1;
                b->mode    = b->reading ? I2C_READ : I2C_POINTER;
            } else if (b->has_oled && (value >> 1) == 0x3C) {
                b->device = DEVICE_OLED;
                b->mode   = I2C_CONTROL;
            } else {
                ack = 0;
            }
        } else if (b->device == DEVICE_BME) {
            if (b->mode == I2C_POINTER) {
                b->pointer = value;
                b->mode    = I2C_DATA;
            } else if (b->mode == I2C_DATA) {
                b->regs[b->pointer] = (uint8_t)value;
                if (b->reg_write_count < REG_WRITES_MAX) {
                    b->reg_writes[b->reg_write_count][0] = b->pointer;
                    b->reg_writes[b->reg_write_count][1] = value;
                    b->reg_write_count++;
                }
                b->pointer = (b->pointer + 1) & 0xFF;
            }
        } else if (b->device == DEVICE_OLED) {
            if (b->mode == I2C_CONTROL) {
                b->stream_is_data = (value & 0x40) != 0;
                b->mode           = I2C_STREAM;
            } else {
                oled_byte(b, value);
            }
        } else {
            ack = 0;
        }
    }

    if (command & 0x04) {                                /* READ one byte */
        if (b->device == DEVICE_BME && b->reading) {
            b->i2c_data = b->regs[b->pointer];
            b->pointer  = (b->pointer + 1) & 0xFF;
            b->bytes_read++;
        } else {
            b->i2c_data = 0xFF;
        }
    }

    if (command & 0x02) {                                /* STOP */
        b->device = DEVICE_NONE;
        b->mode   = I2C_IDLE;
        b->stops++;
    }

    b->nack = ack ? 0 : 1;
}

/* ---- the memory map -------------------------------------------------------- */
static int board_read (cpu8 *cpu, int address)
{
    board *b = (board *)cpu;

    address &= 0xFFF;

    if (address == 0xFF0) {                              /* UART status */
        if (b->key_at >= 0 && cpu->steps >= b->key_at) {
            b->key_pending = 1;
        }
        return 0x02 | (b->key_pending ? 1 : 0);          /* TDRE, RDRF */
    }
    if (address == 0xFF1 && b->key_pending) {            /* UART data */
        b->key_pending = 0;
        b->key_at      = -1;
        return 'x';
    }
    if (address == 0xFF4) {
        return b->i2c_command;
    }
    if (address == 0xFF5) {                              /* I2C status */
        b->status_reads++;
        if (b->busy_left > 0) {
            b->busy_left--;
            return 0x01 | (b->nack << 2);
        }
        return b->nack << 2;
    }
    if (address == 0xFF6) {
        return b->i2c_data;
    }
    if (address == 0xFF7) {
        return 71;                                       /* divider */
    }
    return cpu->memory[address];
}

static void board_write (cpu8 *cpu, int address, int value)
{
    board *b = (board *)cpu;

    address &= 0xFFF;
    value   &= 0xFF;

    if (address == 0xFF1) {
        if (b->uart_len < UART_OUT_SIZE - 1) {
            b->uart_out[b->uart_len++] = (char)value;
            b->uart_out[b->uart_len]   = '\0';
        }
    } else if (address == 0xFF4) {
        b->i2c_command = value;
        b->busy_left   = b->busy_polls;
        b->nack        = 0;
        i2c_bus(b, value);
    } else if (address == 0xFF6) {
        b->i2c_data = value;
    } else if (address >= 0xFF0) {
        /* other registers : nothing here */
    } else {
        cpu->memory[address] = (uint8_t)value;
    }
}

int board_init (board *b, const char *hex_path)
{
    memset(b, 0, sizeof(*b));
    cpu8_init(&b->cpu, board_read, board_write);
    b->key_at         = -1;
    b->busy_polls     = 3;
    b->sensor_address = 0x76;
    return cpu8_load_hex(&b->cpu, hex_path);
}

void board_set_raw_bytes (board *b, const uint8_t raw[6])
{
    memcpy(&b->regs[0xF7], raw, 6);
}

void board_add_bme (board *b, long adc_T, long adc_P, const bme_calibration *cal)
{
    const int values[12] = {
        cal->T1, cal->T2, cal->T3, cal->P1, cal->P2, cal->P3,
        cal->P4, cal->P5, cal->P6, cal->P7, cal->P8, cal->P9,
    };
    uint8_t raw[6];
    int i;

    b->has_bme = 1;
    b->regs[0xD0] = 0x60;                                /* chip id */
    for (i = 0; i < 12; i++) {                           /* 88..9F, little endian */
        b->regs[0x88 + 2 * i]     = (uint8_t)(values[i] & 0xFF);
        b->regs[0x88 + 2 * i + 1] = (uint8_t)((values[i] >> 8) & 0xFF);
    }
    raw[0] = (uint8_t)(adc_P >> 12);
    raw[1] = (uint8_t)((adc_P >> 4) & 0xFF);
    raw[2] = (uint8_t)((adc_P & 0xF) << 4);
    raw[3] = (uint8_t)(adc_T >> 12);
    raw[4] = (uint8_t)((adc_T >> 4) & 0xFF);
    raw[5] = (uint8_t)((adc_T & 0xF) << 4);
    board_set_raw_bytes(b, raw);
}

void board_add_oled (board *b)
{
    b->has_oled   = 1;
    b->col_end    = 127;
    b->page_end   = 3;
}

/* ---- reading the screen ---------------------------------------------------- */
static int pixel (const board *b, int x, int y)
{
    return (b->gram[y / 8][x] >> (y % 8)) & 1;
}

void board_screen_text (const board *b, char lines[3][40])
{
    static const int tops[3] = {0, 12, 24};
    int line, cell, x, row, length;

    for (line = 0; line < 3; line++) {
        int columns[OLED_COLUMNS];
        char *text = lines[line];

        for (x = 0; x < OLED_COLUMNS; x++) {
            columns[x] = 0;
            for (row = 0; row < 8; row++) {
                if (tops[line] + row < 32) {
                    columns[x] |= pixel(b, x, tops[line] + row) << row;
                }
            }
        }

        length = 0;
        for (cell = 0; cell < 21; cell++) {
            char found = '?';
            int g, same;

            for (g = 0; g < FONT_SIZE; g++) {
                same = 1;
                for (x = 0; x < 5; x++) {
                    if ((columns[6 * cell + x] & 0x7F) != font[g].column[x]) {
                        same = 0;
                    }
                }
                if (same) {
                    found = font[g].character;
                    break;
                }
            }
            text[length++] = found;
            if (columns[6 * cell + 5] != 0) {
                text[length++] = '!';
            }
        }
        while (length > 0 && text[length - 1] == ' ') {  /* rstrip */
            length--;
        }
        text[length] = '\0';
    }
}

int board_gap_rows_blank (const board *b)
{
    static const int rows[] = {7, 8, 9, 10, 11, 19, 20, 21, 22, 23, 31};
    size_t r;
    int x;

    for (r = 0; r < sizeof(rows) / sizeof(rows[0]); r++) {
        for (x = 0; x < OLED_COLUMNS; x++) {
            if (pixel(b, x, rows[r])) {
                return 0;
            }
        }
    }
    return 1;
}

void board_print_picture (const board *b, int columns)
{
    int x, y;

    for (y = 0; y < 32; y++) {
        for (x = 0; x < columns; x++) {
            putchar(pixel(b, x, y) ? '#' : '.');
        }
        putchar('\n');
    }
}

int board_count_window_commands (const board *b, int command, int a0, int a1)
{
    int i, count = 0;

    for (i = 0; i < b->command_count; i++) {
        if (b->commands[i].command == command
         && b->commands[i].args[0] == a0 && b->commands[i].args[1] == a1) {
            count++;
        }
    }
    return count;
}

/* ----------------------------------------------------------------------------
 * board.h : the simulated machine around the cpu8 core, for the tests
 *
 *   FF0  UART status   FF1  UART data          a key can be typed after a while
 *   FF4  I2C command   FF5  I2C status         FF6  I2C data   FF7  divider
 *   on the I2C bus     a BME280 (address 76) and an SSD1306 OLED (address 3C)
 *
 * The register layout is the one of the I2C master (mi2c_iface.vhd).
 * ------------------------------------------------------------------------- */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include "cpu8core.h"
#include "bme_ref.h"

#define UART_OUT_SIZE     8192
#define REG_WRITES_MAX    64
#define OLED_CMDS_MAX     8192
#define OLED_PAGES        4
#define OLED_COLUMNS      128

typedef enum { I2C_IDLE, I2C_ADDRESS, I2C_POINTER, I2C_DATA, I2C_READ,
               I2C_CONTROL, I2C_STREAM } i2c_mode;
typedef enum { DEVICE_NONE, DEVICE_BME, DEVICE_OLED } i2c_device;

typedef struct { int command; int args[2]; int count; } oled_command;

typedef struct board {
    cpu8 cpu;                          /* first member : a cpu8 * is a board * */

    /* UART : the text the program prints, and a key typed after key_at steps */
    char     uart_out[UART_OUT_SIZE];
    int      uart_len;
    long     key_at;                   /* -1 : nobody types */
    int      key_pending;

    /* I2C master */
    int      i2c_command;
    int      i2c_data;
    int      busy_left;
    int      busy_polls;
    int      nack;
    long     status_reads;

    /* the bus */
    i2c_device device;
    i2c_mode   mode;
    int      reading;
    int      stops;

    /* BME280 */
    int      has_bme;
    int      sensor_address;
    uint8_t  regs[256];
    int      pointer;
    int      bytes_read;
    int      reg_writes[REG_WRITES_MAX][2];    /* register, value */
    int      reg_write_count;

    /* SSD1306, 128 x 32, horizontal addressing */
    int      has_oled;
    uint8_t  gram[OLED_PAGES][OLED_COLUMNS];
    int      column, page;
    int      col_start, col_end, page_start, page_end;
    oled_command commands[OLED_CMDS_MAX];
    int      command_count;
    int      pending[4];               /* command waiting for its arguments */
    int      pending_count;
    int      need;                     /* arguments still to come */
    int      stream_is_data;
    int      display_on;
} board;

/* Load the .hex image, clear everything, no device on the bus. */
int  board_init (board *b, const char *hex_path);

/* Put a BME280 on the bus : chip id 60, raw values, calibration. */
void board_add_bme (board *b, long adc_T, long adc_P, const bme_calibration *cal);
/* The raw registers F7..FC given directly (bytes as the chip would send them). */
void board_set_raw_bytes (board *b, const uint8_t raw[6]);
void board_add_oled (board *b);

/* Text on the OLED, read back by matching the glyphs : 3 lines of 21 characters,
 * a '!' follows a character when its blank column is not blank. */
void board_screen_text (const board *b, char lines[3][40]);
int  board_gap_rows_blank (const board *b);
void board_print_picture (const board *b, int columns);
int  board_count_window_commands (const board *b, int command, int a0, int a1);

#endif

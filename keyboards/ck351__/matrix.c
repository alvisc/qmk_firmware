// Copyright 2026 alvisc
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "NuMicro.h"
#include "usb_main.h"

#ifdef CK351_DEBUG_RTT
#    include "SEGGER_RTT.h"
#endif

/*
 * CK351 optical matrix reconstructed from the original NUC121 firmware.
 *
 * 6 active-HIGH optical emitter rows x 22 active-HIGH sensor columns.
 * The original firmware scans one row at a time, waits briefly for the
 * optical path to settle, samples all 22 sensors, and switches the row off.
 *
 * QMK setup:
 *   rules.mk:  CUSTOM_MATRIX = lite
 *   config.h:  #define MATRIX_ROWS 6
 *              #define MATRIX_COLS 22
 */

#ifndef CK351_OPTICAL_SETTLE_US
#    define CK351_OPTICAL_SETTLE_US 64
#endif

#ifndef CK351_OPTICAL_INTERROW_US
#    define CK351_OPTICAL_INTERROW_US 0
#endif

/*
 * Original NUC121 firmware GPIO setup observed from the dump:
 *   - row/scan lines: push-pull outputs, driven LOW when idle
 *   - sensor columns: digital inputs, no pull-ups, no quasi mode
 */
#if MATRIX_ROWS != 6
#    error "CK351 optical matrix requires MATRIX_ROWS == 6"
#endif

#if MATRIX_COLS != 22
#    error "CK351 optical matrix requires MATRIX_COLS == 22"
#endif

#if MATRIX_COLS > 32
#    error "CK351 optical matrix requires a 32-bit matrix_row_t"
#endif

/* Include numpad Enter (row 4, column 21), which is missing from the JSON layout. */
const matrix_row_t matrix_mask[MATRIX_ROWS] = {
    0x0003BFFD, 0x003FBFFF, 0x003FBFFF, 0x001C3FFD, 0x003D2FFF, 0x0017BC4D,
};

/* Row order from the original firmware table at 0x000073d4. */
static const pin_t row_pins[MATRIX_ROWS] = {
    C5, /* row 0: function-key row */
    C4, /* row 1: number row */
    B4, /* row 2: Tab/QWERTY row */
    B5, /* row 3: Caps/ASDF row */
    B6, /* row 4: Shift/ZXCV row */
    B7, /* row 5: modifier/space row */
};

/* Column order from the original firmware table at 0x0000741c. */
static const pin_t col_pins[MATRIX_COLS] = {
    PAL_LINE(PE, 2), /* col  0 */
    C13, /* col  1 */
    C12, /* col  2 */
    C11, /* col  3 */
    C10, /* col  4 */
    PAL_LINE(PE, 1), /* col  5 */
    C9,  /* col  6 */
    C8,  /* col  7 */
    A15, /* col  8 */
    PAL_LINE(PE, 0), /* col  9 */
    A14, /* col 10 */
    A13, /* col 11 */
    A12, /* col 12 */
    D0,  /* col 13 */
    D1,  /* col 14 */
    D2,  /* col 15 */
    D3,  /* col 16 */
    D4,  /* col 17 */
    D5,  /* col 18 */
    B15, /* col 19 */
    F0,  /* col 20 */
    F1,  /* col 21 */
};

static inline void row_write(uint8_t row, bool high) {
    gpio_write_pin(row_pins[row], high);
}

static void all_rows_low(void) {
    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        row_write(row, false);
    }
}

static matrix_row_t read_columns(void) {
    matrix_row_t result = 0;

    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        /* Sensor signals were confirmed active HIGH with Tab/Q/W/E. */
        if (gpio_read_pin(col_pins[col])) {
            result |= ((matrix_row_t)1U << col);
        }
    }

    return result;
}

void matrix_init_custom(void) {

    CLK->AHBCLK |= CLK_AHBCLK_GPIOFCKEN_Msk;

#ifdef CK351_DEBUG_RTT

        SEGGER_RTT_Init();
        SEGGER_RTT_WriteString(0, "CK351 matrix RTT ready\r\n");

#endif


    /* Match the working CK351 pinmux: set only PB6/PB7 rows and PF0/PF1 columns. */
    SYS->GPB_MFPL =
        (SYS->GPB_MFPL & ~(SYS_GPB_MFPL_PB6MFP_Msk | SYS_GPB_MFPL_PB7MFP_Msk)) |
        SYS_GPB_MFPL_PB6MFP_GPIO | SYS_GPB_MFPL_PB7MFP_GPIO;
    SYS->GPF_MFPL =
        (SYS->GPF_MFPL & ~(SYS_GPF_MFPL_PF0MFP_Msk | SYS_GPF_MFPL_PF1MFP_Msk)) |
        SYS_GPF_MFPL_PF0MFP_GPIO | SYS_GPF_MFPL_PF1MFP_GPIO;

    /*
     * Original firmware pattern from the GPIO dump:
     *   1. Force all row outputs LOW before changing direction.
     *   2. Configure row lines as push-pull outputs.
     *   3. Configure sensor columns as plain digital inputs.
     *   4. Keep all column output latches LOW and do not enable pull-ups.
     */
    all_rows_low();

    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        gpio_set_pin_output(row_pins[row]);
    }

    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        /* Original FW config: sensor inputs, not quasi-bidirectional. */
        gpio_write_pin_low(col_pins[col]);
        gpio_set_pin_input(col_pins[col]);
    }

}

bool matrix_scan_custom(matrix_row_t current_matrix[]) {
    bool changed = false;
    const keypos_t wakeup_key = USB_SUSPEND_WAKEUP_KEY;
    const bool suspended = USB_DRIVER.state == USB_SUSPENDED;
    const uint8_t first_row = suspended ? wakeup_key.row : 0;
    const uint8_t end_row = suspended ? wakeup_key.row + 1 : MATRIX_ROWS;

    if (!suspended) {
        all_rows_low();
    }

    for (uint8_t row = first_row; row < end_row; ++row) {
        row_write(row, true);

#if CK351_OPTICAL_SETTLE_US > 0
        wait_us(CK351_OPTICAL_SETTLE_US);
#endif

        matrix_row_t sampled;
        if (suspended) {
            const matrix_row_t wakeup_bit = MATRIX_ROW_SHIFTER << wakeup_key.col;
            sampled = current_matrix[row] & ~wakeup_bit;
            if (gpio_read_pin(col_pins[wakeup_key.col])) {
                sampled |= wakeup_bit;
            }
        } else {
            sampled = read_columns();
        }

        /* Never leave an optical emitter enabled while QMK processes data. */
        row_write(row, false);

        if (sampled != current_matrix[row]) {
            current_matrix[row] = sampled;
            changed             = true;
        }

#if CK351_OPTICAL_INTERROW_US > 0
        wait_us(CK351_OPTICAL_INTERROW_US);
#endif
    }

    return changed;
}

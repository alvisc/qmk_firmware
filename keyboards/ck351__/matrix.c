// Copyright 2026 alvisc
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "NuMicro.h"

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
 *
 * NUC121 GPIO MODE field values, two bits per pin.
 */
#define CK351_GPIO_MODE_INPUT       0U
#define CK351_GPIO_MODE_OUTPUT      1U
#define CK351_GPIO_MODE_OPEN_DRAIN  2U
#define CK351_GPIO_MODE_QUASI       3U

#if MATRIX_ROWS != 6
#    error "CK351 optical matrix requires MATRIX_ROWS == 6"
#endif

#if MATRIX_COLS != 22
#    error "CK351 optical matrix requires MATRIX_COLS == 22"
#endif

#if MATRIX_COLS > 32
#    error "CK351 optical matrix requires a 32-bit matrix_row_t"
#endif

typedef struct {
    GPIO_T  *port;
    uint8_t  pin;
} ck351_gpio_t;

/* Row order from the original firmware table at 0x000073d4. */
static const ck351_gpio_t row_pins[MATRIX_ROWS] = {
    {PC, 5}, /* row 0: function-key row */
    {PC, 4}, /* row 1: number row */
    {PB, 4}, /* row 2: Tab/QWERTY row */
    {PB, 5}, /* row 3: Caps/ASDF row */
    {PB, 6}, /* row 4: Shift/ZXCV row */
    {PB, 7}, /* row 5: modifier/space row */
};

/* Column order from the original firmware table at 0x0000741c. */
static const ck351_gpio_t col_pins[MATRIX_COLS] = {
    {PE,  2}, /* col  0 */
    {PC, 13}, /* col  1 */
    {PC, 12}, /* col  2 */
    {PC, 11}, /* col  3 */
    {PC, 10}, /* col  4 */
    {PE,  1}, /* col  5 */
    {PC,  9}, /* col  6 */
    {PC,  8}, /* col  7 */
    {PA, 15}, /* col  8 */
    {PE,  0}, /* col  9 */
    {PA, 14}, /* col 10 */
    {PA, 13}, /* col 11 */
    {PA, 12}, /* col 12 */
    {PD,  0}, /* col 13 */
    {PD,  1}, /* col 14 */
    {PD,  2}, /* col 15 */
    {PD,  3}, /* col 16 */
    {PD,  4}, /* col 17 */
    {PD,  5}, /* col 18 */
    {PB, 15}, /* col 19 */
    {PF,  0}, /* col 20 */
    {PF,  1}, /* col 21 */
};

static inline uint32_t pin_mask(uint8_t pin) {
    return 1UL << pin;
}

/*
 * QMK's NUC121 headers provide PIN_MODE_* constants but do not expose the
 * vendor BSP function GPIO_SetMode(). Each GPIO pin occupies two bits in
 * GPIO_T::MODE, so configure the mode directly.
 */
static inline void gpio_set_mode(GPIO_T *port, uint8_t pin, uint32_t mode) {
    const uint32_t shift = (uint32_t)pin * 2U;
    const uint32_t mask  = 0x3UL << shift;

    port->MODE = (port->MODE & ~mask) | ((mode & 0x3UL) << shift);
}

static inline void row_write(uint8_t row, bool high) {
    const ck351_gpio_t *gpio = &row_pins[row];

    /* DOUT avoids a read-modify-write on the complete PIN register. */
    if (high) {
        gpio->port->DOUT |= pin_mask(gpio->pin);
    } else {
        gpio->port->DOUT &= ~pin_mask(gpio->pin);
    }
}

static void all_rows_low(void) {
    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        row_write(row, false);
    }
}

static matrix_row_t read_columns(void) {
    matrix_row_t result = 0;

    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        const ck351_gpio_t *gpio = &col_pins[col];

        /* Sensor signals were confirmed active HIGH with Tab/Q/W/E. */
        if ((gpio->port->PIN & pin_mask(gpio->pin)) != 0) {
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
        const ck351_gpio_t *gpio = &row_pins[row];
        gpio_set_mode(gpio->port, gpio->pin, CK351_GPIO_MODE_OUTPUT);
    }

    for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
        const ck351_gpio_t *gpio = &col_pins[col];

        /* Original FW config: sensor inputs, not quasi-bidirectional. */
        gpio->port->DOUT &= ~pin_mask(gpio->pin);
        gpio_set_mode(gpio->port, gpio->pin, CK351_GPIO_MODE_INPUT);
    }

}

bool matrix_scan_custom(matrix_row_t current_matrix[]) {
    bool changed = false;

    /* Match the original firmware pattern: force all rows low before scanning. */
    all_rows_low();

    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        row_write(row, true);

#if CK351_OPTICAL_SETTLE_US > 0
        wait_us(CK351_OPTICAL_SETTLE_US);
#endif

        matrix_row_t sampled = read_columns();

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

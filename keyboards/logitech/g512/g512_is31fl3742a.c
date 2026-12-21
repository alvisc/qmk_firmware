/* Copyright 2017 Jason Williams
 * Copyright 2018 Jack Humbert
 * Copyright 2018 Yiancar
 * Copyright 2020 MelGeek
 * Copyright 2021 MasterSpoon
 * Copyright 2026 alvisc
 *
 * Fork of drivers/led/issi/is31fl3742a.c for the Logitech G512.
 *
 * Differences to the stock driver:
 *   - every IS31FL3742A instance has its own ChibiOS I2CDriver
 *     (driver 0 -> I2CD1, driver 1 -> I2CD2); QMK's i2c_master is not used
 *   - the I2C peripherals and their pins are set up here
 *   - the SDB pin is shared by both chips
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "g512_is31fl3742a.h"
#include "rgb_matrix_drivers.h"
#include "hal.h"
#include "gpio.h"
#include "wait.h"
#include "print.h"
#include <string.h>

#define IS31FL3742A_PWM_REGISTER_COUNT 180
#define IS31FL3742A_SCALING_REGISTER_COUNT 180

/* ---- Board defaults (override in config.h) ----------------------------- */

#ifndef G512_I2C1_SCL_PIN
#    define G512_I2C1_SCL_PIN B6
#endif
#ifndef G512_I2C1_SDA_PIN
#    define G512_I2C1_SDA_PIN B7
#endif
#ifndef G512_I2C2_SCL_PIN
#    define G512_I2C2_SCL_PIN B10
#endif
#ifndef G512_I2C2_SDA_PIN
#    define G512_I2C2_SDA_PIN B11
#endif

/* Alternate function of I2C1/I2C2 pins on STM32L1xx */
#ifndef G512_I2C_PIN_AF
#    define G512_I2C_PIN_AF 4
#endif

#ifndef G512_I2C_CLOCK_SPEED
#    define G512_I2C_CLOCK_SPEED 400000
#endif

#ifndef G512_IS31FL3742A_ADDR_0
#    define G512_IS31FL3742A_ADDR_0 IS31FL3742A_I2C_ADDRESS_VCC // driver 0: I2C1, left
#endif
#ifndef G512_IS31FL3742A_ADDR_1
#    define G512_IS31FL3742A_ADDR_1 IS31FL3742A_I2C_ADDRESS_GND // driver 1: I2C2, right
#endif

#ifndef IS31FL3742A_I2C_TIMEOUT
#    define IS31FL3742A_I2C_TIMEOUT 100
#endif

#ifndef IS31FL3742A_I2C_PERSISTENCE
#    define IS31FL3742A_I2C_PERSISTENCE 0
#endif

#ifndef IS31FL3742A_CONFIGURATION
#    define IS31FL3742A_CONFIGURATION 0x31
#endif

#ifndef IS31FL3742A_PWM_FREQUENCY
#    define IS31FL3742A_PWM_FREQUENCY IS31FL3742A_PWM_FREQUENCY_29K_HZ
#endif

#ifndef IS31FL3742A_SW_PULLDOWN
#    define IS31FL3742A_SW_PULLDOWN IS31FL3742A_PDR_8K_OHM
#endif

#ifndef IS31FL3742A_CS_PULLUP
#    define IS31FL3742A_CS_PULLUP IS31FL3742A_PUR_8K_OHM
#endif

#ifndef IS31FL3742A_GLOBAL_CURRENT
#    define IS31FL3742A_GLOBAL_CURRENT 0xFF
#endif

/* ---- Per-chip state ---------------------------------------------------- */

static I2CDriver *const i2c_buses[IS31FL3742A_DRIVER_COUNT] = {&I2CD1, &I2CD2};

static const uint8_t i2c_addresses[IS31FL3742A_DRIVER_COUNT] = {G512_IS31FL3742A_ADDR_0, G512_IS31FL3742A_ADDR_1};

static const I2CConfig i2c_config = {
    .op_mode     = OPMODE_I2C,
    .clock_speed = G512_I2C_CLOCK_SPEED,
    .duty_cycle  = FAST_DUTY_CYCLE_2,
};

typedef struct is31fl3742a_driver_t {
    uint8_t pwm_buffer[IS31FL3742A_PWM_REGISTER_COUNT];
    bool    pwm_buffer_dirty;
    uint8_t scaling_buffer[IS31FL3742A_SCALING_REGISTER_COUNT];
    bool    scaling_buffer_dirty;
} is31fl3742a_driver_t;

static is31fl3742a_driver_t driver_buffers[IS31FL3742A_DRIVER_COUNT];

/* ---- Low level I2C ----------------------------------------------------- */

/* Writes `len` (<= 30) bytes starting at register `reg` of chip `index`. */
static bool is31fl3742a_write_block(uint8_t index, uint8_t reg, const uint8_t *data, uint8_t len) {
    uint8_t    buf[1 + 30];
    I2CDriver *bus = i2c_buses[index];

    buf[0] = reg;
    memcpy(&buf[1], data, len);

#if IS31FL3742A_I2C_PERSISTENCE > 0
    for (uint8_t attempt = 0; attempt < IS31FL3742A_I2C_PERSISTENCE; attempt++) {
#endif
        msg_t status = i2cMasterTransmitTimeout(bus, i2c_addresses[index], buf, len + 1, NULL, 0, TIME_MS2I(IS31FL3742A_I2C_TIMEOUT));
        if (status == MSG_OK) {
            return true;
        }
        if (status == MSG_TIMEOUT) {
            // Bus is stuck, restart the peripheral (recommended by ChibiOS).
            i2cStop(bus);
            i2cStart(bus, &i2c_config);
        }
#if IS31FL3742A_I2C_PERSISTENCE > 0
    }
#endif
    return false;
}

void is31fl3742a_write_register(uint8_t index, uint8_t reg, uint8_t data) {
    is31fl3742a_write_block(index, reg, &data, 1);
}

void is31fl3742a_select_page(uint8_t index, uint8_t page) {
    is31fl3742a_write_register(index, IS31FL3742A_REG_COMMAND_WRITE_LOCK, IS31FL3742A_COMMAND_WRITE_LOCK_MAGIC);
    is31fl3742a_write_register(index, IS31FL3742A_REG_COMMAND, page);
}

static void g512_i2c_init(void) {
    palSetLineMode(G512_I2C1_SCL_PIN, PAL_MODE_ALTERNATE(G512_I2C_PIN_AF) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);
    palSetLineMode(G512_I2C1_SDA_PIN, PAL_MODE_ALTERNATE(G512_I2C_PIN_AF) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);
    palSetLineMode(G512_I2C2_SCL_PIN, PAL_MODE_ALTERNATE(G512_I2C_PIN_AF) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);
    palSetLineMode(G512_I2C2_SDA_PIN, PAL_MODE_ALTERNATE(G512_I2C_PIN_AF) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);

    for (uint8_t i = 0; i < IS31FL3742A_DRIVER_COUNT; i++) {
        i2cStart(i2c_buses[i], &i2c_config);
    }
}

/* ---- Driver ------------------------------------------------------------ */

void is31fl3742a_write_pwm_buffer(uint8_t index) {
    // Assumes page 0 is already selected.
    // Transmit PWM registers in 6 transfers of 30 bytes.
    for (uint8_t i = 0; i < IS31FL3742A_PWM_REGISTER_COUNT; i += 30) {
        is31fl3742a_write_block(index, i, driver_buffers[index].pwm_buffer + i, 30);
    }
}

void is31fl3742a_init_drivers(void) {
    g512_i2c_init();

#if defined(IS31FL3742A_SDB_PIN)
    // One SDB line for both chips.
    gpio_set_pin_output(IS31FL3742A_SDB_PIN);
    gpio_write_pin_high(IS31FL3742A_SDB_PIN);
#endif

    for (uint8_t i = 0; i < IS31FL3742A_DRIVER_COUNT; i++) {
        is31fl3742a_init(i);
    }

    for (int i = 0; i < IS31FL3742A_LED_COUNT; i++) {
        is31fl3742a_set_scaling_register(i, 0xFF, 0xFF, 0xFF);
    }

    for (uint8_t i = 0; i < IS31FL3742A_DRIVER_COUNT; i++) {
        is31fl3742a_update_scaling_registers(i);
    }
}

void is31fl3742a_init(uint8_t index) {
    // In order to avoid the LEDs being driven with garbage data
    // in the LED driver's PWM registers, shutdown is enabled last.
    // Set up the mode and other settings, clear the PWM registers,
    // then disable software shutdown.

    is31fl3742a_select_page(index, IS31FL3742A_COMMAND_SCALING);

    // Turn off all LEDs.
    for (uint8_t i = 0; i < IS31FL3742A_SCALING_REGISTER_COUNT; i++) {
        is31fl3742a_write_register(index, i, 0x00);
    }

    is31fl3742a_select_page(index, IS31FL3742A_COMMAND_PWM);

    for (uint8_t i = 0; i < IS31FL3742A_PWM_REGISTER_COUNT; i++) {
        is31fl3742a_write_register(index, i, 0x00);
    }

    is31fl3742a_select_page(index, IS31FL3742A_COMMAND_FUNCTION);

    is31fl3742a_write_register(index, IS31FL3742A_FUNCTION_REG_PULLDOWNUP, (IS31FL3742A_SW_PULLDOWN << 4) | IS31FL3742A_CS_PULLUP);
    is31fl3742a_write_register(index, IS31FL3742A_FUNCTION_REG_GLOBAL_CURRENT, IS31FL3742A_GLOBAL_CURRENT);
    is31fl3742a_write_register(index, IS31FL3742A_FUNCTION_REG_PWM_FREQUENCY, (IS31FL3742A_PWM_FREQUENCY & 0b0111));
    is31fl3742a_write_register(index, IS31FL3742A_FUNCTION_REG_CONFIGURATION, IS31FL3742A_CONFIGURATION);

    // Wait 10ms to ensure the device has woken up.
    wait_ms(10);
}

void is31fl3742a_set_color(int index, uint8_t red, uint8_t green, uint8_t blue) {
    is31fl3742a_led_t led;

    if (index >= 0 && index < IS31FL3742A_LED_COUNT) {
        memcpy_P(&led, (&g_is31fl3742a_leds[index]), sizeof(led));

        if (driver_buffers[led.driver].pwm_buffer[led.r] == red && driver_buffers[led.driver].pwm_buffer[led.g] == green && driver_buffers[led.driver].pwm_buffer[led.b] == blue) {
            return;
        }

        driver_buffers[led.driver].pwm_buffer[led.r] = red;
        driver_buffers[led.driver].pwm_buffer[led.g] = green;
        driver_buffers[led.driver].pwm_buffer[led.b] = blue;
        driver_buffers[led.driver].pwm_buffer_dirty  = true;
    }
}

void is31fl3742a_set_color_all(uint8_t red, uint8_t green, uint8_t blue) {
    for (int i = 0; i < IS31FL3742A_LED_COUNT; i++) {
        is31fl3742a_set_color(i, red, green, blue);
    }
}

void is31fl3742a_set_scaling_register(uint8_t index, uint8_t red, uint8_t green, uint8_t blue) {
    is31fl3742a_led_t led;
    memcpy_P(&led, (&g_is31fl3742a_leds[index]), sizeof(led));

    driver_buffers[led.driver].scaling_buffer[led.r] = red;
    driver_buffers[led.driver].scaling_buffer[led.g] = green;
    driver_buffers[led.driver].scaling_buffer[led.b] = blue;
    driver_buffers[led.driver].scaling_buffer_dirty  = true;
}

void is31fl3742a_update_pwm_buffers(uint8_t index) {
    if (driver_buffers[index].pwm_buffer_dirty) {
        is31fl3742a_select_page(index, IS31FL3742A_COMMAND_PWM);

        is31fl3742a_write_pwm_buffer(index);

        driver_buffers[index].pwm_buffer_dirty = false;
    }
}

void is31fl3742a_update_scaling_registers(uint8_t index) {
    if (driver_buffers[index].scaling_buffer_dirty) {
        is31fl3742a_select_page(index, IS31FL3742A_COMMAND_SCALING);

        for (uint8_t i = 0; i < IS31FL3742A_SCALING_REGISTER_COUNT; i += 30) {
            is31fl3742a_write_block(index, i, driver_buffers[index].scaling_buffer + i, 30);
        }

        driver_buffers[index].scaling_buffer_dirty = false;
    }
}

void is31fl3742a_flush(void) {
    for (uint8_t i = 0; i < IS31FL3742A_DRIVER_COUNT; i++) {
        is31fl3742a_update_pwm_buffers(i);
    }
}

/* ---- RGB matrix driver hook (RGB_MATRIX_DRIVER = custom) --------------- */

const rgb_matrix_driver_t rgb_matrix_driver = {
    .init          = is31fl3742a_init_drivers,
    .flush         = is31fl3742a_flush,
    .set_color     = is31fl3742a_set_color,
    .set_color_all = is31fl3742a_set_color_all,
};

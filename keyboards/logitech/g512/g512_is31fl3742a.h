/* Copyright 2017 Jason Williams
 * Copyright 2018 Jack Humbert
 * Copyright 2018 Yiancar
 * Copyright 2020 MelGeek
 * Copyright 2021 MasterSpoon
 * Copyright 2026 alvisc
 *
 * Fork of drivers/led/issi/is31fl3742a.h for the Logitech G512:
 * two IS31FL3742A on two separate I2C buses (I2C1 / I2C2), shared SDB pin.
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

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "progmem.h"
#include "util.h"

/* ---- Chip registers ---------------------------------------------------- */

#define IS31FL3742A_REG_COMMAND 0xFD
#define IS31FL3742A_REG_COMMAND_WRITE_LOCK 0xFE
#define IS31FL3742A_COMMAND_WRITE_LOCK_MAGIC 0xC5

#define IS31FL3742A_COMMAND_PWM 0x00
#define IS31FL3742A_COMMAND_SCALING 0x02
#define IS31FL3742A_COMMAND_FUNCTION 0x04

#define IS31FL3742A_FUNCTION_REG_CONFIGURATION 0x00
#define IS31FL3742A_FUNCTION_REG_GLOBAL_CURRENT 0x01
#define IS31FL3742A_FUNCTION_REG_PULLDOWNUP 0x02
#define IS31FL3742A_FUNCTION_REG_PWM_FREQUENCY 0x36
#define IS31FL3742A_FUNCTION_REG_RESET 0x3F

/* 7-bit I2C addresses (as expected by ChibiOS, NOT shifted) */
#define IS31FL3742A_I2C_ADDRESS_GND 0x30
#define IS31FL3742A_I2C_ADDRESS_SCL 0x31
#define IS31FL3742A_I2C_ADDRESS_SDA 0x32
#define IS31FL3742A_I2C_ADDRESS_VCC 0x33

#define IS31FL3742A_PDR_0_OHM 0b000
#define IS31FL3742A_PDR_0K5_OHM 0b001
#define IS31FL3742A_PDR_1K_OHM 0b010
#define IS31FL3742A_PDR_2K_OHM 0b011
#define IS31FL3742A_PDR_4K_OHM 0b100
#define IS31FL3742A_PDR_8K_OHM 0b101
#define IS31FL3742A_PDR_16K_OHM 0b110
#define IS31FL3742A_PDR_32K_OHM 0b111

#define IS31FL3742A_PUR_0_OHM 0b000
#define IS31FL3742A_PUR_0K5_OHM 0b001
#define IS31FL3742A_PUR_1K_OHM 0b010
#define IS31FL3742A_PUR_2K_OHM 0b011
#define IS31FL3742A_PUR_4K_OHM 0b100
#define IS31FL3742A_PUR_8K_OHM 0b101
#define IS31FL3742A_PUR_16K_OHM 0b110
#define IS31FL3742A_PUR_32K_OHM 0b111

#define IS31FL3742A_PWM_FREQUENCY_29K_HZ 0b0000
#define IS31FL3742A_PWM_FREQUENCY_3K6_HZ 0b0011
#define IS31FL3742A_PWM_FREQUENCY_1K8_HZ 0b0111
#define IS31FL3742A_PWM_FREQUENCY_900_HZ 0b1011

/* ---- Board configuration (normally set in config.h) -------------------- */

#define IS31FL3742A_DRIVER_COUNT 2
#define IS31FL3742A_LED_COUNT RGB_MATRIX_LED_COUNT

/* Register offset (0..179) of CSx on SWy; sw = 1..6, cs = 1..30 */
#define IS31FL3742A_REG(sw, cs) ((((sw)-1) * 30) + ((cs)-1))

/* ---- LED map ----------------------------------------------------------- */

typedef struct is31fl3742a_led_t {
    uint8_t driver : 2; // 0 = I2C1 / left, 1 = I2C2 / right
    uint8_t r;
    uint8_t g;
    uint8_t b;
} PACKED is31fl3742a_led_t;

extern const is31fl3742a_led_t PROGMEM g_is31fl3742a_leds[IS31FL3742A_LED_COUNT];

/* ---- API --------------------------------------------------------------- */

void is31fl3742a_init_drivers(void);
void is31fl3742a_init(uint8_t index);
void is31fl3742a_write_register(uint8_t index, uint8_t reg, uint8_t data);
void is31fl3742a_select_page(uint8_t index, uint8_t page);

void is31fl3742a_set_color(int index, uint8_t red, uint8_t green, uint8_t blue);
void is31fl3742a_set_color_all(uint8_t red, uint8_t green, uint8_t blue);

void is31fl3742a_set_scaling_register(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);

void is31fl3742a_update_pwm_buffers(uint8_t index);
void is31fl3742a_update_scaling_registers(uint8_t index);

void is31fl3742a_flush(void);

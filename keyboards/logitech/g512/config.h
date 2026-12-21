/* Copyright 2026 alvisc
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

/* Two IS31FL3742A on two separate I2C buses, handled by g512_is31fl3742a.c
 * (RGB_MATRIX_DRIVER = custom). QMK's i2c_master is not used.
 *
 *   driver 0: I2C1 (PB6 SCL / PB7 SDA), ADDR=VCC -> 0x33, left half
 *   driver 1: I2C2 (PB10 SCL / PB11 SDA), ADDR=GND -> 0x30, right half
 *   SDB: PB2, shared by both chips
 */
#define G512_I2C1_SCL_PIN B6
#define G512_I2C1_SDA_PIN B7
#define G512_I2C2_SCL_PIN B10
#define G512_I2C2_SDA_PIN B11

#define G512_IS31FL3742A_ADDR_0 0x33
#define G512_IS31FL3742A_ADDR_1 0x30

#define IS31FL3742A_SDB_PIN B2

/* Uncomment to light only one LED index in red (see g512.c) when measuring
 * the LED <-> key / chip mapping. */
// #define G512_LED_TEST_INDEX 0

#define DYNAMIC_KEYMAP_MACRO_COUNT 6

#define STM32_ONBOARD_EEPROM_SIZE 4096

#define RGB_MATRIX_MAXIMUM_BRIGHTNESS 230

#define RGB_MATRIX_TIMEOUT 300000

//#define RGB_DISABLE_WHEN_USB_SUSPENDED

#define RGB_MATRIX_SLEEP

/* Reactive effects: track key presses and enable a moderate set of effects.
 * The STM32L100R8 only has 64 KB flash, so every effect counts. */
#define RGB_MATRIX_KEYPRESSES

#define ENABLE_RGB_MATRIX_SOLID_REACTIVE_SIMPLE
#define ENABLE_RGB_MATRIX_SOLID_REACTIVE
#define ENABLE_RGB_MATRIX_SOLID_REACTIVE_WIDE
#define ENABLE_RGB_MATRIX_SOLID_REACTIVE_CROSS
#define ENABLE_RGB_MATRIX_SOLID_REACTIVE_NEXUS
#define ENABLE_RGB_MATRIX_SPLASH
#define ENABLE_RGB_MATRIX_SOLID_SPLASH

#define ENABLE_RGB_MATRIX_SOLID_COLOR
#define ENABLE_RGB_MATRIX_BREATHING
#define ENABLE_RGB_MATRIX_CYCLE_ALL
#define ENABLE_RGB_MATRIX_RAINBOW_MOVING_CHEVRON
#define ENABLE_RGB_MATRIX_RAINBOW_BEACON
#define ENABLE_RGB_MATRIX_RAINBOW_PINWHEELS

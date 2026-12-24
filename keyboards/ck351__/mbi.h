// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "gpio.h"

#define MBI_NUM_DRIVER 3
#define MBI_NUM_CHANNELS 16
#define MBI_NUM_LED_GPIO_PINS 8
#define MBI_SHIFT_REG_WIDTH 16
#define MBI_SHIFT_REG_MSB_MASK 0x8000U
#define MBI_LED_COUNT 128

#define MBI_LED_CAPS_INDICATOR 105
#define MBI_LED_NUM_INDICATOR 106
#define MBI_LED_CONTEXT_KEY 107
#define MBI_LED_SCROLL_INDICATOR 115

#define MBI_MACRO_SLOTS CK351_MACRO_SLOTS
#define MBI_MACRO_MAX_LENGTH CK351_MACRO_MAX_LENGTH

#define MBI_RED_CH 0
#define MBI_GREEN_CH 1
#define MBI_BLUE_CH 2
#define MBI_UNUSED_CH 0xFF

#define MBI_NOPS (40 / (1000000000L / (CPU_CLOCK / 3)))
#define mbi_io_wait \
    do { \
        for (int mbi_wait_index = 0; mbi_wait_index < MBI_NOPS; mbi_wait_index++) { \
            __asm__ volatile("nop\n\t" "nop\n\t" "nop\n\t"); \
        } \
    } while (0)


#ifndef CK351_PALETTE_PROFILES
#    define CK351_PALETTE_PROFILES 4
#endif

bool mbi_save_host_colors_profile(uint8_t profile);
bool mbi_load_palette_profile(uint8_t profile);
uint8_t mbi_get_active_profile(void);

// Lesezugriff fuer die Raw-HID-Konfigurationsabfrage
#define MBI_COLOR_SOURCE_LIVE 0xFFU
bool mbi_host_override_active(void);
uint8_t mbi_get_valid_profiles(void);
bool mbi_read_colors(uint8_t source, uint8_t start, uint8_t count, uint8_t *rgb);
bool mbi_read_macro(uint8_t slot, uint8_t *length, uint8_t *text);
void mbi_next_palette_profile(void);


void mbi_init(void);
void mbi_suspend(void);
void mbi_resume(void);
void mbi_scan_frame(void);
void mbi_housekeeping(void);
uint32_t mbi_debug_value(uint32_t selector);
void mbi_set_color(int index, uint8_t red, uint8_t green, uint8_t blue);
void mbi_set_color_all(uint8_t red, uint8_t green, uint8_t blue);
void mbi_flush(void);
void mbi_set_host_override(bool enabled);
bool mbi_save_host_colors(void);
bool mbi_saved_palette_active(void);
bool mbi_get_saved_color(uint8_t index, uint8_t *red, uint8_t *green, uint8_t *blue);
bool mbi_save_macro(uint8_t slot, const uint8_t *text, uint8_t length);
bool mbi_type_macro(uint8_t slot);
void mbi_host_set_color(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);
void mbi_host_set_color_all(uint8_t red, uint8_t green, uint8_t blue);
void mbi_host_flush(void);
void mbi_shift_data(uint16_t data, uint8_t shift_amount);
void mbi_shift_data_instr(uint16_t data, uint8_t shift_amount, uint8_t instruction);

typedef struct {
    uint8_t color_channel;
    uint8_t color_index;
} mbi_channel_t;

extern const uint8_t g_mbi_led_matrix_co[MBI_NUM_LED_GPIO_PINS][MBI_NUM_CHANNELS];
extern const mbi_channel_t g_mbi_channels[MBI_NUM_DRIVER][MBI_NUM_CHANNELS];

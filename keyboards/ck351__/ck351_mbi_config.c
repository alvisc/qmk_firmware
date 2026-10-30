// Copyright 2026 Michael Schlegel
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mbi.h"
#include "rgb_matrix.h"

led_config_t g_led_config = {
    .matrix_co = {
        [0 ... MATRIX_ROWS - 1] = {[0 ... MATRIX_COLS - 1] = NO_LED},
    },
    .point = {[0 ... MBI_LED_COUNT - 1] = {0, 0}},
    .flags = {[0 ... MBI_LED_COUNT - 1] = LED_FLAG_ALL},
};

const uint8_t g_mbi_led_matrix_co[MBI_NUM_LED_GPIO_PINS][MBI_NUM_CHANNELS] = {
    {  16,  18,  20,  22,  24,  26,  28,  30,  32,  33,  35, 0xFF,   0,   4,   7, 0xFF },
    {  17,  19,  21,  23,  25,  27,  29,  31, 0xFF,  34,  36,  75,   1,   5,   8, 0xFF },
    {  37,  39,  41,  76,  45,  47,  49,  51,  53,  54,  56,  93,   2,   6,   9, MBI_LED_CAPS_INDICATOR },
    {  38,  40,  42,  44,  46,  48,  50,  52,  10,  55,  57,  92,   3,  15, MBI_LED_NUM_INDICATOR, 0xFF },
    {  58,  60,  62,  64,  66,  68,  70,  98,  11,  71,  73,  94, 0xFF, 0xFF, 0xFF,  97 },
    {  59,  61,  63,  65,  67,  69, 0xFF, 0xFF,  87,  12,  72,  91,  95, 0xFF, 0xFF, 0xFF },
    {  74,  77,  79,  81,  83,  85,  99, 101, 102,  88,  90,  96,  13, 0xFF, 0xFF, 0xFF },
    {  43,  78,  80,  82,  84,  86, 0xFF, 100, 103,  89, 104, MBI_LED_SCROLL_INDICATOR,  14, 0xFF, 0xFF, 0xFF },
};

const mbi_channel_t g_mbi_channels[MBI_NUM_DRIVER][MBI_NUM_CHANNELS] = {
    {
        { MBI_RED_CH, 0 }, { MBI_RED_CH, 1 }, { MBI_RED_CH, 2 }, { MBI_RED_CH, 3 },
        { MBI_RED_CH, 4 }, { MBI_RED_CH, 5 }, { MBI_RED_CH, 6 }, { MBI_RED_CH, 7 },
        { MBI_RED_CH, 8 }, { MBI_RED_CH, 9 }, { MBI_RED_CH, 10 }, { MBI_RED_CH, 11 },
        { MBI_RED_CH, 12 }, { MBI_RED_CH, 13 }, { MBI_RED_CH, 14 }, { MBI_RED_CH, 15 },
    },
    {
        { MBI_GREEN_CH, 0 }, { MBI_GREEN_CH, 1 }, { MBI_GREEN_CH, 2 }, { MBI_GREEN_CH, 3 },
        { MBI_GREEN_CH, 4 }, { MBI_GREEN_CH, 5 }, { MBI_GREEN_CH, 6 }, { MBI_GREEN_CH, 7 },
        { MBI_GREEN_CH, 8 }, { MBI_GREEN_CH, 9 }, { MBI_GREEN_CH, 10 }, { MBI_GREEN_CH, 11 },
        { MBI_GREEN_CH, 12 }, { MBI_GREEN_CH, 13 }, { MBI_GREEN_CH, 14 }, { MBI_GREEN_CH, 15 },
    },
    {
        { MBI_BLUE_CH, 0 }, { MBI_BLUE_CH, 1 }, { MBI_BLUE_CH, 2 }, { MBI_BLUE_CH, 3 },
        { MBI_BLUE_CH, 4 }, { MBI_BLUE_CH, 5 }, { MBI_BLUE_CH, 6 }, { MBI_BLUE_CH, 7 },
        { MBI_BLUE_CH, 8 }, { MBI_BLUE_CH, 9 }, { MBI_BLUE_CH, 10 }, { MBI_BLUE_CH, 11 },
        { MBI_BLUE_CH, 12 }, { MBI_BLUE_CH, 13 }, { MBI_BLUE_CH, 14 }, { MBI_BLUE_CH, 15 },
    },
};
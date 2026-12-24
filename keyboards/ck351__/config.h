#pragma once

#ifndef CPU_CLOCK
#    define CPU_CLOCK 48000000UL
#endif

//#include "config_common.h"

// ---------------------------------------------------------------------------
// USB
// ---------------------------------------------------------------------------
//#define VENDOR_ID       0x0C45
//#define PRODUCT_ID      0x8006
//#define DEVICE_VER      0x0001
//#define MANUFACTURER    "CK"
//#define PRODUCT         "CK351"

// ---------------------------------------------------------------------------
// Matrix (Tasten)
// ---------------------------------------------------------------------------
#define MATRIX_ROWS     6
#define MATRIX_COLS     22
#define MATRIX_MASKED
#define USB_SUSPEND_WAKEUP_KEY { .row = 0, .col = 17 } // Pause
/* wait_us() rounds to ChibiOS ticks (10 kHz here); 150 us requests two ticks. */
#define CK351_OPTICAL_SETTLE_US 150

/* The CK351 optical matrix is scanned by custom software in matrix.c. */
#define MATRIX_ROW_PINS \
    { C5, C4, B4, B5, B6, B7 }
#define MATRIX_COL_PINS \
    { E2, C13, C12, C11, C10, E1, C9, C8, A15, E0, A14, A13, A12, D0, D1, D2, D3, D4, D5, B15, F0, F1 }

#define DIODE_DIRECTION COL2ROW

// ---------------------------------------------------------------------------
// MBI-Treiber (LED-Ansteuerung)
// ---------------------------------------------------------------------------

// LED-Typ
#define MBI_LED_TYPE                    MBI_LED_TYPE_RGB

// Chip-Anzahl und Kanalbreiten
#define MBI_NUM_DRIVER                  3       // 3 Chips in Kaskade
#define MBI_NUM_CHANNELS                16      // 16 Kanäle pro Chip
#define MBI_NUM_LED_GPIO_PINS           8       // 8 MUX-Gruppen
#define MBI_SHIFT_REG_WIDTH             16      // 16-Bit PWM pro Kanal

// 108 bekannte LEDs plus 20 Probe-Slots für unzugeordnete MUX-Kanäle.
#define MBI_LED_COUNT                   128

// MBI5042-Kommandos
#define MBI_DATA_LATCH                  1
#define MBI_GLOBAL_LATCH                3
#define MBI_READ_CONFIGURATION          5
#define MBI_WRITE_CONFIGURATION         11
#define MBI_RESET_PWM_COUNTER           13
#define MBI_ENABLE_WRITE_CONFIGURATION  15

// Registerwert, den der MBI-Startpfad an alle drei Treiber schreibt.
#define MBI_CONFIGURATION               0x2A50


// LED-Matrix-Ausrichtung
#define MBI_LED_DIRECTION               COL2ROW
#define MBI_LED_GPIO_ACTIVE_STATE       LOW

// Pins
#define MBI_SDI_PIN                     D10     // PD10
#define MBI_DCLK_PIN                    D9      // PD9
#define MBI_LE_PIN                      B13     // PB13
#define MBI_GCLK_PIN                    B14     // PB14 (BPWM1_CH0)
#define MBIA5042_PWRCTRL_PIN             C3

#define EEPROM_SIZE                     16384
#define CK351_MACRO_SLOTS               4
#define CK351_MACRO_MAX_LENGTH          29
//#define EECONFIG_USER_DATA_SIZE         (8 + MBI_LED_COUNT * 3 + CK351_MACRO_SLOTS * (CK351_MACRO_MAX_LENGTH + 1))
#define EECONFIG_USER_DATA_VERSION      1

// MUX-Pins in Reihenfolge der Original-FW
#define MBI_LED_GPIO_PINS               { B9, B10, B12, A11, A10, D8, B3, B2 }

// GCLK: BPWM1/PCLK1, 48 MHz / 5 = 9.6 MHz; MUX scan: TIMER3 at 1 kHz.

// ---------------------------------------------------------------------------
// RGB-Matrix
// ---------------------------------------------------------------------------
//#define RGB_MATRIX_ENABLE
#define RGB_MATRIX_DRIVER               custom
#define RGB_MATRIX_LED_COUNT            MBI_LED_COUNT

#define ENABLE_RGB_MATRIX_SOLID_COLOR
#define ENABLE_RGB_MATRIX_BREATHING
#define ENABLE_RGB_MATRIX_CYCLE_ALL
#define ENABLE_RGB_MATRIX_RAINBOW_MOVING_CHEVRON
#define ENABLE_RGB_MATRIX_SOLID_REACTIVE

#define RGB_MATRIX_DEFAULT_MODE         RGB_MATRIX_SOLID_REACTIVE
#define RGB_MATRIX_DEFAULT_HUE          0
#define RGB_MATRIX_DEFAULT_SAT          255
#define RGB_MATRIX_DEFAULT_VAL          128

// HE24C128 (16 KB I2C EEPROM)
#define EXTERNAL_EEPROM_BYTE_COUNT 16384
#define EXTERNAL_EEPROM_PAGE_SIZE 64
#define EXTERNAL_EEPROM_ADDRESS_SIZE 2

// 8 Profile * (8 Byte Header + 384 Byte RGB) + 4 Makros * 30 Byte = 3256 Bytes
#define CK351_PALETTE_PROFILES 8
#define EECONFIG_USER_DATA_SIZE (CK351_PALETTE_PROFILES * (8 + 128 * 3) + 4 * 30)

#define RGB_MATRIX_TIMEOUT 300000

//#define RGB_DISABLE_WHEN_USB_SUSPENDED

#define RGB_MATRIX_SLEEP

#define RAW_USAGE_PAGE 0xFF51
#define RAW_USAGE_ID   0x01

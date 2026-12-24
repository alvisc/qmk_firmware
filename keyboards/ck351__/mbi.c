// Copyright (c) 2024 Hansem Ro <hansemro@outlook.com>
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "quantum.h"
#include "NuMicro.h"
#include "mbi.h"
#include "eeconfig.h"
#include "send_string.h"

#ifdef CK351_DEBUG_RTT
#    include "SEGGER_RTT.h"
#endif


#define CK351_RGB_PALETTE_MAGIC 0x434B3350UL
#define CK351_RGB_PALETTE_HEADER_SIZE 8U
#define CK351_PROFILE_RECORD_SIZE (CK351_RGB_PALETTE_HEADER_SIZE + MBI_LED_COUNT * 3U) // 392 Bytes
#define CK351_MACRO_EEPROM_BASE (CK351_PALETTE_PROFILES * CK351_PROFILE_RECORD_SIZE)
#define CK351_MACRO_RECORD_SIZE (MBI_MACRO_MAX_LENGTH + 1U)



static const pin_t mux_pins[MBI_NUM_LED_GPIO_PINS] = MBI_LED_GPIO_PINS;

typedef struct {
    uint16_t red;
    uint16_t green;
    uint16_t blue;
} mbi_led_t;

static mbi_led_t led_buffers[2][MBI_LED_COUNT];
static bool mbi_initialized;
static bool mbi_suspended;
static bool mbi_host_override;
static bool mbi_saved_palette_enabled;
// Eigene Kopie des Profils: die LED-Puffer werden beim Timeout/Suspend schwarz ueberschrieben
static uint8_t saved_palette[MBI_LED_COUNT * 3U];
static const uint8_t mux_scan_order[MBI_NUM_LED_GPIO_PINS] = {7, 6, 5, 4, 3, 2, 1, 0};
static uint8_t mux_scan_position;
static uint8_t active_mux = 0;
#ifdef CK351_MBI_PATTERN_REUSE
static uint16_t latched_pattern[MBI_NUM_CHANNELS * MBI_NUM_DRIVER];
static bool latched_pattern_valid;
#endif
static volatile uint8_t last_scanned_mux;
static volatile uint8_t last_nonzero_channels;
static volatile uint32_t completed_scan_frames;

#ifdef CK351_MBI_DEBUG
typedef struct {
    uint32_t samples;
    uint32_t last_duration_us;
    uint32_t min_duration_us;
    uint32_t max_duration_us;
    uint32_t total_duration_us_low;
    uint32_t total_duration_us_high;
    uint32_t interval_overruns;
    uint32_t pattern_loads;
    uint32_t pattern_reuses;
} mbi_scan_stats_t;

__attribute__((used)) volatile mbi_scan_stats_t ck351_mbi_scan_stats;
#endif



#define MBI_SCAN_TIMER_FREQUENCY 1000000U
//#define MBI_SCAN_TIMER_INTERVAL  1000U
#define MBI_SCAN_TIMER_INTERVAL  833U
//#define MBI_SCAN_TIMER_INTERVAL  2000U   // statt 833U
#define MBI_MUX_BLANKING_US 20U
//#define MBI_MUX_BLANKING_US 15U //zu wenig

static void mbi_scan_timer_cb(GPTDriver *gptp);

static void mbi_mux_blanking_delay(void) {
    uint32_t interval = gptGetIntervalX(&GPTD3);
    uint32_t start = gptGetCounterX(&GPTD3);

    while (true) {
        uint32_t end = gptGetCounterX(&GPTD3);
        uint32_t elapsed = end >= start ? end - start : interval - start + end;
        if (elapsed >= MBI_MUX_BLANKING_US) {
            break;
        }
    }
}

static const GPTConfig mbi_scan_timer_config = {
    .frequency = MBI_SCAN_TIMER_FREQUENCY,
    .callback  = mbi_scan_timer_cb,
};

//#define CK351_RGB_PALETTE_MAGIC 0x434B3350UL
//#define CK351_RGB_PALETTE_HEADER_SIZE 8U
//#define CK351_MACRO_EEPROM_BASE (CK351_RGB_PALETTE_HEADER_SIZE + MBI_LED_COUNT * 3U)
//#define CK351_MACRO_RECORD_SIZE (MBI_MACRO_MAX_LENGTH + 1U)

static uint32_t mbi_palette_checksum(const uint8_t *data, size_t length) {
    uint32_t checksum = 2166136261UL;
    for (size_t index = 0; index < length; index++) {
        checksum = (checksum ^ data[index]) * 16777619UL;
    }
    return checksum;
}

#if 0
static void mbi_load_saved_palette(void) {
    uint32_t header[2];
    uint8_t palette[MBI_LED_COUNT * 3U];
    eeconfig_read_user_datablock(header, 0, sizeof(header));
    if (header[0] != CK351_RGB_PALETTE_MAGIC) {
        return;
    }

    eeconfig_read_user_datablock(palette, CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    if (header[1] != mbi_palette_checksum(palette, sizeof(palette))) {
        return;
    }

    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        mbi_led_t color = {
            .red = (uint16_t)palette[led * 3U] << 8,
            .green = (uint16_t)palette[led * 3U + 1U] << 8,
            .blue = (uint16_t)palette[led * 3U + 2U] << 8,
        };
        led_buffers[0][led] = color;
        led_buffers[1][led] = color;
    }
    mbi_saved_palette_enabled = true;
}

#endif

__attribute__((used)) void mbi_shift_data(uint16_t data, uint8_t shift_amount) {
    while (shift_amount-- > 0) {
        mbi_io_wait;
        gpio_write_pin(MBI_SDI_PIN, data & MBI_SHIFT_REG_MSB_MASK);
        gpio_write_pin_high(MBI_DCLK_PIN);
        mbi_io_wait;
        gpio_write_pin_low(MBI_DCLK_PIN);
        data <<= 1;
    }
}

__attribute__((used)) void mbi_shift_data_instr(uint16_t data, uint8_t shift_amount, uint8_t instruction) {
    if (instruction < shift_amount) {
        gpio_write_pin_low(MBI_LE_PIN);
        mbi_shift_data(data, shift_amount - instruction);
        data <<= shift_amount - instruction;
        gpio_write_pin_high(MBI_LE_PIN);
        mbi_shift_data(data, instruction);
        gpio_write_pin_low(MBI_LE_PIN);
    }
}

static void mbi_shift_word_mask(uint16_t data, uint16_t le_mask) {
    for (int bit = MBI_SHIFT_REG_WIDTH - 1; bit >= 0; bit--) {
        gpio_write_pin(MBI_LE_PIN, (le_mask >> bit) & 1U);
        gpio_write_pin(MBI_SDI_PIN, data & (1U << bit));
        gpio_write_pin_high(MBI_DCLK_PIN);
        mbi_io_wait;
        gpio_write_pin_low(MBI_DCLK_PIN);
    }
    gpio_write_pin_low(MBI_LE_PIN);
}

static void mbi_countdown_delay(uint32_t count) {
    volatile uint32_t remaining = count;
    do {
        remaining--;
        __asm__ volatile("nop");
    } while (remaining != UINT32_MAX);
}

static void mbi_init_pins(void) {
    palSetLineMode(MBIA5042_PWRCTRL_PIN, PAL_MODE_OUTPUT_PUSHPULL);
    palSetLineMode(MBI_DCLK_PIN, PAL_MODE_OUTPUT_PUSHPULL);
    palSetLineMode(MBI_LE_PIN, PAL_MODE_OUTPUT_PUSHPULL);
    palSetLineMode(MBI_SDI_PIN, PAL_MODE_OUTPUT_PUSHPULL);

    for (int pin = 0; pin < MBI_NUM_LED_GPIO_PINS; pin++) {
        palSetLineMode(mux_pins[pin], PAL_MODE_OUTPUT_PUSHPULL);
        gpio_write_pin_high(mux_pins[pin]);
    }

    gpio_write_pin_low(MBI_DCLK_PIN);
    gpio_write_pin_low(MBI_LE_PIN);
    gpio_write_pin_low(MBI_SDI_PIN);
    gpio_write_pin_low(MBIA5042_PWRCTRL_PIN); // LED power enable
    mbi_countdown_delay(600);
}

static void mbi_init_gclk(void) {
    volatile uint32_t *reglctl = (volatile uint32_t *)0x50000100UL;
    volatile uint32_t *mfph    = (volatile uint32_t *)0x5000003CUL;
    volatile uint32_t *clksel1 = (volatile uint32_t *)0x50000214UL;
    volatile uint32_t *apbclk0 = (volatile uint32_t *)0x50000208UL;
    volatile uint32_t *iprst1  = (volatile uint32_t *)0x5000000CUL;
    volatile uint32_t *bpwm1   = (volatile uint32_t *)0x40140000UL;

    *reglctl = 0x59;
    *reglctl = 0x16;
    *reglctl = 0x88;

    *apbclk0 |= (1UL << 20) | (1UL << 21);
    *clksel1 |= (1UL << 28) | (1UL << 29);
    *iprst1 |= 1UL << 21;
    *iprst1 &= ~(1UL << 21);
    *mfph = (*mfph & ~(0xFUL << 24)) | (0x4UL << 24);

    bpwm1[0x00 / 4] = (bpwm1[0x00 / 4] & ~0x3UL) | (1UL << 31);
    bpwm1[0x14 / 4] = 0;
    bpwm1[0x30 / 4] = 4;
    bpwm1[0x50 / 4] = 2;

    for (uint8_t channel = 0; channel < 6; channel++) {
        uint8_t shift = channel * 2;
        uint32_t channel_mask = 3UL << shift;
        uint32_t period_mask = 1UL << (16 + shift);

        bpwm1[0xB0 / 4] = (bpwm1[0xB0 / 4] & ~channel_mask) | (2UL << shift);
        bpwm1[0xB0 / 4] &= ~period_mask;
        bpwm1[0xB4 / 4] = (bpwm1[0xB4 / 4] & ~channel_mask) | (1UL << shift);
        bpwm1[0xB4 / 4] &= ~period_mask;
    }

    bpwm1[0xD8 / 4] |= 0x3F;
    bpwm1[0x110 / 4] = 0x3F;

    *(volatile uint32_t *)0x40040114UL = 1;
}

static void mbi_write_configuration(void) {
    mbi_shift_word_mask(0, 0x7FFF);
    mbi_shift_data(0x2A50, MBI_SHIFT_REG_WIDTH);
    mbi_shift_data(0x2A50, MBI_SHIFT_REG_WIDTH);
    mbi_shift_data_instr(0x2A50, MBI_SHIFT_REG_WIDTH, 0x0B);
}

static void mbi_send_startup_black_frame(void) {
    mbi_shift_data_instr(0, MBI_SHIFT_REG_WIDTH, MBI_RESET_PWM_COUNTER);

    for (int channel = MBI_NUM_CHANNELS - 1; channel >= 0; channel--) {
        for (int driver = MBI_NUM_DRIVER - 1; driver >= 0; driver--) {
            if (driver == 0) {
                    mbi_shift_data_instr(0, MBI_SHIFT_REG_WIDTH, channel == 0 ? 3 : MBI_DATA_LATCH);
            } else {
                mbi_shift_data(0, MBI_SHIFT_REG_WIDTH);
            }
        }
    }

    mbi_shift_data_instr(0, MBI_SHIFT_REG_WIDTH, MBI_RESET_PWM_COUNTER);
    mbi_countdown_delay(600);

    for (uint8_t pin = 0; pin < MBI_NUM_LED_GPIO_PINS; pin++) {
        gpio_write_pin_high(mux_pins[pin]);
    }
    mbi_countdown_delay(1200);
}

static uint16_t mbi_get_channel_value(uint8_t driver, uint8_t channel, uint8_t mux) {
    uint8_t led = g_mbi_led_matrix_co[mux][channel];
    uint8_t color = g_mbi_channels[driver][channel].color_channel;

    if (led >= MBI_LED_COUNT) {
        return 0;
    }

    switch (color) {
        case MBI_RED_CH:
            return led_buffers[1][led].red;
        case MBI_GREEN_CH:
            return led_buffers[1][led].green;
        case MBI_BLUE_CH:
            return led_buffers[1][led].blue;
        default:
            return 0;
    }
}

__attribute__((used)) void mbi_scan_frame(void) {
    if (!mbi_initialized) {
        return;
    }

    uint8_t scanned_mux = active_mux;
    uint8_t nonzero_channels = 0;
#ifdef CK351_MBI_PATTERN_REUSE
    uint16_t scan_pattern[MBI_NUM_CHANNELS * MBI_NUM_DRIVER];
    uint8_t pattern_index = 0;
#endif

    for (uint8_t pin = 0; pin < MBI_NUM_LED_GPIO_PINS; pin++) {
        gpio_write_pin_high(mux_pins[pin]);
    }

#ifdef CK351_MBI_PATTERN_REUSE
    for (int channel = MBI_NUM_CHANNELS - 1; channel >= 0; channel--) {
        for (int driver = MBI_NUM_DRIVER - 1; driver >= 0; driver--) {
            uint16_t value = mbi_get_channel_value(driver, channel, scanned_mux);
            scan_pattern[pattern_index++] = value;
            if (value != 0) {
                nonzero_channels++;
            }
        }
    }

#ifdef CK351_MBI_PATTERN_REUSE
    bool pattern_reused = latched_pattern_valid &&
                          memcmp(scan_pattern, latched_pattern, sizeof(scan_pattern)) == 0;
#else
    bool pattern_reused = false;
#endif
    if (!pattern_reused) {
        pattern_index = 0;
        for (int channel = MBI_NUM_CHANNELS - 1; channel >= 0; channel--) {
            for (int driver = MBI_NUM_DRIVER - 1; driver >= 0; driver--) {
                uint16_t value = scan_pattern[pattern_index++];
                if (driver == 0) {
                    uint8_t latch = (channel == 0) ? 3 : MBI_DATA_LATCH;
                    mbi_shift_data_instr(value, MBI_SHIFT_REG_WIDTH, latch);
                } else {
                    mbi_shift_data(value, MBI_SHIFT_REG_WIDTH);
                }
            }
        }
        memcpy(latched_pattern, scan_pattern, sizeof(scan_pattern));
        latched_pattern_valid = true;
#ifdef CK351_MBI_DEBUG
        ck351_mbi_scan_stats.pattern_loads++;
#endif
    } else {
#ifdef CK351_MBI_DEBUG
        ck351_mbi_scan_stats.pattern_reuses++;
#endif
    }
#else
    for (int channel = MBI_NUM_CHANNELS - 1; channel >= 0; channel--) {
        for (int driver = MBI_NUM_DRIVER - 1; driver >= 0; driver--) {
            uint16_t value = mbi_get_channel_value(driver, channel, scanned_mux);
            if (value != 0) {
                nonzero_channels++;
            }
            if (driver == 0) {
                uint8_t latch = (channel == 0) ? 3 : MBI_DATA_LATCH;
                mbi_shift_data_instr(value, MBI_SHIFT_REG_WIDTH, latch);
            } else {
                mbi_shift_data(value, MBI_SHIFT_REG_WIDTH);
            }
        }
    }
#ifdef CK351_MBI_DEBUG
    ck351_mbi_scan_stats.pattern_loads++;
#endif
#endif

    gpio_write_pin_low(MBI_SDI_PIN);
    gpio_write_pin_low(MBI_DCLK_PIN);
    #if 0
    gpio_write_pin_low(mux_pins[active_mux]);
    mbi_shift_data_instr(0, MBI_SHIFT_REG_WIDTH, MBI_RESET_PWM_COUNTER);
    #else
    mbi_shift_data_instr(0, MBI_SHIFT_REG_WIDTH, MBI_RESET_PWM_COUNTER);
    mbi_mux_blanking_delay();
    gpio_write_pin_low(mux_pins[scanned_mux]);
    #endif

    last_scanned_mux = scanned_mux;
    last_nonzero_channels = nonzero_channels;
    mux_scan_position++;
    if (mux_scan_position >= MBI_NUM_LED_GPIO_PINS) {
        mux_scan_position = 0;
        completed_scan_frames++;
    }
    active_mux = mux_scan_order[mux_scan_position];
}

static void mbi_scan_timer_cb(GPTDriver *gptp) {
    (void)gptp;
    uint32_t interval = gptGetIntervalX(&GPTD3);
    uint32_t start = gptGetCounterX(&GPTD3);
    mbi_scan_frame();
    uint32_t end = gptGetCounterX(&GPTD3);
    uint32_t dur = end >= start ? end - start : interval - start + end;
#ifdef CK351_MBI_DEBUG
    bool interval_overrun = (GPTD3.TIMER->INTSTS & TIMER_INTSTS_TIF_Msk) != 0U;
    if (interval_overrun) {
        dur += interval;
        ck351_mbi_scan_stats.interval_overruns++;
    }

    uint32_t samples = ck351_mbi_scan_stats.samples;
    ck351_mbi_scan_stats.last_duration_us = dur;
    if (samples == 0U || dur < ck351_mbi_scan_stats.min_duration_us) {
        ck351_mbi_scan_stats.min_duration_us = dur;
    }
    if (dur > ck351_mbi_scan_stats.max_duration_us) {
        ck351_mbi_scan_stats.max_duration_us = dur;
    }

    uint32_t old_total_low = ck351_mbi_scan_stats.total_duration_us_low;
    ck351_mbi_scan_stats.total_duration_us_low = old_total_low + dur;
    if (ck351_mbi_scan_stats.total_duration_us_low < old_total_low) {
        ck351_mbi_scan_stats.total_duration_us_high++;
    }
    ck351_mbi_scan_stats.samples = samples + 1U;
#endif
}

static void mbi_init_scan_timer(void) {
#ifdef CK351_MBI_DEBUG
    ck351_mbi_scan_stats.samples = 0U;
    ck351_mbi_scan_stats.last_duration_us = 0U;
    ck351_mbi_scan_stats.min_duration_us = UINT32_MAX;
    ck351_mbi_scan_stats.max_duration_us = 0U;
    ck351_mbi_scan_stats.total_duration_us_low = 0U;
    ck351_mbi_scan_stats.total_duration_us_high = 0U;
    ck351_mbi_scan_stats.interval_overruns = 0U;
    ck351_mbi_scan_stats.pattern_loads = 0U;
    ck351_mbi_scan_stats.pattern_reuses = 0U;
#endif
    mux_scan_position = 0U;
    active_mux = mux_scan_order[0];
#ifdef CK351_MBI_PATTERN_REUSE
    latched_pattern_valid = false;
#endif
    gptStart(&GPTD3, &mbi_scan_timer_config);
    gptStartContinuous(&GPTD3, MBI_SCAN_TIMER_INTERVAL);
}

__attribute__((used)) void mbi_set_color(int index, uint8_t red, uint8_t green, uint8_t blue) {
    if (mbi_host_override || index < 0 || index >= MBI_LED_COUNT) {
        return;
    }

    led_buffers[0][index].red = (uint16_t)red << 8;
    led_buffers[0][index].green = (uint16_t)green << 8;
    led_buffers[0][index].blue = (uint16_t)blue << 8;
}

__attribute__((used)) void mbi_set_color_all(uint8_t red, uint8_t green, uint8_t blue) {
    if (mbi_host_override) {
        return;
    }

    for (int led = 0; led < MBI_LED_COUNT; led++) {
        mbi_set_color(led, red, green, blue);
    }
}

__attribute__((used)) void mbi_flush(void) {
    if (!mbi_host_override) {
        memcpy(led_buffers[1], led_buffers[0], sizeof(led_buffers[0]));
    }
}

void mbi_set_host_override(bool enabled) {
    mbi_host_override = enabled;
    mbi_saved_palette_enabled = false;
}


#if 0
bool mbi_save_host_colors(void) {
    uint8_t palette[MBI_LED_COUNT * 3U];
    __disable_irq();
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        palette[led * 3U] = led_buffers[1][led].red >> 8;
        palette[led * 3U + 1U] = led_buffers[1][led].green >> 8;
        palette[led * 3U + 2U] = led_buffers[1][led].blue >> 8;
    }
    __enable_irq();

    const uint32_t invalid_header[2] = {0, 0};
    const uint32_t header[2] = {
        CK351_RGB_PALETTE_MAGIC,
        mbi_palette_checksum(palette, sizeof(palette)),
    };
    eeconfig_update_user_datablock(invalid_header, 0, sizeof(invalid_header));
    eeconfig_update_user_datablock(palette, CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    eeconfig_update_user_datablock(header, 0, sizeof(header));

    uint32_t verify_header[2];
    eeconfig_read_user_datablock(verify_header, 0, sizeof(verify_header));
    eeconfig_read_user_datablock(palette, CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    if (verify_header[0] != CK351_RGB_PALETTE_MAGIC ||
        verify_header[1] != mbi_palette_checksum(palette, sizeof(palette))) {
        return false;
    }

    __disable_irq();
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        mbi_led_t color = {
            .red = (uint16_t)palette[led * 3U] << 8,
            .green = (uint16_t)palette[led * 3U + 1U] << 8,
            .blue = (uint16_t)palette[led * 3U + 2U] << 8,
        };
        led_buffers[0][led] = color;
        led_buffers[1][led] = color;
    }
    mbi_host_override = false;
    mbi_saved_palette_enabled = true;
    __enable_irq();
    return true;
}
#endif

bool mbi_saved_palette_active(void) {
    return mbi_saved_palette_enabled;
}

bool mbi_get_saved_color(uint8_t index, uint8_t *red, uint8_t *green, uint8_t *blue) {
    if (!mbi_saved_palette_enabled || index >= MBI_LED_COUNT) {
        return false;
    }
    *red = saved_palette[index * 3U];
    *green = saved_palette[index * 3U + 1U];
    *blue = saved_palette[index * 3U + 2U];
    return true;
}

bool mbi_save_macro(uint8_t slot, const uint8_t *text, uint8_t length) {
    if (slot == 0U || slot > MBI_MACRO_SLOTS || length > MBI_MACRO_MAX_LENGTH) {
        return false;
    }
    for (uint8_t index = 0; index < length; index++) {
        if (text[index] < 0x20U || text[index] > 0x7EU) {
            return false;
        }
    }

    uint8_t record[CK351_MACRO_RECORD_SIZE] = {0};
    record[0] = length;
    memcpy(&record[1], text, length);
    uint32_t offset = CK351_MACRO_EEPROM_BASE + (slot - 1U) * CK351_MACRO_RECORD_SIZE;
    eeconfig_update_user_datablock(record, offset, sizeof(record));

    uint8_t verify[CK351_MACRO_RECORD_SIZE];
    eeconfig_read_user_datablock(verify, offset, sizeof(verify));
    return memcmp(record, verify, sizeof(record)) == 0;
}

bool mbi_type_macro(uint8_t slot) {
    if (slot == 0U || slot > MBI_MACRO_SLOTS) {
        return false;
    }

    uint8_t record[CK351_MACRO_RECORD_SIZE];
    uint32_t offset = CK351_MACRO_EEPROM_BASE + (slot - 1U) * CK351_MACRO_RECORD_SIZE;
    eeconfig_read_user_datablock(record, offset, sizeof(record));
    if (record[0] > MBI_MACRO_MAX_LENGTH) {
        return false;
    }

    char text[MBI_MACRO_MAX_LENGTH + 1U];
    memcpy(text, &record[1], record[0]);
    text[record[0]] = '\0';
    send_string(text);
    return true;
}

void mbi_host_set_color(uint8_t index, uint8_t red, uint8_t green, uint8_t blue) {
    if (index >= MBI_LED_COUNT) {
        return;
    }

    led_buffers[0][index].red = (uint16_t)red << 8;
    led_buffers[0][index].green = (uint16_t)green << 8;
    led_buffers[0][index].blue = (uint16_t)blue << 8;
}

void mbi_host_set_color_all(uint8_t red, uint8_t green, uint8_t blue) {
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        mbi_host_set_color(led, red, green, blue);
    }
}

void mbi_host_flush(void) {
    __disable_irq();
    memcpy(led_buffers[1], led_buffers[0], sizeof(led_buffers[0]));
    __enable_irq();
}

__attribute__((noinline, used)) uint32_t mbi_debug_value(uint32_t selector) {
    switch (selector) {
        case 0:
            return mbi_initialized;
        case 1:
            return active_mux;
        case 2:
            return led_buffers[0][0].red;
        case 3:
            return led_buffers[0][0].green;
        case 4:
            return led_buffers[0][0].blue;
        case 5:
            return led_buffers[1][0].red;
        case 6:
            return led_buffers[1][0].green;
        case 7:
            return led_buffers[1][0].blue;
        default:
            return 0xFFFFFFFFUL;
    }
}


void mbi_suspend(void) {
    if (!mbi_initialized || mbi_suspended) {
        return;
    }

    gptStopTimer(&GPTD3);
    gptStop(&GPTD3);

    for (uint8_t pin = 0; pin < MBI_NUM_LED_GPIO_PINS; pin++) {
        gpio_write_pin_high(mux_pins[pin]);
    }
    gpio_write_pin_low(MBI_SDI_PIN);
    gpio_write_pin_low(MBI_DCLK_PIN);
    gpio_write_pin_low(MBI_LE_PIN);

    BPWM1->POEN &= ~BPWM_POEN_POEN0_Msk;
    CLK->APBCLK0 &= ~CLK_APBCLK0_BPWM1CKEN_Msk;
    SYS->GPB_MFPH = (SYS->GPB_MFPH & ~SYS_GPB_MFPH_PB14MFP_Msk) | SYS_GPB_MFPH_PB14MFP_GPIO;
    gpio_set_pin_output(MBI_GCLK_PIN);
    gpio_write_pin_low(MBI_GCLK_PIN);
    gpio_write_pin_high(MBIA5042_PWRCTRL_PIN);

    mbi_suspended = true;
}

void mbi_resume(void) {
    if (!mbi_initialized || !mbi_suspended) {
        return;
    }

    mbi_init_pins();
    mbi_init_gclk();
    mbi_write_configuration();
    mbi_send_startup_black_frame();
    mbi_init_scan_timer();

    mbi_suspended = false;
}

void mbi_housekeeping(void) {
#ifdef CK351_DEBUG_RTT
    static uint32_t last_report;
    if (timer_elapsed32(last_report) >= 250) {
        last_report = timer_read32();
#ifdef CK351_MBI_DEBUG
        uint32_t samples = ck351_mbi_scan_stats.samples;
        uint64_t total_duration_us =
            ((uint64_t)ck351_mbi_scan_stats.total_duration_us_high << 32) |
            ck351_mbi_scan_stats.total_duration_us_low;
        uint32_t average_duration_us =
            samples == 0U ? 0U : (uint32_t)(total_duration_us / samples);
        SEGGER_RTT_printf(0, "MBI frame=%lu mux=%u nonzero=%u RGB0=%04x/%04x/%04x "
                             "PWR=%u scan n=%lu min/avg/max=%lu/%lu/%lu us overrun=%lu\r\n",
                          (unsigned long)completed_scan_frames,
                          last_scanned_mux,
                          last_nonzero_channels,
                          led_buffers[1][0].red,
                          led_buffers[1][0].green,
                          led_buffers[1][0].blue,
                          gpio_read_pin(MBIA5042_PWRCTRL_PIN),
                          (unsigned long)samples,
                          (unsigned long)(samples == 0U ? 0U : ck351_mbi_scan_stats.min_duration_us),
                          (unsigned long)average_duration_us,
                          (unsigned long)ck351_mbi_scan_stats.max_duration_us,
                          (unsigned long)ck351_mbi_scan_stats.interval_overruns);
#else
        SEGGER_RTT_printf(0, "MBI frame=%lu mux=%u nonzero=%u RGB0=%04x/%04x/%04x PWR=%u\r\n",
                          (unsigned long)completed_scan_frames,
                          last_scanned_mux,
                          last_nonzero_channels,
                          led_buffers[1][0].red,
                          led_buffers[1][0].green,
                          led_buffers[1][0].blue,
                          gpio_read_pin(MBIA5042_PWRCTRL_PIN));
#endif
    }
#endif
}


static uint8_t current_palette_profile = 0;

// Speichert aktives Profil im 32-Bit User-EEPROM (0..7 = Profil, 0xFF = QMK Standard-Effekt)
static void mbi_persist_active_profile(uint8_t profile) {
    eeconfig_update_kb((uint32_t)profile);
}

bool mbi_load_palette_profile(uint8_t profile) {
    if (profile >= CK351_PALETTE_PROFILES) {
        return false;
    }
    uint32_t base_offset = (uint32_t)profile * CK351_PROFILE_RECORD_SIZE;
    uint32_t header[2];
    uint8_t palette[MBI_LED_COUNT * 3U];

    eeconfig_read_user_datablock(header, base_offset, sizeof(header));
    if (header[0] != CK351_RGB_PALETTE_MAGIC) {
        return false;
    }

    eeconfig_read_user_datablock(palette, base_offset + CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    if (header[1] != mbi_palette_checksum(palette, sizeof(palette))) {
        return false;
    }

    memcpy(saved_palette, palette, sizeof(saved_palette));
    __disable_irq();
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        mbi_led_t color = {
            .red   = (uint16_t)palette[led * 3U] << 8,
            .green = (uint16_t)palette[led * 3U + 1U] << 8,
            .blue  = (uint16_t)palette[led * 3U + 2U] << 8,
        };
        led_buffers[0][led] = color;
        led_buffers[1][led] = color;
    }
    current_palette_profile   = profile;
    mbi_host_override         = false;
    mbi_saved_palette_enabled = true;
    __enable_irq();

    mbi_persist_active_profile(profile);
    return true;
}

static void mbi_load_saved_palette(void) {
    uint8_t saved_prof = (uint8_t)(eeconfig_read_kb() & 0xFFU);
    if (saved_prof == 0xFFU) {
        // Nutzer hatte zuletzt QMK-Effekt aktiv
        current_palette_profile = CK351_PALETTE_PROFILES;
        return;
    }
    if (saved_prof < CK351_PALETTE_PROFILES && mbi_load_palette_profile(saved_prof)) {
        return;
    }
    // Fallback auf Profil 0
    mbi_load_palette_profile(0);
}

bool mbi_save_host_colors_profile(uint8_t profile) {
    if (profile >= CK351_PALETTE_PROFILES) {
        return false;
    }
    uint32_t base_offset = (uint32_t)profile * CK351_PROFILE_RECORD_SIZE;
    uint8_t palette[MBI_LED_COUNT * 3U];

    __disable_irq();
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        palette[led * 3U]      = led_buffers[1][led].red >> 8;
        palette[led * 3U + 1U] = led_buffers[1][led].green >> 8;
        palette[led * 3U + 2U] = led_buffers[1][led].blue >> 8;
    }
    __enable_irq();

    const uint32_t invalid_header[2] = {0, 0};
    const uint32_t header[2] = {
        CK351_RGB_PALETTE_MAGIC,
        mbi_palette_checksum(palette, sizeof(palette)),
    };
    eeconfig_update_user_datablock(invalid_header, base_offset, sizeof(invalid_header));
    eeconfig_update_user_datablock(palette, base_offset + CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    eeconfig_update_user_datablock(header, base_offset, sizeof(header));

    uint32_t verify_header[2];
    eeconfig_read_user_datablock(verify_header, base_offset, sizeof(verify_header));
    eeconfig_read_user_datablock(palette, base_offset + CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
    if (verify_header[0] != CK351_RGB_PALETTE_MAGIC ||
        verify_header[1] != mbi_palette_checksum(palette, sizeof(palette))) {
        return false;
    }

    memcpy(saved_palette, palette, sizeof(saved_palette));
    __disable_irq();
    for (uint8_t led = 0; led < MBI_LED_COUNT; led++) {
        mbi_led_t color = {
            .red   = (uint16_t)palette[led * 3U] << 8,
            .green = (uint16_t)palette[led * 3U + 1U] << 8,
            .blue  = (uint16_t)palette[led * 3U + 2U] << 8,
        };
        led_buffers[0][led] = color;
        led_buffers[1][led] = color;
    }
    current_palette_profile   = profile;
    mbi_host_override         = false;
    mbi_saved_palette_enabled = true;
    __enable_irq();

    mbi_persist_active_profile(profile);
    return true;
}

bool mbi_host_override_active(void) {
    return mbi_host_override;
}

// Bit n = Profil n hat einen gueltigen Header (Pruefsumme wird erst beim Lesen geprueft)
uint8_t mbi_get_valid_profiles(void) {
    uint8_t mask = 0;
    for (uint8_t profile = 0; profile < CK351_PALETTE_PROFILES; profile++) {
        uint32_t magic = 0;
        eeconfig_read_user_datablock(&magic, (uint32_t)profile * CK351_PROFILE_RECORD_SIZE, sizeof(magic));
        if (magic == CK351_RGB_PALETTE_MAGIC) {
            mask |= (uint8_t)(1U << profile);
        }
    }
    return mask;
}

// Liest nur, aendert weder LEDs noch aktives Profil. start/count muss der Aufrufer pruefen.
bool mbi_read_colors(uint8_t source, uint8_t start, uint8_t count, uint8_t *rgb) {
    if (source == MBI_COLOR_SOURCE_LIVE) {
        for (uint8_t i = 0; i < count; i++) {
            rgb[i * 3U]      = led_buffers[1][start + i].red >> 8;
            rgb[i * 3U + 1U] = led_buffers[1][start + i].green >> 8;
            rgb[i * 3U + 2U] = led_buffers[1][start + i].blue >> 8;
        }
        return true;
    }
    if (source >= CK351_PALETTE_PROFILES) {
        return false;
    }

    uint32_t base_offset = (uint32_t)source * CK351_PROFILE_RECORD_SIZE;
    uint32_t header[2];
    eeconfig_read_user_datablock(header, base_offset, sizeof(header));
    if (header[0] != CK351_RGB_PALETTE_MAGIC) {
        return false;
    }
    // Pruefsumme nur beim ersten Block pruefen, spart EEPROM-Zugriffe
    if (start == 0U) {
        uint8_t palette[MBI_LED_COUNT * 3U];
        eeconfig_read_user_datablock(palette, base_offset + CK351_RGB_PALETTE_HEADER_SIZE, sizeof(palette));
        if (header[1] != mbi_palette_checksum(palette, sizeof(palette))) {
            return false;
        }
    }
    eeconfig_read_user_datablock(rgb, base_offset + CK351_RGB_PALETTE_HEADER_SIZE + start * 3U, count * 3U);
    return true;
}

// text muss MBI_MACRO_MAX_LENGTH Bytes fassen
bool mbi_read_macro(uint8_t slot, uint8_t *length, uint8_t *text) {
    if (slot == 0U || slot > MBI_MACRO_SLOTS) {
        return false;
    }

    uint8_t record[CK351_MACRO_RECORD_SIZE];
    uint32_t offset = CK351_MACRO_EEPROM_BASE + (slot - 1U) * CK351_MACRO_RECORD_SIZE;
    eeconfig_read_user_datablock(record, offset, sizeof(record));
    if (record[0] > MBI_MACRO_MAX_LENGTH) {
        return false;
    }

    *length = record[0];
    memcpy(text, &record[1], record[0]);
    return true;
}

// Abwärtskompatibler Wrapper für bisherigen Aufruf ohne Parameter
bool mbi_save_host_colors(void) {
    return mbi_save_host_colors_profile(0);
}

uint8_t mbi_get_active_profile(void) {
    return current_palette_profile;
}

void mbi_next_palette_profile(void) {
    for (uint8_t step = 1; step <= CK351_PALETTE_PROFILES + 1; step++) {
        uint8_t next = (current_palette_profile + step) % (CK351_PALETTE_PROFILES + 1);
        if (next == CK351_PALETTE_PROFILES) {
            // Zurück zu QMK-Effekten
            mbi_set_host_override(false);
            current_palette_profile = next;
            mbi_persist_active_profile(0xFFU);
            return;
        }
        if (mbi_load_palette_profile(next)) {
            return;
        }
    }
}






//const rgb_matrix_driver_t rgb_matrix_driver __attribute__((used, externally_visible)) = {
const rgb_matrix_driver_t rgb_matrix_driver = {
    .init          = mbi_init,
    .set_color     = mbi_set_color,
    .set_color_all = mbi_set_color_all,
    .flush         = mbi_flush,
};



__attribute__((used)) void mbi_init(void) {
    mbi_init_pins();
    mbi_init_gclk();
    mbi_write_configuration();
    mbi_send_startup_black_frame();
    mbi_load_saved_palette();
    mbi_initialized = true;
    mbi_init_scan_timer();
#ifdef CK351_DEBUG_RTT
    SEGGER_RTT_printf(0, "MBI init: MBIA5042_PWRCTRL_PIN=%u CFG=2a50x3 PB14_MFP=%lx CLKSEL1=%08lx\r\n",
                      gpio_read_pin(MBIA5042_PWRCTRL_PIN),
                      (unsigned long)((*(volatile uint32_t *)0x5000003CUL >> 24) & 0xFUL),
                      (unsigned long)*(volatile uint32_t *)0x50000214UL);
#endif
}

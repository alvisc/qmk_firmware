
// Copyright 2026 alvisc
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "mbi.h"

enum ck351_keycodes {
    CK351_RGB_SOLID = QK_USER,
    CK351_TYPE_MACRO_1,
    CK351_TYPE_MACRO_2,
    CK351_TYPE_MACRO_3,
    CK351_TYPE_MACRO_4,
    CK351_BOOT_RCTRL,
    CK351_BOOT_RSHIFT,
    CK351_BOOT_PAUSE,
    CK351_PROFILE_NEXT, // USER08 in VIA
};

static uint8_t bootloader_chord_state;

#define CK351_BOOT_RCTRL_BIT  (1U << 1)
#define CK351_BOOT_RSHIFT_BIT (1U << 2)
#define CK351_BOOT_PAUSE_BIT  (1U << 3)
#define CK351_BOOT_CHORD_MASK (CK351_BOOT_RCTRL_BIT | CK351_BOOT_RSHIFT_BIT | CK351_BOOT_PAUSE_BIT)

void bootloader_jump(void);

/*
 * CK351 optical matrix, reconstructed from the original firmware.
 *
 * Electrical matrix:
 *   rows: PC5, PC4, PB4, PB5, PB6, PB7
 *   cols: PE2, PC13, PC12, PC11, PC10, PE1, PC9, PC8, PA15, PE0,
 *         PA14, PA13, PA12, PD0, PD1, PD2, PD3, PD4, PD5, PB15, PF0, PF1
 *
 * Two original-firmware values are not standard HID usages:
 *   row 5, col 1  = 0x0140 -> assigned KC_NO until identified
 *   row 5, col 12 = 0x00FE -> used as the Fn layer key
 */

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = {
        /* PC5: function-key row */
        {KC_ESC,  KC_NO,   KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,   KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,  KC_F11,  KC_F12,  KC_NO,   KC_PSCR, KC_SCRL, KC_PAUS, KC_NO,   KC_NO,   KC_NO,   KC_NO},

        /* PC4: number row, navigation and top numpad row */
        {KC_GRV,  KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_MINS, KC_EQL,  KC_BSPC, KC_NO,   KC_INS,  KC_HOME, KC_PGUP, KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS},

        /* PB4: Tab/QWERTY row, navigation and numpad 7-9 */
        {KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_LBRC, KC_RBRC, KC_ENT,  KC_NO,   KC_DEL,  KC_END,  KC_PGDN, KC_P7,   KC_P8,   KC_P9,   KC_PPLS},

        /* PB5: Caps/ASDF row and numpad 4-6 */
        {KC_CAPS, KC_NO,   KC_A,    KC_S,    KC_D,    KC_F,    KC_G,    KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_QUOT, KC_NUHS, KC_NO,   KC_NO,   KC_NO,   KC_NO,   KC_P4,   KC_P5,   KC_P6,   KC_NO},

        /* PB6: Shift/ZXCV row, Up and numpad 1-3/Enter */
        {KC_LSFT, KC_NUBS, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,    KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_NO,   KC_RSFT, KC_NO,   KC_NO,   KC_UP,   KC_NO,   KC_P1,   KC_P2,   KC_P3,   KC_PENT},

        /* PB7: modifier/space row, arrows and numpad 0/dot */
        {KC_LCTL, KC_NO,   KC_LGUI, KC_LALT, KC_NO,   KC_NO,   KC_SPC,  KC_NO,   KC_NO,   KC_NO,   KC_RALT, KC_APP,  MO(1),   KC_RCTL, KC_NO,   KC_LEFT, KC_DOWN, KC_RGHT, KC_P0,   KC_NO,   KC_PDOT, KC_NO},
    },
    [1] = {
        /* Hold Fn (PB7, col 12): RGB controls. */
        {_______, _______, RM_HUED, RM_HUEU, RM_SATD, RM_SATU, RM_VALD, RM_VALU, RM_PREV, RM_NEXT, RM_SPDD, RM_SPDU, CK351_RGB_SOLID, CK351_PROFILE_NEXT, _______, _______, _______, CK351_BOOT_PAUSE, _______, _______, _______, _______},
        {_______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, CK351_TYPE_MACRO_1, CK351_TYPE_MACRO_2, _______, _______, _______, _______, _______},
        {_______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, CK351_TYPE_MACRO_3, CK351_TYPE_MACRO_4, _______, _______, _______, _______, _______},
        {_______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______},
        {_______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, CK351_BOOT_RSHIFT, _______, _______, _______, _______, _______, _______, _______, _______},
        {_______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, CK351_BOOT_RCTRL, _______, _______, _______, _______, _______, _______, _______, _______},
    },
};

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if ((keycode == RM_NEXT || keycode == RM_PREV) && record->event.pressed) {
        mbi_set_host_override(false);
    }
    if ((keycode == RM_NEXT || keycode == RM_PREV || keycode == CK351_RGB_SOLID) && !record->event.pressed) {
        eeconfig_force_flush_rgb_matrix();
    }
    /* Fn selects these custom keycodes. R remains transparent to the base layer.
     * Consume the three chord keys instead of sending modifiers/Pause to the host.
     * Trigger immediately once right Ctrl + right Shift + Pause are all held.
     */
    uint8_t boot_bit = 0;
    switch (keycode) {
        case CK351_BOOT_RCTRL: boot_bit = CK351_BOOT_RCTRL_BIT; break;
        case CK351_BOOT_RSHIFT: boot_bit = CK351_BOOT_RSHIFT_BIT; break;
        case CK351_BOOT_PAUSE: boot_bit = CK351_BOOT_PAUSE_BIT; break;
    }
    if (boot_bit != 0U) {
        if (record->event.pressed) {
            bootloader_chord_state |= boot_bit;
            if (bootloader_chord_state == CK351_BOOT_CHORD_MASK) {
                bootloader_jump();
            }
        } else {
            bootloader_chord_state &= (uint8_t)~boot_bit;
        }
        return false;
    }

    if (keycode == CK351_RGB_SOLID && record->event.pressed) {
        mbi_set_host_override(false);
        rgb_matrix_enable();
        rgb_matrix_mode(RGB_MATRIX_SOLID_COLOR);
        return false;
    }

    if (keycode >= CK351_TYPE_MACRO_1 && keycode <= CK351_TYPE_MACRO_4 && record->event.pressed) {
        mbi_type_macro(keycode - CK351_TYPE_MACRO_1 + 1U);
        return false;
    }

    if (keycode == CK351_PROFILE_NEXT && record->event.pressed) {
        mbi_next_palette_profile();
        return false;
    }

    return true;
}

#if 0
bool rgb_matrix_indicators_user(void) {
    led_t led_state = host_keyboard_led_state();

    rgb_matrix_set_color(MBI_LED_CAPS_INDICATOR, led_state.caps_lock ? 255 : 0, 0, 0);
    rgb_matrix_set_color(MBI_LED_NUM_INDICATOR, 0, 0, led_state.num_lock ? 255 : 0);
    rgb_matrix_set_color(MBI_LED_SCROLL_INDICATOR, 0, 0, 0);

    return true;
}
#endif

bool rgb_matrix_indicators_advanced_user(uint8_t led_min, uint8_t led_max) {
    if (mbi_saved_palette_active()) {
        for (uint8_t index = led_min; index < led_max; index++) {
            uint8_t red, green, blue;
            if (mbi_get_saved_color(index, &red, &green, &blue)) {
                rgb_matrix_set_color(index, red, green, blue);
            }
        }
    }

    led_t led_state = host_keyboard_led_state();
    if (MBI_LED_CAPS_INDICATOR >= led_min && MBI_LED_CAPS_INDICATOR < led_max) {
        rgb_matrix_set_color(MBI_LED_CAPS_INDICATOR, led_state.caps_lock ? 255 : 0, 0, 0);
    }
    if (MBI_LED_NUM_INDICATOR >= led_min && MBI_LED_NUM_INDICATOR < led_max) {
        rgb_matrix_set_color(MBI_LED_NUM_INDICATOR, 0, 0, led_state.num_lock ? 255 : 0);
    }
    if (MBI_LED_SCROLL_INDICATOR >= led_min && MBI_LED_SCROLL_INDICATOR < led_max) {
        rgb_matrix_set_color(MBI_LED_SCROLL_INDICATOR, 0, 0, 0);
    }

    return true;
}

void keyboard_post_init_user(void) {
    mbi_set_host_override(false);
    mbi_set_color_all(0, 0, 0);
    mbi_flush();
}

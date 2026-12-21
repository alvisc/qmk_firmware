/* Copyright 2026 alvisc
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "quantum.h"
#include "g512_is31fl3742a.h"

/* LED n of chip `driver` (driver 0 = I2C1 / ADDR=VCC 0x33, driver 1 = I2C2 /
 * ADDR=GND 0x30). Every chip has 6 SW rows x 10 RGB LEDs (CS1/4/.../28). */
#define G512_LED(driver, n)                                                                              \
    {                                                                                                    \
        driver, IS31FL3742A_REG((n) / 10 + 1, ((n) % 10) * 3 + 1), IS31FL3742A_REG((n) / 10 + 1, ((n) % 10) * 3 + 2), \
            IS31FL3742A_REG((n) / 10 + 1, ((n) % 10) * 3 + 3)                                            \
    }

/* Jeder (driver, n)-Slot darf nur EINMAL vorkommen. Der Treiber prueft das beim
 * Start und gibt Doppelte auf der Konsole aus.
 *
 * LED index = key index in LAYOUT_fullsize_iso / rgb_matrix.layout (row by row).
 *
 *
 * Indicator LEDs: Index 105 (NumLock) und 106 (CapsLock), am Ende des Arrays,
 * RGB_MATRIX_LED_COUNT is 107 (Layout in keyboard.json, flags = 8).
 */




const is31fl3742a_led_t PROGMEM g_is31fl3742a_leds[IS31FL3742A_LED_COUNT] = {
    /* Zeile 1: F-Reihe & Print/Scroll/Pause (Index 0 - 15) */
    G512_LED(0, 0),    /*   0 [0, 0] ESC */
    G512_LED(0, 1),    /*   1 [0, 1] F1 */
    G512_LED(0, 2),    /*   2 [1, 0] F2 */
    G512_LED(0, 3),    /*   3 [1, 1] F3 */
    G512_LED(0, 4),    /*   4 [2, 0] F4 */
    G512_LED(0, 6),    /*   5 [2, 1] F5 */
    G512_LED(0, 16),   /*   6 [3, 0] F6 */
    G512_LED(0, 7),    /*   7 [3, 1] F7 */
    G512_LED(0, 8),    /*   8 [4, 0] F8 */
    G512_LED(1, 0),    /*   9 [4, 1] F9 */
    G512_LED(1, 3),    /*  10 [5, 0] F10 */
    G512_LED(1, 4),    /*  11 [5, 1] F11 */
    G512_LED(1, 14),   /*  12 [6, 0] F12 */
    G512_LED(1, 5),    /*  13 [6, 1] PRINT */
    G512_LED(1, 6),    /*  14 [7, 0] SCROLL */
    G512_LED(1, 36),   /*  15 [7, 1] PAUSE */

    /* Zeile 2: Zahlenreihe + INS/HOME/PGUP + NUM/ / * - (Index 16 - 36) */
    G512_LED(0, 10),   /*  16 [0, 2] ^ (KC_GRV) */
    G512_LED(0, 11),   /*  17 [0, 3] 1 */
    G512_LED(0, 12),   /*  18 [1, 2] 2 */
    G512_LED(0, 13),   /*  19 [1, 3] 3 */
    G512_LED(0, 14),   /*  20 [2, 2] 4 */
    G512_LED(0, 5),    /*  21 [2, 3] 5 */
    G512_LED(0, 15),   /*  22 [3, 2] 6 */
    G512_LED(0, 26),   /*  23 [3, 3] 7 */
    G512_LED(0, 17),   /*  24 [4, 2] 8 */
    G512_LED(0, 18),   /*  25 [4, 3] 9 */
    G512_LED(1, 1),    /*  26 [5, 2] 0 */
    G512_LED(1, 10),   /*  27 [5, 3] ss (KC_MINS) */
    G512_LED(1, 13),   /*  28 [6, 2] akzent (KC_EQL) */
    G512_LED(1, 34),   /*  29 [7, 2] BACKSPACE */
    G512_LED(1, 15),   /*  30 [7, 3] INS */
    G512_LED(1, 16),   /*  31 [8, 2] HOME */
    G512_LED(1, 46),   /*  32 [8, 3] PGUP */
    G512_LED(1, 7),    /*  33 [9, 2] NUM */
    G512_LED(1, 8),    /*  34 [9, 3] KP_/ */
    G512_LED(1, 9),    /*  35 [10,2] KP_* */
    G512_LED(1, 49),   /*  36 [10,3] KP_- */

    /* Zeile 3: QWERTZ-Reihe + DEL/END/PGDN + KP_7/8/9/+ (Index 37 - 56) */
    G512_LED(0, 20),   /*  37 [0, 4] TAB */
    G512_LED(0, 21),   /*  38 [0, 5] Q */
    G512_LED(0, 22),   /*  39 [1, 4] W */
    G512_LED(0, 23),   /*  40 [1, 5] E */
    G512_LED(0, 24),   /*  41 [2, 4] R */
    G512_LED(0, 25),   /*  42 [2, 5] T */
    G512_LED(0, 36),   /*  43 [3, 4] Z (KC_Y) */
    G512_LED(0, 27),   /*  44 [3, 5] U */
    G512_LED(0, 28),   /*  45 [4, 4] I */
    G512_LED(1, 11),   /*  46 [4, 5] O */
    G512_LED(1, 21),   /*  47 [5, 4] P */
    G512_LED(1, 2),   /*  48 [5, 5] Ue (KC_LBRC) */
    G512_LED(1, 23),   /*  49 [6, 4] + (KC_RBRC) */
    G512_LED(1, 25),   /*  50 [7, 4] DEL */
    G512_LED(1, 26),   /*  51 [7, 5] END */
    G512_LED(1, 56),   /*  52 [8, 4] PGDN */
    G512_LED(1, 17),   /*  53 [8, 5] KP_7 */
    G512_LED(1, 18),   /*  54 [9, 4] KP_8 */
    G512_LED(1, 19),   /*  55 [9, 5] KP_9 */
    G512_LED(1, 59),   /*  56 [10,4] KP_+ */

    /* Zeile 4: ASDF-Reihe + ENTER + KP_4/5/6 (Index 57 - 73) */
    G512_LED(0, 30),   /*  57 [0, 6] CAPS */
    G512_LED(0, 31),   /*  58 [0, 7] A */
    G512_LED(0, 32),   /*  59 [1, 6] S */
    G512_LED(0, 33),   /*  60 [1, 7] D */
    G512_LED(0, 34),   /*  61 [2, 6] F */
    G512_LED(0, 35),   /*  62 [2, 7] G */
    G512_LED(0, 46),   /*  63 [3, 6] H */
    G512_LED(0, 37),   /*  64 [3, 7] J */
    G512_LED(0, 38),   /*  65 [4, 6] K */
    G512_LED(1, 31),   /*  66 [4, 7] L */
    G512_LED(1, 41),   /*  67 [5, 6] Oe (KC_SCLN) */
    G512_LED(1, 12),   /*  68 [5, 7] Ae (KC_QUOT) */
    G512_LED(1, 33),   /*  69 [6, 6] # (KC_NUHS) */
    G512_LED(1, 54),    /*  70 [6, 7] ENTER */
    G512_LED(1, 27),   /*  71 [7, 6] KP_4 */
    G512_LED(1, 28),   /*  72 [7, 7] KP_5 */
    G512_LED(1, 29),   /*  73 [8, 6] KP_6 */

    /* Zeile 5: YXCV-Reihe + UP + KP_1/2/3/ENTER (Index 74 - 91) */
    G512_LED(0, 40),   /*  74 [0, 8] LSHIFT */
    G512_LED(0, 41),   /*  75 [0, 9] <> (KC_NUBS) */
    G512_LED(0, 42),   /*  76 [1, 8] Y (KC_Z) */
    G512_LED(0, 43),   /*  77 [1, 9] X */
    G512_LED(0, 44),   /*  78 [2, 8] C */
    G512_LED(0, 54),   /*  79 [2, 9] V */
    G512_LED(0, 45),   /*  80 [3, 8] B */
    G512_LED(0, 56),   /*  81 [3, 9] N */
    G512_LED(0, 47),   /*  82 [4, 8] M */
    G512_LED(0, 48),   /*  83 [4, 9] , */
    G512_LED(1, 51),   /*  84 [5, 8] . */
    G512_LED(1, 22),   /*  85 [5, 9] - (KC_SLSH) */
    G512_LED(1, 43),   /*  86 [6, 9] RSHIFT */
    G512_LED(1, 55),  /*  87 [7, 8] UP */  /* ? PLATZHALTER: war doppelt (1,2) wie Ue, freier Slot, mit G512_PROBE pruefen */
    G512_LED(1, 37),   /*  88 [7, 9] KP_1 */
    G512_LED(1, 38),   /*  89 [8, 8] KP_2 */
    G512_LED(1, 39),   /*  90 [8, 9] KP_3 */
    G512_LED(1, 58),   /*  91 [7,11] KP_ENTER */

    /* Zeile 6: Bottom Row + LEFT/DOWN/RIGHT + KP_0/KP_. (Index 92 - 104) */
    G512_LED(0, 50),   /*  92 [0,10] LCTRL */
    G512_LED(0, 51),   /*  93 [0,11] LWIN */
    G512_LED(0, 52),   /*  94 [1,10] LALT */
    G512_LED(0, 55),   /*  95 [2,10] SPACE */
    G512_LED(0, 58),   /*  96 [3,10] ALTGR */
    G512_LED(1, 42),   /*  97 [3,11] RWIN */
    G512_LED(1, 52),   /*  98 [4,10] MENU */
    G512_LED(1, 53),   /*  99 [4,11] RCTRL */
    G512_LED(1, 35),   /* 100 [5,10] LEFT */
    G512_LED(1, 45),   /* 101 [5,11] DOWN */
    G512_LED(1, 57),   /* 102 [6,10] RIGHT */
    G512_LED(1, 47),   /* 103 [6,11] KP_0 */
    G512_LED(1, 48),   /* 104 [7,10] KP_. */

    /* Indikator-LEDs (kein Key, flags = LED_FLAG_INDICATOR in keyboard.json) */
    G512_LED(1, 20),   /* 105 NumLock-Indikator */
    G512_LED(1, 30),   /* 106 CapsLock-Indikator */
};


#undef G512_LED

/* Indikator-LEDs: Index im Array oben, Farben in config.h ueberschreibbar. */
#define G512_NUM_LOCK_LED  105
#define G512_CAPS_LOCK_LED 106

/* NumLock = blau, CapsLock = rot */
#ifndef G512_NUM_COLOR_R
#    define G512_NUM_COLOR_R 0x00
#endif
#ifndef G512_NUM_COLOR_G
#    define G512_NUM_COLOR_G 0x00
#endif
#ifndef G512_NUM_COLOR_B
#    define G512_NUM_COLOR_B 0xCC
#endif
#ifndef G512_CAPS_COLOR_R
#    define G512_CAPS_COLOR_R 0xFF
#endif
#ifndef G512_CAPS_COLOR_G
#    define G512_CAPS_COLOR_G 0x00
#endif
#ifndef G512_CAPS_COLOR_B
#    define G512_CAPS_COLOR_B 0x00
#endif

/* Mapping helper: add -DG512_LED_TEST_INDEX=<n> (e.g. in config.h) to light only
 * LED <n> in red. Use it to find out which key / chip a given index belongs to. */
bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    if (!rgb_matrix_indicators_advanced_user(led_min, led_max)) {
        return false;
    }
#ifdef G512_LED_TEST_INDEX
    for (uint8_t i = led_min; i < led_max; i++) {
        rgb_matrix_set_color(i, i == G512_LED_TEST_INDEX ? 255 : 0, 0, 0);
    }
#endif
    led_t led_state = host_keyboard_led_state();
    /* Beide LEDs werden in jedem Frame explizit gesetzt (an: Farbe, aus: schwarz),
     * dadurch ueberschreiben sie das Ergebnis jedes Effekts. */
    if (led_state.num_lock) {
        RGB_MATRIX_INDICATOR_SET_COLOR(G512_NUM_LOCK_LED, G512_NUM_COLOR_R, G512_NUM_COLOR_G, G512_NUM_COLOR_B);
    } else {
        RGB_MATRIX_INDICATOR_SET_COLOR(G512_NUM_LOCK_LED, 0, 0, 0);
    }
    if (led_state.caps_lock) {
        RGB_MATRIX_INDICATOR_SET_COLOR(G512_CAPS_LOCK_LED, G512_CAPS_COLOR_R, G512_CAPS_COLOR_G, G512_CAPS_COLOR_B);
    } else {
        RGB_MATRIX_INDICATOR_SET_COLOR(G512_CAPS_LOCK_LED, 0, 0, 0);
    }
    return true;
}

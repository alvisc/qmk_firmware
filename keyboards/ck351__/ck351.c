// Copyright 2022 Nick Brassel (@tzarc)
// SPDX-License-Identifier: GPL-2.0-or-later
#include "quantum.h"
#include "mbi.h"
#include "raw_hid.h"
#include "rgb_matrix.h"
#include "fmc.h"
#include "keymap_introspection.h"

#ifdef CK351_DEBUG_RTT
#    include "SEGGER_RTT.h"
#endif


// Stack-Frame-Struktur, die die CPU bei einem Fault automatisch anlegt
typedef struct {
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r12;
    uint32_t lr;
    uint32_t pc;
    uint32_t psr;
} hardfault_frame_t;

__attribute__((naked)) void HardFault_Handler(void) {
    __asm volatile (
        "movs r0, #4          \n"  // Prüfe EXC_RETURN Bit 2
        "mov r1, lr           \n"
        "tst r0, r1           \n"
        "beq 1f               \n"
        "mrs r0, psp          \n"  // Process Stack Pointer wurde genutzt
        "b 2f                 \n"
        "1:                   \n"
        "mrs r0, msp          \n"  // Main Stack Pointer wurde genutzt
        "2:                   \n"
        "b hardfault_report   \n"  // Sprung in die C-Funktion
    );
}

__attribute__((used, noinline, externally_visible))
void hardfault_report(hardfault_frame_t *frame) {
    __disable_irq();
    #ifdef CK351_DEBUG_RTT
    SEGGER_RTT_printf(0, "\r\n*** HARDFAULT ***\r\n"
                         "PC=%08lx LR=%08lx PSR=%08lx\r\n"
                         "R0=%08lx R1=%08lx R2=%08lx R3=%08lx R12=%08lx\r\n",
                      (unsigned long)frame->pc,
                      (unsigned long)frame->lr,
                      (unsigned long)frame->psr,
                      (unsigned long)frame->r0,
                      (unsigned long)frame->r1,
                      (unsigned long)frame->r2,
                      (unsigned long)frame->r3,
                      (unsigned long)frame->r12);
    #endif
    while (1) { __NOP(); }
}

#define NUC121_HIRC_TRIM_REG (*(volatile uint32_t *)(SYS_BASE + 0x110UL))
#define NUC121_HIRC_AUTO_TRIM (SYS_IRCTCTL_REFCKSEL_Msk | 0x2UL)
#define NUC121_HIRC_TRIM_THRESHOLD 16UL
#define CK351_RAW_HID_REPORT_SIZE 32U

// Globale Flags
static volatile bool pending_set_led;
static volatile uint8_t pending_led_index, pending_r, pending_g, pending_b;

static volatile bool pending_set_all;
static volatile uint8_t pending_all_r, pending_all_g, pending_all_b;
static volatile bool pending_save_palette;
static volatile bool pending_save_macro;
static volatile bool pending_bootloader_jump;
static volatile uint8_t pending_macro_slot, pending_macro_length;
static volatile uint8_t pending_macro_text[MBI_MACRO_MAX_LENGTH];


volatile uint32_t raw_rx_count;
volatile uint8_t  raw_rx_last_cmd;
volatile uint8_t  raw_rx_last_status;
__attribute__((used)) volatile uint32_t ck351_suspend_power_down_count;
__attribute__((used)) volatile uint32_t ck351_suspend_wakeup_count;

enum {
    CK351_RAW_RGB_SET_LED = 0x01,
    CK351_RAW_RGB_SET_ALL = 0x02,
    CK351_RAW_RGB_RESUME = 0x03,
    CK351_RAW_RGB_SAVE = 0x04,
    CK351_RAW_SET_MACRO = 0x05,
    CK351_RAW_BOOTLOADER = 0x06,
    CK351_RAW_RGB_LOAD_PROFILE = 0x07,
    CK351_RAW_RGB_SET_BULK = 0x08,
    CK351_RAW_GET_KEYCODE = 0x09,
    CK351_RAW_GET_CONFIG = 0x0A,
    CK351_RAW_GET_COLORS = 0x0B,
    CK351_RAW_GET_MACRO = 0x0C,
};

#define CK351_RAW_PROTOCOL_VERSION 1U
#define CK351_RAW_COLORS_PER_REPORT 9U // (32 - 4 Byte Kopf) / 3
_Static_assert(MBI_MACRO_MAX_LENGTH <= CK351_RAW_HID_REPORT_SIZE - 3U, "Makro passt nicht in einen Report");

enum {
    CK351_RAW_OK = 0x00,
    CK351_RAW_UNKNOWN_COMMAND = 0x01,
    CK351_RAW_RGB_BAD_LED_INDEX = 0x02,
    CK351_RAW_RGB_SAVE_FAILED = 0x03,
    CK351_RAW_BAD_MACRO = 0x04,
    CK351_RAW_RGB_LOAD_FAILED = 0x05,
    CK351_RAW_BAD_KEY_POSITION = 0x06,
};

void raw_hid_receive(uint8_t *data, uint8_t length) {
    raw_rx_last_cmd = data[0];
    raw_rx_count++;
    if (length != CK351_RAW_HID_REPORT_SIZE) {
        return;
    }

#if 0 //def CK351_DEBUG_RTT
    SEGGER_RTT_printf(0, "raw rx cmd=%u arg=%u\r\n", data[0], data[1]);
#endif

    uint8_t response[CK351_RAW_HID_REPORT_SIZE] = {0};
    uint8_t command = data[0];
    uint8_t status = CK351_RAW_OK;
    bool defer_response = false;

    switch (command) {
        case CK351_RAW_RGB_SET_LED:
            if (data[1] >= MBI_LED_COUNT) { status = CK351_RAW_RGB_BAD_LED_INDEX; break; }
            pending_set_led = true;
            pending_led_index = data[1];
            pending_r = data[2]; pending_g = data[3]; pending_b = data[4];
            break;
#if 0 //def CK351_DEBUG_RTT
            SEGGER_RTT_WriteString(0, "raw set flushed\r\n");
#endif
            break;

        case CK351_RAW_RGB_SET_ALL:
            pending_set_all = true;
            pending_all_r = data[1];
            pending_all_g = data[2];
            pending_all_b = data[3];
            break;

        case CK351_RAW_RGB_RESUME:
            mbi_set_host_override(false);
            rgb_matrix_enable_noeeprom();
            break;
#if 0
        case CK351_RAW_RGB_SAVE:
            pending_save_palette = true;
            defer_response = true;
            break;
#endif
        case CK351_RAW_SET_MACRO:
            if (data[1] == 0U || data[1] > MBI_MACRO_SLOTS || data[2] > MBI_MACRO_MAX_LENGTH) {
                status = CK351_RAW_BAD_MACRO;
                break;
            }
            for (uint8_t index = 0; index < data[2]; index++) {
                if (data[3U + index] < 0x20U || data[3U + index] > 0x7EU) {
                    status = CK351_RAW_BAD_MACRO;
                    break;
                }
            }
            if (status != CK351_RAW_OK) {
                break;
            }
            pending_macro_slot = data[1];
            pending_macro_length = data[2];
            for (uint8_t index = 0; index < data[2]; index++) {
                pending_macro_text[index] = data[3U + index];
            }
            pending_save_macro = true;
            defer_response = true;
            break;

        case CK351_RAW_BOOTLOADER:
            pending_bootloader_jump = true;
            defer_response = true;
            break;
        
        case CK351_RAW_RGB_SAVE: { // data[1] = Profil 0..7, default 0
            uint8_t profile = data[1];
            status = mbi_save_host_colors_profile(profile) ? CK351_RAW_OK : CK351_RAW_RGB_SAVE_FAILED;
            break;
        }
        case CK351_RAW_RGB_LOAD_PROFILE: { // data[1] = Profil 0..7
            uint8_t profile = data[1];
            status = mbi_load_palette_profile(profile) ? CK351_RAW_OK : CK351_RAW_RGB_LOAD_FAILED;
            break;
        }
        case CK351_RAW_RGB_SET_BULK: { // [1]=count (max 7), [2..29]=[idx,R,G,B] * count
            uint8_t count = data[1];
            if (count > 7U) {
                status = CK351_RAW_RGB_BAD_LED_INDEX;
                break;
            }
            mbi_set_host_override(true);
            for (uint8_t i = 0; i < count; i++) {
                uint8_t idx = data[2 + i * 4U];
                if (idx >= MBI_LED_COUNT) {
                    status = CK351_RAW_RGB_BAD_LED_INDEX;
                    break;
                }
                mbi_host_set_color(idx, data[3 + i * 4U], data[4 + i * 4U], data[5 + i * 4U]);
            }
            mbi_host_flush();
            break;
        }

        case CK351_RAW_GET_KEYCODE: { // [1]=layer [2]=row [3]=col
            uint8_t layer = data[1], row = data[2], col = data[3];
            memset(data, 0, length);
            data[0] = CK351_RAW_GET_KEYCODE | 0x80U;
            if (layer < keymap_layer_count() && row < MATRIX_ROWS && col < MATRIX_COLS) {
                uint16_t kc = keymap_key_to_keycode(layer, (keypos_t){ .row = row, .col = col });
                data[2] = kc >> 8;
                data[3] = kc & 0xFF;
            } else {
                data[1] = CK351_RAW_BAD_KEY_POSITION;
            }
            raw_hid_send(data, length);
            defer_response = true; // schon beantwortet
            break;
        }


        case CK351_RAW_GET_CONFIG:
            response[2] = CK351_RAW_PROTOCOL_VERSION;
            response[3] = MBI_LED_COUNT;
            response[4] = CK351_PALETTE_PROFILES;
            response[5] = mbi_get_active_profile(); // == Profilanzahl: QMK-Effekt
            response[6] = (mbi_host_override_active() ? 0x01U : 0U) |
                          (mbi_saved_palette_active() ? 0x02U : 0U) |
                          (rgb_matrix_is_enabled() ? 0x04U : 0U);
            response[7]  = rgb_matrix_get_mode();
            response[8]  = rgb_matrix_get_hue();
            response[9]  = rgb_matrix_get_sat();
            response[10] = rgb_matrix_get_val();
            response[11] = rgb_matrix_get_speed();
            response[12] = get_highest_layer(default_layer_state);
            response[13] = get_highest_layer(layer_state | default_layer_state);
            response[14] = keymap_layer_count();
            response[15] = MBI_MACRO_SLOTS;
            response[16] = mbi_get_valid_profiles();
            break;

        case CK351_RAW_GET_COLORS: { // [1]=Quelle (0xFF=live, 0..7=Profil) [2]=Start [3]=Anzahl 1..9
            uint8_t source = data[1], start = data[2], count = data[3];
            if (count == 0U || count > CK351_RAW_COLORS_PER_REPORT || start >= MBI_LED_COUNT || count > MBI_LED_COUNT - start) {
                status = CK351_RAW_RGB_BAD_LED_INDEX;
                break;
            }
            if (!mbi_read_colors(source, start, count, &response[4])) {
                status = CK351_RAW_RGB_LOAD_FAILED;
                break;
            }
            response[2] = start;
            response[3] = count;
            break;
        }

        case CK351_RAW_GET_MACRO: // [1]=Slot 1..4, Antwort: [2]=Laenge [3..]=Text
            if (!mbi_read_macro(data[1], &response[2], &response[3])) {
                status = CK351_RAW_BAD_MACRO;
            }
            break;

        default:
            status = CK351_RAW_UNKNOWN_COMMAND;
            break;
    }

    response[0] = command | 0x80U;
    response[1] = status;
    if (!defer_response) {
        raw_hid_send(response, sizeof(response));
    }
#if 0 //def CK351_DEBUG_RTT
    SEGGER_RTT_WriteString(0, "raw ack returned\r\n");
#endif
}

extern matrix_row_t raw_matrix[MATRIX_ROWS];

__attribute__((used)) void matrix_scan_kb(void) {
    matrix_scan_user();

#if 0 //def CK351_DEBUG_RTT
    static bool have_previous_scan;
    static matrix_row_t previous_raw[MATRIX_ROWS];
   // static uint32_t rtt_last_report;

  

    bool changed = !have_previous_scan;
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        if (raw_matrix[row] != previous_raw[row]) {
            changed = true;
            previous_raw[row] = raw_matrix[row];
        }
    }

if (changed ) {
//if (changed || timer_elapsed32(rtt_last_report) >= 1000) {
    //rtt_last_report = timer_read32();

    SEGGER_RTT_WriteString(0, "scan raw=");
    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        SEGGER_RTT_printf(0, "%s%08lx", row ? "/" : "",
                          (unsigned long)raw_matrix[row]);
    }

    SEGGER_RTT_WriteString(0, " key=");
    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        SEGGER_RTT_printf(0, "%s%08lx", row ? "/" : "",
                          (unsigned long)matrix_get_row(row));
    }
    SEGGER_RTT_WriteString(0, "\r\n");
}
    have_previous_scan = true;
#endif
}

__attribute__((used)) void housekeeping_task_kb(void) {
    static bool trim_initialized;
    static uint32_t default_trim;
    static uint32_t last_trim;

    if (!trim_initialized) {
        default_trim    = NUC121_HIRC_TRIM_REG;
        last_trim       = default_trim;
        trim_initialized = true;
        USBD->INTSTS = USBD_INTSTS_SOFIF_Msk;
    }

    if ((SYS->IRCTCTL & SYS_IRCTCTL_FREQSEL_Msk) != 0x2UL) {
        if (USBD->INTSTS & USBD_INTSTS_SOFIF_Msk) {
            USBD->INTSTS = USBD_INTSTS_SOFIF_Msk;
            SYS->IRCTCTL = NUC121_HIRC_AUTO_TRIM;
        }
    }

    if (SYS->IRCTISTS & (SYS_IRCTISTS_CLKERRIF_Msk | SYS_IRCTISTS_TFAILIF_Msk)) {
        NUC121_HIRC_TRIM_REG = last_trim;
        SYS->IRCTCTL = 0;
        SYS->IRCTISTS = SYS_IRCTISTS_CLKERRIF_Msk | SYS_IRCTISTS_TFAILIF_Msk;
        USBD->INTSTS = USBD_INTSTS_SOFIF_Msk;
    }

    if ((NUC121_HIRC_TRIM_REG > (default_trim + NUC121_HIRC_TRIM_THRESHOLD)) ||
        (NUC121_HIRC_TRIM_REG < (default_trim - NUC121_HIRC_TRIM_THRESHOLD))) {
        NUC121_HIRC_TRIM_REG = last_trim;
    } else {
        last_trim = NUC121_HIRC_TRIM_REG;
    }


    if (pending_set_led) {
        pending_set_led = false;
        mbi_set_host_override(true);
        mbi_host_set_color(pending_led_index, pending_r, pending_g, pending_b);
        mbi_host_flush();
    }

    if (pending_set_all) {
        pending_set_all = false;
        mbi_set_host_override(true);
        mbi_host_set_color_all(pending_all_r, pending_all_g, pending_all_b);
        mbi_host_flush();
    }

    if (pending_save_palette) {
        pending_save_palette = false;
        uint8_t response[CK351_RAW_HID_REPORT_SIZE] = {0};
        response[0] = CK351_RAW_RGB_SAVE | 0x80U;
        if (mbi_save_host_colors()) {
            rgb_matrix_enable_noeeprom();
        } else {
            response[1] = CK351_RAW_RGB_SAVE_FAILED;
        }
        raw_hid_send(response, sizeof(response));
    }

    if (pending_save_macro) {
        pending_save_macro = false;
        uint8_t response[CK351_RAW_HID_REPORT_SIZE] = {0};
        response[0] = CK351_RAW_SET_MACRO | 0x80U;
        if (!mbi_save_macro(pending_macro_slot, (const uint8_t *)pending_macro_text, pending_macro_length)) {
            response[1] = CK351_RAW_RGB_SAVE_FAILED;
        }
        raw_hid_send(response, sizeof(response));
    }

    if (pending_bootloader_jump) {
        pending_bootloader_jump = false;
        bootloader_jump();
    }


    #ifdef CK351_DEBUG_RTT
    static uint32_t loop_count, loop_last_report;
    loop_count++;
    if (timer_elapsed32(loop_last_report) >= 1000) {
        SEGGER_RTT_printf(0, "LOOP %lu Hz\r\n", (unsigned long)loop_count);
        loop_count = 0;
        loop_last_report = timer_read32();
    }
    #endif

    mbi_housekeeping();

}

void suspend_power_down_kb(void) {
    ck351_suspend_power_down_count++;
    mbi_suspend();
    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    ck351_suspend_wakeup_count++;
    mbi_resume();
    suspend_wakeup_init_user();
}

#ifdef CK351_BOOT_CONFIG_WRITE
/* Direct FMC access: no LDROM ISP software guard. Never replace a busy command;
 * bound the wait and check ISPFF before treating a read/write as successful.
 */
static bool ck351_fmc_command(uint32_t command, uint32_t address, uint32_t *value) {
    if (FMC->ISPTRG & 1U) {
        return false;
    }
    uint32_t remaining = FMC_TIMEOUT_ERASE;
    FMC->ISPCTL |= FMC_ISPCTL_ISPFF_Msk;
    FMC->ISPCMD = command;
    FMC->ISPADDR = address;
    FMC->ISPDAT = *value;
    FMC->ISPTRG = 1U;
    __ISB();
    while (FMC->ISPTRG & 1U) {
        if (remaining-- == 0U) {
            return false;
        }
    }
    if (FMC_GET_FAIL_FLAG()) {
        FMC->ISPCTL |= FMC_ISPCTL_ISPFF_Msk;
        return false;
    }
    if (command == FMC_ISPCMD_READ) {
        *value = FMC->ISPDAT;
    }
    return true;
}

static bool ck351_update_boot_config(void) {
    /* Tested on the user's CK351 hardware, but potentially dangerous: CONFIG
     * erase/program is not atomic. Power loss can destroy the boot configuration;
     * readback detects failures but cannot provide rollback after a page erase.
     */
    uint32_t config0 = 0U;
    uint32_t config1 = 0U;
    if (!ck351_fmc_command(FMC_ISPCMD_READ, FMC_CONFIG0_ADDR, &config0)) {
        return false;
    }
    uint32_t target_config0 = (config0 & ~0xC0UL) | 0xC2UL;
    /* CBS[7:6]=11 selects persistent APROM without IAP; bit 1 clears Security
     * Lock. Preserve every other bit and skip flash wear if already configured.
     */
    if (target_config0 == config0) {
        return true;
    }
    if (!ck351_fmc_command(FMC_ISPCMD_READ, FMC_CONFIG1_ADDR, &config1)) {
        return false;
    }

    /* CONFIG0 and CONFIG1 share the erased page. Keep CONFIG1 in RAM and restore
     * it even if programming CONFIG0 fails; then verify both complete words.
     */
    FMC_ENABLE_CFG_UPDATE();
    uint32_t erase_data = 0U;
    if (!ck351_fmc_command(FMC_ISPCMD_PAGE_ERASE, FMC_CONFIG0_ADDR, &erase_data)) {
        return false;
    }
    bool config0_written = ck351_fmc_command(FMC_ISPCMD_PROGRAM, FMC_CONFIG0_ADDR, &target_config0);
    bool config1_written = ck351_fmc_command(FMC_ISPCMD_PROGRAM, FMC_CONFIG1_ADDR, &config1);
    uint32_t verify_config0 = 0U;
    uint32_t verify_config1 = 0U;
    bool config0_read = ck351_fmc_command(FMC_ISPCMD_READ, FMC_CONFIG0_ADDR, &verify_config0);
    bool config1_read = ck351_fmc_command(FMC_ISPCMD_READ, FMC_CONFIG1_ADDR, &verify_config1);
    return config0_written && config1_written && config0_read && config1_read &&
           verify_config0 == target_config0 && verify_config1 == config1;
}
#endif

void bootloader_jump(void) {
    /* Both Raw HID and the Fn chord enter here. Optional CONFIG writes need
     * uninterrupted execution; save interrupt state for the failure-return path.
     */
    uint32_t interrupt_mask = __get_PRIMASK();
    __disable_irq();
    SYS_UnlockReg();
    bool config_updated = true;
#ifdef CK351_BOOT_CONFIG_WRITE
    uint32_t saved_ispctl = FMC->ISPCTL & ~FMC_ISPCTL_ISPFF_Msk;
    FMC_ENABLE_ISP();
    config_updated = ck351_update_boot_config();
    FMC->ISPCTL = saved_ispctl;
#endif
    if (config_updated) {
        /* BS survives the requested system reset, unlike a power cycle. Thus
         * enter LDROM now while retaining persistent APROM selection in CONFIG.
         */
        FMC_SET_LDROM_BOOT();
    }
    SYS_LockReg();
    if (config_updated) {
        NVIC_SystemReset();
    }
    __set_PRIMASK(interrupt_mask);
}

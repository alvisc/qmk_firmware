// Copyright 2022 Nick Brassel (@tzarc)
// SPDX-License-Identifier: GPL-2.0-or-later
#include "quantum.h"
#include "mbi.h"

#ifdef CK351_DEBUG_RTT
#    include "SEGGER_RTT.h"
#endif

#define NUC121_HIRC_TRIM_REG (*(volatile uint32_t *)(SYS_BASE + 0x110UL))
#define NUC121_HIRC_AUTO_TRIM (SYS_IRCTCTL_REFCKSEL_Msk | 0x2UL)
#define NUC121_HIRC_TRIM_THRESHOLD 16UL

extern matrix_row_t raw_matrix[MATRIX_ROWS];

__attribute__((used)) void matrix_scan_kb(void) {
    matrix_scan_user();

#ifdef CK351_DEBUG_RTT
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

    mbi_housekeeping();

}

void bootloader_jump(void) {
    // TODO: Work out how to jump to LDROM, for now just reset the board.
    NVIC_SystemReset();
}

# ARM version, CORTEX-M0/M1 are 6, CORTEX-M3/M4/M7 are 7
ARMV = 6

# MCU architecture
# NUC121 series is Cortex M0
MCU = cortex-m0

# Nuvoton NuMicro platform selection
MCU_FAMILY = NUMICRO
MCU_SERIES = NUC121

# Concrete board
BOARD = NUC121SC2AE

# Bootloader
BOOTLOADER = custom

# linker script to use
MCU_LDSCRIPT = NUC121xC2AE

# startup code to use
MCU_STARTUP = NUC121

# EEPROM backend
EEPROM_DRIVER = custom
OPT_DEFS += -DDEBOUNCE=1

# Optical matrix
CUSTOM_MATRIX = lite
SRC += matrix.c
SRC += ck351.c

# MBI5042 driver, LED mapping, and startup LED state.
SRC += mbi.c
SRC += ck351_mbi_config.c

# External EEPROM driver.
SRC += eeprom_custom.c

# Features
DEBOUNCE_TYPE = sym_defer_pk
BOOTMAGIC_ENABLE = yes
MOUSEKEY_ENABLE = yes
EXTRAKEY_ENABLE = yes
CONSOLE_ENABLE = yes
COMMAND_ENABLE = yes
NKRO_ENABLE = yes
RGB_MATRIX_ENABLE = yes
NO_USB_STARTUP_CHECK = yes
RAW_ENABLE = yes

# Reduce firmware size if needed
LTO_ENABLE = yes
#LTO_ENABLE = no

# RTT debug trace for matrix scan analysis
ifeq ($(DEBUG_RTT),yes)
OPT_DEFS += -DCK351_DEBUG_RTT
EXTRAINCDIRS += $(KEYBOARD_PATH_1) $(CHIBIOS_CONTRIB)/ext/SEGGER/RTT
SRC += $(CHIBIOS_CONTRIB)/ext/SEGGER/RTT/SEGGER_RTT.c
SRC += $(CHIBIOS_CONTRIB)/ext/SEGGER/RTT/SEGGER_RTT_printf.c
endif

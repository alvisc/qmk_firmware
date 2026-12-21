MCU = STM32L100R8
BOARD = GENERIC_STM32_L100R8

BOOTLOADER = custom
EEPROM_DRIVER = vendor
#CONSOLE_ENABLE = yes
#KEYCODE_STRING_ENABLE = yes
VIA_ENABLE = yes

# RGB matrix: forked IS31FL3742A driver with two I2C buses
# (keyboard.json: rgb_matrix.driver = custom)
SRC += g512_is31fl3742a.c

# The custom driver talks to ChibiOS I2CD1/I2CD2 directly (no i2c_master.c),
# so only the HAL I2C subsystem has to be enabled.
OPT_DEFS += -DHAL_USE_I2C=TRUE

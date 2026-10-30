/* Copyright 2024 (Ihr Name) */
/* Basierend auf dem rekonstruierten Bitbang-I2C-Treiber für 24Cxx-EEPROMs */

#include <stdint.h>
#include <string.h>

#include "eeprom_driver.h"
#include "timer.h"
#ifdef CK351_DEBUG_RTT
#    include "SEGGER_RTT.h"
#endif

#define I2C_SCL_TIMEOUT_MS 1

/* ============================================================================
 * KONFIGURATION
 * Passen Sie diese Werte an Ihre Hardware an.
 * ========================================================================= */

/* QMK-Konvention: Die 7-Bit-Adresse ist bereits um ein Bit verschoben. */
#ifndef EXTERNAL_EEPROM_I2C_BASE_ADDRESS
#    define EXTERNAL_EEPROM_I2C_BASE_ADDRESS 0xA0
#endif

/* HE24C128: 16 KiB, 64-Byte-Seiten, zwei Adressbytes. */
#ifndef EXTERNAL_EEPROM_BYTE_COUNT
#    define EXTERNAL_EEPROM_BYTE_COUNT 16384
#endif

/* Die Seitenteilung unten verwendet eine Zweierpotenz. */
#ifndef EXTERNAL_EEPROM_PAGE_SIZE
#    define EXTERNAL_EEPROM_PAGE_SIZE 64
#endif

/* Anzahl der Adressbytes (1 für <=2KiB, 2 für >=4KiB) */
#ifndef EXTERNAL_EEPROM_ADDRESS_SIZE
#    define EXTERNAL_EEPROM_ADDRESS_SIZE 2
#endif

#if EXTERNAL_EEPROM_ADDRESS_SIZE != 1 && EXTERNAL_EEPROM_ADDRESS_SIZE != 2
#    error "EEPROM address size must be 1 or 2 bytes"
#endif

#if EXTERNAL_EEPROM_PAGE_SIZE < 1 || (EXTERNAL_EEPROM_PAGE_SIZE & (EXTERNAL_EEPROM_PAGE_SIZE - 1)) != 0
#    error "EEPROM page size must be a power of two"
#endif


/* NUC121 GPIO-Basisadressen */
#define GPIO_BA         0x50004000UL
#define GPIO_PA_PDIO(n) (*(volatile uint32_t *)(GPIO_BA + 0x200 + (0x04 * (n))))
#define GPIO_PC_PDIO(n) (*(volatile uint32_t *)(GPIO_BA + 0x280 + (0x04 * (n))))



/* ============================================================================
 * DATENSTRUKTUREN (aus der Disassembly rekonstruiert)
 * ========================================================================= */

typedef struct I2C_Bus {
    void (*sda_write)(int value);
    int  (*sda_read)(void);
    int  (*scl_read)(void);
    void (*scl_write_a)(int value);
    void (*scl_write_b)(int value);
} I2C_Bus;

/* ============================================================================
 * LOW-LEVEL BITBANG-I2C (rekonstruiert)
 * ========================================================================= */

/* 0x2ED0: Steuerbyte für 24c128 erzeugen */
static uint8_t EEPROM_BuildControlByte(uint8_t ctrl)
{
    return (uint8_t)((EXTERNAL_EEPROM_I2C_BASE_ADDRESS & 0xFE) | (ctrl & 0x01));
}

/* 0x3072: Ein Byte schreiben, ACK lesen */
static int I2C_WriteByte(I2C_Bus *bus, uint8_t byte)
{
    int ack = 0;
    for (int i = 0; i < 8; i++) {
        bus->sda_write((byte >> 7) & 1);
        byte = (uint8_t)((byte & 0x7F) << 1);
        bus->scl_write_b(1);
        bus->scl_write_b(0);
    }

    bus->sda_write(1);
    bus->scl_write_a(1);
    bus->scl_write_b(1);

    int retries = 0x63;
    do {
        if (bus->sda_read() == 0) {
            ack = 1;
            break;
        }
    } while (--retries != 0);

    bus->scl_write_a(0);
    bus->scl_write_b(0);
    return ack;
}

static int I2C_WaitForSCLHigh(I2C_Bus *bus) {
    const uint32_t start_time = timer_read32();

    bus->scl_write_b(1);
    while (!bus->scl_read()) {
        if (timer_elapsed32(start_time) >= I2C_SCL_TIMEOUT_MS) {
            return 0;
        }
    }

    return 1;
}

static int I2C_BusRecover(I2C_Bus *bus) {
    bus->sda_write(1);
    bus->scl_write_a(0);

    for (uint8_t pulse = 0; pulse < 9; ++pulse) {
        if (!I2C_WaitForSCLHigh(bus)) {
            bus->sda_write(1);
            return 0;
        }
        if (bus->sda_read()) {
            break;
        }
        bus->scl_write_a(0);
    }

    bus->scl_write_a(0);
    bus->sda_write(0);
    if (!I2C_WaitForSCLHigh(bus)) {
        bus->sda_write(1);
        return 0;
    }
    bus->sda_write(1);

    return bus->scl_read() && bus->sda_read();
}

/* 0x3168: Startbedingung */
static int I2C_Start(I2C_Bus *bus) {
    bus->sda_write(1);
    if (!I2C_WaitForSCLHigh(bus)) {
        return 0;
    }

    if (!bus->sda_read() && !I2C_BusRecover(bus)) {
        return 0;
    }
    if (!bus->sda_read() || !bus->scl_read()) {
        return 0;
    }

    bus->sda_write(0);
    bus->scl_write_a(0);
    return 1;
}

/* 0x31AA: Stopbedingung */
static int I2C_Stop(I2C_Bus *bus) {
    bus->sda_write(0);
    if (!I2C_WaitForSCLHigh(bus)) {
        bus->sda_write(1);
        return 0;
    }
    bus->sda_write(1);
    return bus->scl_read() && bus->sda_read();
}

/* 0x11DE: Vollständige Transaktion (Schreiben) */
static int I2C_Transfer(I2C_Bus *bus,
                        uint8_t ctrl,
                        uint16_t addr,
                        const uint8_t *buf,
                        int len)
{
    int written = -1;

    if (!I2C_Start(bus))
        goto error;

    if (!I2C_WriteByte(bus, ctrl))
        goto error;

#if EXTERNAL_EEPROM_ADDRESS_SIZE == 2
    {
        if (!I2C_WriteByte(bus, (uint8_t)(addr >> 8)))
            goto error;
    }
#endif

    if (!I2C_WriteByte(bus, (uint8_t)(addr & 0xFF)))
        goto error;

    written = 0;
    if (buf == NULL)
        goto maybe_stop;

    while (len > 0) {
        if (!I2C_WriteByte(bus, *buf++))
            goto error;
        len--;
        written++;
    }

    goto stop;

error:
    I2C_Stop(bus);
    return written;

stop:
    I2C_Stop(bus);
    return written;

maybe_stop:
    if (len == 0)
        return written;
    goto stop;
}

/* 0x31C4: Transfer an Seitengrenze aufteilen */
static int I2C_TransferBlock(I2C_Bus *bus,
                             uint8_t ctrl,
                             uint16_t addr,
                             const uint8_t *buf,
                             int len)
{
    int page_size = EXTERNAL_EEPROM_PAGE_SIZE;
    int to_boundary = page_size - (addr & (page_size - 1));
    int chunk = (len < to_boundary) ? len : to_boundary;

    uint8_t control = EEPROM_BuildControlByte(ctrl);
    return I2C_Transfer(bus, control, addr, buf, chunk);
}

/* 0x2F60: Lesetransfer */
static int SoftwareI2C_Transfer(I2C_Bus *bus,
                                uint8_t ctrl,
                                uint16_t addr,
                                uint8_t *buf,
                                int len)
{
    uint8_t control = EEPROM_BuildControlByte(ctrl);
    int     result  = -1;

    /* Adresszeiger setzen (0-Byte-Schreibzugriff) */
    if (I2C_Transfer(bus, control, addr, NULL, 0) < 0)
        return result;

    if (!I2C_Start(bus))
        goto stop;

    if (!I2C_WriteByte(bus, (uint8_t)(control | 0x01)))
        goto stop;

    result = 0;
    if (buf == NULL)
        goto stop;

    while (len != 0) {
        uint8_t *p = buf++;
        bus->sda_write(1);
        bus->scl_write_a(1);

        for (int bit = 0; bit < 8; bit++) {
            *p = (uint8_t)(*p << 1);
            bus->scl_write_b(1);
            if (bus->sda_read())
                *p |= 0x01;
            bus->scl_write_b(0);
        }
        bus->scl_write_a(0);

        bus->sda_write(len == 1 ? 1 : 0);
        bus->scl_write_b(1);
        bus->scl_write_b(0);

        result++;
        len--;
    }

stop:
    I2C_Stop(bus);
    return result;
}

/* ============================================================================
 * HARDWARE-ABSTRAKTION (an Ihre Pins anpassen!)
 * ========================================================================= */


/* Beispiel: SDA auf PC.0, SCL auf PC.1 */
#define SDA_PIN 0
#define SCL_PIN 1
#define GPIO_PC_MODE (*(volatile uint32_t *)(GPIO_BA + 0x080))

static void sda_write(int value) {
    GPIO_PC_PDIO(SDA_PIN) = (value) ? 1 : 0;
}

static int sda_read(void) {
    return (int)(GPIO_PC_PDIO(SDA_PIN) & 0x01);
}

static int scl_read(void) {
    return (int)(GPIO_PC_PDIO(SCL_PIN) & 0x01);
}

static void scl_write_a(int value) {
    GPIO_PC_PDIO(SCL_PIN) = (value) ? 1 : 0;
    //wait_us(2);  /* ~250 kHz Halbperiode */
}

static void scl_write_b(int value) {
    GPIO_PC_PDIO(SCL_PIN) = (value) ? 1 : 0;
}



/* Statische Instanz des Bus-Deskriptors */
static I2C_Bus i2c_bus = {
    .sda_write   = sda_write,
    .sda_read    = sda_read,
    .scl_read    = scl_read,
    .scl_write_a = scl_write_a,
    .scl_write_b = scl_write_b,
};

/* ============================================================================
 * QMK EEPROM DRIVER API
 * ========================================================================= */

__attribute__((used)) void eeprom_driver_init(void) {
    const uint32_t pin_modes = (0x3UL << (SDA_PIN * 2)) | (0x3UL << (SCL_PIN * 2));
    const uint32_t open_drain = (0x2UL << (SDA_PIN * 2)) | (0x2UL << (SCL_PIN * 2));

    GPIO_PC_PDIO(SDA_PIN) = 1;
    GPIO_PC_PDIO(SCL_PIN) = 1;
    GPIO_PC_MODE = (GPIO_PC_MODE & ~pin_modes) | open_drain;

#if 0
/#ifdef CK351_DEBUG_RTT
    SEGGER_RTT_Init();

    uint8_t data[16] = {0};
    const int bytes_read = SoftwareI2C_Transfer(&i2c_bus, 0, 0, data, sizeof(data));

    SEGGER_RTT_printf(0, "EEPROM read=%d data:", bytes_read);
    for (uint8_t i = 0; i < sizeof(data); ++i) {
        SEGGER_RTT_printf(0, " %02X", data[i]);
    }
    SEGGER_RTT_WriteString(0, "\r\n");
#endif
}

void eeprom_driver_format(bool erase) {
    /* erase=false: EEPROM braucht keine Formatierung. */
    if (erase) {
        eeprom_driver_erase();
    }
}

static int EEPROM_WaitReady(void) {
    const uint8_t control = EEPROM_BuildControlByte(0);
    const uint32_t start_time = timer_read32();

    while (timer_elapsed32(start_time) < 10) {
        if (!I2C_Start(&i2c_bus)) {
            continue;
        }

        const int ready = I2C_WriteByte(&i2c_bus, control);
        I2C_Stop(&i2c_bus);
        if (ready) {
            return 1;
        }
    }

    return 0;
}

void eeprom_driver_erase(void) {
    /* Alle Bytes auf 0x00 setzen. */
    uint8_t  zero[EXTERNAL_EEPROM_PAGE_SIZE];
    uint16_t addr;

    memset(zero, 0x00, sizeof(zero));

    for (addr = 0; addr < EXTERNAL_EEPROM_BYTE_COUNT; addr += EXTERNAL_EEPROM_PAGE_SIZE) {
        if (I2C_TransferBlock(&i2c_bus, 0, addr, zero, EXTERNAL_EEPROM_PAGE_SIZE) != EXTERNAL_EEPROM_PAGE_SIZE) {
            return;
        }
        if (!EEPROM_WaitReady()) {
            return;
        }
    }
}

void eeprom_read_block(void *buf, const void *addr, size_t len) {
    uint16_t offset = (uint16_t)(uintptr_t)addr;
    SoftwareI2C_Transfer(&i2c_bus, 0, offset, (uint8_t *)buf, (int)len);
}

void eeprom_write_block(const void *buf, void *addr, size_t len) {
    uint16_t        offset = (uint16_t)(uintptr_t)addr;
    const uint8_t  *src    = (const uint8_t *)buf;

    while (len > 0) {
        int page_size = EXTERNAL_EEPROM_PAGE_SIZE;
        int to_boundary = page_size - (offset & (page_size - 1));
        int chunk = (len < (size_t)to_boundary) ? (int)len : to_boundary;

        if (I2C_TransferBlock(&i2c_bus, 0, offset, src, chunk) != chunk) {
            return;
        }
        if (!EEPROM_WaitReady()) {
            return;
        }

        offset += (uint16_t)chunk;
        src    += chunk;
        len    -= (size_t)chunk;
    }
}
// SPI stays enabled. Select the board and flash pins in interfaces.syscfg.
#include "interfaces.h"
#include <stdint.h>
#include <stdio.h>
#include <FreeRTOS.h>
#include <task.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/SPI.h>
#include "ti_drivers_config.h"

#ifdef CONFIG_MX25_CS
#define FLASH_CS CONFIG_MX25_CS
#define EXPECTED_ID 0xC22814u  // LaunchPad MX25R8035F
#else
#define FLASH_CS CONFIG_BY25_CS
#define EXPECTED_ID 0x684017u  // External BY25Q64ES
#endif

static SPI_Handle bus;

static bool exchange(uint8_t *tx, uint8_t *rx, size_t count)
{
    SPI_Transaction t = {0};
    t.txBuf = tx;
    t.rxBuf = rx;
    t.count = count;
    GPIO_write(FLASH_CS, 0);
    bool ok = SPI_transfer(bus, &t);
    GPIO_write(FLASH_CS, 1);  // Always release CS, including on timeout.
    return ok && t.status == SPI_TRANSFER_COMPLETED && t.count == count;
}

void flash_id(char *reply, size_t size)
{
    if (!bus) {
        SPI_init();
        SPI_Params p;
        SPI_Params_init(&p);
        p.mode = SPI_CONTROLLER;
        p.bitRate = 1000000;
        p.frameFormat = SPI_POL0_PHA0;
        p.transferMode = SPI_MODE_BLOCKING;
        p.transferTimeout = pdMS_TO_TICKS(100) + 1;
        bus = SPI_open(CONFIG_SPI_0, &p);
        if (!bus) {
            snprintf(reply, size, "SPI open failed");
            return;
        }
    }

    // Wake the chip, then request its three JEDEC ID bytes. No program or erase.
    uint8_t wake = 0xAB, tx[4] = {0x9F, 0, 0, 0}, rx[4] = {0};
    bool ok = exchange(&wake, rx, 1);
    vTaskDelay(pdMS_TO_TICKS(1) + 1);
    if (!ok || !exchange(tx, rx, sizeof tx)) {
        snprintf(reply, size, "SPI transfer failed");
        return;
    }
    unsigned id = ((unsigned)rx[1] << 16) | ((unsigned)rx[2] << 8) | rx[3];
    const char *status = id == EXPECTED_ID ? "OK" : "unexpected ID";
    if (id == 0 || id == 0xFFFFFF) status = "no response";
    snprintf(reply, size, "SPI %s %06X", status, id);
}

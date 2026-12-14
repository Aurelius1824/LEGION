// I2C ID checks only. The separate sensor projects handle measurements.
#include "interfaces.h"
#include <stdint.h>
#include <stdio.h>
#include <FreeRTOS.h>
#include <ti/drivers/I2C.h>
#include "ti_drivers_config.h"

#define HDC_ADDR 0x41  // ADDR high. Use 0x40 for ADDR low with the INA226 disconnected.
#define INA_ADDR 0x40  // A0 and A1 grounded. Set SDA and SCL in interfaces.syscfg.

static I2C_Handle bus;

static int_fast16_t read_reg(uint8_t address, uint8_t reg, uint8_t *data, size_t count)
{
    if (!bus) {
        I2C_init();
        I2C_Params p;
        I2C_Params_init(&p);
        p.bitRate = I2C_100kHz;
        p.transferMode = I2C_MODE_BLOCKING;
        bus = I2C_open(CONFIG_I2C_0, &p);
        if (!bus) return I2C_STATUS_ERROR;
    }
    // Write the register pointer and read the data with a repeated START.
    I2C_Transaction t = {0};
    t.targetAddress = address;
    t.writeBuf = &reg;
    t.writeCount = 1;
    t.readBuf = data;
    t.readCount = count;
    return I2C_transferTimeout(bus, &t, pdMS_TO_TICKS(50) + 1);
}

static const char *result(const char *name, int_fast16_t rc, bool match, char *out)
{
    const char *status;
    if (!bus) status = "open failed";
    else if (rc == I2C_STATUS_ADDR_NACK) status = "no response";
    else if (rc == I2C_STATUS_TIMEOUT || rc == I2C_STATUS_CLOCK_TIMEOUT) status = "timeout";
    else if (rc != I2C_STATUS_SUCCESS) status = "bus error";
    else status = match ? "OK" : "unexpected ID";
    snprintf(out, 32, "%s %s", name, status);
    return out;
}

const char *hdc_id(void)
{
    static char out[32];
    uint8_t id[4] = {0};
    int_fast16_t rc = read_reg(HDC_ADDR, 0xFC, id, 4);
    // HDC2080 returns manufacturer 0x5449 and device 0x07D0 low byte first.
    bool match = id[0] == 0x49 && id[1] == 0x54 && id[2] == 0xD0 && id[3] == 0x07;
    return result("HDC2080", rc, match, out);
}

const char *ina_id(void)
{
    static char out[32];
    uint8_t maker[2] = {0}, die[2] = {0};
    int_fast16_t rc = read_reg(INA_ADDR, 0xFE, maker, 2);
    if (rc == I2C_STATUS_SUCCESS) rc = read_reg(INA_ADDR, 0xFF, die, 2);
    // INA226 sends the high byte first. The last four bits are the revision.
    bool match = maker[0] == 0x54 && maker[1] == 0x49 &&
                 die[0] == 0x22 && (die[1] & 0xF0) == 0x60;
    return result("INA226", rc, match, out);
}

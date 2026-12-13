/* INA226 | LP-EM-CC1354P10-1
 * Header pins: 1 = 3.3 V, 20 = GND, 9 = SCL, 10 = SDA. Use 3.3 V pull-ups.
 * Import the .projectspec in CCS. XDS110 UART: 115200 8N1.
 * Ground A0/A1. Measure in series: supply + to IN+, IN- to load +.
 * Match the fitted shunt before rebuilding and flashing.
 */
#define NAME "INA226"
#define ADDRESS 0x40
#ifndef SHUNT_MOHM
#define SHUNT_MOHM 100  // For a 30 mOhm shunt (R030), change 100 to 30.
#endif
#if SHUNT_MOHM < 1 || SHUNT_MOHM > 10000
#error "Enter the shunt in whole milliohms (1 to 10000)."
#endif

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ti/drivers/I2C.h>
#include <ti/drivers/UART2.h>
#include <FreeRTOS.h>
#include <task.h>
#include <ti/drivers/Board.h>
#include "ti_drivers_config.h"

static I2C_Handle bus;
static UART2_Handle port;
static int_fast16_t status;
volatile int32_t current_uA;
volatile bool diagnostics = false;  // Set true in CCS Expressions to compare with a meter.
volatile int32_t meter_uA = 0;      // Signed meter reading in uA. Example: 100 mA = 100000.
volatile unsigned samples;
volatile bool valid;
const char *volatile last_error;
volatile unsigned uart_errors;

static TickType_t ticks(uint32_t ms)
{
    return pdMS_TO_TICKS(ms) + 1;  // allow for a partial first tick
}

// Reading a register uses a repeated START between the write and read.
static bool transfer(uint8_t *tx, size_t nw, uint8_t *rx, size_t nr)
{
    I2C_Transaction t = {0};
    t.targetAddress = ADDRESS;
    t.writeBuf = tx;
    t.writeCount = nw;
    t.readBuf = rx;
    t.readCount = nr;
    status = I2C_transferTimeout(bus, &t, ticks(50));
    return status == I2C_STATUS_SUCCESS;
}

static const char *bus_error(void)
{
    switch (status) {
    case I2C_STATUS_ADDR_NACK:     return "no response at address";
    case I2C_STATUS_DATA_NACK:     return "data rejected";
    case I2C_STATUS_TIMEOUT:
    case I2C_STATUS_CLOCK_TIMEOUT: return "I2C timeout";
    case I2C_STATUS_BUS_BUSY:      return "bus busy";
    case I2C_STATUS_ARB_LOST:      return "arbitration lost";
    default:                       return "I2C error";
    }
}

static bool read_reg(uint8_t reg, uint16_t *value)
{
    uint8_t data[2];
    if (!transfer(&reg, 1, data, 2)) return false;
    *value = ((uint16_t)data[0] << 8) | data[1];  // high byte first
    return true;
}

static bool write_reg(uint8_t reg, uint16_t value)
{
    uint8_t tx[] = {reg, (uint8_t)(value >> 8), (uint8_t)value};
    return transfer(tx, sizeof tx, NULL, 0);
}

static const char *measure(void)
{
    uint16_t maker, die, cal, flags, shunt, current;
    if (!read_reg(0xFE, &maker) || !read_reg(0xFF, &die)) return bus_error();
    if (maker != 0x5449 || (die & 0xFFF0) != 0x2260)
        return "unexpected sensor ID";

    // CAL = 2048 makes the current and shunt registers use the same counts.
    if (!write_reg(0x05, 2048) || !read_reg(0x05, &cal)) return bus_error();
    if (cal != 2048) return "calibration mismatch";

    // Trigger shunt only, averaging 16 conversions of 1.1 ms each.
    if (!write_reg(0x00, 0x4521)) return bus_error();
    TickType_t start = xTaskGetTickCount();
    do {
        vTaskDelay(ticks(3));
        if (!read_reg(0x06, &flags)) return bus_error();
        if (flags & 0x0008) break;
    } while ((TickType_t)(xTaskGetTickCount() - start) < ticks(100));
    if (!(flags & 0x0008)) return "conversion timeout";
    if (flags & 0x0004) return "math overflow";

    if (!read_reg(0x01, &shunt) || !read_reg(0x04, &current)) return bus_error();
    if (shunt == 0x7FFF || shunt == 0x8000) return "shunt at limit";
    if (current != shunt) return "current and shunt disagree";

    // Signed counts, 2.5 uV per count across the shunt. Round to the nearest uA.
    int32_t raw = current < 0x8000 ? (int32_t)current : (int32_t)current - 65536;
    int32_t half = (int32_t)SHUNT_MOHM / 2;
    current_uA = (raw * 2500 + (raw < 0 ? -half : half)) / (int32_t)SHUNT_MOHM;
    return NULL;
}

static void format_reading(char *line, size_t size)
{
    long ua = current_uA;
    if (diagnostics) {
        long ref = meter_uA;
        int64_t diff = (int64_t)ua - ref;
        snprintf(line, size,
                 "INA226  R=%u mOhm  measured=%ld uA  meter=%ld uA  diff=%s%lu uA\r\n",
                 (unsigned)SHUNT_MOHM, ua, ref, diff < 0 ? "-" : "+",
                 (unsigned long)(diff < 0 ? -diff : diff));
        return;
    }
    unsigned long mag = ua < 0 ? -ua : ua;
    snprintf(line, size, "INA226  %s%lu.%03lu mA  (R = %u mOhm)\r\n",
             ua < 0 ? "-" : "", mag / 1000, mag % 1000, (unsigned)SHUNT_MOHM);
}

// One sample per loop. In CCS, check valid before using the last reading.
static void sample(void)
{
    char line[112];
    valid = false;
    last_error = bus ? measure() : "I2C open failed";
    if (last_error) {
        snprintf(line, sizeof line, "%s error: %s\r\n", NAME, last_error);
    } else {
        format_reading(line, sizeof line);
        ++samples;
        valid = true;
    }

    size_t n = 0, len = strlen(line);
    if (!port || UART2_writeTimeout(port, line, len, &n, ticks(100))
                  != UART2_STATUS_SUCCESS || n != len)
        ++uart_errors;
}

static void sensorTask(void *arg)
{
    (void)arg;
    // MCU TX/RX in launchpad.syscfg: DIO13/DIO12 on LaunchPad, DIO24/DIO25 on AJ's PCB.
    UART2_Params uart;
    UART2_Params_init(&uart);
    uart.baudRate = 115200;
    uart.writeMode = UART2_Mode_BLOCKING;

    // Set SCL/SDA in launchpad.syscfg. LaunchPad uses DIO4/DIO5, AJs_PCB_Design_12-12-2026 uses DIO18/DIO20.
    I2C_init();
    I2C_Params i2c;
    I2C_Params_init(&i2c);
    i2c.bitRate = I2C_100kHz;
    i2c.transferMode = I2C_MODE_BLOCKING;
    vTaskDelay(ticks(20));
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        if (!port) port = UART2_open(CONFIG_UART2_0, &uart);
        if (!bus) bus = I2C_open(CONFIG_I2C_0, &i2c);
        sample();
        // Keep a one-second period. Skip missed cycles after a long pause.
        if (xTaskDelayUntil(&lastWake, pdMS_TO_TICKS(1000)) == pdFALSE)
            lastWake = xTaskGetTickCount();
    }
}

int main(void)
{
    Board_init();
    if (xTaskCreate(sensorTask, NAME, 1024, NULL, 2, NULL) == pdPASS)
        vTaskStartScheduler();
    return 1;
}

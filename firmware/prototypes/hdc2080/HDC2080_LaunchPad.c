/* HDC2080 | LP-EM-CC1354P10-1
 * Header pins: 1 = 3.3 V, 20 = GND, 9 = SCL, 10 = SDA. Use 3.3 V pull-ups.
 * Import the .projectspec in CCS. XDS110 UART: 115200 8N1.
 * Tie ADDR high for 0x41 or low for 0x40. Connect one module.
 */
#define NAME "HDC2080"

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

static uint8_t address = 0x41;
static I2C_Handle bus;
static UART2_Handle port;
static int_fast16_t status;
volatile int32_t temp_c100;
volatile uint32_t rh_pct100;
volatile unsigned samples;
volatile bool valid;
const char *volatile last_error;
volatile unsigned uart_errors;

static TickType_t ticks(uint32_t ms)
{
    return pdMS_TO_TICKS(ms) + 1;  // allow for a partial first tick
}

// Reading a register uses a repeated START between the write and read.
static bool transfer(uint8_t addr, uint8_t *tx, size_t nw, uint8_t *rx, size_t nr)
{
    I2C_Transaction t = {0};
    t.targetAddress = addr;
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

static bool read_reg(uint8_t reg, uint8_t *data, size_t count)
{
    return transfer(address, &reg, 1, data, count);
}

static bool write_reg(uint8_t reg, uint8_t value)
{
    uint8_t tx[] = {reg, value};
    return transfer(address, tx, sizeof tx, NULL, 0);
}

static uint16_t word(const uint8_t *p)
{
    return p[0] | ((uint16_t)p[1] << 8);  // low byte first
}

static const char *find_sensor(void)
{
    // The INA226 also answers at 0x40. Only remember an address after both IDs match.
    uint8_t addr = address;
    const char *error = "no response at address";
    for (int i = 0; i < 2; ++i) {
        uint8_t reg = 0xFC, id[4];
        if (transfer(addr, &reg, 1, id, sizeof id)) {
            if (word(id) == 0x5449 && word(id + 2) == 0x07D0) {
                address = addr;
                return NULL;
            }
            error = "unexpected sensor ID";
        } else if (status == I2C_STATUS_DATA_NACK) {
            error = bus_error();
        } else if (status != I2C_STATUS_ADDR_NACK) {
            return bus_error();
        }
        addr = addr == 0x41 ? 0x40 : 0x41;
    }
    return error;
}

static const char *measure(void)
{
    uint8_t data[4], ready;
    const char *error = find_sensor();
    if (error) return error;

    // Heater off. Clear any old ready flag, then start both 14-bit channels.
    if (!write_reg(0x0E, 0x00) || !write_reg(0x07, 0x80) ||
        !read_reg(0x04, &ready, 1) || !write_reg(0x0F, 0x01))
        return bus_error();

    TickType_t start = xTaskGetTickCount();
    do {
        vTaskDelay(ticks(2));
        if (!read_reg(0x04, &ready, 1)) return bus_error();
        if (ready & 0x80) break;
    } while ((TickType_t)(xTaskGetTickCount() - start) < ticks(50));
    if (!(ready & 0x80)) return "conversion timeout";
    if (!read_reg(0x00, data, 4)) return bus_error();

    // Hundredths. TI Rev C gives a -40.38 C offset at 3.3 V.
    uint32_t t = word(data), h = word(data + 2);
    temp_c100 = (int32_t)((16500u * t + 32768u) / 65536u) - 4038;
    rh_pct100 = (10000u * h + 32768u) / 65536u;
    return NULL;
}

static void format_reading(char *line, size_t size)
{
    long t = temp_c100;
    unsigned long mag = t < 0 ? -t : t;
    unsigned long rh = rh_pct100;
    snprintf(line, size, "HDC2080  %s%lu.%02lu C  %lu.%02lu %%RH\r\n",
             t < 0 ? "-" : "", mag / 100, mag % 100, rh / 100, rh % 100);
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

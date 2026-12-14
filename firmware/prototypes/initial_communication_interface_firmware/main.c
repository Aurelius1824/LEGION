/* Initial Communication Interface Firmware
 * Send one line at a time over the USB serial port. Board and pins: interfaces.syscfg.
 */
#include "interfaces.h"
#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
#include <ti/drivers/Board.h>

static const char *run_command(const char *line, char *reply, size_t size)
{
    if (strcmp(line, "PING") == 0) return "PONG";
    if (strncmp(line, "ECHO ", 5) == 0 && line[5]) return line + 5;
    if (strcmp(line, "HDC") == 0) return hdc_id();
    if (strcmp(line, "INA") == 0) return ina_id();
    if (strcmp(line, "I2C") == 0) {
        const char *hdc = hdc_id();
        const char *ina = ina_id();
        snprintf(reply, size, "%s | %s", hdc, ina);
        return reply;
    }
    if (strcmp(line, "SPI") == 0) {
        flash_id(reply, size);
        return reply;
    }
    return "Use PING, ECHO text, HDC, INA, I2C or SPI";
}

static void console(void *arg)
{
    (void)arg;
    char line[64], reply[96];
    while (!uart_open()) vTaskDelay(pdMS_TO_TICKS(500) + 1);

    // Each bus opens on its first command. A missing sensor won't block SPI.
    for (;;) {
        const char *answer = uart_read_line(line, sizeof line)
                             ? run_command(line, reply, sizeof reply)
                             : "ERROR invalid line";
        if (!uart_send_line(answer)) vTaskDelay(pdMS_TO_TICKS(20) + 1);
    }
}

int main(void)
{
    Board_init();
    if (xTaskCreate(console, "Interfaces", 1024, NULL, 2, NULL) == pdPASS)
        vTaskStartScheduler();
    return 1;
}

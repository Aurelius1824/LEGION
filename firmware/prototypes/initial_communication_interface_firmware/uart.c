// Set TX and RX in interfaces.syscfg. The host and MCU use 115200 8N1.
#include "interfaces.h"
#include <stdint.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
#include <ti/drivers/UART2.h>
#include "ti_drivers_config.h"

static UART2_Handle port;

bool uart_open(void)
{
    UART2_Params p;
    UART2_Params_init(&p);
    p.baudRate = 115200;
    p.readMode = UART2_Mode_BLOCKING;
    p.writeMode = UART2_Mode_BLOCKING;
    p.readReturnMode = UART2_ReadReturnMode_FULL;
    port = UART2_open(CONFIG_UART2_0, &p);
    if (!port) return false;
    UART2_rxEnable(port);
    return true;
}

bool uart_read_line(char *line, size_t size)
{
    size_t used = 0;
    bool bad = false;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        char ch;
        size_t n = 0;
        int_fast16_t rc = UART2_read(port, &ch, 1, &n);
        TickType_t now = xTaskGetTickCount();
        // Forget a partial command after a long pause or a USB reconnect.
        if ((TickType_t)(now - last) >= pdMS_TO_TICKS(3000)) {
            used = 0;
            bad = false;
        }
        last = now;
        if (rc != UART2_STATUS_SUCCESS || n != 1) {
            UART2_flushRx(port);
            return false;
        }
        if (ch == '\r' || ch == '\n') {
            if (bad) return false;
            if (!used) continue;
            line[used] = '\0';
            return true;
        }
        // Discard an entire damaged line rather than executing a truncated command.
        if (ch < ' ' || ch > '~' || used + 1 >= size) bad = true;
        if (!bad) line[used++] = ch;
    }
}

bool uart_send_line(const char *line)
{
    char out[100];
    size_t n = strlen(line), sent = 0;
    if (n > sizeof out - 2) return false;
    memcpy(out, line, n);
    out[n++] = '\r';
    out[n++] = '\n';
    int_fast16_t rc = UART2_writeTimeout(port, out, n, &sent, pdMS_TO_TICKS(200) + 1);
    return rc == UART2_STATUS_SUCCESS && sent == n;
}

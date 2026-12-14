#ifndef LEGION_INTERFACES_H
#define LEGION_INTERFACES_H

#include <stdbool.h>
#include <stddef.h>

bool uart_open(void);
bool uart_read_line(char *line, size_t size);
bool uart_send_line(const char *line);

const char *hdc_id(void);
const char *ina_id(void);
void flash_id(char *reply, size_t size);

#endif

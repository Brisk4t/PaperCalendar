#include "console.h"

#include <stdlib.h>
#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "settings.h"

void console_start(void)
{
    usb_serial_jtag_driver_config_t cfg = {.tx_buffer_size = 2048, .rx_buffer_size = 256};
    usb_serial_jtag_driver_install(&cfg);
    usb_serial_jtag_vfs_use_driver(); // logs go through the driver too, so they survive a USB reconnect
}

console_command_t console_poll(int *arg)
{
    static char line[32];
    static size_t len;
    char c;
    while (usb_serial_jtag_read_bytes(&c, 1, 0) == 1) {
        if (c != '\n' && c != '\r') {
            if (len < sizeof line - 1) line[len++] = c;
            continue;
        }
        line[len] = 0;
        len = 0;
        if (strcmp(line, "status") == 0) return CONSOLE_STATUS;
        if (strcmp(line, "demo") == 0) return CONSOLE_DEMO;
        if (strncmp(line, "sleep ", 6) == 0) {
            *arg = atoi(line + 6);
            return CONSOLE_SLEEP;
        }
        for (int i = 0; i < ACTION_COUNT; i++) {
            if (strcasecmp(line, action_names[i]) == 0) {
                *arg = i;
                return CONSOLE_ACTION;
            }
        }
    }
    return CONSOLE_NONE;
}

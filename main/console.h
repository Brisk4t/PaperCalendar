#pragma once

// Debug commands over USB serial: "status", "demo", "setup", "sleep <seconds>", or an action
// such as "next page" or "zoom out".
void console_start(void);

typedef enum { CONSOLE_NONE, CONSOLE_STATUS, CONSOLE_DEMO, CONSOLE_SLEEP, CONSOLE_ACTION } console_command_t;
console_command_t console_poll(int *arg); // seconds for SLEEP, action_t for ACTION

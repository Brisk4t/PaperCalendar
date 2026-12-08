// Deep sleep between updates, light sleep while the panel refreshes.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { WAKE_COLD, WAKE_TIMER, WAKE_BUTTON } wake_t;

wake_t power_wake_reason(uint32_t *button_pins); // pins are set for WAKE_BUTTON
bool power_on_usb(void); // connected to a computer: stay awake so it can be flashed and watched
void power_allow_light_sleep(bool allow); // off while Wi-Fi is up
void power_panel_wait(void);              // epd_wait_cb_t
void power_deep_sleep(uint32_t seconds) __attribute__((noreturn)); // 0 = until a button is pressed

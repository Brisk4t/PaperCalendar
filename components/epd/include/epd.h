// Good Display GDEM042F86: 4.2", 400x300, black / white / yellow / red, SSD2683 controller.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#define EPD_PIN_BUSY 5 // low while busy
#define EPD_PIN_CS 6
#define EPD_PIN_SDA 7
#define EPD_PIN_SCL 10
#define EPD_PIN_RST 20
#define EPD_PIN_DC 21

// Called repeatedly while the panel is busy; should wait a little (or sleep until BUSY goes high)
typedef void (*epd_wait_cb_t)(void);

void epd_init(epd_wait_cb_t wait);
// Shows a 2 bits per pixel frame, then puts the controller into deep sleep. Takes 12-25 s.
// Returns ESP_ERR_INVALID_RESPONSE if the panel finished too quickly to have drawn anything.
esp_err_t epd_show(const uint8_t *frame, uint32_t size, bool fast);
uint32_t epd_last_refresh_ms(void);
void epd_hold_pins(void); // keeps the panel asleep while the chip is in deep sleep

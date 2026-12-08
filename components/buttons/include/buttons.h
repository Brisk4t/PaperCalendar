// Two buttons to ground, sampled in the background. Unknown pins are learned: the first one
// pressed becomes button A, the next new one button B.
#pragma once
#include "gesture.h"

#define BUTTON_COUNT 2
#define BUTTON_WAKE_PINS 0x1E // GPIO1-4: can wake the C3 from deep sleep. GPIO0 measures the battery.
#define BUTTON_SCAN_PINS (BUTTON_WAKE_PINS | 1 << 9) // also shown on the setup page: 9 = BOOT

typedef struct {
    int button;
    gesture_kind_t kind;
} button_event_t;

typedef void (*buttons_learned_cb_t)(const int8_t pins[BUTTON_COUNT]);

// pins: GPIO numbers, -1 = not known yet. woke_by: pins that woke the chip; their press has
// often ended by the time the app runs, so it's replayed.
void buttons_start(const int8_t pins[BUTTON_COUNT], uint32_t woke_by, buttons_learned_cb_t learned);
void buttons_set_pins(const int8_t pins[BUTTON_COUNT]);
bool buttons_get(button_event_t *ev, uint32_t wait_ms);
bool buttons_idle(void);
uint32_t buttons_pressed_pins(void); // all scanned pins that read low right now
uint32_t buttons_wake_mask(void);    // pins to arm for waking up; skips any stuck low

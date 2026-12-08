// Recognizes taps, double taps, holds and a both-buttons hold. Pure logic, no hardware access.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GESTURE_DEBOUNCE_MS 20
#define GESTURE_DOUBLE_MS 350 // longest gap between the taps of a double tap
#define GESTURE_HOLD_MS 600
#define GESTURE_CHORD_MS 1500 // both buttons

typedef enum { GESTURE_NONE, GESTURE_SINGLE, GESTURE_DOUBLE, GESTURE_HOLD, GESTURE_CHORD } gesture_kind_t;

typedef struct {
    struct {
        bool raw, down;         // last sample, debounced state
        uint32_t raw_at, since; // when each last changed
        uint8_t taps;
        bool done; // this press already counted, ignore its release
    } b[2];
    bool both; // both went down together, until all are released
} gesture_t;

// Call every ~10 ms with the current levels. Reports at most one gesture per call.
gesture_kind_t gesture_update(gesture_t *g, const bool down[2], uint32_t now_ms, int *button);
// True when nothing is pressed and no gesture is pending
bool gesture_idle(const gesture_t *g);

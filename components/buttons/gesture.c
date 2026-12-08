#include "gesture.h"

// Follows one button; returns a gesture once it's certain
static gesture_kind_t update_button(gesture_t *g, int i, uint32_t now)
{
    if (g->b[i].raw != g->b[i].down && now - g->b[i].raw_at >= GESTURE_DEBOUNCE_MS) {
        g->b[i].down = g->b[i].raw;
        g->b[i].since = g->b[i].raw_at;
        if (g->b[i].down) {
            g->b[i].done = false;
        }
        else if (!g->b[i].done && !g->both && ++g->b[i].taps == 2) {
            g->b[i].taps = 0;
            return GESTURE_DOUBLE;
        }
    }
    uint32_t held = now - g->b[i].since;
    if (g->both) return GESTURE_NONE;
    if (g->b[i].down && !g->b[i].done && held >= GESTURE_HOLD_MS) {
        g->b[i].done = true;
        g->b[i].taps = 0;
        return GESTURE_HOLD;
    }
    if (!g->b[i].down && !g->b[i].raw && g->b[i].taps && held >= GESTURE_DOUBLE_MS) {
        g->b[i].taps = 0;
        return GESTURE_SINGLE;
    }
    return GESTURE_NONE;
}

gesture_kind_t gesture_update(gesture_t *g, const bool down[2], uint32_t now, int *button)
{
    gesture_kind_t result = GESTURE_NONE;
    for (int i = 0; i < 2; i++) {
        if (down[i] != g->b[i].raw) {
            g->b[i].raw = down[i];
            g->b[i].raw_at = now;
        }
    }
    for (int i = 0; i < 2 && result == GESTURE_NONE; i++) {
        result = update_button(g, i, now);
        *button = i;
    }

    // both down: only the chord counts until everything is released
    if (g->b[0].down && g->b[1].down && !g->both) {
        g->both = true;
        g->b[0].taps = g->b[1].taps = 0;
    }
    if (g->both) {
        uint32_t last = g->b[0].since > g->b[1].since ? g->b[0].since : g->b[1].since;
        if (g->b[0].down && g->b[1].down && !g->b[0].done && now - last >= GESTURE_CHORD_MS) {
            g->b[0].done = g->b[1].done = true;
            *button = 0;
            return GESTURE_CHORD;
        }
        if (!g->b[0].down && !g->b[1].down) g->both = false;
    }
    return result;
}

bool gesture_idle(const gesture_t *g)
{
    for (int i = 0; i < 2; i++) {
        if (g->b[i].raw || g->b[i].down || g->b[i].taps) return false;
    }
    return true;
}

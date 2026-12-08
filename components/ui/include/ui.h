// Draws the calendar and the setup screens into the gfx framebuffer.
#pragma once
#include "cal.h"

typedef struct {
    cal_view_t view;
    int32_t anchor; // day the view is positioned on
    time_t now;
    int week_start; // 0 = Sunday
    bool clock_24h;
    const char *notice; // short warning in the header, NULL for none
    int battery;        // percent, -1 = don't show
    bool battery_low;   // show it in red
} ui_state_t;

void ui_draw_calendar(const ui_state_t *s);

// QR code as a bitmap, so the UI doesn't depend on the generator
#define UI_QR_MAX 57
typedef struct {
    int size;
    uint8_t bits[(UI_QR_MAX * UI_QR_MAX + 7) / 8];
} ui_qr_t;

// Full-screen message: title, text lines, and an optional QR code on the right
void ui_draw_message(const char *title, const char *const *lines, int line_count, const ui_qr_t *qr);

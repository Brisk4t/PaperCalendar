#pragma once
#include "ui.h"

#define HEADER_H 28

void ui_header(const ui_state_t *s);
void ui_timegrid(const ui_state_t *s, int32_t first, int days);
void ui_month(const ui_state_t *s, int32_t first, int weeks);

void ui_centered(int cx, int y, const gfx_font_t *f, const char *str, gfx_color_t c);
// "9", "9:30", "9am", "14:00"; suffix adds am / pm on the 12 h clock
void ui_format_time(char *out, size_t size, time_t t, bool clock_24h, bool suffix);
// Day number, in a red disc when it's today
void ui_day_number(int cx, int y, const gfx_font_t *f, const char *str, int disc, bool today);
// All-day bar; open ends mean it continues on the previous / next row
void ui_bar(int x, int y, int w, int h, const cal_event_t *e, bool open_left, bool open_right);

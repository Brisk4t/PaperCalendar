// 2-week and month views: a grid of day cells
#include <stdio.h>
#include <string.h>

#include "ui_internal.h"

#define WEEKDAY_H 13
#define LINE_H 13
#define NUMBER_H 13
#define MAX_LANES 12

static int cell_x(int i) { return GFX_W * i / 7; }

// Takes the first run of `need` free lanes shared by all days in mask, or returns -1
static int take_lanes(uint8_t lanes[], int count, uint8_t mask, int need)
{
    for (int l = 0; l + need <= count; l++) {
        bool ok = true;
        for (int k = 0; k < need; k++) ok = ok && !(lanes[l + k] & mask);
        if (!ok) continue;
        for (int k = 0; k < need; k++) lanes[l + k] |= mask;
        return l;
    }
    return -1;
}

static int events_on(int32_t day)
{
    int n = 0;
    for (uint32_t i = 0; i < cal_store.count; i++) {
        int32_t a, b;
        if (!cal_event_visible(&cal_store.events[i])) continue;
        cal_event_days(&cal_store.events[i], &a, &b);
        // timed events past midnight are listed on their first day only
        if (!cal_event_is_bar(&cal_store.events[i])) b = a;
        if (day >= a && day <= b) n++;
    }
    return n;
}

// Timed event: colored square and title, or with two lines the time first and the title below
static void draw_timed(int x, int y, int w, const cal_event_t *e, int lines, bool clock_24h)
{
    const gfx_shade_t *s = cal_event_shade(e);
    gfx_round_shade(x, y + 3, 8, 8, 2, s);
    gfx_round_outline(x, y + 3, 8, 8, 2, s->base == GFX_RED ? GFX_RED : GFX_BLACK);
    if (lines == 1) {
        gfx_text_clipped(x + 10, y, w - 10, &font_helvR10, e->title, GFX_BLACK, GFX_NONE);
        return;
    }
    char t[12];
    ui_format_time(t, sizeof t, e->start, clock_24h, true);
    gfx_text(x + 10, y, &font_helvR10, t, GFX_BLACK, GFX_NONE);
    gfx_text_wrapped(x + 1, y + 12, w - 1, lines - 1, 12, &font_helvB10, e->title, GFX_BLACK, GFX_NONE);
}

static void draw_week(const ui_state_t *s, int32_t first, int y, int h, int month, bool roomy)
{
    int32_t today = cal_local_day(s->now, NULL);
    for (int i = 0; i < 7; i++) {
        int yy, m, d, x = cell_x(i), w = cell_x(i + 1) - x;
        char num[12];
        cal_civil_from_day(first + i, &yy, &m, &d);
        // light tint marks days outside the month
        static const gfx_shade_t dim = {GFX_WHITE, GFX_BLACK, 1, 0, 0, GFX_NONE};
        if (month && m != month) gfx_fill_shade(x, y, w, h, &dim);
        if (i) gfx_dotted_v(x, y, h, GFX_BLACK);
        bool is_today = first + i == today;
        if (d == 1 && !is_today) {
            snprintf(num, sizeof num, "%.3s 1", cal_month_names[m - 1]);
        }
        else {
            snprintf(num, sizeof num, "%d", d);
        }
        ui_day_number(x + w / 2, y, !month || m == month ? &font_helvB10 : &font_helvR10, num, 15, is_today);
    }
    gfx_dotted_h(0, y, GFX_W, GFX_BLACK);

    // lanes are shared by the whole week, so bars line up across days
    uint8_t lanes[MAX_LANES] = {0};
    int top = y + NUMBER_H, count = (h - NUMBER_H) / LINE_H, shown[7] = {0}, total[7];
    if (count > MAX_LANES) count = MAX_LANES;
    for (int i = 0; i < 7; i++) {
        total[i] = events_on(first + i);
        // keep the last lane for "+N more" where the day certainly overflows
        if (total[i] > count) lanes[count - 1] |= 1 << i;
    }
    for (uint32_t k = 0; k < cal_store.count; k++) {
        const cal_event_t *e = &cal_store.events[k];
        int32_t a, b;
        if (!cal_event_visible(e)) continue;
        cal_event_days(e, &a, &b);
        bool bar = cal_event_is_bar(e);
        int from = a - first, to = bar ? b - first : from;
        if (to < 0 || from > 6) continue;
        bool open_l = from < 0, open_r = to > 6;
        if (open_l) from = 0;
        if (open_r) to = 6;
        uint8_t mask = (uint8_t)((1 << (to + 1)) - (1 << from));
        // with room to spare, timed events get a time line and up to two title lines
        int need = 1;
        if (!bar && roomy && total[from] * 2 <= count) need = total[from] * 3 <= count ? 3 : 2;
        int lane = take_lanes(lanes, count, mask, need);
        if (lane < 0 && need > 1) lane = take_lanes(lanes, count, mask, need = 1);
        if (lane < 0) continue;
        for (int i = from; i <= to; i++) shown[i]++;
        int x = cell_x(from) + 2, w = cell_x(to + 1) - (bar ? 1 : 2) - x, ly = top + lane * LINE_H;
        if (bar) {
            ui_bar(x, ly, w, LINE_H - 1, e, open_l, open_r);
        }
        else {
            draw_timed(x, ly, w, e, need, s->clock_24h);
        }
    }
    for (int i = 0; i < 7; i++) {
        char more[16];
        if (total[i] <= shown[i]) continue;
        snprintf(more, sizeof more, "+%d more", total[i] - shown[i]);
        gfx_text(cell_x(i) + 4, top + (count - 1) * LINE_H, &font_helvB10, more, GFX_BLACK, GFX_NONE);
    }
}

void ui_month(const ui_state_t *s, int32_t first, int weeks)
{
    int y, month = 0, d, top = HEADER_H + WEEKDAY_H;
    if (s->view == VIEW_MONTH) cal_civil_from_day(s->anchor, &y, &month, &d);
    for (int i = 0; i < 7; i++) {
        ui_centered((cell_x(i) + cell_x(i + 1)) / 2, HEADER_H - 1, &font_helvR10, cal_weekday_names[cal_weekday(first + i)],
                    GFX_BLACK);
    }
    for (int w = 0; w < weeks; w++) {
        int y0 = top + (GFX_H - top) * w / weeks, y1 = top + (GFX_H - top) * (w + 1) / weeks;
        draw_week(s, first + w * 7, y0, y1 - y0, month, weeks == 2);
    }
}

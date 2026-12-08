#include <stdio.h>
#include <string.h>

#include "ui_internal.h"

// Google's calendar icon with today's date in it
static void draw_icon(int x, int y, int day_of_month)
{
    char num[4];
    gfx_round_shade(x, y, 19, 19, 3, &cal_styles[STYLE_RED]);
    gfx_fill(x + 2, y + 5, 15, 12, GFX_WHITE);
    snprintf(num, sizeof num, "%d", day_of_month);
    ui_centered(x + 9, y + 6, &font_helvB08, num, GFX_BLACK);
}

// "December 2026", or "Dec 2026 – Jan 2027" style when the range spans months
static void range_title(char *out, size_t size, const ui_state_t *s)
{
    int32_t first;
    int days, y1, m1, d1, y2, m2, d2;
    cal_view_range(s->view, s->anchor, s->week_start, &first, &days);
    cal_civil_from_day(first, &y1, &m1, &d1);
    cal_civil_from_day(first + days - 1, &y2, &m2, &d2);
    if (s->view == VIEW_MONTH) {
        cal_civil_from_day(s->anchor, &y1, &m1, &d1);
        m2 = m1;
    }
    const char *a = cal_month_names[m1 - 1], *b = cal_month_names[m2 - 1];
    if (s->view == VIEW_DAY) {
        snprintf(out, size, "%s %d, %d", a, d1, y1);
    }
    else if (m1 == m2) {
        snprintf(out, size, "%s %d", a, y1);
    }
    else if (y1 == y2) {
        snprintf(out, size, "%.3s \xE2\x80\x93 %.3s %d", a, b, y1);
    }
    else {
        snprintf(out, size, "%.3s %d \xE2\x80\x93 %.3s %d", a, y1, b, y2);
    }
}

// Rounded label ending at x; returns where it starts
static int draw_label(int x, const char *text, int max_w, const gfx_shade_t *s)
{
    int w = gfx_text_width(&font_helvB10, text);
    if (w > max_w) w = max_w;
    x -= w + 12;
    gfx_round_shade(x, 5, w + 12, 18, 6, s);
    gfx_text_clipped(x + 6, 7, w, &font_helvB10, text, s->text, s->halo);
    return x;
}

// Battery symbol ending at x, with the percentage if there's room; returns where it starts
static int draw_battery(int x, const ui_state_t *s, bool with_text)
{
    char text[8];
    gfx_color_t c = s->battery_low ? GFX_RED : GFX_BLACK;
    x -= 2;
    gfx_fill(x, 12, 2, 4, c);
    x -= 18;
    gfx_round_outline(x, 9, 18, 10, 2, c);
    gfx_fill(x + 2, 11, (14 * s->battery + 50) / 100, 6, c);
    if (!with_text) return x;
    snprintf(text, sizeof text, "%d%%", s->battery);
    x -= gfx_text_width(&font_helvB10, text) + 3;
    gfx_text(x, 7, &font_helvB10, text, c, GFX_NONE);
    return x;
}

void ui_header(const ui_state_t *s)
{
    char title[48];
    int y, m, d;
    cal_civil_from_day(cal_local_day(s->now, NULL), &y, &m, &d);
    draw_icon(4, 4, d);

    // from the right: view name, battery, the account or calendar shown (nothing while all are), warning
    static const gfx_shade_t outline = {GFX_WHITE, GFX_WHITE, 0, GFX_BLACK, GFX_NONE, GFX_BLACK};
    int x = draw_label(GFX_W - 3, cal_view_names[s->view], 80, &outline);
    const cal_calendar_t *cal = cal_filter_shown();
    if (s->battery >= 0) x = draw_battery(x - 5, s, !cal || !s->notice) - 1;
    if (cal) x = draw_label(x - 4, cal->name, 80, cal_color_shade(cal->color));
    if (s->notice) x = draw_label(x - 4, s->notice, 80, &cal_styles[STYLE_RED]);

    // biggest title that fits in what's left
    static const gfx_font_t *const fonts[] = {&font_helvR18, &font_helvR14, &font_helvR12};
    int space = x - 4 - 28, i = 0;
    range_title(title, sizeof title, s);
    while (i < 2 && gfx_text_width(fonts[i], title) > space) i++;
    gfx_text_clipped(28, 14 - (fonts[i]->ascent + fonts[i]->descent) / 2, space, fonts[i], title, GFX_BLACK, GFX_NONE);
}

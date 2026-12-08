#include <stdio.h>

#include "ui_internal.h"

void ui_centered(int cx, int y, const gfx_font_t *f, const char *str, gfx_color_t c)
{
    gfx_text(cx - (gfx_text_width(f, str) - 1) / 2, y, f, str, c, GFX_NONE);
}

void ui_format_time(char *out, size_t size, time_t t, bool clock_24h, bool suffix)
{
    struct tm tm;
    localtime_r(&t, &tm);
    if (clock_24h) {
        snprintf(out, size, "%d:%02d", tm.tm_hour, tm.tm_min);
        return;
    }
    int h = tm.tm_hour % 12 ? tm.tm_hour % 12 : 12;
    const char *ap = !suffix ? "" : tm.tm_hour < 12 ? "am" : "pm";
    if (tm.tm_min) {
        snprintf(out, size, "%d:%02d%s", h, tm.tm_min, ap);
    }
    else {
        snprintf(out, size, "%d%s", h, ap);
    }
}

void ui_day_number(int cx, int y, const gfx_font_t *f, const char *str, int disc, bool today)
{
    if (today) gfx_disc(cx, y + (f->ascent + f->descent) / 2, disc, GFX_RED);
    // white outline keeps it readable on the tinted cells
    int x = cx - (gfx_text_width(f, str) - 1) / 2;
    gfx_text(x, y, f, str, today ? GFX_WHITE : GFX_BLACK, today ? GFX_NONE : GFX_WHITE);
}

void ui_bar(int x, int y, int w, int h, const cal_event_t *e, bool open_left, bool open_right)
{
    const gfx_shade_t *s = cal_event_shade(e);
    // square off the continuing ends by drawing the rounded box past them
    gfx_clip_t old = gfx_set_clip(x, y, w, h);
    gfx_round_shade(x - (open_left ? 4 : 0), y, w + (open_left ? 4 : 0) + (open_right ? 4 : 0), h, 3, s);
    gfx_text_clipped(x + 3, y + (h - 13) / 2, w - 5, &font_helvR10, e->title, s->text, s->halo);
    gfx_restore_clip(old);
}

void ui_draw_calendar(const ui_state_t *s)
{
    int32_t first;
    int days;
    gfx_clear(GFX_WHITE);
    cal_view_range(s->view, s->anchor, s->week_start, &first, &days);
    ui_header(s);
    if (days <= 7) {
        ui_timegrid(s, first, days);
    }
    else {
        ui_month(s, first, days / 7);
    }
}

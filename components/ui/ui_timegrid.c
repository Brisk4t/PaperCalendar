// Day, 3-day and week views: day columns over an hour grid
#include <stdio.h>
#include <string.h>

#include "ui_internal.h"

#define GUTTER 39
#define BAR_H 15
#define MAX_BAR_ROWS 4
#define MAX_PER_DAY 48
#define MIN_BLOCK_H 15 // one line of normal text
#define MIN_MINUTES 20 // shorter events take this much room when checking for overlaps

typedef struct {
    const cal_event_t *e;
    int start, end; // minutes within the day
    int col, cols;  // position among overlapping events
} block_t;

typedef struct {
    int32_t first;
    int days;
    int top, hour0, hour1; // grid position and visible hours
} grid_t;

static int col_x(const grid_t *g, int i) { return GUTTER + (GFX_W - GUTTER) * i / g->days; }
static int minute_y(const grid_t *g, int min)
{
    return g->top + (min - g->hour0 * 60) * (GFX_H - 1 - g->top) / ((g->hour1 - g->hour0) * 60);
}

// Minutes of the event that fall on this day; false if none
static bool clip_to_day(const cal_event_t *e, int32_t day, int *start, int *end)
{
    int32_t a, b;
    if (cal_event_is_bar(e) || !cal_event_visible(e)) return false;
    cal_event_days(e, &a, &b);
    if (day < a || day > b) return false;
    cal_local_day(e->start, start);
    cal_local_day(e->end, end);
    if (day > a) *start = 0;
    if (day < b || (*end == 0 && e->end > e->start)) *end = 1440;
    return true;
}

// Working hours by default, stretched so that no event is hidden
static void pick_hours(grid_t *g)
{
    g->hour0 = 8;
    g->hour1 = 19;
    for (uint32_t i = 0; i < cal_store.count; i++) {
        for (int d = 0; d < g->days; d++) {
            int s, e;
            if (!clip_to_day(&cal_store.events[i], g->first + d, &s, &e)) continue;
            if (s / 60 < g->hour0) g->hour0 = s / 60;
            if ((e + 59) / 60 > g->hour1) g->hour1 = (e + 59) / 60;
        }
    }
}

static void draw_day_headers(const grid_t *g, int32_t today)
{
    for (int i = 0; i < g->days; i++) {
        int y, m, d, cx = (col_x(g, i) + col_x(g, i + 1)) / 2;
        char num[4];
        cal_civil_from_day(g->first + i, &y, &m, &d);
        snprintf(num, sizeof num, "%d", d);
        bool is_today = g->first + i == today;
        ui_centered(cx, HEADER_H, &font_helvB10, cal_weekday_names[cal_weekday(g->first + i)],
                    is_today ? GFX_RED : GFX_BLACK);
        ui_day_number(cx, HEADER_H + 13, &font_helvR18, num, 22, is_today);
    }
}

// All-day strip. Returns its height.
static int draw_bars(const grid_t *g, int top)
{
    uint8_t used[MAX_BAR_ROWS] = {0}; // one bit per day
    int hidden[7] = {0}, rows = 0;
    for (uint32_t i = 0; i < cal_store.count; i++) {
        const cal_event_t *e = &cal_store.events[i];
        int32_t a, b;
        if (!cal_event_is_bar(e) || !cal_event_visible(e)) continue;
        cal_event_days(e, &a, &b);
        int from = a - g->first, to = b - g->first;
        if (to < 0 || from >= g->days) continue;
        bool open_l = from < 0, open_r = to >= g->days;
        if (open_l) from = 0;
        if (open_r) to = g->days - 1;
        // first row with all of the event's days free; the last row is kept for "+N"
        uint8_t mask = (uint8_t)((1 << (to + 1)) - (1 << from));
        int r = 0;
        while (r < MAX_BAR_ROWS - 1 && (used[r] & mask)) r++;
        if (r == MAX_BAR_ROWS - 1) {
            for (int d = from; d <= to; d++) hidden[d]++;
            continue;
        }
        used[r] |= mask;
        if (r + 1 > rows) rows = r + 1;
        int x = col_x(g, from) + 1;
        ui_bar(x, top + r * BAR_H, col_x(g, to + 1) - 2 - x, BAR_H - 1, e, open_l, open_r);
    }
    for (int d = 0; d < g->days; d++) {
        char more[16];
        if (!hidden[d]) continue;
        rows = MAX_BAR_ROWS;
        snprintf(more, sizeof more, g->days > 3 ? "+%d" : "+%d more", hidden[d]);
        gfx_text(col_x(g, d) + 4, top + (MAX_BAR_ROWS - 1) * BAR_H, &font_helvB10, more, GFX_BLACK, GFX_NONE);
    }
    return rows * BAR_H + 2;
}

static void draw_hour_lines(const grid_t *g, bool clock_24h)
{
    // label every second hour when the rows get too short
    int row_h = (GFX_H - g->top) / (g->hour1 - g->hour0), every = row_h < 14 ? 2 : 1;
    for (int h = g->hour0; h <= g->hour1; h++) {
        int y = minute_y(g, h * 60);
        if (h < g->hour1) gfx_dotted_h(GUTTER - 4, y, GFX_W - GUTTER + 4, GFX_BLACK);
        if (h == g->hour0 || h == g->hour1 || (h - g->hour0) % every) continue;
        char label[12];
        if (clock_24h) {
            snprintf(label, sizeof label, "%02d:00", h);
        }
        else {
            snprintf(label, sizeof label, "%d %s", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM");
        }
        gfx_text(GUTTER - 5 - gfx_text_width(&font_helvR10, label), y - 7, &font_helvR10, label, GFX_BLACK, GFX_NONE);
    }
    for (int i = 0; i < g->days; i++) gfx_dotted_v(col_x(g, i) - 1, g->top - 4, GFX_H - g->top + 4, GFX_BLACK);
}

// Gives overlapping events side-by-side columns. Blocks are sorted by start.
static void assign_columns(block_t *b, int n)
{
    int group = 0, group_end = -1, col_end[MAX_PER_DAY], cols = 0;
    for (int i = 0; i <= n; i++) {
        if (i == n || b[i].start >= group_end) {
            for (int k = group; k < i; k++) b[k].cols = cols;
            group = i;
            group_end = -1;
            cols = 0;
            if (i == n) break;
        }
        int end = b[i].end < b[i].start + MIN_MINUTES ? b[i].start + MIN_MINUTES : b[i].end, c = 0;
        while (c < cols && col_end[c] > b[i].start) c++;
        if (c == cols) cols++;
        col_end[c] = end;
        b[i].col = c;
        if (end > group_end) group_end = end;
    }
}

// Short events are drawn taller to fit their text, as far as the next event leaves room
static int block_height(const grid_t *g, const block_t *blocks, int n, int i)
{
    int y = minute_y(g, blocks[i].start), h = minute_y(g, blocks[i].end) - y;
    if (h >= MIN_BLOCK_H) return h;
    int limit = MIN_BLOCK_H;
    for (int k = i + 1; k < n; k++) {
        int gap = minute_y(g, blocks[k].start) - y;
        if (blocks[k].start >= blocks[i].start + MIN_MINUTES && gap < limit) limit = gap;
    }
    return h > limit ? h : limit;
}

static void draw_block(const grid_t *g, const block_t *b, int x, int w, int h, const ui_state_t *s)
{
    const gfx_shade_t *sh = cal_event_shade(b->e);
    // bold where there's width for it; the small font only where nothing else fits
    const gfx_font_t *title_font = g->days == 1 ? &font_helvB12 : g->days == 3 ? &font_helvB10 : &font_helvR10;
    const gfx_font_t *time_font = g->days == 1 ? &font_helvR12 : &font_helvR10;
    if (h < title_font->ascent + title_font->descent + 1) title_font = time_font = &font_helvR10;
    if (h < MIN_BLOCK_H - 1) title_font = time_font = &font_helvR08;
    int y = minute_y(g, b->start), bx = x + w * b->col / b->cols, bw = x + w * (b->col + 1) / b->cols - bx - 1;
    if (y + h > GFX_H) y = GFX_H - h;

    gfx_round_shade(bx, y, bw, h - 1, 3, sh);
    int edge = sh->border != GFX_NONE;
    gfx_clip_t old = gfx_set_clip(bx + edge, y + edge, bw - 2 * edge, h - 1 - 2 * edge);
    int line_h = title_font->ascent + title_font->descent - 1, lines = (h - 1) / line_h;
    int pad = lines * line_h + 2 <= h ? 1 : 0;
    if (title_font == &font_helvR08) pad = (h - 11) / 2;
    if (lines < 1) lines = 1;

    char from[12], to[12], when[32];
    ui_format_time(from, sizeof from, b->e->start, s->clock_24h, false);
    ui_format_time(to, sizeof to, b->e->end, s->clock_24h, true);
    snprintf(when, sizeof when, "%s \xE2\x80\x93 %s", from, to);
    // start time only where the full range would be cut off
    if (gfx_text_width(time_font, when) > bw - 3) ui_format_time(when, sizeof when, b->e->start, s->clock_24h, true);
    int used = gfx_text_wrapped(bx + 3, y + pad, bw - 4, lines, line_h, title_font, b->e->title, sh->text, sh->halo);
    if (used < lines) gfx_text_clipped(bx + 3, y + pad + used * line_h, bw - 4, time_font, when, sh->text, sh->halo);
    gfx_restore_clip(old);
}

static void draw_day(const grid_t *g, int i, const ui_state_t *s)
{
    block_t blocks[MAX_PER_DAY];
    int n = 0;
    for (uint32_t k = 0; k < cal_store.count && n < MAX_PER_DAY; k++) {
        block_t *b = &blocks[n];
        b->e = &cal_store.events[k];
        if (clip_to_day(b->e, g->first + i, &b->start, &b->end)) n++;
    }
    assign_columns(blocks, n);
    int x = col_x(g, i), w = col_x(g, i + 1) - x - 2;
    for (int k = 0; k < n; k++) draw_block(g, &blocks[k], x, w, block_height(g, blocks, n, k), s);
}

// Red line with a dot, like Google's
static void draw_now_line(const grid_t *g, int col, int minute)
{
    if (minute < g->hour0 * 60 || minute > g->hour1 * 60) return;
    int y = minute_y(g, minute), x = col_x(g, col);
    gfx_fill(x - 1, y - 2, col_x(g, col + 1) - x, 4, GFX_WHITE); // keeps it visible on top of events
    gfx_fill(x - 1, y - 1, col_x(g, col + 1) - x, 2, GFX_RED);
    gfx_disc(x, y, 8, GFX_RED);
}

void ui_timegrid(const ui_state_t *s, int32_t first, int days)
{
    int minute;
    int32_t today = cal_local_day(s->now, &minute);
    grid_t g = {.first = first, .days = days};
    pick_hours(&g);
    draw_day_headers(&g, today);
    int strip = HEADER_H + 37;
    g.top = strip + draw_bars(&g, strip) + 1;
    draw_hour_lines(&g, s->clock_24h);
    for (int i = 0; i < days; i++) draw_day(&g, i, s);
    if (today >= first && today < first + days) draw_now_line(&g, today - first, minute);
}

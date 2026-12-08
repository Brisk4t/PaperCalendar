#include <stdio.h>
#include <strings.h>

#include "cal.h"

#define SOLID(c, text) {c, c, 0, text, GFX_NONE, GFX_NONE}
#define LINES(c, line, text, border) {c, line, GFX_LINES, text, c | GFX_KEEPOUT, border}
#define DITHER(c, mix, level, text, halo) {c, mix, level, text, halo, GFX_NONE}

const gfx_shade_t cal_styles[STYLE_COUNT] = {
    [STYLE_RED] = SOLID(GFX_RED, GFX_WHITE),
    [STYLE_YELLOW] = SOLID(GFX_YELLOW, GFX_BLACK),
    [STYLE_WHITE] = {GFX_WHITE, GFX_WHITE, 0, GFX_BLACK, GFX_NONE, GFX_BLACK},
    [STYLE_BLACK] = {GFX_BLACK, GFX_BLACK, 0, GFX_WHITE, GFX_NONE, GFX_WHITE},
    [STYLE_WHITE_LINES] = LINES(GFX_WHITE, GFX_BLACK, GFX_BLACK, GFX_BLACK),
    [STYLE_BLACK_LINES] = LINES(GFX_BLACK, GFX_WHITE, GFX_WHITE, GFX_WHITE),
    [STYLE_YELLOW_LINES] = LINES(GFX_YELLOW, GFX_BLACK, GFX_BLACK, GFX_NONE),
    [STYLE_RED_LINES] = LINES(GFX_RED, GFX_WHITE, GFX_WHITE, GFX_NONE),
    [STYLE_ORANGE] = DITHER(GFX_YELLOW, GFX_RED, 8, GFX_BLACK, GFX_YELLOW),
    [STYLE_PINK] = DITHER(GFX_WHITE, GFX_RED, 5, GFX_BLACK, GFX_WHITE),
    [STYLE_DARK_RED] = DITHER(GFX_BLACK, GFX_RED, 8, GFX_WHITE, GFX_BLACK),
    [STYLE_PALE_YELLOW] = DITHER(GFX_WHITE, GFX_YELLOW, 8, GFX_BLACK, GFX_NONE),
    [STYLE_OLIVE] = DITHER(GFX_YELLOW, GFX_BLACK, 6, GFX_BLACK, GFX_YELLOW),
    [STYLE_GRAY] = DITHER(GFX_WHITE, GFX_BLACK, 8, GFX_BLACK, GFX_WHITE),
    [STYLE_LIGHT_GRAY] = DITHER(GFX_WHITE, GFX_BLACK, 2, GFX_BLACK, GFX_WHITE),
    [STYLE_DARK_GRAY] = DITHER(GFX_BLACK, GFX_WHITE, 4, GFX_WHITE, GFX_BLACK),
};

// For each color: what the API reports for calendars (Google's old, paler palette), what Google
// Calendar really shows, and the style used unless changed in setup
static const struct {
    char api[8];
    uint32_t rgb;
} palette[COLOR_COUNT] = {
    [COLOR_TOMATO] = {"#f83a22", 0xd50000},    [COLOR_FLAMINGO] = {"#d06b64", 0xe67c73},
    [COLOR_CHERRY] = {"#f691b2", 0xd81b60},    [COLOR_RADICCHIO] = {"#cca6ac", 0xad1457},
    [COLOR_TANGERINE] = {"#fa573c", 0xf4511e}, [COLOR_PUMPKIN] = {"#ff7537", 0xef6c00},
    [COLOR_MANGO] = {"#ffad46", 0xf09300},     [COLOR_BANANA] = {"#fad165", 0xf6bf26},
    [COLOR_CITRON] = {"#fbe983", 0xe4c441},    [COLOR_AVOCADO] = {"#b3dc6c", 0xc0ca33},
    [COLOR_PISTACHIO] = {"#7bd148", 0x7cb342}, [COLOR_SAGE] = {"#92e1c0", 0x33b679},
    [COLOR_BASIL] = {"#16a765", 0x0b8043},     [COLOR_EUCALYPTUS] = {"#42d692", 0x009688},
    [COLOR_PEACOCK] = {"#9fe1e7", 0x039be5},   [COLOR_COBALT] = {"#9fc6e7", 0x4285f4},
    [COLOR_BLUEBERRY] = {"#4986e7", 0x3f51b5}, [COLOR_LAVENDER] = {"#9a9cff", 0x7986cb},
    [COLOR_WISTERIA] = {"#b99aff", 0xb39ddb},  [COLOR_AMETHYST] = {"#a47ae2", 0x9e69af},
    [COLOR_GRAPE] = {"#cd74e6", 0x8e24aa},     [COLOR_COCOA] = {"#ac725e", 0x795548},
    [COLOR_BIRCH] = {"#cabdbf", 0xa79b8e},     [COLOR_GRAPHITE] = {"#c2c2c2", 0x616161},
};

const uint8_t cal_default_styles[COLOR_COUNT] = {
    [COLOR_TOMATO] = STYLE_RED,          [COLOR_FLAMINGO] = STYLE_PINK,       [COLOR_CHERRY] = STYLE_PINK,
    [COLOR_RADICCHIO] = STYLE_RED_LINES, [COLOR_TANGERINE] = STYLE_ORANGE,    [COLOR_PUMPKIN] = STYLE_ORANGE,
    [COLOR_MANGO] = STYLE_YELLOW_LINES,  [COLOR_BANANA] = STYLE_YELLOW,       [COLOR_CITRON] = STYLE_YELLOW,
    [COLOR_AVOCADO] = STYLE_PALE_YELLOW, [COLOR_PISTACHIO] = STYLE_PALE_YELLOW, [COLOR_SAGE] = STYLE_PALE_YELLOW,
    [COLOR_BASIL] = STYLE_OLIVE,         [COLOR_EUCALYPTUS] = STYLE_OLIVE,    [COLOR_PEACOCK] = STYLE_BLACK,
    [COLOR_COBALT] = STYLE_BLACK,        [COLOR_BLUEBERRY] = STYLE_BLACK_LINES, [COLOR_LAVENDER] = STYLE_WHITE_LINES,
    [COLOR_WISTERIA] = STYLE_WHITE_LINES, [COLOR_AMETHYST] = STYLE_DARK_RED,  [COLOR_GRAPE] = STYLE_DARK_RED,
    [COLOR_COCOA] = STYLE_DARK_RED,      [COLOR_BIRCH] = STYLE_WHITE,         [COLOR_GRAPHITE] = STYLE_GRAY,
};

static const uint8_t *styles = cal_default_styles;
static uint8_t bars;

void cal_set_styles(const uint8_t s[COLOR_COUNT], uint8_t bar_style)
{
    styles = s;
    bars = bar_style;
}

const gfx_shade_t *cal_color_shade(uint8_t color)
{
    uint8_t s = styles[color < COLOR_COUNT ? color : COLOR_PEACOCK];
    return &cal_styles[s < STYLE_COUNT ? s : STYLE_BLACK];
}

const gfx_shade_t *cal_event_shade(const cal_event_t *e)
{
    if (bars >= 1 && bars <= STYLE_COUNT && cal_event_is_bar(e)) return &cal_styles[bars - 1];
    return cal_color_shade(e->color == COLOR_OF_CALENDAR ? cal_store.calendars[e->calendar].color : e->color);
}

cal_color_t cal_color_from_event_id(int id)
{
    static const uint8_t map[] = {COLOR_OF_CALENDAR, COLOR_LAVENDER, COLOR_SAGE, COLOR_GRAPE, COLOR_FLAMINGO, COLOR_BANANA,
                                  COLOR_TANGERINE, COLOR_PEACOCK, COLOR_GRAPHITE, COLOR_BLUEBERRY, COLOR_BASIL, COLOR_TOMATO};
    return id >= 1 && id <= 11 ? map[id] : COLOR_OF_CALENDAR;
}

cal_color_t cal_color_from_hex(const char *hex)
{
    unsigned rgb;
    for (int i = 0; i < COLOR_COUNT; i++) {
        if (strcasecmp(hex, palette[i].api) == 0) return i;
    }
    if (sscanf(hex, "#%6x", &rgb) != 1) return COLOR_PEACOCK;
    // custom color: take the closest one
    int best = 0, best_distance = 1 << 30;
    for (int i = 0; i < COLOR_COUNT; i++) {
        int distance = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            int d = (int)(rgb >> shift & 255) - (int)(palette[i].rgb >> shift & 255);
            distance += d * d;
        }
        if (distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    return best;
}

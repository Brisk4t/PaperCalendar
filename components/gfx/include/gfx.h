// Drawing into a 400x300, 4-color framebuffer. No hardware access, so it also builds on a PC.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GFX_W 400
#define GFX_H 300
#define GFX_FB_SIZE (GFX_W * GFX_H / 4)

// Values are the panel's native 2-bit codes
typedef enum { GFX_BLACK = 0, GFX_WHITE = 1, GFX_YELLOW = 2, GFX_RED = 3 } gfx_color_t;
#define GFX_NONE 0xFF
#define GFX_KEEPOUT 0x10 // added to a halo color: clears a box around the text instead of an outline

typedef struct {
    uint16_t code;
    uint16_t offset;
    uint8_t w, h;
    int8_t xoff, yoff;
    uint8_t advance;
} gfx_glyph_t;

typedef struct {
    const gfx_glyph_t *glyphs;
    const uint8_t *bits;
    uint16_t count;
    uint8_t ascent, descent;
} gfx_font_t;

extern const gfx_font_t font_helvR08, font_helvB08, font_helvR10, font_helvB10, font_helvR12, font_helvB12, font_helvR14,
    font_helvB14, font_helvR18;

#define GFX_LINES 0xFF // level: horizontal lines of `mix` instead of dithering

// A fill of one or two colors, plus the text color that stays readable on it
typedef struct {
    uint8_t base, mix; // gfx_color_t
    uint8_t level;     // how many of every 16 pixels use `mix`, or GFX_LINES
    uint8_t text;      // text color
    uint8_t halo;      // cleared around the text: color, color | GFX_KEEPOUT, or GFX_NONE
    uint8_t border;    // 1 px edge, GFX_NONE for none
} gfx_shade_t;

typedef struct {
    int16_t x0, y0, x1, y1; // x1 / y1 exclusive
} gfx_clip_t;

const uint8_t *gfx_buffer(void);
void gfx_clear(gfx_color_t c);
gfx_clip_t gfx_set_clip(int x, int y, int w, int h); // returns the previous clip
void gfx_restore_clip(gfx_clip_t c);
void gfx_pixel(int x, int y, gfx_color_t c);
gfx_color_t gfx_get(int x, int y);
void gfx_fill(int x, int y, int w, int h, gfx_color_t c);
void gfx_fill_shade(int x, int y, int w, int h, const gfx_shade_t *s);
void gfx_round_shade(int x, int y, int w, int h, int r, const gfx_shade_t *s);
void gfx_round_outline(int x, int y, int w, int h, int r, gfx_color_t c);
void gfx_disc(int cx, int cy, int d, gfx_color_t c); // d = diameter, centered on cx, cy
void gfx_dotted_h(int x, int y, int w, gfx_color_t c);
void gfx_dotted_v(int x, int y, int h, gfx_color_t c);

// Text. y is the top of the line; line height is ascent + descent.
int gfx_text(int x, int y, const gfx_font_t *f, const char *s, gfx_color_t c, uint8_t halo);
int gfx_text_width(const gfx_font_t *f, const char *s);
// Number of bytes of s that fit in max_w
size_t gfx_text_fit(const gfx_font_t *f, const char *s, int max_w);
// Draws s, cut off at the last character that fits (Google Calendar clips the same way)
void gfx_text_clipped(int x, int y, int max_w, const gfx_font_t *f, const char *s, gfx_color_t c, uint8_t halo);
// Word-wraps s into max_lines lines, returns the number of lines drawn
int gfx_text_wrapped(int x, int y, int max_w, int max_lines, int line_h, const gfx_font_t *f, const char *s,
                     gfx_color_t c, uint8_t halo);

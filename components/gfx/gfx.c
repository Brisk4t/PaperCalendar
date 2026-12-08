#include "gfx.h"

#include <string.h>

static uint8_t fb[GFX_FB_SIZE];
static gfx_clip_t clip = {0, 0, GFX_W, GFX_H};

static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

const uint8_t *gfx_buffer(void) { return fb; }

void gfx_clear(gfx_color_t c) { memset(fb, c * 0x55, sizeof fb); }

// Limits drawing to a rectangle, inside whatever clip is already active
gfx_clip_t gfx_set_clip(int x, int y, int w, int h)
{
    gfx_clip_t old = clip;
    if (x > clip.x0) clip.x0 = x;
    if (y > clip.y0) clip.y0 = y;
    if (x + w < clip.x1) clip.x1 = x + w;
    if (y + h < clip.y1) clip.y1 = y + h;
    return old;
}

void gfx_restore_clip(gfx_clip_t c) { clip = c; }

void gfx_pixel(int x, int y, gfx_color_t c)
{
    if (x < clip.x0 || x >= clip.x1 || y < clip.y0 || y >= clip.y1) return;
    uint8_t *p = &fb[(y * GFX_W + x) / 4];
    int shift = 6 - 2 * (x % 4);
    *p = (*p & ~(3 << shift)) | (c << shift);
}

gfx_color_t gfx_get(int x, int y) { return (fb[(y * GFX_W + x) / 4] >> (6 - 2 * (x % 4))) & 3; }

// row: distance from the top of the shape, so lines always start the same way
static void shade_pixel(int x, int y, int row, const gfx_shade_t *s)
{
    bool mix = s->level == GFX_LINES ? row % 4 == 2 : bayer[y & 3][x & 3] < s->level;
    gfx_pixel(x, y, mix ? s->mix : s->base);
}

void gfx_fill(int x, int y, int w, int h, gfx_color_t c)
{
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) gfx_pixel(i, j, c);
    }
}

void gfx_fill_shade(int x, int y, int w, int h, const gfx_shade_t *s) { gfx_round_shade(x, y, w, h, 0, s); }

// How far a rounded rectangle's edge is inset on row j
static int corner_inset(int j, int h, int r)
{
    int dy = j < r ? r - j : (j >= h - r ? j - (h - r) + 1 : 0);
    if (dy == 0) return 0;
    int inset = 0;
    // half-pixel centers: (2*dx - 1)^2 + (2*dy - 1)^2 <= (2r)^2
    while (inset < r) {
        int dx = 2 * (r - inset) - 1, d = 2 * dy - 1;
        if (dx * dx + d * d <= 4 * r * r) break;
        inset++;
    }
    return inset;
}

void gfx_round_shade(int x, int y, int w, int h, int r, const gfx_shade_t *s)
{
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    for (int j = 0; j < h; j++) {
        int in = corner_inset(j, h, r);
        for (int i = in; i < w - in; i++) shade_pixel(x + i, y + j, j, s);
    }
    if (s->border != GFX_NONE) gfx_round_outline(x, y, w, h, r, s->border);
}

void gfx_round_outline(int x, int y, int w, int h, int r, gfx_color_t c)
{
    for (int j = 0; j < h; j++) {
        int in = corner_inset(j, h, r);
        // on curved rows, run the edge up to where the neighboring row starts
        int next = j == 0 || j == h - 1 ? (w + 1) / 2 : corner_inset(j < h / 2 ? j - 1 : j + 1, h, r);
        int run = next > in ? next - in : 1;
        for (int i = in; i < in + run; i++) {
            gfx_pixel(x + i, y + j, c);
            gfx_pixel(x + w - 1 - i, y + j, c);
        }
    }
}

void gfx_disc(int cx, int cy, int d, gfx_color_t c)
{
    gfx_shade_t s = {.base = c, .mix = c, .border = GFX_NONE};
    gfx_round_shade(cx - d / 2, cy - d / 2, d, d, d / 2, &s);
}

void gfx_dotted_h(int x, int y, int w, gfx_color_t c)
{
    for (int i = x; i < x + w; i++) {
        if (i % 2 == 0) gfx_pixel(i, y, c);
    }
}

void gfx_dotted_v(int x, int y, int h, gfx_color_t c)
{
    for (int j = y; j < y + h; j++) {
        if (j % 2 == 0) gfx_pixel(x, j, c);
    }
}

// Reads one UTF-8 codepoint and advances *s
static uint32_t next_code(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p++;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (extra) c &= 0x3F >> extra;
    while (extra-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    *s = (const char *)p;
    return c;
}

// Binary search; characters the font lacks (emoji etc.) return NULL and are skipped
static const gfx_glyph_t *find_glyph(const gfx_font_t *f, uint32_t code)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->glyphs[mid].code == code) return &f->glyphs[mid];
        if (f->glyphs[mid].code < code) {
            lo = mid + 1;
        }
        else {
            hi = mid - 1;
        }
    }
    return NULL;
}

static int draw_pass(int x, int y, const gfx_font_t *f, const char *s, const char *end, gfx_color_t c)
{
    while (s < end && *s) {
        const gfx_glyph_t *g = find_glyph(f, next_code(&s));
        if (!g) continue;
        const uint8_t *bits = f->bits + g->offset;
        int stride = (g->w + 7) / 8, top = y + f->ascent - g->yoff - g->h;
        for (int j = 0; j < g->h; j++) {
            for (int i = 0; i < g->w; i++) {
                if (bits[j * stride + i / 8] & (0x80 >> (i % 8))) gfx_pixel(x + g->xoff + i, top + j, c);
            }
        }
        x += g->advance;
    }
    return x;
}

static int draw_span(int x, int y, const gfx_font_t *f, const char *s, size_t n, gfx_color_t c, uint8_t halo)
{
    if (halo != GFX_NONE && (halo & GFX_KEEPOUT)) {
        int w = 0;
        for (const char *p = s; p < s + n;) {
            const gfx_glyph_t *g = find_glyph(f, next_code(&p));
            if (g) w += g->advance;
        }
        gfx_fill(x - 2, y, w + 3, f->ascent + f->descent, halo & 3);
    }
    // The halo is the same text drawn around the final position
    else if (halo != GFX_NONE) {
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (dx || dy) draw_pass(x + dx, y + dy, f, s, s + n, halo);
            }
        }
    }
    return draw_pass(x, y, f, s, s + n, c);
}

int gfx_text(int x, int y, const gfx_font_t *f, const char *s, gfx_color_t c, uint8_t halo)
{
    return draw_span(x, y, f, s, strlen(s), c, halo);
}

int gfx_text_width(const gfx_font_t *f, const char *s)
{
    int w = 0;
    while (*s) {
        const gfx_glyph_t *g = find_glyph(f, next_code(&s));
        if (g) w += g->advance;
    }
    return w;
}

size_t gfx_text_fit(const gfx_font_t *f, const char *s, int max_w)
{
    const char *p = s, *last = s;
    int w = 0;
    while (*p) {
        const gfx_glyph_t *g = find_glyph(f, next_code(&p));
        // the last column of a glyph is spacing, so it may hang over the edge
        if (g && (w += g->advance) > max_w + 1) break;
        last = p;
    }
    return last - s;
}

void gfx_text_clipped(int x, int y, int max_w, const gfx_font_t *f, const char *s, gfx_color_t c, uint8_t halo)
{
    draw_span(x, y, f, s, gfx_text_fit(f, s, max_w), c, halo);
}

int gfx_text_wrapped(int x, int y, int max_w, int max_lines, int line_h, const gfx_font_t *f, const char *s,
                     gfx_color_t c, uint8_t halo)
{
    int line = 0;
    while (*s && line < max_lines) {
        while (*s == ' ') s++;
        size_t n = gfx_text_fit(f, s, max_w);
        if (n == 0) break;
        // back up to the last space unless the rest fits, or this is the last line anyway
        if (s[n] && s[n] != ' ' && line < max_lines - 1) {
            size_t k = n;
            while (k > 0 && s[k] != ' ') k--;
            if (k > 0) n = k;
        }
        draw_span(x, y + line * line_h, f, s, n, c, halo);
        s += n;
        line++;
    }
    return line;
}

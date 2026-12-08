#include "ui_internal.h"

void ui_draw_message(const char *title, const char *const *lines, int line_count, const ui_qr_t *qr)
{
    gfx_clear(GFX_WHITE);
    gfx_fill(0, 0, GFX_W, 36, GFX_BLACK);
    gfx_text(12, 7, &font_helvR18, title, GFX_WHITE, GFX_NONE);

    int text_w = GFX_W - 24;
    if (qr && qr->size) {
        // biggest whole-pixel module size that fits, 180 px at most
        int m = 180 / qr->size, side = m * qr->size, x0 = GFX_W - 14 - side, y0 = 36 + (GFX_H - 36 - side) / 2;
        for (int i = 0; i < qr->size * qr->size; i++) {
            if (qr->bits[i / 8] & (1 << (i % 8))) {
                gfx_fill(x0 + i % qr->size * m, y0 + i / qr->size * m, m, m, GFX_BLACK);
            }
        }
        text_w = x0 - 12 - 4 * m; // quiet zone
    }
    int y = 50;
    for (int i = 0; i < line_count; i++) {
        // lines starting with '*' are values to read off, shown bold
        bool bold = lines[i][0] == '*';
        const gfx_font_t *f = bold ? &font_helvB14 : &font_helvR12;
        int lh = f->ascent + f->descent + 1;
        y += gfx_text_wrapped(12, y, text_w, 6, lh, f, lines[i] + bold, GFX_BLACK, GFX_NONE) * lh + 6;
    }
}

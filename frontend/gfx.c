/* Software drawing into the front end's frame */
#include "gfx.h"
#include "font8x16.h"
#include "font_ui.h"
#include <stdlib.h>
#include <string.h>

/* drawing into the frame covers the text there */
static void text_clear(gfx *g, int x0, int y0, int x1, int y1)
{
    if (!g->tx || x1 <= x0) return;
    int tw = g->w * GFX_TS;
    for (int j = y0 * GFX_TS; j < y1 * GFX_TS; j++) memset(&g->tx[j * tw + x0 * GFX_TS], 0, (size_t)(x1 - x0) * GFX_TS * 4);
}

void gfx_fill(gfx *g, int x, int y, int w, int h, uint32_t c)
{
    int x0 = x < g->cx0 ? g->cx0 : x, y0 = y < g->cy0 ? g->cy0 : y;
    int x1 = x + w > g->cx1 ? g->cx1 : x + w, y1 = y + h > g->cy1 ? g->cy1 : y + h;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) g->px[j * g->w + i] = c;
    if (y1 > y0) text_clear(g, x0, y0, x1, y1);
}

void gfx_pset(gfx *g, int x, int y, uint32_t c)
{
    if (x >= g->cx0 && y >= g->cy0 && x < g->cx1 && y < g->cy1) { g->px[y * g->w + x] = c; text_clear(g, x, y, x + 1, y + 1); }
}

void gfx_box(gfx *g, int x, int y, int w, int h, uint32_t c)
{
    gfx_fill(g, x, y, w, 1, c);
    gfx_fill(g, x, y + h - 1, w, 1, c);
    gfx_fill(g, x, y, 1, h, c);
    gfx_fill(g, x + w - 1, y, 1, h, c);
}

void gfx_line(gfx *g, int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pset(g, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_thick_line(gfx *g, int x0, int y0, int x1, int y1, uint32_t c)
{
    gfx_line(g, x0, y0, x1, y1, c);
    gfx_line(g, x0 + 1, y0, x1 + 1, y1, c);
    gfx_line(g, x0, y0 + 1, x1, y1 + 1, c);
}

/* the old 8x16 font (kept for reference; all text now goes through gfx_text below) */
void gfx_text_mono(gfx *g, int x, int y, const char *s, uint32_t c)
{
    for (; *s; s++, x += GFX_CW) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const unsigned char *gl = fe_font[ch - 32];
        for (int r = 0; r < GFX_CH; r++)
            for (int b = 0; b < 8; b++)
                if (gl[r] & (0x80 >> b)) gfx_pset(g, x + b, y + r, c);
    }
}

void gfx_clip(gfx *g, int x, int y, int w, int h)
{
    g->cx0 = x < 0 ? 0 : x; g->cy0 = y < 0 ? 0 : y;
    g->cx1 = x + w > g->w ? g->w : x + w; g->cy1 = y + h > g->h ? g->h : y + h;
}

void gfx_noclip(gfx *g) { g->cx0 = 0; g->cy0 = 0; g->cx1 = g->w; g->cy1 = g->h; }

/* Text in the UI font, laid out on the old font's 8 px grid so tables keep their columns: the
   string splits into cells at runs of two or more spaces (single spaces stay inside a cell), each
   cell starts where it did in the old font, and a cell that is a number (digits, sign, %, .)
   lines up on its right edge instead, as the old columns did. */
void gfx_text(gfx *g, int x, int y, const char *s, uint32_t c)
{
    int n = (int)strlen(s), i = 0;
    while (i < n) {
        while (i < n && s[i] == ' ') i++;
        if (i >= n) break;
        int j = i;
        while (j < n && !(s[j] == ' ' && (j + 1 >= n || s[j + 1] == ' '))) j++;   /* the cell is s[i..j) */
        char cell[256];
        int len = j - i < 255 ? j - i : 255, num = 1;
        memcpy(cell, s + i, (size_t)len); cell[len] = 0;
        for (int k = 0; k < len; k++)
            if (!((cell[k] >= '0' && cell[k] <= '9') || cell[k] == '+' || cell[k] == '-' || cell[k] == '%' || cell[k] == '.')) num = 0;
        int cx = x + i * GFX_CW;
        if (num) cx = x + j * GFX_CW - gfx_text_ui_width(cell, GFX_MENU);
        gfx_text_ui(g, cx, y, cell, c, GFX_MENU);
        i = j;
    }
}

/* measured in frame pixels from the 3x face (rounded up), so layout matches what is drawn */
int gfx_text_ui_width(const char *s, int font)
{
    (void)font;
    int n = 0;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        n += ui_menu3_w[ch - 32];
    }
    return (n + GFX_TS - 1) / GFX_TS;
}

static uint32_t blend(uint32_t b, uint32_t c, int al)
{
    unsigned R = ((c >> 16 & 255) * al + (b >> 16 & 255) * (255 - al)) / 255;
    unsigned G = ((c >> 8 & 255) * al + (b >> 8 & 255) * (255 - al)) / 255;
    unsigned B = ((c & 255) * al + (b & 255) * (255 - al)) / 255;
    return R << 16 | G << 8 | B;
}

void gfx_text_ui(gfx *g, int x, int y, const char *s, uint32_t c, int font)
{
    (void)font;
    c &= 0xffffff;
    if (!g->tx) {                                        /* no text layer: the 1x face into the frame */
        for (; *s; s++) {
            unsigned ch = (unsigned char)*s;
            if (ch < 32 || ch > 126) ch = '?';
            int gw = ui_menu_w[ch - 32], o = ui_menu_off[ch - 32];
            for (int r = 0; r < 16; r++)
                for (int i = 0; i < gw; i++) {
                    int al = ui_menu_px[o + r * gw + i], X = x + i, Y = y + r;
                    if (!al || X < g->cx0 || Y < g->cy0 || X >= g->cx1 || Y >= g->cy1) continue;
                    g->px[Y * g->w + X] = blend(g->px[Y * g->w + X], c, al);
                }
            x += gw;
        }
        return;
    }
    int tw = g->w * GFX_TS, X0 = x * GFX_TS, Y0 = y * GFX_TS;
    int cx0 = g->cx0 * GFX_TS, cy0 = g->cy0 * GFX_TS, cx1 = g->cx1 * GFX_TS, cy1 = g->cy1 * GFX_TS;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        int gw = ui_menu3_w[ch - 32], o = ui_menu3_off[ch - 32];
        for (int r = 0; r < 16 * GFX_TS; r++)
            for (int i = 0; i < gw; i++) {
                int al = ui_menu3_px[o + r * gw + i], X = X0 + i, Y = Y0 + r;
                if (!al || X < cx0 || Y < cy0 || X >= cx1 || Y >= cy1) continue;
                uint32_t *t = &g->tx[Y * tw + X];
                int ta = (int)(*t >> 24);
                if (!ta) { *t = (uint32_t)al << 24 | c; continue; }      /* over clear: the glyph as it is */
                int na = al + ta * (255 - al) / 255;                     /* over other text: 'over' */
                uint32_t col = blend(*t & 0xffffff, c, na ? al * 255 / na : 0);
                *t = (uint32_t)na << 24 | col;
            }
        X0 += gw;
    }
}

/* Software drawing into the front end's frame */
#include "gfx.h"
#include "font8x16.h"
#include "font_ui.h"
#include <stdlib.h>
#include <string.h>

void gfx_fill(gfx *g, int x, int y, int w, int h, uint32_t c)
{
    int x0 = x < g->cx0 ? g->cx0 : x, y0 = y < g->cy0 ? g->cy0 : y;
    int x1 = x + w > g->cx1 ? g->cx1 : x + w, y1 = y + h > g->cy1 ? g->cy1 : y + h;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) g->px[j * g->w + i] = c;
}

void gfx_pset(gfx *g, int x, int y, uint32_t c)
{
    if (x >= g->cx0 && y >= g->cy0 && x < g->cx1 && y < g->cy1) g->px[y * g->w + x] = c;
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

static void ui_font(int font, const unsigned char **w, const unsigned char (**off)[2], const unsigned char **px)
{
    if (font == GFX_BAR) { *w = ui_bar_w; *off = ui_bar_off; *px = ui_bar_px; }
    else { *w = ui_menu_w; *off = ui_menu_off; *px = ui_menu_px; }
}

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

int gfx_text_ui_width(const char *s, int font)
{
    const unsigned char *w, (*off)[2], *px;
    ui_font(font, &w, &off, &px);
    int n = 0;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        n += w[ch - 32];
    }
    return n;
}

void gfx_text_ui(gfx *g, int x, int y, const char *s, uint32_t c, int font)
{
    const unsigned char *w, (*off)[2], *px;
    ui_font(font, &w, &off, &px);
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        int gw = w[ch - 32], o = off[ch - 32][0] | off[ch - 32][1] << 8;
        for (int r = 0; r < 16; r++)
            for (int i = 0; i < gw; i++) {
                int al = px[o + r * gw + i], X = x + i, Y = y + r;
                if (!al || X < g->cx0 || Y < g->cy0 || X >= g->cx1 || Y >= g->cy1) continue;
                uint32_t b = g->px[Y * g->w + X];
                unsigned R = ((c >> 16 & 255) * al + (b >> 16 & 255) * (255 - al)) / 255;
                unsigned G = ((c >> 8 & 255) * al + (b >> 8 & 255) * (255 - al)) / 255;
                unsigned B = ((c & 255) * al + (b & 255) * (255 - al)) / 255;
                g->px[Y * g->w + X] = R << 16 | G << 8 | B;
            }
        x += gw;
    }
}

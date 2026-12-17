/* Software drawing into the front end's frame */
#include "gfx.h"
#include "font8x16.h"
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

void gfx_text(gfx *g, int x, int y, const char *s, uint32_t c)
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

void gfx_text_shadow(gfx *g, int x, int y, const char *s, uint32_t c)
{
    gfx_text(g, x + 1, y + 1, s, 0x000000);
    gfx_text(g, x, y, s, c);
}

/* flat-topped hex, HEX_W x HEX_H, top-left at (x, y) */
static int hex_inset(int r)
{
    int d2 = abs(2 * r - (HEX_H - 1));          /* twice the distance from the middle row */
    return (d2 * (HEX_W / 4) + (HEX_H - 1) / 2) / (HEX_H - 1);
}

void gfx_hex(gfx *g, int x, int y, uint32_t c)
{
    for (int r = 0; r < HEX_H; r++) {
        int in = hex_inset(r);
        gfx_fill(g, x + in, y + r, HEX_W - 2 * in, 1, c);
    }
}

void gfx_hex_outline(gfx *g, int x, int y, uint32_t c)
{
    for (int r = 0; r < HEX_H; r++) {
        int in = hex_inset(r);
        if (r == 0 || r == HEX_H - 1) gfx_fill(g, x + in, y + r, HEX_W - 2 * in, 1, c);
        else {
            gfx_pset(g, x + in, y + r, c);
            gfx_pset(g, x + HEX_W - 1 - in, y + r, c);
        }
    }
}

void gfx_clip(gfx *g, int x, int y, int w, int h)
{
    g->cx0 = x < 0 ? 0 : x; g->cy0 = y < 0 ? 0 : y;
    g->cx1 = x + w > g->w ? g->w : x + w; g->cy1 = y + h > g->h ? g->h : y + h;
}

void gfx_noclip(gfx *g) { g->cx0 = 0; g->cy0 = 0; g->cx1 = g->w; g->cy1 = g->h; }

void gfx_text_big(gfx *g, int x, int y, const char *s, uint32_t c, int k)
{
    for (; *s; s++, x += GFX_CW * k) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const unsigned char *gl = fe_font[ch - 32];
        for (int r = 0; r < GFX_CH; r++)
            for (int b = 0; b < 8; b++)
                if (gl[r] & (0x80 >> b)) gfx_fill(g, x + b * k, y + r * k, k, k, c);
    }
}

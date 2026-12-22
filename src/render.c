/*
 * The world map window as the WINDOW library draws it (HEXWINDOW 0000:1648h, CHKDRAW
 * 183Fh, DRAWHEX 1C97h, QUADRIL 0666:0838h), in the EGA colours. See
 * decomp/clean/WINDOW/drawhex.bas and docs/IMAGES.md.
 */
#include "internal.h"
#include <string.h>

static const uint32_t ega[16] = {
    0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
    0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
};

/* QUADRIL's fill patterns (library data 18E0h): mode -> one byte per row (y AND 3),
   leftmost pixel in the top bit, lined up with the screen's own 8-pixel columns */
static const unsigned char pattern[12][4] = {
    { 0x00, 0x00, 0x00, 0x00 }, { 0x00, 0xcc, 0x00, 0x33 }, { 0xcc, 0xcc, 0x33, 0x33 },
    { 0xff, 0xcc, 0xff, 0x33 }, { 0xff, 0xff, 0xff, 0xff }, { 0xaa, 0x55, 0xaa, 0x55 },
    { 0x55, 0xff, 0x55, 0xff }, { 0xff, 0x88, 0x88, 0x88 }, { 0x88, 0x55, 0x22, 0x55 },
    { 0x00, 0x66, 0x66, 0x00 }, { 0x33, 0xcc, 0x33, 0xcc }, { 0x55, 0x55, 0xaa, 0xaa }
};

typedef struct { soa_canvas *c; int clip_y1; int lines, tag, no_mud; } win;   /* lines: roads and rivers only, each pixel = its type */

/* a pattern bit set takes colour word's low byte, clear its high byte (0BA1h, EGA) */
static void plot(win *w, int x, int y, int mode, int colour)
{
    if (x < 0 || y < 0 || x >= w->c->w || y >= w->c->h || y > w->clip_y1) return;
    if (w->lines && w->tag) { w->c->px[y * w->c->w + x] = 0xff000000u | (uint32_t)w->tag; return; }   /* the type, no dither */
    int bit = pattern[mode % 12][y & 3] >> (7 - (x & 7)) & 1;
    w->c->px[y * w->c->w + x] = ega[bit ? colour & 15 : colour >> 8 & 15] | 0xff000000u;
}

static void rect(win *w, int x0, int y0, int x1, int y1, int mode, int colour)   /* 0A3Bh */
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) plot(w, x, y, mode, colour);
}

/* four corners: filled between the left and right edges on each row (085Ch) */
static void quad(win *w, const int *px, const int *py, int mode, int colour)
{
    int y0 = py[0], y1 = py[0];
    for (int i = 1; i < 4; i++) { if (py[i] < y0) y0 = py[i]; if (py[i] > y1) y1 = py[i]; }
    for (int y = y0; y <= y1; y++) {
        int lo = 1 << 20, hi = -(1 << 20);
        for (int i = 0; i < 4; i++)
            for (int j = i + 1; j < 4; j++) {          /* every pair: covers the hull */
                int ax = px[i], ay = py[i], bx = px[j], by = py[j];
                if ((y < ay && y < by) || (y > ay && y > by)) continue;
                int x = ay == by ? ax : ax + (bx - ax) * (y - ay) / (by - ay);
                if (ay == by) { if (bx < lo) lo = bx; if (bx > hi) hi = bx; }
                if (x < lo) lo = x;
                if (x > hi) hi = x;
            }
        for (int x = lo; x <= hi; x++) plot(w, x, y, mode, colour);
    }
}

/* the band along hexside s, w thick, round the centre (19B1h-1A75h) */
static void side_band(win *wn, int cx, int cy, int s, int w, int mode, int colour)
{
    int x0 = (s == 2 || s == 3) ? 15 - w : -16;
    int y0 = s == 4 ? 15 - 2 * w : (s == 5 || s == 3) ? 0 : -16;
    int x1 = s >= 5 ? w - 16 : 15;
    int y1 = s == 1 ? 2 * w - 16 : (s == 2 || s == 6) ? 0 : 15;
    rect(wn, cx + x0, cy + y0, cx + x1, cy + y1, mode, colour);
}

/* the two corners where a path w wide meets hexside s (1ACBh-1C17h) */
static void side_ends(int s, int w, int *xa, int *ya, int *xb, int *yb)
{
    *xa = s == 1 ? w + 1 : (s == 2 || s == 3) ? 15 : s == 4 ? -1 - w : -16;
    *ya = s == 1 ? -16 : s == 2 ? w - 7 : s == 3 ? w + 9 : s == 4 ? 15 : s == 5 ? 7 - w : -9 - w;
    *xb = s == 1 ? -1 - w : (s == 2 || s == 3) ? 15 : s == 4 ? w + 1 : -16;
    *yb = s == 1 ? -16 : s == 2 ? -9 - w : s == 3 ? 7 - w : s == 4 ? 15 : s == 5 ? w + 9 : w - 7;
}

/* a path from hexside a to hexside b (b = 0: straight across), 29B9h */
static void path(win *wn, int cx, int cy, int a, int b, int w, int mode, int colour)
{
    if (a == 0) { a = b; b = 0; }
    if (a < 1 || a > 6) return;
    if (b == 0) b = a + 3 - 6 * (a > 3);              /* FN 01A6h: the opposite side */
    if (b < 1 || b > 6) return;
    int px[4], py[4];
    side_ends(b, w, &px[0], &py[0], &px[1], &py[1]);
    side_ends(a, w, &px[2], &py[2], &px[3], &py[3]);
    for (int i = 0; i < 4; i++) { px[i] += cx; py[i] += cy; }
    quad(wn, px, py, mode, colour);
}

static void pic(win *w, const soa_pics *p, int n, int ca, int cb, int x, int y)
{
    if (ca >= 0) soa_pics_draw_colours(p, SOA_PIC_FEATURE, n, ca, cb, w->c, x, y);
    else soa_pics_draw(p, SOA_PIC_FEATURE, n, 0, w->c, x, y);
}

/* small fills in a sprinkle of spots (235Ah: 7 x 2, 24A7h: 9 x 5) */
static const signed char spots3[4][3][2] = {
    { { 3, -11 }, { -1, 0 }, { -16, 7 } }, { { -13, -14 }, { -12, -3 }, { 2, 10 } },
    { { -15, -8 }, { -1, -5 }, { 5, 5 } }, { { 4, -15 }, { -11, 2 }, { -10, 12 } } };
static const signed char spots4[4][3][2] = {
    { { 3, -15 }, { -1, 0 }, { -16, 11 } }, { { -13, -14 }, { 1, -3 }, { 99, 99 } },
    { { -15, -8 }, { -1, -5 }, { 99, 99 } }, { { 4, -15 }, { 6, 10 }, { 99, 99 } } };

/* one cell: its layer values (cells[0] ground, then layers 1..layers), explored or
   not, and the city drawn on it (-1 none) with its status */
static void draw_cell(win *w, const soa_pics *p, const int *cells, int layers, int explored,
                      int city, int status, int ox, int oy)
{
    int cx = ox + 16, cy = oy + 16;
    if (!explored) { if (!w->lines) rect(w, ox, oy, ox + 31, oy + 31, 4, 0x44); return; }   /* 1868h */
    int c0 = cells[0], t = c0 >> 8 & 255;
    if (w->lines) {                                     /* the modern map: roads, rivers, forts, walls (tagged); mud, sand (original colours) */
        for (int l = layers; l >= 1; l--) {
            int c = cells[l];
            if (c <= 0) continue;
            int lt = c >> 8, a = c & 15, b = c >> 4 & 15;
            w->tag = lt;
            if (lt == 11) path(w, cx, cy, a, b, 0, 5, 0x4466);          /* trail */
            else if (lt == 12) path(w, cx, cy, a, b, 1, 6, 0x44);       /* path */
            else if (lt == 13) path(w, cx, cy, a, b, 1, 6, 0xcc);       /* road */
            else if (lt == 21) path(w, cx, cy, a, b, 0, 5, 0x1122);
            else if (lt == 22) path(w, cx, cy, a, b, 1, 3, 0x1122);
            else if (lt == 23) path(w, cx, cy, a, b, 2, 1, 0x1122);
            else {                                       /* forts and walls keep their type; mud and sand (tag 0) their colours */
                if (lt != 7 && (lt < 16 || lt > 19)) w->tag = 0;
                if (lt == 3 && !w->no_mud) {
                    for (int g = 0; g <= a && g < 4; g++)
                        for (int i = 0; i < 3; i++) rect(w, cx + spots3[g][i][0], cy + spots3[g][i][1], cx + spots3[g][i][0] + 7, cy + spots3[g][i][1] + 2, 10, 0x66);
                } else if (lt == 4 && !w->no_mud) {
                    for (int g = 0; g <= a && g < 4; g++)
                        for (int i = 0; i < 3; i++)
                            if (spots4[g][i][0] != 99) rect(w, cx + spots4[g][i][0], cy + spots4[g][i][1], cx + spots4[g][i][0] + 9, cy + spots4[g][i][1] + 5, 5, 0x66);
                } else if (lt == 7) {
                    for (int sd = 1; sd <= 6; sd++) side_band(w, cx, cy, sd, a * 2 + 1, 2, 0x4488);
                } else if (lt >= 16 && lt <= 19) {
                    static const int md[4] = { 8, 2, 9, 5 }, col[4] = { 0x44, 0x44, 0x4400, 4 }, wd[4] = { 3, 3, 5, 5 };
                    if (a > 0) side_band(w, cx, cy, a, wd[lt - 16], md[lt - 16], col[lt - 16]);
                    if (b > 0) side_band(w, cx, cy, b, wd[lt - 16], md[lt - 16], col[lt - 16]);
                }
            }
        }
        return;
    }
    if (t == 5) rect(w, ox, oy, ox + 31, oy + 31, 3, 0x4466);                /* 1D12h */
    else if (t >= 1) rect(w, ox, oy, ox + 31, oy + 31, 4, 0x66);
    else rect(w, ox, oy, ox + 31, oy + 31, 1, 0x1133);
    /* the ground's pictures, then each layer from the top down, then the city */
    soa_world_pic list[32];
    int n = soa_cell_pictures(0, c0, list, 32);
    for (int k = 0; k < n; k++) pic(w, p, list[k].pic, -1, 0, ox + list[k].x, oy + list[k].y);
    for (int l = layers; l >= 1; l--) {
        int c = cells[l];
        if (c <= 0) continue;
        int lt = c >> 8, a = c & 15, b = c >> 4 & 15;
        n = soa_cell_pictures(l, c, list, 32);
        for (int k = 0; k < n; k++) pic(w, p, list[k].pic, -1, 0, ox + list[k].x, oy + list[k].y);
        switch (lt) {
        case 3:
            for (int g = 0; g <= a && g < 4; g++)
                for (int i = 0; i < 3; i++) rect(w, cx + spots3[g][i][0], cy + spots3[g][i][1], cx + spots3[g][i][0] + 7, cy + spots3[g][i][1] + 2, 10, 0x66);
            break;
        case 4:
            for (int g = 0; g <= a && g < 4; g++)
                for (int i = 0; i < 3; i++)
                    if (spots4[g][i][0] != 99) rect(w, cx + spots4[g][i][0], cy + spots4[g][i][1], cx + spots4[g][i][0] + 9, cy + spots4[g][i][1] + 5, 5, 0x66);
            break;
        case 7: {                                        /* a fort: walls all round (26C9h) */
            int wd = a * 2 + 1;
            for (int sd = 1; sd <= 6; sd++) side_band(w, cx, cy, sd, wd, 2, 0x4488);
            break;
        }
        case 11: path(w, cx, cy, a, b, 0, 5, 0x4466); break;   /* trail */
        case 12: path(w, cx, cy, a, b, 1, 6, 0x44); break;     /* path */
        case 13: path(w, cx, cy, a, b, 1, 6, 0xcc); break;     /* road */
        case 16: case 17: case 18: case 19: {                  /* entrenchment .. block */
            static const int md[4] = { 8, 2, 9, 5 }, col[4] = { 0x44, 0x44, 0x4400, 4 }, wd[4] = { 3, 3, 5, 5 };
            if (a > 0) side_band(w, cx, cy, a, wd[lt - 16], md[lt - 16], col[lt - 16]);
            if (b > 0) side_band(w, cx, cy, b, wd[lt - 16], md[lt - 16], col[lt - 16]);
            break;
        }
        case 21: path(w, cx, cy, a, b, 0, 5, 0x1122); break;   /* stream */
        case 22: path(w, cx, cy, a, b, 1, 3, 0x1122); break;   /* brook */
        case 23: path(w, cx, cy, a, b, 2, 1, 0x1122); break;   /* river */
        default: break;
        }
    }
    if (city >= 0)                                      /* CHKDRAW 192Dh, holder's colour (0464h) */
        pic(w, p, city + 1, status >= 300 ? 4 : status >= 200 ? 2 : status >= 100 ? 9 : 3, 0, cx, cy);
}

void soa_render_world(const soa_state *s, const soa_pics *p, soa_canvas *c, int scroll_x, int scroll_y)
{
    if (!s || !p || !c) return;
    win w = { c, 175, 0, 0, 0 };                        /* SETCLIP(0, 175) */
    for (int i = 0; i < c->w * c->h; i++) c->px[i] = 0xff000000u;
    for (int x = scroll_x; x <= scroll_x + 9; x++)
        for (int y = scroll_y; y <= scroll_y + 5; y++) {
            if (x < 0 || y < 0 || x >= SOA_MAP_W || y >= SOA_MAP_H) continue;
            soa_hex_info h;
            soa_world_hex(s, x, y, &h);
            int cells[3] = { s->map[0][y][x], s->map[1][y][x], s->map[2][y][x] };
            int city = h.city >= 0 && s->v10[ROW_10][h.city] == x * 100 + y ? h.city : -1;
            draw_cell(&w, p, cells, 2, h.explored, city, city >= 0 ? s->v10[ROW_STATUS][city] : 0,
                      (x - scroll_x) * 32, (y - scroll_y) * 32 - (x & 1) * 16);
        }
}

/* a sand cell's spots (24A7h): grade a's patches, each 10 x 6 at x, y from the cell's top-left */
int soa_sand_spots(int cell, int out[][2], int max)
{
    int a = cell & 15, n = 0;
    for (int g = 0; g <= a && g < 4; g++)
        for (int i = 0; i < 3 && n < max; i++)
            if (spots4[g][i][0] != 99) { out[n][0] = 16 + spots4[g][i][0]; out[n][1] = 16 + spots4[g][i][1]; n++; }
    return n;
}

/* a mud cell's spots (235Ah): grade a's patches, each 8 x 3 at x, y from the cell's top-left */
int soa_mud_spots(int cell, int out[][2], int max)
{
    int a = cell & 15, n = 0;
    for (int g = 0; g <= a && g < 4; g++)
        for (int i = 0; i < 3 && n < max; i++) { out[n][0] = 16 + spots3[g][i][0]; out[n][1] = 16 + spots3[g][i][1]; n++; }
    return n;
}

/* the modern map's roads and rivers: the same window, only those, in the original's
   shapes; each drawn pixel holds its layer type (11-13, 21-23), alpha 0 elsewhere */
void soa_render_world_lines(const soa_state *s, soa_canvas *c, int scroll_x, int scroll_y, int no_mud)
{
    if (!s || !c) return;
    win w = { c, 175, 1, 0, no_mud };
    for (int i = 0; i < c->w * c->h; i++) c->px[i] = 0;
    for (int x = scroll_x; x <= scroll_x + 9; x++)
        for (int y = scroll_y; y <= scroll_y + 5; y++) {
            if (x < 0 || y < 0 || x >= SOA_MAP_W || y >= SOA_MAP_H) continue;
            soa_hex_info h;
            soa_world_hex(s, x, y, &h);
            int cells[3] = { s->map[0][y][x], s->map[1][y][x], s->map[2][y][x] };
            draw_cell(&w, NULL, cells, 2, h.explored, -1, 0, (x - scroll_x) * 32, (y - scroll_y) * 32 - (x & 1) * 16);
        }
}

/* HEXWAR draws its battle map with the same routines, three layers, no cities */
void soa_render_cells_lines(const int *map, int w, int h, int layers, soa_canvas *c, int scroll_x, int scroll_y, int no_mud)
{
    if (!map || !c) return;
    win wn = { c, 175, 1, 0, no_mud };
    for (int i = 0; i < c->w * c->h; i++) c->px[i] = 0;
    for (int x = scroll_x; x <= scroll_x + 9; x++)
        for (int y = scroll_y; y <= scroll_y + 5; y++) {
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            int cells[4];
            for (int l = 0; l <= layers && l < 4; l++) cells[l] = map[(l * h + y) * w + x];
            draw_cell(&wn, NULL, cells, layers, 1, -1, 0, (x - scroll_x) * 32, (y - scroll_y) * 32 - (x & 1) * 16);
        }
}

void soa_render_cells(const int *map, int w, int h, int layers, const soa_pics *p, soa_canvas *c,
                      int scroll_x, int scroll_y)
{
    if (!map || !p || !c) return;
    win wn = { c, 175, 0, 0, 0 };
    for (int i = 0; i < c->w * c->h; i++) c->px[i] = 0xff000000u;
    for (int x = scroll_x; x <= scroll_x + 9; x++)
        for (int y = scroll_y; y <= scroll_y + 5; y++) {
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            int cells[4];
            for (int l = 0; l <= layers && l < 4; l++) cells[l] = map[(l * h + y) * w + x];
            draw_cell(&wn, p, cells, layers, 1, -1, 0, (x - scroll_x) * 32, (y - scroll_y) * 32 - (x & 1) * 16);
        }
}

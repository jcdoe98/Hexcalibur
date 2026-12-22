/*
 * The modern map: the classic map window (10 x 6 cells, same scrolling) drawn at 2x.
 * Ground: land brown and forest cells green (both lightly dithered), the sea shaded by
 * depth with foam on the coast and ripples that move (a->anim), unexplored grey swirls, a thin
 * darker outline around every cell, crinkly shores and forest edges; then the original's roads and rivers
 * at 2x, the pictures that have art (all but shore pieces) where the original puts them, cities
 * with their original name plate and a red (opponent, under siege) or blue (yours) outline,
 * and the army leader's modern figure.
 */
#include "fe_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LAND  0xaa5500                      /* the original's ground brown (EGA 6) */
#define WATER 0x0000aa                      /* the sea's cells (coloured later: see SEA_) */
#define SEA_SHALLOW_R 0x4a
#define SEA_SHALLOW_G 0x9c
#define SEA_SHALLOW_B 0xe0                  /* by the shore */
#define SEA_DEEP_R 0x1a
#define SEA_DEEP_G 0x4a
#define SEA_DEEP_B 0x9a                     /* 48 px out and beyond */
#define SEA_FOAM 0xd8ecf8                   /* the line along the coast */
#define FOREST 0x82bc57                     /* forest cells: the green at the tree art's base */
#define FOG   0x6e7076                      /* unexplored (swirled by fog_at) */

static uint32_t darker(uint32_t c) { return (c >> 1) & 0x7f7f7f; }

/* a light texture for the land and forest ground: 2 of every 16 pixels (4 x 4 ordered
   pattern, in map coordinates) a shade lighter or darker */
static uint32_t textured(uint32_t c, int wx, int wy)
{
    static const unsigned char bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int b = bayer[wy & 3][wx & 3], d = b == 0 ? 14 : b == 9 ? -14 : 0;
    if (!d) return c;
    int r = (int)(c >> 16 & 255) + d, g = (int)(c >> 8 & 255) + d, bl = (int)(c & 255) + d;
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; bl = bl < 0 ? 0 : bl > 255 ? 255 : bl;
    return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)bl;
}

/* roads and rivers: the original's dithered EGA colours mapped to solid modern ones */
static uint32_t line_colour(int type)
{
    switch (type) {
    case 11: return 0xd8b27a;                /* trail (red/brown dither): light tan */
    case 12: return 0xb8b0a0;                /* path (red dither), the main road: stone grey */
    case 13: return 0xb8b0a0;                /* road (light red/black): stone grey, as the path */
    case 21: return 0x5aa0e6;                /* stream (blue/green): light blue */
    case 22: return 0x3d86d6;                /* brook: mid blue */
    default: return 0x2a6fc9;                /* river: deep blue */
    }
}

/* the art: GAME/modern/feature_NN.pam (tools/modern_pack.py), each the original FEATURE
   picture's box at 2x, RGBA. Loaded on first use; a missing file draws nothing. */
typedef struct { uint32_t *px; int w, h; } img;
static img feature[45];
static img unit[29];                                    /* UNIT pictures by class (an army word's high byte) */
static int loaded;

static void load_pam(const char *path, img *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char line[128];
    int w = 0, h = 0, depth = 0, ok = 0;
    if (!fgets(line, sizeof line, f) || strncmp(line, "P7", 2) != 0) { fclose(f); return; }
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "WIDTH ", 6)) w = atoi(line + 6);
        else if (!strncmp(line, "HEIGHT ", 7)) h = atoi(line + 7);
        else if (!strncmp(line, "DEPTH ", 6)) depth = atoi(line + 6);
        else if (!strncmp(line, "ENDHDR", 6)) { ok = 1; break; }
    }
    unsigned char *raw = ok && w > 0 && h > 0 && w <= 1024 && h <= 1024 && depth == 4 ? malloc((size_t)w * (size_t)h * 4) : NULL;
    uint32_t *px = raw ? malloc((size_t)w * (size_t)h * sizeof *px) : NULL;
    if (!px || fread(raw, 4, (size_t)w * (size_t)h, f) != (size_t)w * (size_t)h) { free(raw); free(px); fclose(f); return; }
    fclose(f);
    for (int i = 0; i < w * h; i++)
        px[i] = (uint32_t)raw[i * 4 + 3] << 24 | (uint32_t)raw[i * 4] << 16 | (uint32_t)raw[i * 4 + 1] << 8 | raw[i * 4 + 2];
    free(raw);
    out->px = px; out->w = w; out->h = h;
}

static void load_art(const app *a)
{
    if (loaded) return;
    loaded = 1;
    /* everything but the cities (1-20) and the bank pieces (33-44); the tree crown has its trunk */
    static const int wanted[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
                                  21, 23, 24, 25, 26, 27, 28, 29, 31, 32 };   /* cities 1-20 without their name plate */
    char path[1200];
    for (int k = 0; k < (int)(sizeof wanted / sizeof *wanted); k++) {
        snprintf(path, sizeof path, "%s/modern/feature_%02d.pam", a->p->game_dir, wanted[k]);
        load_pam(path, &feature[wanted[k]]);
    }
    for (int n = 1; n < 29; n++) {
        snprintf(path, sizeof path, "%s/modern/unit_%02d.pam", a->p->game_dir, n);
        load_pam(path, &unit[n]);
    }
}

/* FEATURE.BIN's city plates: 12 rows (24 at 2x), under these four cities, over the rest */
static int plate_below(int n) { return n == 1 || n == 2 || n == 5 || n == 20; }

/* a picture in place of the original's: the original's box (its bounds at x, y) at 2x;
   a city's art leaves out the plate. halo: a 3 px outline in that colour (0: none) */
static void sprite(const app *a, uint32_t *out, int n, int x, int y, uint32_t halo)
{
    int x0, y0, x1, y1;
    if (!soa_pics_bounds(a->pics, SOA_PIC_FEATURE, n, 0, &x0, &y0, &x1, &y1)) return;
    const img *im = &feature[n];
    int X = (x + x0) * 2, Y = (y + y0) * 2 + (n <= 20 && !plate_below(n) ? 24 : 0);
    if (halo)
        for (int j = -3; j < im->h + 3; j++)
            for (int i = -3; i < im->w + 3; i++) {
                int px = X + i, py = Y + j, near = 0;
                if (px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
                if (i >= 0 && j >= 0 && i < im->w && j < im->h && im->px[j * im->w + i] >> 24 >= 128) continue;
                for (int dj = -3; dj <= 3 && !near; dj++)
                    for (int di = -3; di <= 3; di++) {
                        int u = i + di, v = j + dj;
                        if (di * di + dj * dj <= 10 && u >= 0 && v >= 0 && u < im->w && v < im->h && im->px[v * im->w + u] >> 24 >= 128) { near = 1; break; }
                    }
                if (near) out[py * MODERN_W + px] = halo;
            }
    for (int j = 0; j < im->h; j++)
        for (int i = 0; i < im->w; i++) {
            uint32_t v = im->px[j * im->w + i];
            int px = X + i, py = Y + j;
            if (v >> 24 < 128 || px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
            out[py * MODERN_W + px] = v & 0xffffff;
        }
}

/* the city's own name plate, cut from its FEATURE picture and drawn as the original
   does, in the holder's colour (ARAGON 0464h): the original's lettering, at twice the size */
static void city_plate(app *a, uint32_t *out, int n, int x, int y, int status)
{
    int x0, y0, x1, y1;
    if (!soa_pics_bounds(a->pics, SOA_PIC_FEATURE, n, 0, &x0, &y0, &x1, &y1)) return;
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 12 || w > 200 || h > 200) return;
    static uint32_t tmp[200 * 200];
    memset(tmp, 0, sizeof tmp);
    soa_canvas c = { tmp, w, h };
    int ca = status >= 300 ? 4 : status >= 200 ? 2 : status >= 100 ? 9 : 3;
    soa_pics_draw_colours(a->pics, SOA_PIC_FEATURE, n, ca, 0, &c, -x0, -y0);
    /* the plate's rows: from its edge, any letter tops, then the rows as wide as the plate
       (at least 60% of the picture); the building starts where the rows get narrower */
    int below = plate_below(n), started = 0, rows = 0;
    for (int k = 0; k < h && k < 16; k++) {
        int j = below ? h - 1 - k : k, l = w, r = -1;
        for (int i = 0; i < w; i++) if (tmp[j * w + i] >> 24) { if (i < l) l = i; r = i; }
        int wide = r - l + 1 >= w * 6 / 10;
        if (wide) started = 1;
        else if (started) break;
        rows = k + 1;
    }
    int r0 = below ? h - rows : 0;
    for (int j = r0; j < r0 + rows; j++)
        for (int i = 0; i < w; i++) {
            uint32_t v = tmp[j * w + i];
            if (!(v >> 24)) continue;
            for (int dj = 0; dj < 2; dj++)
                for (int di = 0; di < 2; di++) {
                    int px = (x + x0 + i) * 2 + di, py = (y + y0 + j) * 2 + dj;
                    if (px >= 0 && py >= 0 && px < MODERN_W && py < MODERN_H) out[py * MODERN_W + px] = v & 0xffffff;
                }
        }
}

/* an army's leader: the modern figure for its class, shrunk (area average) to fit inside
   its cell, bottom-centred as the original; 0 if there's no figure for it */
int fe_modern_unit(app *a, int word, int cell_x, int cell_y, int cell)
{
    load_art(a);
    int n = word >> 8 & 255;
    if (n <= 0 || n >= 29 || !unit[n].px) return 0;
    const img *s = &unit[n];
    int fit = cell - 6, w = s->w, h = s->h;
    if (w > fit || h > fit) { if (w >= h) { h = h * fit / w; w = fit; } else { w = w * fit / h; h = fit; } }
    int X = cell_x + (cell - w) / 2, Y = cell_y + cell - 4 - h;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int x = X + i, y = Y + j;
            if (x < 0 || x >= FE_W || y < TOP_H || y >= BAR_Y) continue;
            int sx0 = i * s->w / w, sx1 = (i + 1) * s->w / w, sy0 = j * s->h / h, sy1 = (j + 1) * s->h / h;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            unsigned r = 0, g = 0, b = 0, on = 0, all = 0;
            for (int v = sy0; v < sy1; v++)
                for (int u = sx0; u < sx1; u++) {
                    uint32_t p = s->px[v * s->w + u];
                    all++;
                    if ((p >> 24) < 128) continue;
                    r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; on++;
                }
            if (on * 2 < all) continue;
            a->fb[y * FE_W + x] = (r / on) << 16 | (g / on) << 8 | (b / on);
        }
    return 1;
}

/* smooth value noise on a lattice, 0..1 */
static double lattice(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (double)((h ^ (h >> 16)) & 0xffff) / 65535.0;
}

static double noise(double x, double y)
{
    int ix = (int)floor(x), iy = (int)floor(y);
    double fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    double a = lattice(ix, iy), b = lattice(ix + 1, iy), c = lattice(ix, iy + 1), d = lattice(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

static double fbm(double x, double y)
{
    return 0.5 * noise(x, y) + 0.25 * noise(x * 2.03, y * 2.03) + 0.125 * noise(x * 4.01, y * 4.01) + 0.0625 * noise(x * 8.1, y * 8.1);
}

/* the fog: grey swirls, warped noise in map coordinates so it flows across cells */
static uint32_t fog_at(int wx, int wy)
{
    double x = wx / 90.0, y = wy / 90.0;
    double qx = fbm(x, y), qy = fbm(x + 5.2, y + 1.3);
    double rx = fbm(x + 4 * qx + 1.7, y + 4 * qy + 9.2), ry = fbm(x + 4 * qx + 8.3, y + 4 * qy + 2.8);
    double v = fbm(x + 4 * rx, y + 4 * ry);
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    int g = 70 + (int)(v * 110);
    return (uint32_t)g << 16 | (uint32_t)g << 8 | (uint32_t)(g + 8 > 255 ? 255 : g + 8);
}

/* a cell's ground: -1 off the map or unexplored, 0 water, 1 land, 2 forest */
static int kind(const soa_state *s, int x, int y)
{
    if (x < 0 || y < 0 || x >= SOA_MAP_W || y >= SOA_MAP_H) return -1;
    soa_hex_info h;
    soa_world_hex(s, x, y, &h);
    if (!h.explored) return -1;
    if ((s->map[0][y][x] >> 8 & 255) == 0) return 0;
    for (int l = 1; l <= 2; l++) if (s->map[l][y][x] > 0 && (s->map[l][y][x] >> 8 & 255) == 2) return 2;   /* layer type 2 */
    return 1;
}

/* the cell under map pixel wx, wy (odd columns sit half a cell higher) */
static void cell_at(int wx, int wy, int *x, int *y)
{
    *x = (int)floor(wx / 64.0);
    *y = (int)floor((wy + (*x & 1) * 32) / 64.0);
}

void fe_modern_render(app *a, uint32_t *out, int sx, int sy)
{
    const soa_state *s = a->s;
    load_art(a);
    static unsigned char wm[MODERN_W * MODERN_H], grid[MODERN_W * MODERN_H];   /* water (1) / land (2); cell edges */
    static short dist[MODERN_W * MODERN_H];
    static uint32_t cache[MODERN_W * MODERN_H];          /* the ground with the still sea, kept for water ticks */
    static float phase[MODERN_W * MODERN_H];
    static int csx, csy, cached;
    if (!a->anim_tick || !cached || sx != csx || sy != csy) {   /* a full redraw; a tick only moves the water */
    memset(wm, 0, sizeof wm);
    memset(grid, 0, sizeof grid);
    for (int i = 0; i < MODERN_W * MODERN_H; i++) out[i] = 0;      /* off the map: black, as the classic */
    for (int x = sx; x <= sx + 9 && x < SOA_MAP_W; x++)
        for (int y = sy; y <= sy + 5 && y < SOA_MAP_H; y++) {
            if (x < 0 || y < 0) continue;
            soa_hex_info h;
            soa_world_hex(s, x, y, &h);
            int t = s->map[0][y][x] >> 8 & 255;
            int forest = 0;                                          /* layer type 2 (the trees) */
            for (int l = 1; l <= 2; l++) if (s->map[l][y][x] > 0 && (s->map[l][y][x] >> 8 & 255) == 2) forest = 1;
            uint32_t c = !h.explored ? FOG : t == 0 ? WATER : forest ? FOREST : LAND;
            int ox = (x - sx) * 64, oy = (y - sy) * 64 - (x & 1) * 32;   /* the classic's cell, at 2x */
            for (int j = 0; j < 64; j++)
                for (int i = 0; i < 64; i++) {
                    int X = ox + i, Y = oy + j;
                    if (X < 0 || Y < 0 || X >= MODERN_W || Y >= MODERN_H) continue;
                    int wx = x * 64 + i, wy = y * 64 - (x & 1) * 32 + j;          /* map pixel */
                    uint32_t cc = c;
                    if (h.explored) {          /* crinkly edges: water, land and forest grass decided at a wobbled point */
                        int k = c == WATER ? 0 : c == FOREST ? 2 : 1, nx, ny;
                        double dx = (fbm(wx / 22.0, wy / 22.0) - 0.47) * 40, dy = (fbm(wx / 22.0 + 7.1, wy / 22.0 + 3.3) - 0.47) * 40;
                        cell_at(wx + (int)dx, wy + (int)dy, &nx, &ny);
                        int k2 = kind(s, nx, ny);
                        if (k2 >= 0 && k2 != k) cc = k2 == 0 ? WATER : k2 == 2 ? FOREST : LAND;
                    }
                    uint32_t v = !h.explored ? fog_at(wx, wy) : cc == LAND || cc == FOREST ? textured(cc, wx, wy) : cc;
                    out[Y * MODERN_W + X] = i == 0 || j == 0 ? darker(v) : v;   /* each cell's left and top edge: */
                    if (h.explored) wm[Y * MODERN_W + X] = cc == WATER ? 1 : 2;   /* with its neighbours', an outline */
                    grid[Y * MODERN_W + X] = i == 0 || j == 0;
                }
        }
    /* the water: distance to the nearest land (two-pass chamfer, in pixels), then a modern
       blue from shallow by the shore to deep, a light foam line on the coast; ripples per frame */
    for (int i = 0; i < MODERN_W * MODERN_H; i++) dist[i] = wm[i] == 2 ? 0 : 999;
    for (int y = 0; y < MODERN_H; y++)
        for (int x = 0; x < MODERN_W; x++) {
            short *d = &dist[y * MODERN_W + x];
            if (x > 0 && d[-1] + 2 < *d) *d = d[-1] + 2;
            if (y > 0 && d[-MODERN_W] + 2 < *d) *d = d[-MODERN_W] + 2;
            if (x > 0 && y > 0 && d[-MODERN_W - 1] + 3 < *d) *d = d[-MODERN_W - 1] + 3;
            if (x < MODERN_W - 1 && y > 0 && d[-MODERN_W + 1] + 3 < *d) *d = d[-MODERN_W + 1] + 3;
        }
    for (int y = MODERN_H - 1; y >= 0; y--)
        for (int x = MODERN_W - 1; x >= 0; x--) {
            short *d = &dist[y * MODERN_W + x];
            if (x < MODERN_W - 1 && d[1] + 2 < *d) *d = d[1] + 2;
            if (y < MODERN_H - 1 && d[MODERN_W] + 2 < *d) *d = d[MODERN_W] + 2;
            if (x < MODERN_W - 1 && y < MODERN_H - 1 && d[MODERN_W + 1] + 3 < *d) *d = d[MODERN_W + 1] + 3;
            if (x > 0 && y < MODERN_H - 1 && d[MODERN_W - 1] + 3 < *d) *d = d[MODERN_W - 1] + 3;
        }
    for (int Y = 0; Y < MODERN_H; Y++)
        for (int X = 0; X < MODERN_W; X++) {
            int i = Y * MODERN_W + X;
            if (wm[i] != 1) continue;
            double d = dist[i] / 2.0;                    /* pixels to the shore */
            if (d <= 2.0) { out[i] = grid[i] ? darker(SEA_FOAM) : SEA_FOAM; wm[i] = 3; continue; }   /* foam: still */
            double t = d > 48 ? 1.0 : (d - 2) / 46.0;   /* shallow to deep over 48 px */
            int r = (int)(SEA_SHALLOW_R + (SEA_DEEP_R - SEA_SHALLOW_R) * t);
            int g = (int)(SEA_SHALLOW_G + (SEA_DEEP_G - SEA_SHALLOW_G) * t);
            int b = (int)(SEA_SHALLOW_B + (SEA_DEEP_B - SEA_SHALLOW_B) * t);
            out[i] = (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
            int wx = X + sx * 64, wy = Y + sy * 64;       /* the ripple's phase here: bands bent by noise */
            phase[i] = (float)(wy * 0.35 + wx * 0.08 + fbm(wx / 40.0, wy / 40.0) * 9.0);
        }
    memcpy(cache, out, sizeof cache);
    csx = sx; csy = sy; cached = 1;
    }
    /* each frame: the cached ground, the ripples moved on by the clock (a->anim, tenths of a second) */
    memcpy(out, cache, sizeof cache);
    for (int i = 0; i < MODERN_W * MODERN_H; i++) {
        if (wm[i] != 1) continue;
        uint32_t c = cache[i];
        if (sin(phase[i] - a->anim * 0.6) > 0.93) {
            int r = (int)(c >> 16 & 255) + 28, g = (int)(c >> 8 & 255) + 30, b = (int)(c & 255) + 30;
            c = (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 | (uint32_t)(b > 255 ? 255 : b);
        }
        out[i] = grid[i] ? darker(c) : c;
    }
    static uint32_t ln[320 * 176];                       /* roads and rivers, the original's, at 2x */
    soa_canvas lc = { ln, 320, 176 };
    soa_render_world_lines(s, &lc, sx, sy, 1);           /* mud: drawn below, ours */
    for (int j = 0; j < 176; j++)
        for (int i = 0; i < 320; i++) {
            uint32_t v = ln[j * 320 + i];
            if (!(v >> 24)) continue;
            for (int dj = 0; dj < 2; dj++)
                for (int di = 0; di < 2; di++) {
                    int t = (int)(v & 255);          /* roads and rivers carry their type; the rest its colour */
                    out[(j * 2 + dj) * MODERN_W + i * 2 + di] = (t >= 11 && t <= 13) || (t >= 21 && t <= 23) ? line_colour(t) : v & 0xffffff;
                }
        }
    for (int x = sx; x <= sx + 9 && x < SOA_MAP_W; x++)   /* mud: a simple wet patch on each of the original's spots */
            for (int y = sy; y <= sy + 5 && y < SOA_MAP_H; y++) {
                soa_hex_info h;
                soa_world_hex(s, x, y, &h);
                if (!h.explored) continue;
                for (int l = 1; l <= 2; l++) {
                    int c = s->map[l][y][x];
                    if (c <= 0 || (c >> 8 & 255) != 3) continue;
                    int sp[12][2], n = soa_mud_spots(c, sp, 12);
                    int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
                    for (int k = 0; k < n; k++) {      /* the 8 x 3 spot at 2x: a 16 x 6 oval, dark, a lighter sheen top-left */
                        int X = (ox + sp[k][0]) * 2, Y = (oy + sp[k][1]) * 2;
                        for (int j = 0; j < 6; j++)
                            for (int i = 0; i < 16; i++) {
                                double u = (i - 7.5) / 8.0, v = (j - 2.5) / 3.0;
                                if (u * u + v * v > 1.0) continue;
                                int px = X + i, py = Y + j;
                                if (px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
                                uint32_t col = u * u + v * v > 0.6 ? 0x2e1a0c : 0x452814;          /* rim, body */
                                if (j == 1 && i >= 4 && i <= 7) col = 0x7a5434;                    /* sheen */
                                out[py * MODERN_W + px] = col;
                            }
                    }
                }
            }
    for (int pass = 0; pass < 2; pass++)                 /* the pictures with art, where the original puts them; */
    for (int x = sx; x <= sx + 9 && x < SOA_MAP_W; x++)  /* the trees (29) in a second pass, on top of the rest */
        for (int y = sy; y <= sy + 5 && y < SOA_MAP_H; y++) {
            soa_world_pic list[48];
            int n = soa_world_hex_pictures(s, x, y, list, 48);
            int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
            for (int k = 0; k < n; k++) {
                int p = list[k].pic;
                if ((p == 29) != pass) continue;
                if (p < 0 || p >= 45 || !feature[p].px) continue;
                if (p >= 1 && p <= 20) {                 /* a city: red if hostile, blue if yours, and its plate */
                    int st = s->v10[ROW_STATUS][p - 1];
                    sprite(a, out, p, ox + list[k].x, oy + list[k].y, st < 100 ? 0x2a6cff : st >= 310 ? 0xff2a2a : 0);
                    city_plate(a, out, p, ox + list[k].x, oy + list[k].y, st);
                } else sprite(a, out, p, ox + list[k].x, oy + list[k].y, 0);
            }
        }
}

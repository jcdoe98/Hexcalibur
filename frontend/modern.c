/*
 * The modern map: the classic map window (10 x 6 cells, same scrolling) drawn at 2x.
 * Fog: grey swirls that turn slowly. Ground: plain cells grass green, forest cells green, mountain tops rust red, mud dark brown, sand yellowish brown,
 * the rest brown (all lightly dithered), the sea shaded by
 * depth with foam on the coast and ripples that move (a->anim), unexplored grey swirls, a thin
 * darker outline around every cell, crinkly shores and forest edges; then the original's roads and rivers
 * at 2x, the pictures that have art (all but shore pieces) where the original puts them, cities
 * with their original name plate and a red (opponent, under siege) or blue (yours) outline,
 * and the army leader's modern figure; then drifting clouds with
 * shadows, light shafts, haze and drifting motes, and tilt-shift, bloom and a vignette over it all.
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
#define PLAIN 0x93b85a                      /* plain cells: grass green, a little yellower than forest */
#define TOP   0x8a3424                      /* mountain tops: rust red, as the classic draws them red */
#define MUD   0x5a3a1e                      /* mud cells: dark brown */
#define SAND  0xc8a25a                      /* sand cells: yellowish brown */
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
static img unit[29];
static img sand;                                        /* modern/tex_sand.pam: fills the sand patches */                                    /* UNIT pictures by class (an army word's high byte) */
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
    snprintf(path, sizeof path, "%s/modern/tex_sand.pam", a->p->game_dir);
    load_pam(path, &sand);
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
/* the original's side colours (UNIT.BIN schemes 0-3: red, green, magenta, cyan) as hues; the
   art's teal accents are side 3's, recoloured for the others */
static uint32_t side_colour(uint32_t c, int side)
{
    static const double hue[4] = { 0, 120, 300, -1 };
    if (side < 0 || side > 3 || hue[side] < 0) return c;
    double r = (c >> 16 & 255) / 255.0, g = (c >> 8 & 255) / 255.0, b = (c & 255) / 255.0;
    double mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b), d = mx - mn;
    if (mx <= 0 || d / mx < 0.35) return c;
    double h = mx == r ? fmod((g - b) / d, 6) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
    h *= 60; if (h < 0) h += 360;
    if (h < 160 || h > 205) return c;                    /* not the teal */
    double s = d / mx, v = mx, H = hue[side] / 60, f = H - floor(H);
    double p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), R, G, B;
    switch ((int)floor(H) % 6) {
    case 0: R = v; G = t; B = p; break;
    case 1: R = q; G = v; B = p; break;
    case 2: R = p; G = v; B = t; break;
    case 3: R = p; G = q; B = v; break;
    case 4: R = t; G = p; B = v; break;
    default: R = v; G = p; B = q; break;
    }
    return (uint32_t)(R * 255) << 16 | (uint32_t)(G * 255) << 8 | (uint32_t)(B * 255);
}

static int draw_unit(app *a, int word, int side, int cell_x, int cell_y, int cell_w, int cell_h, uint32_t halo);
int fe_modern_unit(app *a, int word, int cell_x, int cell_y, int cell) { return draw_unit(a, word, 3, cell_x, cell_y, cell, cell, 0); }
int fe_modern_unit_side(app *a, int word, int side, int box_x, int box_y, int box_w, int box_h, uint32_t halo)
{
    return draw_unit(a, word, side, box_x, box_y, box_w, box_h, halo);
}

/* the figure shrunk (area average) to fit box w x h, bottom-centred, in the side's colour */
static int draw_unit(app *a, int word, int side, int cell_x, int cell_y, int cell_w, int cell_h, uint32_t halo)
{
    static uint32_t fig[FE_W * 160];                     /* the shrunk figure first (0 = empty), then the outline */
    load_art(a);
    int n = word >> 8 & 255;
    if (n <= 0 || n >= 29 || !unit[n].px) return 0;
    const img *s = &unit[n];
    int fw = cell_w - 6, fh = cell_h - 4, w = s->w, h = s->h;
    if (w > fw || h > fh) { double k = fw / (double)w < fh / (double)h ? fw / (double)w : fh / (double)h; w = (int)(w * k); h = (int)(h * k); }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    int X = cell_x + (cell_w - w) / 2, Y = cell_y + cell_h - 2 - h;
    if (w > FE_W || h > 160) return 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            fig[j * w + i] = 0;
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
            fig[j * w + i] = 0xff000000u | side_colour((r / on) << 16 | (g / on) << 8 | (b / on), side);
        }
    for (int j = -2; j < h + 2; j++)                     /* a 2 px outline in the side's highlight (friend blue, foe red) */
        for (int i = -2; i < w + 2; i++) {
            int x = X + i, y = Y + j;
            if (x < 0 || x >= FE_W || y < TOP_H || y >= BAR_Y) continue;
            if (i >= 0 && j >= 0 && i < w && j < h && fig[j * w + i]) { a->fb[y * FE_W + x] = fig[j * w + i] & 0xffffff; continue; }
            if (!halo) continue;
            int near = 0;
            for (int dj = -2; dj <= 2 && !near; dj++)
                for (int di = -2; di <= 2; di++) {
                    int u = i + di, v = j + dj;
                    if (di * di + dj * dj <= 5 && u >= 0 && v >= 0 && u < w && v < h && fig[v * w + u]) { near = 1; break; }
                }
            if (near) a->fb[y * FE_W + x] = halo;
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
static uint32_t fog_at(int wx, int wy, double t)       /* t: seconds; the warp turns slowly with it */
{
    double x = wx / 90.0, y = wy / 90.0;
    double qx = fbm(x + 0.05 * t, y - 0.03 * t), qy = fbm(x + 5.2 - 0.04 * t, y + 1.3 + 0.05 * t);
    double rx = fbm(x + 4 * qx + 1.7, y + 4 * qy + 9.2), ry = fbm(x + 4 * qx + 8.3, y + 4 * qy + 2.8);
    double v = fbm(x + 4 * rx, y + 4 * ry);
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    int g = 70 + (int)(v * 110);
    return (uint32_t)g << 16 | (uint32_t)g << 8 | (uint32_t)(g + 8 > 255 ? 255 : g + 8);
}

/* what's drawn: the world map (s) or a battle map (cells as map[layer][y][x], w x h,
   every cell seen, no cities) */
typedef struct { const soa_state *s; const int *cells; int w, h, layers; } msrc;

static int cellv(const msrc *m, int l, int x, int y)
{
    return m->s ? m->s->map[l][y][x] : m->cells[(l * m->h + y) * m->w + x];
}

static int explored(const msrc *m, int x, int y)
{
    if (!m->s) return 1;
    soa_hex_info h;
    soa_world_hex(m->s, x, y, &h);
    return h.explored;
}

/* a cell's ground: -1 off the map or unexplored, 0 water, 1 land (rough, hill, mountain), 2 forest, 3 plain, 4 top,
   5 mud, 6 sand (forest wins over mud and sand) */
static int kind(const msrc *m, int x, int y)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return -1;
    if (!explored(m, x, y)) return -1;
    int t = cellv(m, 0, x, y) >> 8 & 255;
    if (t == 0) return 0;
    int f = 0;                                                                   /* the cell's growth feature */
    for (int l = 1; l <= m->layers; l++) {
        int c = cellv(m, l, x, y), ft = c > 0 ? c >> 8 & 255 : 0;
        if (ft == 2) return 2;                                                   /* forest */
        if (ft == 3 || ft == 4) f = ft;
    }
    if (f == 3) return 5;                                                        /* mud */
    if (f == 4) return 6;                                                        /* sand */
    if (t == 1) return 3;                                                        /* plain */
    if (t == 5) return 4;                                                        /* mountain top */
    return 1;
}
static uint32_t kind_colour(int k) { return k == 0 ? WATER : k == 2 ? FOREST : k == 3 ? PLAIN : k == 4 ? TOP : k == 5 ? MUD : k == 6 ? SAND : LAND; }

/* the cell under map pixel wx, wy (odd columns sit half a cell higher) */
static void cell_at(int wx, int wy, int *x, int *y)
{
    *x = (int)floor(wx / 64.0);
    *y = (int)floor((wy + (*x & 1) * 32) / 64.0);
}

/* ---- effect presets ---- */
typedef struct {
    int clouds;          /* drifting clouds and their shadows */
    double shafts;       /* light shaft brightness, 0 = off */
    double haze;         /* haze toward the top, 0 = off */
    int motes;           /* drifting dust motes */
    int tilt_shift;      /* soft top and bottom */
    double bloom;        /* glow strength, 0 = off */
    double vignette;     /* corner darkening, 0 = off */
} fx_preset;
static const fx_preset FX_LIGHT = { 1, 0.12, 0, 1, 0, 0, 0 };          /* the default: clouds, motes, soft shafts */
static const fx_preset FX_FULL  = { 1, 0.28, 0.22, 1, 1, 0.55, 0.38 };  /* everything (saved 2026-12-21) */
static const fx_preset *const fx_presets[] = { &FX_LIGHT, &FX_FULL };   /* 0 is the default */
static const fx_preset *fx = &FX_LIGHT;

/* ---- clouds: soft white patches drifting over the map, their shadows on the ground ----
   density from noise in map coordinates, worked out at quarter size and smoothed up;
   the wind moves them with the water clock (a->anim) */
static void clouds(uint32_t *out, int sx, int sy, int anim)
{
    enum { QW = MODERN_W / 4 + 2, QH = MODERN_H / 4 + 2 };
    static float cd[QW * QH], sd[QW * QH];
    double drift = anim * 0.8;                           /* map pixels per tenth of a second */
    for (int j = 0; j < QH; j++)
        for (int i = 0; i < QW; i++) {
            double wx = sx * 64 + i * 4 - drift, wy = sy * 64 + j * 4 - drift * 0.35;
            double n = fbm(wx / 230.0 + 31.7, wy / 230.0 + 11.3);
            double m = fbm((wx + 46) / 230.0 + 31.7, (wy + 70) / 230.0 + 11.3);   /* the cloud that shades here */
            double c = (n - 0.56) / 0.16, h = (m - 0.56) / 0.16;
            cd[j * QW + i] = (float)(c < 0 ? 0 : c > 1 ? 1 : c * c * (3 - 2 * c));
            sd[j * QW + i] = (float)(h < 0 ? 0 : h > 1 ? 1 : h * h * (3 - 2 * h));
        }
    for (int y = 0; y < MODERN_H; y++)
        for (int x = 0; x < MODERN_W; x++) {
            double fx = x / 4.0, fy = y / 4.0;
            int i0 = (int)fx, j0 = (int)fy;
            double u = fx - i0, v = fy - j0;
            #define BL(a) ((a)[j0 * QW + i0] * (1 - u) * (1 - v) + (a)[j0 * QW + i0 + 1] * u * (1 - v) + \
                           (a)[(j0 + 1) * QW + i0] * (1 - u) * v + (a)[(j0 + 1) * QW + i0 + 1] * u * v)
            double c = BL(cd), sh = BL(sd);
            #undef BL
            if (c <= 0.001 && sh <= 0.001) continue;
            uint32_t p = out[y * MODERN_W + x];
            double r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
            double dark = 1 - 0.28 * sh;                 /* shadow first, then the cloud over it */
            r *= dark; g *= dark; b *= dark;
            double w = 0.6 * c;
            r += (244 - r) * w; g += (246 - g) * w; b += (250 - b) * w;
            out[y * MODERN_W + x] = (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
        }
}

/* ---- atmosphere, all faked on the flat picture: light shafts, haze, drifting motes ---- */
static uint32_t add_rgb(uint32_t p, double r, double g, double b, double k)   /* p + k * (r, g, b) */
{
    double R = (p >> 16 & 255) + r * k, G = (p >> 8 & 255) + g * k, B = (p & 255) + b * k;
    return (uint32_t)(R > 255 ? 255 : R < 0 ? 0 : R) << 16 | (uint32_t)(G > 255 ? 255 : G < 0 ? 0 : G) << 8 |
           (uint32_t)(B > 255 ? 255 : B < 0 ? 0 : B);
}

static void atmosphere(uint32_t *out, int anim)
{
    double t = anim * 0.1;                               /* seconds */
    for (int y = 0; y < MODERN_H; y++) {
        double hz = 1.0 - (double)y / MODERN_H;          /* haze: thicker toward the top (farther away) */
        hz = fx->haze * hz * hz;
        double fall = 1.0 - (double)y / (MODERN_H * 1.1);   /* shafts fade as they come down */
        for (int x = 0; x < MODERN_W; x++) {
            uint32_t p = out[y * MODERN_W + x];
            /* light shafts: four soft beams slanting down from the upper left, swaying and breathing */
            double along = x * 0.82 - y * 0.57, beam = 0;   /* position across the beams */
            for (int k = 0; k < 4; k++) {
                double c = -60 + k * 150 + 18 * sin(t * 0.15 + k * 2.1), w = 22 + 10 * k % 3 * 6;
                double d = fabs(along - c) / w;
                if (d < 1) { double e = 1 - d; beam += e * e * (0.7 + 0.3 * sin(t * 0.4 + k)); }
            }
            if (beam > 0 && fall > 0 && fx->shafts > 0) p = add_rgb(p, 255, 236, 190, fx->shafts * (beam > 1 ? 1 : beam) * fall);
            /* haze: toward a pale blue-grey */
            double r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
            r += (198 - r) * hz; g += (210 - g) * hz; b += (224 - b) * hz;
            out[y * MODERN_W + x] = (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
        }
    }
    /* motes: 70 specks of dust or pollen drifting with the wind, each twinkling */
    for (int k = 0; k < (fx->motes ? 70 : 0); k++) {
        double sxk = lattice(k, 1) * MODERN_W, syk = lattice(k, 2) * MODERN_H;
        double vx = 3 + lattice(k, 3) * 6, vy = -1.5 + lattice(k, 4) * 3;          /* pixels a second */
        double x = fmod(sxk + vx * t + 6 * sin(t * 0.7 + k), MODERN_W), y = fmod(syk + vy * t + 4 * sin(t * 0.9 + k * 1.7), MODERN_H);
        if (x < 0) x += MODERN_W;
        if (y < 0) y += MODERN_H;
        double tw = 0.55 + 0.45 * sin(t * (1.5 + lattice(k, 5) * 2) + k);           /* twinkle */
        int X = (int)x, Y = (int)y, big = lattice(k, 6) > 0.7;
        for (int dy = 0; dy <= big; dy++)
            for (int dx = 0; dx <= big; dx++)
                if (X + dx < MODERN_W && Y + dy < MODERN_H)
                    out[(Y + dy) * MODERN_W + X + dx] = add_rgb(out[(Y + dy) * MODERN_W + X + dx], 255, 248, 220, 0.75 * tw);
    }
}

/* ---- post-processing on the finished map: tilt-shift, bloom, vignette ---- */

/* box blur, radius r, horizontal then vertical, on 3 channels kept as ints (separable) */
static void blur(const int *src, int *dst, int r)
{
    static int tmp[MODERN_W * MODERN_H * 3];
    for (int y = 0; y < MODERN_H; y++)
        for (int c = 0; c < 3; c++) {
            int sum = 0, n = 0;
            for (int x = -r; x <= r; x++) if (x >= 0 && x < MODERN_W) { sum += src[(y * MODERN_W + x) * 3 + c]; n++; }
            for (int x = 0; x < MODERN_W; x++) {
                tmp[(y * MODERN_W + x) * 3 + c] = sum / n;
                int out = x - r, in = x + r + 1;
                if (out >= 0) { sum -= src[(y * MODERN_W + out) * 3 + c]; n--; }
                if (in < MODERN_W) { sum += src[(y * MODERN_W + in) * 3 + c]; n++; }
            }
        }
    for (int x = 0; x < MODERN_W; x++)
        for (int c = 0; c < 3; c++) {
            int sum = 0, n = 0;
            for (int y = -r; y <= r; y++) if (y >= 0 && y < MODERN_H) { sum += tmp[(y * MODERN_W + x) * 3 + c]; n++; }
            for (int y = 0; y < MODERN_H; y++) {
                dst[(y * MODERN_W + x) * 3 + c] = sum / n;
                int out = y - r, in = y + r + 1;
                if (out >= 0) { sum -= tmp[(out * MODERN_W + x) * 3 + c]; n--; }
                if (in < MODERN_H) { sum += tmp[(in * MODERN_W + x) * 3 + c]; n++; }
            }
        }
}

static void post(uint32_t *out)
{
    enum { N = MODERN_W * MODERN_H };
    static int img[N * 3], soft[N * 3], glow[N * 3], tmp2[N * 3];
    for (int i = 0; i < N; i++) {
        img[i * 3] = out[i] >> 16 & 255; img[i * 3 + 1] = out[i] >> 8 & 255; img[i * 3 + 2] = out[i] & 255;
        int l = (img[i * 3] * 3 + img[i * 3 + 1] * 6 + img[i * 3 + 2]) / 10;      /* bloom: only what's bright */
        int k = l > 170 ? (l - 170) * 3 : 0;
        for (int c = 0; c < 3; c++) glow[i * 3 + c] = img[i * 3 + c] * k / 255;
    }
    if (fx->tilt_shift) { blur(img, soft, 4); blur(soft, tmp2, 4); }   /* the tilt-shift's soft copy (twice: smoother) */
    if (fx->bloom > 0) { blur(glow, glow, 6); blur(glow, glow, 6); }   /* the glow, spread (twice) */
    for (int y = 0; y < MODERN_H; y++) {
        double e = fabs(y - MODERN_H * 0.55) / (MODERN_H * 0.5);   /* tilt-shift: sharp band a little below centre */
        double t = e < 0.2 ? 0 : e > 0.8 ? 1 : (e - 0.2) / 0.6;   /* a narrower sharp band, full blur sooner */
        t = fx->tilt_shift ? t * t * (3 - 2 * t) : 0;
        for (int x = 0; x < MODERN_W; x++) {
            int i = y * MODERN_W + x;
            double dx = (x - MODERN_W / 2.0) / (MODERN_W / 2.0), dy = (y - MODERN_H / 2.0) / (MODERN_H / 2.0);
            double v = sqrt(dx * dx * 0.8 + dy * dy);              /* vignette: darker toward the corners */
            double vf = v < 0.6 ? 1 : 1 - fx->vignette * ((v - 0.6) / 0.8 > 1 ? 1 : (v - 0.6) / 0.8);
            int px[3];
            for (int c = 0; c < 3; c++) {
                double p = img[i * 3 + c] * (1 - t) + tmp2[i * 3 + c] * t + glow[i * 3 + c] * fx->bloom;
                p *= vf;
                px[c] = p > 255 ? 255 : p < 0 ? 0 : (int)p;
            }
            out[i] = (uint32_t)px[0] << 16 | (uint32_t)px[1] << 8 | (uint32_t)px[2];
        }
    }
}

static void render(app *a, uint32_t *out, int sx, int sy, const msrc *m)
{
    const soa_state *s = m->s;
    load_art(a);
    fx = fx_presets[a->fx_full ? 1 : 0];                 /* the game menu's Effects: Light / Full */
    static unsigned char wm[MODERN_W * MODERN_H], grid[MODERN_W * MODERN_H], fogm[MODERN_W * MODERN_H];   /* water (1) / land (2); cell edges */
    static short dist[MODERN_W * MODERN_H];
    static uint32_t cache[MODERN_W * MODERN_H];          /* the ground with the still sea, kept for water ticks */
    static float phase[MODERN_W * MODERN_H];
    static int csx, csy, cached, cworld;
    if (!a->anim_tick || !cached || sx != csx || sy != csy || cworld != (s != NULL)) {   /* a full redraw; a tick only moves the water */
    memset(wm, 0, sizeof wm);
    memset(grid, 0, sizeof grid);
    memset(fogm, 0, sizeof fogm);
    for (int i = 0; i < MODERN_W * MODERN_H; i++) out[i] = 0;      /* off the map: black, as the classic */
    for (int x = sx; x <= sx + 9 && x < m->w; x++)
        for (int y = sy; y <= sy + 5 && y < m->h; y++) {
            if (x < 0 || y < 0) continue;
            struct { int explored; } h = { explored(m, x, y) };
            uint32_t c = !h.explored ? FOG : kind_colour(kind(m, x, y));
            int ox = (x - sx) * 64, oy = (y - sy) * 64 - (x & 1) * 32;   /* the classic's cell, at 2x */
            for (int j = 0; j < 64; j++)
                for (int i = 0; i < 64; i++) {
                    int X = ox + i, Y = oy + j;
                    if (X < 0 || Y < 0 || X >= MODERN_W || Y >= MODERN_H) continue;
                    int wx = x * 64 + i, wy = y * 64 - (x & 1) * 32 + j;          /* map pixel */
                    uint32_t cc = c;
                    if (h.explored) {          /* crinkly edges: water, land and forest grass decided at a wobbled point */
                        int k = kind(m, x, y), nx, ny;
                        double dx = (fbm(wx / 22.0, wy / 22.0) - 0.47) * 40, dy = (fbm(wx / 22.0 + 7.1, wy / 22.0 + 3.3) - 0.47) * 40;
                        cell_at(wx + (int)dx, wy + (int)dy, &nx, &ny);
                        int k2 = kind(m, nx, ny);
                        if (k2 >= 0 && k2 != k) cc = kind_colour(k2);
                    }
                    uint32_t v = !h.explored ? fog_at(wx, wy, 0) : cc == LAND || cc == FOREST || cc == PLAIN || cc == TOP || cc == MUD || cc == SAND ? textured(cc, wx, wy) : cc;
                    out[Y * MODERN_W + X] = i == 0 || j == 0 ? darker(v) : v;   /* each cell's left and top edge: */
                    if (h.explored) wm[Y * MODERN_W + X] = cc == WATER ? 1 : 2;   /* with its neighbours', an outline */
                    grid[Y * MODERN_W + X] = i == 0 || j == 0;
                    fogm[Y * MODERN_W + X] = !h.explored;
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
    csx = sx; csy = sy; cached = 1; cworld = s != NULL;
    }
    /* each frame: the cached ground, the ripples moved on by the clock (a->anim, tenths of a second) */
    memcpy(out, cache, sizeof cache);
    {   /* the fog swirls: worked out at quarter size each frame, smoothed up, on the fog's pixels */
        enum { QW = MODERN_W / 4 + 2, QH = MODERN_H / 4 + 2 };
        static uint32_t q[QW * QH];
        int any = 0;
        for (int i = 0; i < MODERN_W * MODERN_H && !any; i++) any = fogm[i];
        if (any) {
            double t = a->anim * 0.1;
            for (int j = 0; j < QH; j++)
                for (int i = 0; i < QW; i++) q[j * QW + i] = fog_at(sx * 64 + i * 4, sy * 64 + j * 4, t) & 255;
            for (int Y = 0; Y < MODERN_H; Y++)
                for (int X = 0; X < MODERN_W; X++) {
                    int k = Y * MODERN_W + X;
                    if (!fogm[k]) continue;
                    int i0 = X / 4, j0 = Y / 4;
                    double u = (X % 4) / 4.0, v = (Y % 4) / 4.0;
                    double b = q[j0 * QW + i0] * (1 - u) * (1 - v) + q[j0 * QW + i0 + 1] * u * (1 - v) +
                               q[(j0 + 1) * QW + i0] * (1 - u) * v + q[(j0 + 1) * QW + i0 + 1] * u * v;   /* blue */
                    int g = (int)b - 8;
                    uint32_t c = (uint32_t)g << 16 | (uint32_t)g << 8 | (uint32_t)b;
                    cache[k] = c;                    /* (not needed again, but keeps cache and screen alike) */
                    out[k] = grid[k] ? darker(c) : c;
                }
        }
    }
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
    if (s) soa_render_world_lines(s, &lc, sx, sy, 1);    /* mud: drawn below, ours */
    else soa_render_cells_lines(m->cells, m->w, m->h, m->layers, &lc, sx, sy, 1);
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
    for (int x = sx; x <= sx + 9 && x < m->w; x++)       /* mud: a simple wet patch on each of the original's spots */
            for (int y = sy; y <= sy + 5 && y < m->h; y++) {
                if (x < 0 || y < 0 || !explored(m, x, y)) continue;
                for (int l = 1; l <= m->layers; l++) {
                    int c = cellv(m, l, x, y);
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
    for (int x = sx; x <= sx + 9 && x < m->w; x++)       /* sand: the sand texture in an oval on each of the original's spots */
        for (int y = sy; y <= sy + 5 && y < m->h; y++) {
            if (x < 0 || y < 0 || !explored(m, x, y)) continue;
            for (int l = 1; l <= m->layers; l++) {
                int c = cellv(m, l, x, y);
                if (c <= 0 || (c >> 8 & 255) != 4) continue;
                int sp[12][2], n = soa_sand_spots(c, sp, 12);
                int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
                for (int k = 0; k < n; k++) {          /* the 10 x 6 spot at 2x: a 20 x 12 oval */
                    int X = (ox + sp[k][0]) * 2, Y = (oy + sp[k][1]) * 2;
                    for (int j = 0; j < 12; j++)
                        for (int i = 0; i < 20; i++) {
                            double u = (i - 9.5) / 10.0, v = (j - 5.5) / 6.0, r = u * u + v * v;
                            if (r > 1.0) continue;
                            int px = X + i, py = Y + j;
                            if (px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
                            int wx = px + sx * 64, wy = py + sy * 64;
                            uint32_t col = sand.px ? sand.px[(wy % sand.h + sand.h) % sand.h * sand.w + (wx % sand.w + sand.w) % sand.w] & 0xffffff : 0xd8c08a;
                            if (r > 0.75) col = darker(col) + 0x303030;   /* a soft rim */
                            out[py * MODERN_W + px] = col;
                        }
                }
            }
        }
    for (int pass = 0; pass < 2; pass++)                 /* the pictures with art, where the original puts them; */
    for (int x = sx; x <= sx + 9 && x < m->w; x++)       /* the trees (29) in a second pass, on top of the rest */
        for (int y = sy; y <= sy + 5 && y < m->h; y++) {
            if (x < 0 || y < 0) continue;
            soa_world_pic list[48];
            int n = 0;
            if (s) n = soa_world_hex_pictures(s, x, y, list, 48);
            else {                                       /* a battle cell: the ground's pictures, then the layers top down */
                n = soa_cell_pictures(0, cellv(m, 0, x, y), list, 48);
                for (int l = m->layers; l >= 1; l--) n += soa_cell_pictures(l, cellv(m, l, x, y), list + n, 48 - n);
            }
            int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
            for (int k = 0; k < n; k++) {
                int p = list[k].pic;
                if ((p == 29) != pass) continue;
                if (p < 0 || p >= 45 || !feature[p].px) continue;
                if (p >= 1 && p <= 20 && s) {            /* a city: red if hostile, blue if yours, and its plate */
                    int st = s->v10[ROW_STATUS][p - 1];
                    sprite(a, out, p, ox + list[k].x, oy + list[k].y, st < 100 ? 0x2a6cff : st >= 310 ? 0xff2a2a : 0);
                    city_plate(a, out, p, ox + list[k].x, oy + list[k].y, st);
                } else sprite(a, out, p, ox + list[k].x, oy + list[k].y, 0);
            }
        }
    if (fx->clouds) clouds(out, sx, sy, a->anim);        /* drifting clouds and their shadows */
    atmosphere(out, a->anim);                            /* light shafts, haze, motes (as the preset says) */
    if (fx->tilt_shift || fx->bloom > 0 || fx->vignette > 0) post(out);   /* tilt-shift, bloom, vignette */
}

void fe_modern_render(app *a, uint32_t *out, int sx, int sy)
{
    msrc m = { a->s, NULL, SOA_MAP_W, SOA_MAP_H, 2 };
    render(a, out, sx, sy, &m);
}

/* a battle map in the same way: cells as map[layer][y][x], layers 1..3, all seen */
void fe_modern_render_battle(app *a, uint32_t *out, const int *cells, int w, int h, int sx, int sy)
{
    msrc m = { NULL, cells, w, h, 3 };
    render(a, out, sx, sy, &m);
}

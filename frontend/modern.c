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
#define ROUGH 0xa07a4a                      /* rough: the grass with more dirt (marker; drawn by textured) */
#define HILL  0x8a6e44                      /* hills: grassy brown (marker) */
#define MOUNT 0x857868                      /* mountains: bare rock */
#define SAND  0xc8a25a                      /* sand cells: yellowish brown */
#define FOG   0x6e7076                      /* unexplored (swirled by fog_at) */

static uint32_t darker(uint32_t c) { return (c >> 1) & 0x7f7f7f; }

static double fbm(double x, double y);
static double lattice(int x, int y);
typedef struct { uint32_t *px; int w, h; } img;
static img grass;                                       /* modern/tex_grass.pam: plains and forest ground */
static img earth;                                       /* modern/tex_earth.pam: rough and hill ground */
static img plain, top;                                  /* modern/tex_plain.pam, tex_top.pam: plains, mountain tops */
static img mudt;                                        /* modern/tex_mud.pam: mud cells */
static img sand;                                        /* modern/tex_sand.pam: sand cells */

/* a simple ground texture, in map coordinates. Grass: two greens mixed (yellower and deeper)
   with soft patches of bare dirt showing through, which gives it depth; bare ground: soft
   mottling and the odd pebble. Both get a fine 2 px grain. */
static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    if (t <= 0) return a;
    if (t >= 1) return b;
    return (uint32_t)((a >> 16 & 255) * (1 - t) + (b >> 16 & 255) * t) << 16 |
           (uint32_t)((a >> 8 & 255) * (1 - t) + (b >> 8 & 255) * t) << 8 | (uint32_t)((a & 255) * (1 - t) + (b & 255) * t);
}

static uint32_t tex_at(const img *t, int wx, int wy)
{
    return t->px[(wy % t->h + t->h) % t->h * t->w + (wx % t->w + t->w) % t->w] & 0xffffff;
}

static uint32_t textured(uint32_t c, int wx, int wy)
{
    if (c == PLAIN && plain.px) return tex_at(&plain, wx, wy);   /* grassland */
    if (c == TOP && top.px) return tex_at(&top, wx, wy);         /* summit rock and snow */
    if (c == MUD && mudt.px) return tex_at(&mudt, wx, wy);       /* wet churned mud */
    if (c == SAND && sand.px) return tex_at(&sand, wx, wy);      /* dry sand */
    uint32_t base = c;
    if ((c == PLAIN || c == FOREST || c == ROUGH || c == HILL) && grass.px) {   /* the grass texture, by map position */
        uint32_t t = grass.px[(wy % grass.h + grass.h) % grass.h * grass.w + (wx % grass.w + grass.w) % grass.w] & 0xffffff;
        if (c == FOREST) return mix(t, 0x1e3a14, 0.18);  /* forest ground a little deeper */
        if ((c == ROUGH || c == HILL) && earth.px) {      /* the earth texture; hills a little darker */
            uint32_t e = earth.px[(wy % earth.h + earth.h) % earth.h * earth.w + (wx % earth.w + earth.w) % earth.w] & 0xffffff;
            return c == HILL ? mix(e, 0x2a1a0c, 0.22) : e;
        }
        return t;
    }
    if (c == MOUNT) {                                     /* bare rock: grey-brown, mottled, with darker cracks */
        double f = 0.85 + 0.3 * fbm(wx / 18.0 + 2.2, wy / 18.0 + 6.6);
        if (fbm(wx / 6.0 + 9.9, wy / 6.0 + 1.1) > 0.68) f *= 0.82;
        return mix(0, MOUNT, f > 1 ? 1 : f) | 0;
    }
    if (c == PLAIN || c == FOREST) {
        double tone = fbm(wx / 40.0 + 11.3, wy / 40.0 + 4.1);              /* yellower here, deeper there */
        base = mix(c == PLAIN ? 0x8cb655 : 0x7cb04f, c == PLAIN ? 0x9cbd5b : 0x8ab857, (tone - 0.3) / 0.4);
        /* dirt as fine flecks between the grass, a few pixels each, thicker in some areas */
        double wear = fbm(wx / 60.0 + 51.7, wy / 60.0 + 23.9);
        double fleck = fbm(wx / 3.0 + 7.7, wy / 3.0 + 2.3);
        if (fleck > 0.74 - (wear - 0.45) * 0.25) base = mix(base, 0x8a7448, 0.7);
    } else {
        double f = 0.9 + 0.2 * fbm(wx / 34.0 + 11.3, wy / 34.0 + 4.1);
        if (lattice(wx * 3 + 5, wy * 3 + 9) > 0.988) f *= 1.18;            /* a pebble */
        base = mix(0, c, f > 1 ? 1 : f);
        if (f > 1) base = mix(c, 0xffffff, (f - 1) * 0.5);
    }
    double g = 1 + (lattice(wx >> 1, wy >> 1) - 0.5) * 0.07;               /* grain */
    int r = (int)((base >> 16 & 255) * g), gg = (int)((base >> 8 & 255) * g), bl = (int)((base & 255) * g);
    r = r > 255 ? 255 : r; gg = gg > 255 ? 255 : gg; bl = bl > 255 ? 255 : bl;
    return (uint32_t)r << 16 | (uint32_t)gg << 8 | (uint32_t)bl;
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

static double fbm(double x, double y);
static double lattice(int x, int y);
static double noise(double x, double y);
static uint32_t shade(uint32_t c, double f)
{
    int r = (int)((c >> 16 & 255) * f), g = (int)((c >> 8 & 255) * f), b = (int)((c & 255) * f);
    return (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 | (uint32_t)(b > 255 ? 255 : b);
}

static int is_way(int t) { return (t >= 11 && t <= 13) || (t >= 21 && t <= 23); }   /* roads and rivers */
static int is_wall(int t) { return t == 7 || (t >= 16 && t <= 19); }

/* the line drawings (the original's at 1x, ln) turned into the modern overlay at 2x (ov, 0 = none):
   roads and rivers follow a gently wobbled copy of their shape, with darker edges and surface
   detail (cobbles, dirt specks); forts and walls become stone or earthworks with a dark outline */
static void build_lines(const uint32_t *ln, uint32_t *ov, int sx, int sy, const int (*cities)[2], int ncities)
{
    #define LN(x, y) ((x) < 0 || (y) < 0 || (x) >= 320 || (y) >= 176 ? 0u : ln[(y) * 320 + (x)])
    for (int Y = 0; Y < MODERN_H; Y++)
        for (int X = 0; X < MODERN_W; X++) {
            int wx = X + sx * 64, wy = Y + sy * 64;
            ov[Y * MODERN_W + X] = 0;
            /* the wobble: long, visible bends from one smooth noise octave. Steep changes in the shift
               squeeze or stretch the road (fbm's fine octaves swelled it into blobs), so only gentle ones */
            double dx = (noise(wx / 90.0 + 17.1, wy / 90.0 + 3.7) - 0.5) * 44;
            double dy = (noise(wx / 90.0 + 4.9, wy / 90.0 + 21.3) - 0.5) * 44;
            double near = 1e9;                                                 /* roads run straight into cities */
            for (int k = 0; k < ncities; k++) {
                double ex = X - cities[k][0], ey = Y - cities[k][1], d = sqrt(ex * ex + ey * ey);
                if (d < near) near = d;
            }
            if (near < 96) { double f = near < 24 ? 0 : (near - 24) / 72; f = f * f * (3 - 2 * f); dx *= f; dy *= f; }
            int qx = (int)floor((X + dx) / 2), qy = (int)floor((Y + dy) / 2);
            uint32_t v = LN(qx, qy);
            int t = v >> 24 ? (int)(v & 255) : 0;
            if (is_way(t)) {
                int edge = 0;                                                    /* a side of it, close by */
                for (int k = 0; k < 4 && !edge; k++) {
                    int ex = (int)floor((X + dx + (k == 0 ? 2 : k == 1 ? -2 : 0)) / 2), ey = (int)floor((Y + dy + (k == 2 ? 2 : k == 3 ? -2 : 0)) / 2);
                    uint32_t e = LN(ex, ey);
                    if (!(e >> 24) || !is_way((int)(e & 255))) edge = 1;
                }
                uint32_t c = line_colour(t);
                if (t == 11) {                                                   /* trail: dirt with specks */
                    if (lattice(wx, wy) > 0.82) c = shade(c, 0.82);
                    else if (lattice(wx + 7, wy) > 0.9) c = shade(c, 1.1);
                } else if (t <= 13) {                                            /* path and road: cobbles */
                    int row = wy >> 2, col = (wx + (row & 1) * 2) >> 2;
                    c = (wx + (row & 1) * 2) % 4 == 0 || wy % 4 == 0 ? shade(c, 0.78) : shade(c, 0.9 + 0.18 * lattice(col, row));
                } else c = shade(c, 0.94 + 0.12 * fbm(wx / 6.0 + 1.3, wy / 6.0 + 2.9));   /* water: a little life */
                ov[Y * MODERN_W + X] = 0xff000000u | (edge ? shade(c, t <= 13 ? 0.68 : 0.8) : c);
                continue;
            }
            v = LN(X / 2, Y / 2);                                                /* walls stay on the original's lines */
            if (!(v >> 24)) continue;
            t = (int)(v & 255);
            if (is_way(t)) continue;                                               /* a road's old, unbent place */
            if (!is_wall(t)) { ov[Y * MODERN_W + X] = 0xff000000u | (v & 0xffffff); continue; }   /* anything else as drawn */
            int edge = 0;
            for (int k = 0; k < 4 && !edge; k++) {
                uint32_t e = LN(X / 2 + (k == 0) - (k == 1), Y / 2 + (k == 2) - (k == 3));
                if (!(e >> 24) || !is_wall((int)(e & 255))) edge = 1;
            }
            uint32_t c;
            if (t == 16) c = shade(0x7a5a36, 0.88 + 0.2 * lattice(wx >> 1, wy >> 1));          /* entrenchment: earth */
            else {                                                                         /* stone: bricks */
                uint32_t base = t == 19 ? 0x6e6660 : 0xa89a84;
                int row = wy / 3, off = (row & 1) * 3, brick = (wx + off) / 6;
                c = wy % 3 == 0 || (wx + off) % 6 == 0 ? shade(base, 0.62) : shade(base, 0.9 + 0.18 * lattice(brick, row));
            }
            ov[Y * MODERN_W + X] = 0xff000000u | (edge ? 0x2a2420 : c);
        }
    #undef LN
}

/* the art: GAME/modern/feature_NN.pam (tools/modern_pack.py), each the original FEATURE
   picture's box at 2x, RGBA. Loaded on first use; a missing file draws nothing. */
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
    snprintf(path, sizeof path, "%s/modern/tex_grass.pam", a->p->game_dir);
    load_pam(path, &grass);
    snprintf(path, sizeof path, "%s/modern/tex_earth.pam", a->p->game_dir);
    load_pam(path, &earth);
    snprintf(path, sizeof path, "%s/modern/tex_plain.pam", a->p->game_dir);
    load_pam(path, &plain);
    snprintf(path, sizeof path, "%s/modern/tex_top.pam", a->p->game_dir);
    load_pam(path, &top);
    snprintf(path, sizeof path, "%s/modern/tex_mud.pam", a->p->game_dir);
    load_pam(path, &mudt);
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
    const img *src = &feature[n];
    /* the original picture's own size at 2x (a city's less its plate), the art shrunk to fit it,
       bottom-centred: the original's composition */
    int city = n <= 20, bw = (x1 - x0) * 2, bh = (y1 - y0) * 2 - (city ? 24 : 0);
    int X0 = (x + x0) * 2, Y0 = (y + y0) * 2 + (city && !plate_below(n) ? 24 : 0);
    if (bw < 1 || bh < 1) return;
    int ax0 = src->w, ay0 = src->h, ax1 = -1, ay1 = -1;  /* the art's visible part, without its empty margins */
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++)
            if (src->px[j * src->w + i] >> 24 >= 128) { if (i < ax0) ax0 = i; if (i > ax1) ax1 = i; if (j < ay0) ay0 = j; if (j > ay1) ay1 = j; }
    if (ax1 < 0) return;
    int aw = ax1 - ax0 + 1, ah = ay1 - ay0 + 1;
    double k = bw / (double)aw < bh / (double)ah ? bw / (double)aw : bh / (double)ah;
    int w = (int)(aw * k + 0.5), h = (int)(ah * k + 0.5);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    static uint32_t sc[256 * 256];
    if (w > 256 || h > 256) return;
    for (int j = 0; j < h; j++)                          /* area average of the opaque source pixels */
        for (int i = 0; i < w; i++) {
            int sx0 = ax0 + i * aw / w, sx1 = ax0 + (i + 1) * aw / w, sy0 = ay0 + j * ah / h, sy1 = ay0 + (j + 1) * ah / h;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            unsigned r = 0, g = 0, b = 0, on = 0, all = 0;
            for (int v = sy0; v < sy1; v++)
                for (int u = sx0; u < sx1; u++) {
                    uint32_t p = src->px[v * src->w + u];
                    all++;
                    if ((p >> 24) < 128) continue;
                    r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; on++;
                }
            sc[j * w + i] = on * 2 >= all ? 0xff000000u | (r / on) << 16 | (g / on) << 8 | (b / on) : 0;
        }
    int X = X0 + (bw - w) / 2, Y = Y0 + bh - h;
    if (halo)
        for (int j = -3; j < h + 3; j++)
            for (int i = -3; i < w + 3; i++) {
                int px = X + i, py = Y + j, near = 0;
                if (px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
                if (i >= 0 && j >= 0 && i < w && j < h && sc[j * w + i]) continue;
                for (int dj = -3; dj <= 3 && !near; dj++)
                    for (int di = -3; di <= 3; di++) {
                        int u = i + di, v = j + dj;
                        if (di * di + dj * dj <= 10 && u >= 0 && v >= 0 && u < w && v < h && sc[v * w + u]) { near = 1; break; }
                    }
                if (near) out[py * MODERN_W + px] = halo;
            }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            uint32_t v = sc[j * w + i];
            int px = X + i, py = Y + j;
            if (!v || px < 0 || py < 0 || px >= MODERN_W || py >= MODERN_H) continue;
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
    if (t == 2) return 7;                                                        /* rough */
    if (t == 3) return 8;                                                        /* hill */
    if (t == 4) return 9;                                                        /* mountain */
    return 1;
}
static uint32_t kind_colour(int k)
{
    return k == 0 ? WATER : k == 2 ? FOREST : k == 3 ? PLAIN : k == 4 ? TOP : k == 5 ? MUD : k == 6 ? SAND :
           k == 7 ? ROUGH : k == 8 ? HILL : k == 9 ? MOUNT : LAND;
}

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
    double tilt_shift;   /* soft top and bottom: how much of the soft copy at the edges, 0 = off */
    double bloom;        /* glow strength, 0 = off */
    double vignette;     /* corner darkening, 0 = off */
} fx_preset;
static const fx_preset FX_LIGHT = { 1, 0.12, 0, 1, 0.45, 0, 0.15 };    /* the default: clouds, motes, soft shafts, light tilt-shift and vignette */
static const fx_preset FX_FULL  = { 1, 0.28, 0.22, 1, 1, 0.55, 0.38 };  /* everything (saved 2026-12-21) */
static const fx_preset *const fx_presets[] = { &FX_LIGHT, &FX_FULL };   /* 0 is the default */
static const fx_preset *fx = &FX_LIGHT;

/* ---- clouds: soft white patches drifting over the map, their shadows on the ground ----
   density from noise in map coordinates, worked out at quarter size and smoothed up;
   the wind moves them with the water clock (a->anim) */
enum { CQW = MODERN_W / 4 + 2, CQH = MODERN_H / 4 + 2 };
static float mtng[CQW * CQH];                           /* how mountainous the ground is around each cloud sample, 0-1 */

static void clouds(uint32_t *out, int sx, int sy, int anim)
{
    enum { QW = CQW, QH = CQH };
    static float cd[QW * QH], sd[QW * QH];
    double drift = anim * 0.8;                           /* map pixels per tenth of a second */
    for (int j = 0; j < QH; j++)
        for (int i = 0; i < QW; i++) {
            double wx = sx * 64 + i * 4 - drift, wy = sy * 64 + j * 4 - drift * 0.35;
            double n = fbm(wx / 230.0 + 31.7, wy / 230.0 + 11.3);
            double m = fbm((wx + 46) / 230.0 + 31.7, (wy + 70) / 230.0 + 11.3);   /* the cloud that shades here */
            double lo = 0.56 - 0.2 * mtng[j * QW + i];        /* more cloud over the mountains */
            double c = (n - lo) / 0.16, h = (m - lo) / 0.16;
            cd[j * QW + i] = (float)(c < 0 ? 0 : c > 1 ? 1 : c * c * (3 - 2 * c));
            sd[j * QW + i] = (float)(h < 0 ? 0 : h > 1 ? 1 : h * h * (3 - 2 * h));
        }
    for (int y = 0; y < MODERN_H; y++)
        for (int x = 0; x < MODERN_W; x++) {
            double qx = x / 4.0, qy = y / 4.0;
            int i0 = (int)qx, j0 = (int)qy;
            double u = qx - i0, v = qy - j0;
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
    if (fx->tilt_shift > 0) { blur(img, soft, 4); blur(soft, tmp2, 4); }   /* the tilt-shift's soft copy (twice: smoother) */
    if (fx->bloom > 0) { blur(glow, glow, 6); blur(glow, glow, 6); }   /* the glow, spread (twice) */
    for (int y = 0; y < MODERN_H; y++) {
        double e = fabs(y - MODERN_H * 0.55) / (MODERN_H * 0.5);   /* tilt-shift: sharp band a little below centre */
        double t = e < 0.2 ? 0 : e > 0.8 ? 1 : (e - 0.2) / 0.6;   /* a narrower sharp band, full blur sooner */
        t = t * t * (3 - 2 * t) * fx->tilt_shift;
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
    static unsigned char wm[MODERN_W * MODERN_H], grid[MODERN_W * MODERN_H], fogm[MODERN_W * MODERN_H], topm[MODERN_W * MODERN_H];
    static unsigned char mtm[MODERN_W * MODERN_H];       /* mountain and summit ground, for the clouds */   /* water (1) / land (2); cell edges */
    static short dist[MODERN_W * MODERN_H];
    static uint32_t cache[MODERN_W * MODERN_H];          /* the ground with the still sea, kept for water ticks */
    static float phase[MODERN_W * MODERN_H], falpha[MODERN_W * MODERN_H];
    static uint32_t lnov[MODERN_W * MODERN_H];           /* roads, rivers and walls at 2x, made with the ground */   /* ripple phase; fog over explored ground */
    static int csx, csy, cached, cworld;
    if (!a->anim_tick || !cached || sx != csx || sy != csy || cworld != (s != NULL)) {   /* a full redraw; a tick only moves the water */
    memset(wm, 0, sizeof wm);
    memset(grid, 0, sizeof grid);
    memset(fogm, 0, sizeof fogm);
    memset(topm, 0, sizeof topm);
    memset(mtm, 0, sizeof mtm);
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
                    int fogged = !h.explored;
                    if (h.explored) {          /* crinkly edges: water, land and forest grass decided at a wobbled point */
                        int k = kind(m, x, y), nx, ny;
                        double dx = (fbm(wx / 22.0, wy / 22.0) - 0.47) * 40, dy = (fbm(wx / 22.0 + 7.1, wy / 22.0 + 3.3) - 0.47) * 40;
                        cell_at(wx + (int)dx, wy + (int)dy, &nx, &ny);
                        int k2 = kind(m, nx, ny);
                        if (k2 >= 0 && k2 != k) cc = kind_colour(k2);
                    }
                    uint32_t v = fogged ? fog_at(wx, wy, 0) : cc == WATER ? cc : textured(cc, wx, wy);
                    out[Y * MODERN_W + X] = i == 0 || j == 0 ? darker(v) : v;   /* each cell's left and top edge: */
                    if (!fogged) wm[Y * MODERN_W + X] = cc == WATER ? 1 : 2;     /* with its neighbours', an outline */
                    grid[Y * MODERN_W + X] = i == 0 || j == 0;
                    topm[Y * MODERN_W + X] = !fogged && cc == TOP;
                    mtm[Y * MODERN_W + X] = !fogged && (cc == TOP || cc == MOUNT);
                    fogm[Y * MODERN_W + X] = (unsigned char)fogged;
                }
        }
    /* mountain tops: icy spikes reaching out from their edge into the ground around them.
       Distance from the ice, then thin pointed tongues where a ridged noise crests. */
    {
        int any = 0;
        for (int i = 0; i < MODERN_W * MODERN_H && !any; i++) any = topm[i];
        if (any) {
            for (int i = 0; i < MODERN_W * MODERN_H; i++) dist[i] = topm[i] ? 0 : 999;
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
                    if (topm[i] || fogm[i] || wm[i] == 1 || dist[i] >= 80) continue;
                    int wx = X + sx * 64, wy = Y + sy * 64;
                    double r = 1 - fabs(2 * fbm(wx / 11.0 + 3.3, wy / 11.0 + 7.7) - 1);   /* ridged: thin crests */
                    double reach = pow(r, 5) * 38;                                       /* sharp, up to ~38 px */
                    if (dist[i] / 2.0 < reach) { uint32_t v = textured(TOP, wx, wy); out[i] = grid[i] ? darker(v) : v; }
                }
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
    {   /* how mountainous it is around each cloud sample: the share of mountain ground within ~40 px */
        static int sat[(MODERN_W + 1) * (MODERN_H + 1)];
        for (int y = 0; y <= MODERN_H; y++)
            for (int x = 0; x <= MODERN_W; x++)
                sat[y * (MODERN_W + 1) + x] = x == 0 || y == 0 ? 0 : mtm[(y - 1) * MODERN_W + x - 1] + sat[(y - 1) * (MODERN_W + 1) + x]
                                              + sat[y * (MODERN_W + 1) + x - 1] - sat[(y - 1) * (MODERN_W + 1) + x - 1];
        for (int j = 0; j < CQH; j++)
            for (int i = 0; i < CQW; i++) {
                int x0 = i * 4 - 40, y0 = j * 4 - 40, x1 = i * 4 + 40, y1 = j * 4 + 40;
                x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > MODERN_W ? MODERN_W : x1; y1 = y1 > MODERN_H ? MODERN_H : y1;
                int area = (x1 - x0) * (y1 - y0);
                int n = sat[y1 * (MODERN_W + 1) + x1] - sat[y0 * (MODERN_W + 1) + x1] - sat[y1 * (MODERN_W + 1) + x0] + sat[y0 * (MODERN_W + 1) + x0];
                mtng[j * CQW + i] = area > 0 ? (float)n / (float)area : 0;
            }
    }
    {
        static uint32_t ln[320 * 176];                   /* the original's line drawings, at 1x */
        soa_canvas lc = { ln, 320, 176 };
        if (s) soa_render_world_lines(s, &lc, sx, sy, 1);   /* mud and sand: drawn later, ours */
        else soa_render_cells_lines(m->cells, m->w, m->h, m->layers, &lc, sx, sy, 1);
        int cities[64][2], nc = 0;                       /* the cities in view: where their roads must arrive */
        if (s)
            for (int x = sx; x <= sx + 9 && x < m->w; x++)
                for (int y = sy; y <= sy + 5 && y < m->h; y++) {
                    soa_world_pic list[48];
                    int n = soa_world_hex_pictures(s, x, y, list, 48);
                    for (int k = 0; k < n && nc < 64; k++)
                        if (list[k].pic >= 1 && list[k].pic <= 20) {
                            cities[nc][0] = ((x - sx) * 32 + 16) * 2;
                            cities[nc][1] = ((y - sy) * 32 - (x & 1) * 16 + 16) * 2; nc++;
                        }
                }
        build_lines(ln, lnov, sx, sy, (const int (*)[2])cities, nc);
    }
    /* the fog's soft edge: distance (in pixels) to the nearest fog, then a cloud-like falloff
       over about 30 px, puffed out by noise; never over the fog cells themselves */
    for (int i = 0; i < MODERN_W * MODERN_H; i++) dist[i] = fogm[i] ? 0 : 999;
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
            falpha[i] = 0;
            if (fogm[i] || dist[i] >= 90) continue;
            double d = dist[i] / 2.0, puff = fbm((X + sx * 64) / 26.0 + 3.1, (Y + sy * 64) / 26.0 + 8.7);
            double t = 1 - d / (18 + 26 * puff);         /* puffier where the noise is high */
            if (t <= 0) continue;
            falpha[i] = (float)(t * t * (3 - 2 * t) * 0.95);
        }
    csx = sx; csy = sy; cached = 1; cworld = s != NULL;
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
    {   /* the fog swirls: worked out at quarter size each frame, smoothed up, on the fog's pixels */
        enum { QW = MODERN_W / 4 + 2, QH = MODERN_H / 4 + 2 };
        static uint32_t q[QW * QH];
        int any = 0;
        for (int i = 0; i < MODERN_W * MODERN_H && !any; i++) any = fogm[i] || falpha[i] > 0;
        if (any) {
            double t = a->anim * 0.1;
            for (int j = 0; j < QH; j++)
                for (int i = 0; i < QW; i++) q[j * QW + i] = fog_at(sx * 64 + i * 4, sy * 64 + j * 4, t) & 255;
            for (int Y = 0; Y < MODERN_H; Y++)
                for (int X = 0; X < MODERN_W; X++) {
                    int k = Y * MODERN_W + X;
                    if (!fogm[k] && falpha[k] <= 0) continue;
                    int i0 = X / 4, j0 = Y / 4;
                    double u = (X % 4) / 4.0, v = (Y % 4) / 4.0;
                    double b = q[j0 * QW + i0] * (1 - u) * (1 - v) + q[j0 * QW + i0 + 1] * u * (1 - v) +
                               q[(j0 + 1) * QW + i0] * (1 - u) * v + q[(j0 + 1) * QW + i0 + 1] * u * v;   /* blue */
                    int g = (int)b - 8;
                    uint32_t c = (uint32_t)g << 16 | (uint32_t)g << 8 | (uint32_t)b;
                    if (fogm[k]) { out[k] = c; continue; }   /* no cell outlines in the fog: it's a cloud */
                    uint32_t o = out[k];                 /* the soft edge: fog drifting over the ground */
                    double al = falpha[k];
                    int R = (int)((o >> 16 & 255) * (1 - al) + (c >> 16 & 255) * al);
                    int G = (int)((o >> 8 & 255) * (1 - al) + (c >> 8 & 255) * al);
                    int B = (int)((o & 255) * (1 - al) + (c & 255) * al);
                    out[k] = (uint32_t)R << 16 | (uint32_t)G << 8 | (uint32_t)B;
                }
        }
    }
    for (int i = 0; i < MODERN_W * MODERN_H; i++) if (lnov[i]) out[i] = lnov[i] & 0xffffff;   /* roads, rivers, walls */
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
    {   /* snow over the mountain tops: flakes drifting down, drawn only where they're over the ice */
        double t = a->anim * 0.1;
        for (int k = 0; k < 1200; k++) {
            double x0 = lattice(k, 11) * MODERN_W, y0 = lattice(k, 12) * MODERN_H;
            double x = fmod(x0 + 6 * sin(t * 0.8 + k) + t * 4, MODERN_W), y = fmod(y0 + t * (10 + lattice(k, 13) * 10), MODERN_H);
            if (x < 0) x += MODERN_W;
            int X = (int)x, Y = (int)y;
            if (X < 1 || Y < 1 || X >= MODERN_W - 1 || Y >= MODERN_H - 1) continue;
            int near = 0;                                    /* over the ice, or right at its edge */
            for (int dy = -6; dy <= 6 && !near; dy += 3)
                for (int dx = -6; dx <= 6; dx += 3) if (topm[(Y + dy) * MODERN_W + X + dx]) { near = 1; break; }
            if (!near) continue;
            double tw = 0.7 + 0.3 * sin(t * 2 + k);
            int big = lattice(k, 14) > 0.4;
            for (int dy = 0; dy <= big; dy++)
                for (int dx = 0; dx <= big; dx++) out[(Y + dy) * MODERN_W + X + dx] = add_rgb(out[(Y + dy) * MODERN_W + X + dx], 255, 255, 255, 0.85 * tw);
        }
    }
    if (fx->clouds) clouds(out, sx, sy, a->anim);        /* drifting clouds and their shadows */
    atmosphere(out, a->anim);                            /* light shafts, haze, motes (as the preset says) */
    if (fx->tilt_shift > 0 || fx->bloom > 0 || fx->vignette > 0) post(out);   /* tilt-shift, bloom, vignette */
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

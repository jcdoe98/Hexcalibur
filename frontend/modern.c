/*
 * The modern map: the classic view (the original's map window, 10 x 6 cells) with new art.
 * Layout, roads, rivers, fog and where each picture goes all come from the original's
 * drawing code (src/render.c, soa_world_hex_pictures); only the art changes:
 *   - ground: tiling 64 x 64 textures by ground type, in place of the EGA fills
 *   - roads, trails, rivers, walls: the original's shapes, filled from textures
 *   - pictures: a modern sprite where the pack has one (feature_NN.pam), the original
 *     otherwise; cities get their name drawn on a plate in the holder's colour
 * The pack is the "modern" folder in the game folder, made from your own game's art by
 * tools/modern_pack.py. Without it the view isn't offered.
 */
#include "fe_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t *px; int w, h; } img;
enum { T_GRASS, T_WATER, T_HIGHLAND, T_ROAD, T_TRAIL, T_SAND, T_COUNT };
static const char *const tex_name[T_COUNT] = { "grass", "water", "highland", "road", "trail", "sand" };

struct fe_modern {
    img feature[45];
    img unit[29];                                     /* UNIT.BIN pictures by class (the high byte); rulers 11-15 so far */
    img tex[T_COUNT];
};

/* PAM (P7) with RGB_ALPHA, as tools/modern_pack.py writes it */
static int load_pam(const char *path, img *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[128];
    int w = 0, h = 0, depth = 0, ok = 0;
    if (!fgets(line, sizeof line, f) || strncmp(line, "P7", 2) != 0) { fclose(f); return 0; }
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "WIDTH ", 6)) w = atoi(line + 6);
        else if (!strncmp(line, "HEIGHT ", 7)) h = atoi(line + 7);
        else if (!strncmp(line, "DEPTH ", 6)) depth = atoi(line + 6);
        else if (!strncmp(line, "ENDHDR", 6)) { ok = 1; break; }
    }
    if (!ok || w <= 0 || h <= 0 || w > 1024 || h > 1024 || depth != 4) { fclose(f); return 0; }
    unsigned char *raw = malloc((size_t)w * (size_t)h * 4);
    uint32_t *px = malloc((size_t)w * (size_t)h * sizeof *px);
    if (!raw || !px || fread(raw, 4, (size_t)w * (size_t)h, f) != (size_t)w * (size_t)h) {
        free(raw); free(px); fclose(f); return 0;
    }
    fclose(f);
    for (int i = 0; i < w * h; i++)
        px[i] = (uint32_t)raw[i * 4 + 3] << 24 | (uint32_t)raw[i * 4] << 16 | (uint32_t)raw[i * 4 + 1] << 8 | raw[i * 4 + 2];
    free(raw);
    out->px = px; out->w = w; out->h = h;
    return 1;
}

fe_modern *fe_modern_load(const char *game_dir)
{
    fe_modern *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    char path[1200];
    int need = 0;
    for (int t = 0; t < T_COUNT; t++) {
        snprintf(path, sizeof path, "%s/modern/tex_%s.pam", game_dir, tex_name[t]);
        if (load_pam(path, &m->tex[t])) need++;
    }
    for (int n = 1; n < 45; n++) {
        snprintf(path, sizeof path, "%s/modern/feature_%02d.pam", game_dir, n);
        load_pam(path, &m->feature[n]);
    }
    for (int n = 1; n < 29; n++) {
        snprintf(path, sizeof path, "%s/modern/unit_%02d.pam", game_dir, n);
        load_pam(path, &m->unit[n]);
    }
    if (!m->tex[T_GRASS].px) { fe_modern_free(m); return NULL; }   /* no pack */
    (void)need;
    return m;
}

void fe_modern_free(fe_modern *m)
{
    if (!m) return;
    for (int n = 0; n < 45; n++) free(m->feature[n].px);
    for (int n = 0; n < 29; n++) free(m->unit[n].px);
    for (int t = 0; t < T_COUNT; t++) free(m->tex[t].px);
    free(m);
}

/* ---- drawing into the 640 x 352 window ---- */
#define WATER 0x2a62b8                              /* until there's a water shader */
#define MW 640
#define MH 352

static uint32_t tex_at(const fe_modern *m, int t, int x, int y)
{
    const img *i = m->tex[t].px ? &m->tex[t] : &m->tex[T_GRASS];
    return i->px[((unsigned)y % (unsigned)i->h) * (unsigned)i->w + (unsigned)x % (unsigned)i->w] & 0xffffff;
}

static uint32_t shade(uint32_t c, int pct)
{
    uint32_t r = (c >> 16 & 255) * (uint32_t)pct / 100, g = (c >> 8 & 255) * (uint32_t)pct / 100, b = (c & 255) * (uint32_t)pct / 100;
    return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

static void put(uint32_t *out, int x, int y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < MW && y < MH) out[y * MW + x] = c;
}

static void blend(uint32_t *out, int x, int y, uint32_t argb)
{
    if (x < 0 || y < 0 || x >= MW || y >= MH || (argb >> 24) < 128) return;
    out[y * MW + x] = argb & 0xffffff;
}

/* the ground of every explored cell (1x cell origin ox, oy), fog for the rest */
static void ground(const fe_modern *m, uint32_t *out, int t, int explored, int ox, int oy, int wx, int wy)
{
    for (int j = 0; j < 64; j++)
        for (int i = 0; i < 64; i++) {
            int x = ox * 2 + i, y = oy * 2 + j;
            if (x < 0 || y < 0 || x >= MW || y >= MH) continue;
            uint32_t c;
            if (!explored) {
                unsigned hsh = (unsigned)(x + wx) * 73856093u ^ (unsigned)(y + wy) * 19349663u;
                c = 0x1c1e26 + ((hsh >> 7 & 3) * 0x020202);
            } else {
                if (t == 0) c = WATER;                  /* flat for now; no grid: nothing happens on water */
                else {
                    /* each cell its own 64 x 64 window of the texture, picked by its place on the map */
                    const img *tx = &m->tex[t >= 4 && m->tex[T_HIGHLAND].px ? T_HIGHLAND : T_GRASS];
                    unsigned hsh = (unsigned)(ox * 2 + wx) * 2654435761u ^ (unsigned)(oy * 2 + wy + 4096) * 40503u;
                    int span_x = tx->w > 64 ? tx->w - 63 : 1, span_y = tx->h > 64 ? tx->h - 63 : 1;
                    int u0 = (int)(hsh % (unsigned)span_x), v0 = (int)((hsh >> 16) % (unsigned)span_y);
                    c = tx->px[(v0 + j) % tx->h * tx->w + (u0 + i) % tx->w] & 0xffffff;
                    if (i == 0 || j == 0) c = shade(c, 55);              /* the grid */
                }
            }
            out[y * MW + x] = c;
        }
}

/* roads, rivers, walls and spots: the original's shapes, filled from the textures */
static void overlay(const fe_modern *m, uint32_t *out, const uint32_t *ov, int wx, int wy)
{
    for (int y = 0; y < 176; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t v = ov[y * 320 + x];
            if (!(v >> 24)) continue;
            int lt = (int)(v >> 8 & 255), bit = (int)(v & 1);
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    int X = x * 2 + i, Y = y * 2 + j;
                    uint32_t c;
                    switch (lt) {
                    case 11: case 12: {                                                        /* trail, path: tan dirt */
                        uint32_t d = tex_at(m, T_TRAIL, X + wx, Y + wy);
                        int l = (int)((d >> 16 & 255) + (d >> 8 & 255) + (d & 255)) / 3;
                        c = shade(0xc8a878, 70 + l * 40 / 255);
                        break;
                    }
                    case 13: c = tex_at(m, T_ROAD, X + wx, Y + wy); break;                    /* road */
                    case 20: case 21: case 22: case 23: c = WATER; break;
                    case 3: c = shade(tex_at(m, T_TRAIL, X + wx, Y + wy), 70); break;         /* mud */
                    case 4: c = tex_at(m, T_SAND, X + wx, Y + wy); break;                     /* sand */
                    case 5: c = 0xe8f0ff; break;                                              /* ice */
                    default: c = shade(tex_at(m, T_ROAD, X + wx, Y + wy), bit ? 110 : 80); break;   /* walls */
                    }
                    put(out, X, Y, c);
                }
        }
}

/* an original picture at twice the size; bank pieces (33-44) take the ground's textures */
static void original_2x(const app *a, const fe_modern *m, uint32_t *out, int n, int ca, int x, int y, int wx, int wy)
{
    int x0, y0, x1, y1;
    if (!soa_pics_bounds(a->pics, SOA_PIC_FEATURE, n, 0, &x0, &y0, &x1, &y1)) return;
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || w > 200 || h > 200) return;
    static uint32_t tmp[200 * 200];
    memset(tmp, 0, sizeof tmp);
    soa_canvas c = { tmp, w, h };
    if (ca >= 0) soa_pics_draw_colours(a->pics, SOA_PIC_FEATURE, n, ca, 0, &c, -x0, -y0);
    else soa_pics_draw(a->pics, SOA_PIC_FEATURE, n, 0, &c, -x0, -y0);
    int bank = n >= 33 && n <= 44;
    if (bank)                                          /* close the dither: a hole between land is land */
        for (int pass = 0; pass < 2; pass++)
            for (int j = 1; j < h - 1; j++)
                for (int i = 1; i < w - 1; i++) {
                    if (tmp[j * w + i] >> 24) continue;
                    int lr = (tmp[j * w + i - 1] >> 24) && (tmp[j * w + i + 1] >> 24);
                    int ud = (tmp[(j - 1) * w + i] >> 24) && (tmp[(j + 1) * w + i] >> 24);
                    if (lr || ud) tmp[j * w + i] = 0xff000001u;
                }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            uint32_t v = tmp[j * w + i];
            if (!(v >> 24)) continue;
            for (int dj = 0; dj < 2; dj++)
                for (int di = 0; di < 2; di++) {
                    int X = (x + x0 + i) * 2 + di, Y = (y + y0 + j) * 2 + dj;
                    uint32_t col = v & 0xffffff;
                    if (bank) {
                        int edge = i == 0 || j == 0 || i == w - 1 || j == h - 1 ? 0
                                 : !(tmp[j * w + i - 1] >> 24) || !(tmp[j * w + i + 1] >> 24) || !(tmp[(j - 1) * w + i] >> 24) || !(tmp[(j + 1) * w + i] >> 24);
                        col = edge ? 0xd8c890 : tex_at(m, T_GRASS, X + wx, Y + wy);
                    }
                    put(out, X, Y, col);
                }
        }
}

/* FEATURE.BIN's city plates: 12 rows (24 at 2x), under these four cities, over the rest */
static int plate_below(int n) { return n == 1 || n == 2 || n == 5 || n == 20; }

static void sprite(const app *a, const fe_modern *m, uint32_t *out, int n, int x, int y)
{
    int x0, y0, x1, y1;
    if (!soa_pics_bounds(a->pics, SOA_PIC_FEATURE, n, 0, &x0, &y0, &x1, &y1)) return;
    const img *s = &m->feature[n];
    int X = (x + x0) * 2, Y = (y + y0) * 2 + (n <= 20 && !plate_below(n) ? 24 : 0);
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) blend(out, X + i, Y + j, s->px[j * s->w + i]);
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
                for (int di = 0; di < 2; di++) put(out, (x + x0 + i) * 2 + di, (y + y0 + j) * 2 + dj, v & 0xffffff);
        }
}

void fe_modern_render(app *a, const fe_modern *m, uint32_t *out, int sx, int sy)
{
    const soa_state *s = a->s;
    int wx = sx * 64, wy = sy * 64;                   /* textures stay put as the window scrolls */
    for (int i = 0; i < MW * MH; i++) out[i] = 0x1c1e26;
    for (int x = sx; x <= sx + 9 && x < SOA_MAP_W; x++)
        for (int y = sy; y <= sy + 5 && y < SOA_MAP_H; y++) {
            soa_hex_info h;
            soa_world_hex(s, x, y, &h);
            ground(m, out, s->map[0][y][x] >> 8 & 255, h.explored, (x - sx) * 32, (y - sy) * 32 - (x & 1) * 16, wx, wy);
        }
    static uint32_t ov[320 * 176];
    soa_canvas c = { ov, 320, 176 };
    soa_render_world_overlay(s, &c, sx, sy);
    overlay(m, out, ov, wx, wy);
    for (int x = sx; x <= sx + 9 && x < SOA_MAP_W; x++)
        for (int y = sy; y <= sy + 5 && y < SOA_MAP_H; y++) {
            soa_world_pic list[48];
            int n = soa_world_hex_pictures(s, x, y, list, 48);
            int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
            for (int k = 0; k < n; k++) {
                int p = list[k].pic, px = ox + list[k].x, py = oy + list[k].y;
                if (p == 30 && m->feature[29].px) continue;          /* the modern tree has its trunk */
                int city = p >= 1 && p <= 20 ? p - 1 : -1;
                int st = city >= 0 ? s->v10[ROW_STATUS][city] : 0;
                if (m->feature[p].px) {
                    sprite(a, m, out, p, px, py);
                    if (city >= 0) city_plate(a, out, p, px, py, st);
                } else {
                    int ca = city >= 0 ? (st >= 300 ? 4 : st >= 200 ? 2 : st >= 100 ? 9 : 3) : -1;
                    original_2x(a, m, out, p, ca, px, py, wx, wy);
                }
            }
        }
}

/* an army's leader on the map: the modern figure for its picture's class, bottom-centred in
   the cell as the original is; 0 if the pack has none */
int fe_modern_unit(app *a, const fe_modern *m, int word, int cell_x, int cell_y, int cell)
{
    int n = word >> 8 & 255;
    if (n <= 0 || n >= 29 || !m->unit[n].px) return 0;
    const img *s = &m->unit[n];
    int X = cell_x + (cell - s->w) / 2, Y = cell_y + cell - 4 - s->h;
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) {
            int x = X + i, y = Y + j;
            uint32_t v = s->px[j * s->w + i];
            if ((v >> 24) < 128 || x < 0 || x >= FE_W || y < TOP_H || y >= BAR_Y) continue;
            a->fb[y * FE_W + x] = v & 0xffffff;
        }
    return 1;
}

/* the battle map in the same way: cells as map[layer][h][w], all seen, no cities */
void fe_modern_render_cells(app *a, const fe_modern *m, uint32_t *out, const int *map, int w, int h, int layers, int sx, int sy)
{
    int wx = sx * 64, wy = sy * 64;
    for (int i = 0; i < MW * MH; i++) out[i] = 0x1c1e26;
    for (int x = sx; x <= sx + 9 && x < w; x++)
        for (int y = sy; y <= sy + 5 && y < h; y++)
            ground(m, out, map[y * w + x] >> 8 & 255, 1, (x - sx) * 32, (y - sy) * 32 - (x & 1) * 16, wx, wy);
    static uint32_t ov[320 * 176];
    soa_canvas c = { ov, 320, 176 };
    soa_render_cells_overlay(map, w, h, layers, &c, sx, sy);
    overlay(m, out, ov, wx, wy);
    for (int x = sx; x <= sx + 9 && x < w; x++)
        for (int y = sy; y <= sy + 5 && y < h; y++) {
            int ox = (x - sx) * 32, oy = (y - sy) * 32 - (x & 1) * 16;
            for (int l = 0; l <= layers; l++) {
                int lay = l == 0 ? 0 : layers + 1 - l;           /* ground first, then the top layer down */
                soa_world_pic list[32];
                int n = soa_cell_pictures(lay, map[(lay * h + y) * w + x], list, 32);
                for (int k = 0; k < n; k++) {
                    int p = list[k].pic, px = ox + list[k].x, py = oy + list[k].y;
                    if (p == 30 && m->feature[29].px) continue;
                    if (m->feature[p].px) sprite(a, m, out, p, px, py);
                    else original_2x(a, m, out, p, -1, px, py, wx, wy);
                }
            }
        }
}

/* teal (the colour the figures are drawn in) turned to a side's colour, keeping the shading:
   the original's schemes, 0 red, 1 green, 2 magenta, 3 cyan (yours, unchanged) */
static uint32_t side_tint(uint32_t c, int side)
{
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (side == 3 || mx - mn < 40 || r >= g || r >= b) return c;   /* not teal */
    int v = mx, lo = mn;
    switch (side & 3) {
    case 0: return (uint32_t)v << 16 | (uint32_t)lo << 8 | (uint32_t)lo;          /* red */
    case 1: return (uint32_t)lo << 16 | (uint32_t)v << 8 | (uint32_t)lo;          /* green */
    default: return (uint32_t)v << 16 | (uint32_t)lo << 8 | (uint32_t)v;          /* magenta */
    }
}

/* a battle stack's top unit, standing centred in its cell; 0 if the pack has none */
int fe_modern_unit_at(app *a, const fe_modern *m, int word, int side, int cell_x, int cell_y, int cell)
{
    int n = word >> 8 & 255;
    if (n <= 0 || n >= 29 || !m->unit[n].px) return 0;
    const img *s = &m->unit[n];
    int x = cell_x + (cell - s->w) / 2, y = cell_y + cell - 6 - s->h;
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) {
            int X = x + i, Y = y + j;
            uint32_t v = s->px[j * s->w + i];
            if ((v >> 24) < 128 || X < 0 || X >= FE_W || Y < TOP_H || Y >= BAR_Y) continue;
            a->fb[Y * FE_W + X] = side_tint(v & 0xffffff, side);
        }
    return 1;
}

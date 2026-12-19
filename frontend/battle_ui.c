/*
 * The battle screen: you play side 3 with the same seven buttons as the rest of the game.
 *
 * Browse with the cursor. OK on your units picks them (all of a stack, or one) and opens
 * their orders: Move, Force March, Attack, Fire, Cast, Entrench, Supply, Place (turn 1).
 * Move, Fire, Attack, Cast and Place then ask for a hex with the cursor (OK to confirm,
 * Back to cancel). MENU (or OK on a hex without your units) opens the battle menu:
 * End Turn, Next Unit, Auto Move, Status, Log, Quit.
 */
#include "fe_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define set_status_battle(a, msg) fe_set_status((a), "%s", (msg))

#define BM 24
#define LOG_MAX 400
#define MAXSEL 64

#define C_YOU   0x3060ffu
#define C_ALLY  0x40b0c0u
#define C_FOE0  0xd03030u
#define C_FOE2  0xe08020u

enum { M_BROWSE, M_MOVE, M_FORCE, M_FIRE, M_ATTACK, M_CAST, M_PLACE };

typedef struct bui {
    app *a;
    soa_state *s;
    const soa_data *d;
    soa_battle *b;
    soa_io io;
    int cx, cy, scroll;
    fe_window win;               /* the classic view's scroll position (MVCURS/POSWINDOW) */
    int classic;                 /* the original's map window, twice the size */
    int mode, sel[MAXSEL], nsel, spell;
    int dirs[BM * BM], ndirs, path[BM * BM], pathn, budget;
    char log[LOG_MAX][MSG_W + 1];
    int nlog;
} bui;

static bui g_bui;

/* ---- text from the battle: kept in a log and shown after each order or turn ---- */
static void b_text(void *u, const char *line)
{
    bui *bu = u;
    fe_queue_line(bu->a, line);
    if (bu->nlog >= LOG_MAX) {
        memmove(bu->log[0], bu->log[LOG_MAX / 4], sizeof bu->log[0] * (size_t)(LOG_MAX - LOG_MAX / 4));
        bu->nlog -= LOG_MAX / 4;
    }
    snprintf(bu->log[bu->nlog++], MSG_W + 1, "%s", line);
}

static int b_menu(void *u, int count, const char *const *labels)
{
    bui *bu = u;
    int n = bu->a->nmsg;
    bu->a->nmsg = 0;
    int k = fe_choose(bu->a, "", bu->a->msg, n, labels, count, 0);
    return k < 0 ? 0 : k;
}

static int is_ally(int a, int b) { return (a & 1) == (b & 1); }

/* ---- geometry (same layout as the world map) ---- */
#define CK 2
#define CELL (32 * CK)
static void classic_scroll(const bui *bu, int *sx, int *sy) { *sx = bu->win.sx; *sy = bu->win.sy; }

static void origin(const bui *bu, int x, int y, int *ox, int *oy)
{
    if (bu->classic) {   /* HEXWINDOW's cells: 32 x 32, odd columns half a cell higher */
        int sx, sy;
        classic_scroll(bu, &sx, &sy);
        *ox = (x - sx) * CELL;
        *oy = TOP_H + (y - sy) * CELL - (x & 1) * CELL / 2;
        return;
    }
    *ox = MAP_X + x * HEX_DX;
    *oy = MAP_Y + y * HEX_H + ((x & 1) ? 0 : HEX_H / 2) - bu->scroll;
}

static void center(const bui *bu, int x, int y, int *px, int *py)
{
    origin(bu, x, y, px, py);
    *px += bu->classic ? CELL / 2 : HEX_W / 2;
    *py += bu->classic ? CELL / 2 : HEX_H / 2;
}

static void corner(const bui *bu, int x, int y, int k, int *px, int *py)
{
    /* 0 top-left, 1 top-right, 2 right, 3 bottom-right, 4 bottom-left, 5 left */
    static const int cx[6] = { 5, 14, 19, 14, 5, 0 }, cy[6] = { 0, 0, 8, 15, 15, 8 };
    int ox, oy;
    origin(bu, x, y, &ox, &oy);
    *px = ox + cx[k];
    *py = oy + cy[k];
}

static int dir_to(int x, int y, int nx, int ny)
{
    for (int d = 1; d <= 6; d++) {
        int ax, ay;
        if (soa_hex_neighbour(x, y, d, &ax, &ay) && ax == nx && ay == ny) return d;
    }
    return 0;
}

static int visible(const bui *bu, int x, int y)
{
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    if (in.visibility >= BM) return 1;
    for (int i = 0; i < in.units; i++) {
        soa_bunit_info u;
        if (soa_battle_unit(bu->b, i, &u) || !u.alive || !is_ally(u.side, 3)) continue;
        if (u.x >= 0 && soa_hex_distance(u.x, u.y, x, y) <= in.visibility) return 1;
    }
    return 0;
}

/* units on a hex the player can see; mine_only keeps side 3 */
static int units_here(const bui *bu, int x, int y, int *out, int max, int mine_only)
{
    int ids[128], n = soa_battle_units_at(bu->b, x, y, ids, 128), m = 0;
    for (int i = 0; i < n && m < max; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, ids[i], &u);
        if (mine_only && u.side != 3) continue;
        if (!is_ally(u.side, 3) && soa_battle_hex_hidden(bu->b, x, y)) continue;   /* unspotted */
        out[m++] = ids[i];
    }
    return m;
}

static int enemies_at(const bui *bu, int x, int y)
{
    int ids[64], n = units_here(bu, x, y, ids, 64, 0), e = 0;
    for (int i = 0; i < n; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, ids[i], &u);
        if (!is_ally(u.side, 3)) e++;
    }
    return e;
}

static uint32_t side_colour(int side)
{
    return side == 3 ? C_YOU : side == 1 ? C_ALLY : side == 0 ? C_FOE0 : C_FOE2;
}

/* ---- drawing ---- */
static uint32_t base_col(int t)
{
    static const uint32_t c[6] = { 0x2850a0, 0x78a850, 0x90a058, 0x9c7c48, 0x8c8478, 0xd8d8e0 };
    return t >= 0 && t < 6 ? c[t] : 0x606060;
}

static void draw_hex(bui *bu, int x, int y)
{
    gfx *g = &bu->a->g;
    int ox, oy;
    origin(bu, x, y, &ox, &oy);
    int base = soa_battle_cell(bu->b, 0, x, y) >> 8;
    uint32_t c = base_col(base);
    int el = soa_battle_elevation(bu->b, x, y);
    if (el > 0 && base != 0) {   /* higher ground a touch lighter */
        int k = el > 4 ? 4 : el;
        uint32_t r = (c >> 16) & 255, gg = (c >> 8) & 255, bb = c & 255;
        r += (255 - r) * (uint32_t)k / 28; gg += (255 - gg) * (uint32_t)k / 28; bb += (255 - bb) * (uint32_t)k / 28;
        c = r << 16 | gg << 8 | bb;
    }
    gfx_hex(g, ox, oy, c);
    gfx_hex_outline(g, ox, oy, ((c >> 1) & 0x7f7f7f) + 0x202020);
    for (int l = 1; l < 4; l++) {
        int f = soa_battle_cell(bu->b, l, x, y) >> 8;
        uint32_t fc = 0;
        if (f == 1) fc = 0x4c8030;
        else if (f == 2) fc = 0x205a20;
        else if (f == 3) fc = 0x604830;
        else if (f == 4) fc = 0xd8c880;
        else if (f == 5) fc = 0xe8f0ff;
        if (fc)
            for (int j = 3; j < HEX_H - 3; j += 3)
                for (int i = 4 + (j % 2) * 2; i < HEX_W - 4; i += 4) {
                    gfx_pset(g, ox + i, oy + j, fc);
                    if (f == 2) { gfx_pset(g, ox + i + 1, oy + j, fc); gfx_pset(g, ox + i, oy + j - 1, fc); }
                }
        if (f >= 6 && f <= 9) {
            gfx_fill(g, ox + 5, oy + 4, 10, 8, f >= 7 ? 0x707070 : 0xb09070);
            gfx_box(g, ox + 5, oy + 4, 10, 8, 0x303030);
        }
    }
}

static void draw_lines(bui *bu, int x, int y)
{
    gfx *g = &bu->a->g;
    int cx, cy;
    center(bu, x, y, &cx, &cy);
    for (int l = 1; l < 4; l++) {
        int v = soa_battle_cell(bu->b, l, x, y), f = v >> 8;
        int sa = v & 15, sb = (v >> 4) & 15;
        int sides[2] = { sa, sb };
        for (int k = 0; k < 2; k++) {
            int d = sides[k];
            if (d < 1 || d > 6) continue;
            if (f >= 16 && f <= 19) {           /* wall along that hexside */
                int x0, y0, x1, y1;
                corner(bu, x, y, (d + 5) % 6, &x0, &y0);
                corner(bu, x, y, d % 6, &x1, &y1);
                gfx_thick_line(g, x0, y0, x1, y1, f == 19 ? 0x202020 : 0x505050);
                continue;
            }
            int road = f >= 11 && f <= 13, river = f >= 20 && f <= 23;
            if (!road && !river) continue;
            int nx, ny, px, py;
            soa_hex_neighbour(x, y, d, &nx, &ny);
            center(bu, nx, ny, &px, &py);
            px = (cx + px) / 2; py = (cy + py) / 2;
            uint32_t col = road ? 0xc8a870 : 0x4080f0;
            if (river && f >= 22) gfx_thick_line(g, cx, cy, px, py, col);
            else gfx_line(g, cx, cy, px, py, col);
        }
    }
}

static int selected(const bui *bu, int id)
{
    for (int i = 0; i < bu->nsel; i++) if (bu->sel[i] == id) return 1;
    return 0;
}

static void draw_units(bui *bu, int x, int y)
{
    gfx *g = &bu->a->g;
    int ids[64], n = units_here(bu, x, y, ids, 64, 0);
    if (!n) return;
    soa_bunit_info u;
    soa_battle_unit(bu->b, ids[0], &u);
    int ox, oy;
    origin(bu, x, y, &ox, &oy);
    int hits = 0, max = 0, moves = 0, hero = 0, sel = 0;
    for (int i = 0; i < n; i++) {
        soa_bunit_info v;
        soa_battle_unit(bu->b, ids[i], &v);
        hits += v.hits; max += v.max_hits;
        if (v.moves > 0) moves = 1;
        if (v.type < 40) hero = 1;
        if (selected(bu, ids[i])) sel = 1;
    }
    uint32_t c = side_colour(u.side);
    if (u.side == 3 && !moves) c = 0x2a3a78;   /* spent this turn */
    int x0, y0, x1, y1;
    if (bu->classic && bu->a->pics && soa_pics_bounds(bu->a->pics, SOA_PIC_UNIT, u.icon, u.side, &x0, &y0, &x1, &y1)) {
        /* DRAWUNIT (WINDOW 2AE6h): up to 8 of the stack, drawn last to first, unit k of m at
           x + CINT(7 * (1 - k / (m + 1))), y - 16 + 16 * (an unassigned variable, so 0) - 1 */
        int m = n < 8 ? n : 8;
        if (bu->a->modern && bu->a->mpack &&                /* the top unit's modern figure, and a count */
            fe_modern_unit_at(bu->a, bu->a->mpack, u.icon, u.side, ox, oy, CELL)) {
            if (n > 1) {
                char t[8];
                snprintf(t, sizeof t, "%d", n);
                int tw = (int)strlen(t) * GFX_CW + 4;
                gfx_fill(g, ox + CELL - tw - 2, oy + 2, tw, 16, 0x101014);
                gfx_text(g, ox + CELL - tw, oy + 2, t, 0xffffff);
            }
            m = 0;                                          /* the original figures are skipped */
        }
        for (int k = m; k >= 1; k--) {
            soa_bunit_info v;
            soa_battle_unit(bu->b, ids[k - 1], &v);
            int a0, b0, a1, b1;     /* ICON places the picture by its own origin */
            if (!soa_pics_bounds(bu->a->pics, SOA_PIC_UNIT, v.icon, v.side, &a0, &b0, &a1, &b1)) continue;
            fe_draw_pic(bu->a, SOA_PIC_UNIT, v.icon, v.side, ox + (soa_cint(7.0 * (1.0 - (double)k / (m + 1))) + a0) * CK, oy + (b0 - 17) * CK, CK);
        }
        /* the port's own marks, kept under and around the figures (which stand 8 to 12
           pixels either side of the cell's top edge) */
        int w = max > 0 ? 40 * hits / max : 0;
        gfx_fill(g, ox + 12, oy + 13 * CK, 40, 3, 0x400000);
        gfx_fill(g, ox + 12, oy + 13 * CK, w < 1 && hits > 0 ? 1 : w, 3, hits * 3 > max ? 0x50e050 : 0xe05030);
        if (u.side == 3 && !moves) gfx_fill(g, ox + 2, oy - 8 * CK, 6, 6, 0x2a3a78);
        if (sel) gfx_box(g, ox + 1, oy - 9 * CK, CELL - 2, 24 * CK, 0xffffff);
        return;
    }
    if (bu->a->pics && soa_pics_bounds(bu->a->pics, SOA_PIC_UNIT, u.icon, u.side, &x0, &y0, &x1, &y1)) {
        /* the top unit's own picture, in its side's colour scheme (as COPYDRAW does) */
        fe_draw_pic(bu->a, SOA_PIC_UNIT, u.icon, u.side, ox + (HEX_W - (x1 - x0)) / 2, oy + HEX_H - 3 - (y1 - y0), 1);
        if (u.side == 3 && !moves) gfx_fill(g, ox + 2, oy + 1, 3, 3, 0x2a3a78);
        for (int i = 1; i < n && i < 4; i++) gfx_fill(g, ox + 17, oy + 13 - i * 3, 2, 2, 0xffffff);
    } else {
        gfx_fill(g, ox + 3, oy + 2, 14, 10, 0x000000);
        gfx_fill(g, ox + 4, oy + 3, 12, 8, c);
        if (hero) gfx_fill(g, ox + 6, oy + 5, 3, 3, 0xffd860);
        for (int i = 1; i < n && i < 4; i++) gfx_fill(g, ox + 15 - i * 3, oy + 4, 2, 2, 0xffffff);
    }
    int w = max > 0 ? 14 * hits / max : 0;
    gfx_fill(g, ox + 3, oy + 12, 14, 2, 0x400000);
    gfx_fill(g, ox + 3, oy + 12, w < 1 && hits > 0 ? 1 : w, 2, hits * 3 > max ? 0x50e050 : 0xe05030);
    if (sel) gfx_box(g, ox + 2, oy + 1, 16, 14, 0xffffff);
}

/* in the classic view the side panel gives way to the map: one line about the hex */
/* the modern unit card: the stack under the cursor, as bars */
static void bar(gfx *g, app *a, int x, int y, const char *label, int v, int max, uint32_t c, const char *txt)
{
    fe_text(a, x, y, C_DIM, "%s", label);
    int w = 96, f = max > 0 ? (v < 0 ? 0 : v > max ? max : v) * w / max : 0;
    gfx_fill(g, x + 56, y + 4, w, 8, 0x202430);
    gfx_fill(g, x + 56, y + 4, f, 8, c);
    fe_text(a, x + 160, y, C_TEXT, "%s", txt);
}

static void unit_card(bui *bu)
{
    app *a = bu->a;
    gfx *g = &a->g;
    int ids[64], n = units_here(bu, bu->cx, bu->cy, ids, 64, 0);
    if (n <= 0 || !visible(bu, bu->cx, bu->cy)) return;
    soa_bunit_info u;
    if (soa_battle_unit(bu->b, ids[0], &u)) return;
    int lines = 4 + (u.can_fire ? 1 : 0), w = 236, h = 20 + lines * 16, x = 4, y = BAR_Y - h - 4;
    gfx_fill(g, x, y, w, h, 0x161a24);
    gfx_box(g, x, y, w, h, u.side == 3 ? 0x55ffff : is_ally(u.side, 3) ? 0x55ff55 : 0xff5555);
    fe_text(a, x + 6, y + 3, u.side == 3 ? 0x55ffff : is_ally(u.side, 3) ? 0x55ff55 : 0xff7060, "%.18s%s", u.name, n > 1 ? "  +more" : "");
    char t[32];
    int yy = y + 20;
    snprintf(t, sizeof t, "%d", u.men);           bar(g, a, x + 6, yy, "Men", u.men, u.men > 0 ? u.men : 1, 0x8890b0, t); yy += 16;
    snprintf(t, sizeof t, "%d/%d", u.hits, u.max_hits); bar(g, a, x + 6, yy, "Hits", u.hits, u.max_hits, 0x60d060, t); yy += 16;
    snprintf(t, sizeof t, "%d", u.morale);        bar(g, a, x + 6, yy, "Morale", u.morale, 100, u.morale < 30 ? 0xff6050 : 0xe0c050, t); yy += 16;
    snprintf(t, sizeof t, "%d/%d", u.moves, u.max_moves); bar(g, a, x + 6, yy, "Moves", u.moves, u.max_moves, 0x60a0ff, t); yy += 16;
    if (u.can_fire) { snprintf(t, sizeof t, "%d", u.ammo); bar(g, a, x + 6, yy, "Ammo", u.ammo, 20, 0xd0a060, t); }
}

static void draw_classic_bar(bui *bu)
{
    gfx *g = &bu->a->g;
    gfx_fill(g, 0, BAR_Y, FE_W, FE_H - BAR_Y, 0x482a30);
    if (bu->a->status[0]) { fe_text(bu->a, 6, BAR_Y + 2, C_HI, "%s", bu->a->status); return; }
    int ids[64], n = units_here(bu, bu->cx, bu->cy, ids, 64, 0);
    if (n > 0) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, ids[0], &u);
        fe_text(bu->a, 6, BAR_Y + 2, C_TEXT, "%s%s  Hits %d/%d  Mv %d/%d  Mor %d", u.name, n > 1 ? " +" : "",
                u.hits, u.max_hits, u.moves, u.max_moves, u.morale);
    } else fe_text(bu->a, 6, BAR_Y + 2, C_DIM, "Hex %d,%d  height %d   OK: orders  MENU: battle menu", bu->cx, bu->cy,
                   soa_battle_elevation(bu->b, bu->cx, bu->cy));
}

static void reach_map(bui *bu, unsigned char *out);

static void draw_battle(app *a)
{
    bui *bu = a->bg_ctx;
    gfx *g = &a->g;
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    gfx_noclip(g);
    gfx_fill(g, 0, 0, FE_W, FE_H, C_BG);
    gfx_fill(g, 0, 0, FE_W, TOP_H, 0x482a30);
    fe_text(a, 6, 1, C_HI, "Turn %d", in.turn);
    fe_text(a, 80, 1, C_TEXT, "%s", in.map ? in.map : "");
    int foe = in.vp[0] + in.vp[2], you = in.vp[1] + in.vp[3];
    if (bu->classic && a->modern) fe_text(a, 200, 1, you >= 50 ? C_GOOD : C_TEXT, "VP you %d / 50  foe %d", you, foe);
    else fe_text(a, 220, 1, C_TEXT, "VP you %d  foe %d", you, foe);
    fe_text(a, 400, 1, C_TEXT, "War chest %.0f", in.gold[3]);
    if (bu->classic && bu->a->pics) {   /* HEXWAR's own map drawing (DRAWHEX), twice the size */
        fe_window_follow(&bu->win, bu->cx, bu->cy, BM - 1, BM - 1);
        static int cells[4][BM][BM];
        static uint32_t win[320 * 176];
        for (int l = 0; l < 4; l++) for (int y = 0; y < BM; y++) for (int x = 0; x < BM; x++) cells[l][y][x] = soa_battle_cell(bu->b, l, x, y);
        soa_canvas c = { win, 320, 176 };
        int sx, sy;
        classic_scroll(bu, &sx, &sy);
        gfx_clip(g, 0, TOP_H, FE_W, BAR_Y - TOP_H);
        if (a->modern && a->mpack) {                   /* the same map, the modern art */
            static uint32_t mw[640 * 352];
            fe_modern_render_cells(a, a->mpack, mw, &cells[0][0][0], BM, BM, 3, sx, sy);
            for (int j = 0; j < 352 && TOP_H + j < BAR_Y; j++) memcpy(a->fb + (TOP_H + j) * FE_W, mw + j * 640, 640 * sizeof *mw);
        } else {
            soa_render_cells(&cells[0][0][0], BM, BM, 3, bu->a->pics, &c, sx, sy);
            for (int j = 0; j < 176; j++) for (int i = 0; i < 320; i++) gfx_fill(g, i * CK, TOP_H + j * CK, CK, CK, win[j * 320 + i] & 0xffffff);
        }
        if (a->modern && (bu->mode == M_MOVE || bu->mode == M_FORCE)) {   /* where they can get to */
            static unsigned char reach[BM * BM];
            reach_map(bu, reach);
            for (int y = sy; y < sy + 6 && y < BM; y++)
                for (int x = sx; x < sx + 10 && x < BM; x++) {
                    int r = reach[y * BM + x];
                    if (!r) continue;
                    int ox, oy;
                    origin(bu, x, y, &ox, &oy);
                    uint32_t tint = r == 1 ? 0xffd860 : 0xff8030;
                    for (int j = 2; j < CELL - 1; j++)
                        for (int i = 2; i < CELL - 1; i++) {
                            int X = ox + i, Y = oy + j;
                            if (X < 0 || X >= FE_W || Y < TOP_H || Y >= BAR_Y) continue;
                            uint32_t *p = &a->fb[Y * FE_W + X];
                            *p = ((*p & 0xfefefe) >> 1) + ((tint & 0xfefefe) >> 1);
                        }
                }
        }
        for (int y = sy; y < sy + 6 && y < BM; y++) for (int x = sx; x < sx + 10 && x < BM; x++) draw_units(bu, x, y);
        if ((bu->mode == M_MOVE || bu->mode == M_FORCE) && bu->pathn > 1)
            for (int i = 1; i < bu->pathn; i++) {
                int x0, y0, x1, y1;
                center(bu, bu->path[i - 1] % BM, bu->path[i - 1] / BM, &x0, &y0);
                center(bu, bu->path[i] % BM, bu->path[i] / BM, &x1, &y1);
                gfx_thick_line(g, x0, y0, x1, y1, i <= bu->budget ? C_HI : 0x806040);
            }
        int ox, oy;
        origin(bu, bu->cx, bu->cy, &ox, &oy);
        uint32_t cc = bu->mode == M_BROWSE ? 0xffffff : bu->mode == M_FIRE || bu->mode == M_ATTACK ? 0xff5050 : C_HI;
        gfx_box(g, ox, oy, CELL, CELL, cc);
        gfx_box(g, ox + 1, oy + 1, CELL - 2, CELL - 2, cc);
        gfx_noclip(g);
        draw_classic_bar(bu);
        if (a->modern) unit_card(bu);
        return;
    }
    gfx_clip(g, 0, TOP_H, PANEL_X, MAP_VH);
    for (int y = 0; y < BM; y++) for (int x = 0; x < BM; x++) draw_hex(bu, x, y);
    for (int y = 0; y < BM; y++) for (int x = 0; x < BM; x++) draw_lines(bu, x, y);
    if (in.visibility < BM)   /* shade what you can't see */
        for (int y = 0; y < BM; y++) for (int x = 0; x < BM; x++)
            if (!visible(bu, x, y)) {
                int ox, oy;
                origin(bu, x, y, &ox, &oy);
                for (int j = 0; j < HEX_H; j += 2) for (int i = (j / 2) % 2; i < HEX_W; i += 2) gfx_pset(g, ox + i, oy + j, 0x000000);
            }
    for (int y = 0; y < BM; y++) for (int x = 0; x < BM; x++) draw_units(bu, x, y);
    if ((bu->mode == M_MOVE || bu->mode == M_FORCE) && bu->pathn > 1) {
        for (int i = 1; i < bu->pathn; i++) {
            int x0, y0, x1, y1;
            center(bu, bu->path[i - 1] % BM, bu->path[i - 1] / BM, &x0, &y0);
            center(bu, bu->path[i] % BM, bu->path[i] / BM, &x1, &y1);
            uint32_t c = i <= bu->budget ? C_HI : 0x806040;
            gfx_thick_line(g, x0, y0, x1, y1, c);
        }
    }
    int ox, oy;
    origin(bu, bu->cx, bu->cy, &ox, &oy);
    uint32_t cc = bu->mode == M_BROWSE ? 0xffffff : bu->mode == M_FIRE || bu->mode == M_ATTACK ? 0xff5050 : C_HI;
    gfx_hex_outline(g, ox, oy, cc);
    gfx_hex_outline(g, ox - 1, oy, cc);
    gfx_noclip(g);

    /* panel */
    int x = PANEL_X + 4, y = TOP_H + 6;
    gfx_fill(g, PANEL_X, TOP_H, FE_W - PANEL_X, BAR_Y - TOP_H, C_PANEL);
    gfx_fill(g, PANEL_X, TOP_H, 1, BAR_Y - TOP_H, C_FRAME);
    char t[80];
    int n = snprintf(t, sizeof t, "%s", soa_terrain_name(0, soa_battle_cell(bu->b, 0, bu->cx, bu->cy) >> 8));
    for (int l = 1; l < 4; l++) {
        int f = soa_battle_cell(bu->b, l, bu->cx, bu->cy) >> 8;
        if (f && *soa_terrain_name(l, f) && n < 60) n += snprintf(t + n, sizeof t - (size_t)n, " %s", soa_terrain_name(l, f));
    }
    fe_text(a, x, y, C_DIM, "%.29s", t); y += 16;
    fe_text(a, x, y, C_DIM, "Hex %d,%d  height %d", bu->cx, bu->cy, soa_battle_elevation(bu->b, bu->cx, bu->cy)); y += 16;
    {   /* the Hex command's readout (1985h) */
        int miss, hand, vis;
        soa_battle_hex_cover(bu->b, bu->cx, bu->cy, &miss, &hand, &vis);
        fe_text(a, x, y, C_DIM, "Defense Miss:%d Hand:%d Vis:%d", miss, hand, vis); y += 20;
    }
    int ids[64], m = units_here(bu, bu->cx, bu->cy, ids, 64, 0);
    if (!m && !visible(bu, bu->cx, bu->cy)) { fe_text(a, x, y, C_DIM, "Out of sight"); y += 16; }
    for (int i = 0; i < m && y < BAR_Y - 60; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, ids[i], &u);
        fe_text(a, x, y, side_colour(u.side) | 0x404040, "%s%.20s", selected(bu, ids[i]) ? ">" : "", u.name); y += 16;
        fe_text(a, x + 8, y, C_TEXT, "Hits %d/%d Men %d", u.hits, u.max_hits, u.men); y += 16;
        if (u.side == 3 || is_ally(u.side, 3)) {
            fe_text(a, x + 8, y, C_TEXT, "Mv %d/%d Mor %d Am %d", u.moves, u.max_moves, u.morale, u.ammo); y += 16;
        }
        if (u.status & 3) {
            fe_text(a, x + 8, y, C_DIM, "%s%s", (u.status & 1) ? "entrenched " : "", (u.status & 2) ? "shaken" : ""); y += 16;
        }
    }
    if (bu->mode == M_MOVE || bu->mode == M_FORCE)
        fe_text(a, x, BAR_Y - 36, C_HI, bu->pathn > 1 ? "Route: %d steps" : "No route", bu->pathn - 1);

    gfx_fill(g, 0, BAR_Y, FE_W, FE_H - BAR_Y, 0x482a30);
    const char *hint = "OK: your units' orders   MENU: battle menu";
    switch (bu->mode) {
    case M_MOVE: case M_FORCE: hint = "Pick where to go.  OK: march  BACK: cancel"; break;
    case M_FIRE: hint = "Pick a target to fire at.  OK  BACK: cancel"; break;
    case M_ATTACK: hint = "Pick the hex next to you to attack.  OK  BACK"; break;
    case M_CAST: hint = "Pick the spell's target hex.  OK  BACK: cancel"; break;
    case M_PLACE: hint = "Select position.  OK: place here  BACK: other choices"; break;
    default: break;
    }
    if (a->status[0]) fe_text(a, 6, BAR_Y + 2, C_HI, "%s", a->status);
    else fe_text(a, 6, BAR_Y + 2, C_DIM, "%s", hint);
}

static void scroll_to_cursor(bui *bu)
{
    if (bu->classic) return;      /* the classic view follows the cursor by itself */
    int ox, oy;
    origin(bu, bu->cx, bu->cy, &ox, &oy);
    if (oy < TOP_H + 8) bu->scroll -= TOP_H + 8 - oy;
    if (oy + HEX_H > BAR_Y - 8) bu->scroll += oy + HEX_H - (BAR_Y - 8);
    int maxs = MAP_PX_H - MAP_VH;
    if (bu->scroll > maxs) bu->scroll = maxs;
    if (bu->scroll < 0) bu->scroll = 0;
}

static void cursor_key(bui *bu, int k)
{
    if (k == FE_UP && bu->cy > 0) bu->cy--;
    else if (k == FE_DOWN && bu->cy < BM - 1) bu->cy++;
    else if (k == FE_LEFT && bu->cx > 0) bu->cx--;
    else if (k == FE_RIGHT && bu->cx < BM - 1) bu->cx++;
    scroll_to_cursor(bu);
}

static void refresh(bui *bu) { draw_battle(bu->a); fe_present(bu->a); }

/* results of an order or a turn */
static void show_events(bui *bu, const char *title)
{
    if (bu->a->nmsg) fe_show_queue_quiet(bu->a, title);   /* the original printed these on the line */
}

/* ---- routes ---- */
static int group_hex(bui *bu, int *x, int *y)
{
    soa_bunit_info u;
    if (!bu->nsel || soa_battle_unit(bu->b, bu->sel[0], &u)) return 0;
    *x = u.x; *y = u.y;
    return 1;
}

static int group_moves(bui *bu)
{
    int m = 999;
    for (int i = 0; i < bu->nsel; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, bu->sel[i], &u);
        if (u.moves < m) m = u.moves;
    }
    return m == 999 ? 0 : m;
}

static void plan_route(bui *bu, int force)
{
    enum { N = BM * BM };
    static int dist[N], prev[N], done[N];
    int sx, sy;
    bu->pathn = 0; bu->ndirs = 0; bu->budget = 0;
    if (!group_hex(bu, &sx, &sy) || (sx == bu->cx && sy == bu->cy)) return;
    for (int i = 0; i < N; i++) { dist[i] = 1 << 29; prev[i] = -1; done[i] = 0; }
    dist[sy * BM + sx] = 0;
    int target = bu->cy * BM + bu->cx;
    for (;;) {
        int u = -1;
        for (int i = 0; i < N; i++) if (!done[i] && dist[i] < (1 << 29) && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0 || u == target) break;
        done[u] = 1;
        int ux = u % BM, uy = u / BM;
        if (u != sy * BM + sx && enemies_at(bu, ux, uy)) continue;
        for (int d = 1; d <= 6; d++) {
            int nx, ny;
            if (!soa_hex_neighbour(ux, uy, d, &nx, &ny)) continue;
            int c = soa_battle_step_cost_from(bu->b, bu->sel, bu->nsel, ux, uy, d);
            if (c < 0) continue;
            if (c == 0) c = 1;
            int v = ny * BM + nx;
            if (dist[u] + c < dist[v]) { dist[v] = dist[u] + c; prev[v] = u; }
        }
    }
    if (prev[target] < 0) return;
    int rev[N], n = 0;
    for (int v = target; v >= 0 && n < N; v = prev[v]) rev[n++] = v;
    for (int i = n - 1; i >= 0; i--) bu->path[bu->pathn++] = rev[i];
    for (int i = 1; i < bu->pathn; i++)
        bu->dirs[bu->ndirs++] = dir_to(bu->path[i - 1] % BM, bu->path[i - 1] / BM, bu->path[i] % BM, bu->path[i] / BM);
    /* how many steps fit: a step is allowed while what's spent is under the budget */
    int budget = group_moves(bu);
    if (force) budget = budget * 3 / 2;
    int spent = 0, steps = 0;
    for (int i = 1; i < bu->pathn && spent < budget; i++, steps++) spent = dist[bu->path[i]];
    bu->budget = steps;
}

/* every hex the selected units can reach this turn: 1 within their moves, 2 only by
   force march (x1.5), 0 not at all. A step is allowed while what's spent is under the budget. */
static void reach_map(bui *bu, unsigned char *out)
{
    enum { N = BM * BM };
    static int dist[N], done[N];
    int sx, sy;
    memset(out, 0, N);
    if (!group_hex(bu, &sx, &sy)) return;
    int budget = group_moves(bu), force = budget * 3 / 2;
    for (int i = 0; i < N; i++) { dist[i] = 1 << 29; done[i] = 0; }
    dist[sy * BM + sx] = 0;
    for (;;) {
        int u = -1;
        for (int i = 0; i < N; i++) if (!done[i] && dist[i] < (1 << 29) && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        if (dist[u] >= force) continue;                  /* no step starts from here */
        int ux = u % BM, uy = u / BM;
        if (u != sy * BM + sx && enemies_at(bu, ux, uy)) continue;
        for (int d = 1; d <= 6; d++) {
            int nx, ny;
            if (!soa_hex_neighbour(ux, uy, d, &nx, &ny)) continue;
            int c = soa_battle_step_cost_from(bu->b, bu->sel, bu->nsel, ux, uy, d);
            if (c < 0) continue;
            if (c == 0) c = 1;
            int v = ny * BM + nx;
            if (dist[u] + c < dist[v]) dist[v] = dist[u] + c;
            unsigned char r = dist[u] < budget ? 1 : 2;
            if (!out[v] || r < out[v]) out[v] = r;
        }
    }
    out[sy * BM + sx] = 0;
}

/* ---- picking units ---- */
static int pick_units(bui *bu, int x, int y)
{
    int ids[64], n = units_here(bu, x, y, ids, 64, 1);
    bu->nsel = 0;
    if (!n) return 0;
    if (n == 1) { bu->sel[0] = ids[0]; bu->nsel = 1; return 1; }
    char lab[65][48];
    const char *opt[65];
    snprintf(lab[0], sizeof lab[0], "All %d units", n);
    opt[0] = lab[0];
    for (int i = 0; i < n; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, ids[i], &u);
        snprintf(lab[i + 1], sizeof lab[i + 1], "%-16.16s hits %3d mv %2d", u.name, u.hits, u.moves);
        opt[i + 1] = lab[i + 1];
    }
    int k = fe_choose_simple(bu->a, "WHICH UNITS?", opt, n + 1, 0);
    if (k < 0) return 0;
    if (k == 0) { memcpy(bu->sel, ids, sizeof(int) * (size_t)n); bu->nsel = n; }
    else { bu->sel[0] = ids[k - 1]; bu->nsel = 1; }
    return 1;
}

static void report(bui *bu, int r, const char *ok)
{
    if (r < 0) { set_status_battle(bu->a, soa_battle_error_text(r)); fe_errbeep(bu->a); }
    else {
        if (ok) set_status_battle(bu->a, ok);
        fe_chirp(bu->a);                          /* OrdersDone [B023]: each order of yours */
    }
    show_events(bu, "");
}

/* ---- target modes ---- */
static int target_mode(bui *bu, int mode)
{
    bu->mode = mode;
    for (;;) {
        if (mode == M_MOVE || mode == M_FORCE) plan_route(bu, mode == M_FORCE);
        refresh(bu);
        int k = fe_wait(bu->a);
        bu->a->status[0] = 0;
        if (k == FE_BACK || bu->a->quit) { bu->mode = M_BROWSE; bu->pathn = 0; return 0; }
        if (k == FE_OK) { bu->mode = M_BROWSE; return 1; }
        cursor_key(bu, k);
    }
}

static void unit_orders(bui *bu)
{
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    soa_bunit_info u0;
    soa_battle_unit(bu->b, bu->sel[0], &u0);
    int can_fire = 0;
    for (int i = 0; i < bu->nsel; i++) {
        soa_bunit_info u;
        soa_battle_unit(bu->b, bu->sel[i], &u);
        if (u.can_fire) can_fire = 1;
    }
    int atk = soa_battle_attack_types(bu->b, bu->sel, bu->nsel);
    enum { O_MOVE, O_FORCE, O_ATTACK, O_FIRE, O_CAST, O_ENTRENCH, O_SUPPLY, O_CANCEL };
    const char *opt[9];
    int act[9], n = 0;
    opt[n] = "Move"; act[n++] = O_MOVE;
    opt[n] = "Force March"; act[n++] = O_FORCE;
    if (atk > 0) { opt[n] = "Attack"; act[n++] = O_ATTACK; }
    if (can_fire) { opt[n] = "Fire"; act[n++] = O_FIRE; }
    if (bu->nsel == 1 && u0.can_cast && u0.spells > 0) { opt[n] = "Cast Spell"; act[n++] = O_CAST; }
    opt[n] = "Entrench"; act[n++] = O_ENTRENCH;
    opt[n] = "Supply"; act[n++] = O_SUPPLY;
    opt[n] = "Cancel"; act[n++] = O_CANCEL;
    char title[40];
    snprintf(title, sizeof title, "%.20s%s", u0.name, bu->nsel > 1 ? " +" : "");
    int k = fe_choose_simple(bu->a, title, opt, n, 0);
    if (k < 0) { bu->nsel = 0; return; }
    int x = 0, y = 0;
    group_hex(bu, &x, &y);
    switch (act[k]) {
    case O_MOVE: case O_FORCE: {
        int force = act[k] == O_FORCE;
        if (target_mode(bu, force ? M_FORCE : M_MOVE) && bu->ndirs > 0) {
            int r = soa_battle_move(bu->b, bu->sel, bu->nsel, bu->dirs, bu->ndirs, force);
            if (r >= 0) {
                group_hex(bu, &bu->cx, &bu->cy);
                scroll_to_cursor(bu);
                if (r < bu->ndirs) set_status_battle(bu->a, "Moved as far as the moves allow.");
            }
            report(bu, r, NULL);
        } else if (bu->a->status[0] == 0 && bu->pathn <= 1 && !(bu->cx == x && bu->cy == y)) set_status_battle(bu->a, "No way there.");
        bu->pathn = 0;
        break;
    }
    case O_ATTACK: {
        if (!target_mode(bu, M_ATTACK)) break;
        int d = dir_to(x, y, bu->cx, bu->cy);
        if (!d) { set_status_battle(bu->a, "Attack a hex next to your units."); break; }
        static const char *const types[] = { "None", "Hand", "Charge", "Overrun" };
        int cap = soa_battle_attack_cap(bu->b, bu->sel, bu->nsel, d);
        if (!cap) { set_status_battle(bu->a, "Not enough moves to attack there."); break; }
        /* the units are in the enemy hex now: None (or Escape) backs out, 2 moves lost */
        int t = fe_choose_simple(bu->a, "Attack", types, cap + 1, 1);
        if (t < 0) t = 0;
        report(bu, soa_battle_attack(bu->b, bu->sel, bu->nsel, d, t), NULL);
        break;
    }
    case O_FIRE:
        if (target_mode(bu, M_FIRE)) report(bu, soa_battle_fire(bu->b, bu->sel, bu->nsel, bu->cx, bu->cy), NULL);
        break;
    case O_CAST: {
        char lab[13][40];
        const char *o[13];
        int ns = u0.spells > 12 ? 12 : u0.spells;
        for (int i = 0; i < ns; i++) { snprintf(lab[i], sizeof lab[i], "%s", soa_spell_name(u0.cls, i + 1)); o[i] = lab[i]; }
        int sp = fe_choose_simple(bu->a, "SPELLS", o, ns, 0);
        if (sp < 0) break;
        if (target_mode(bu, M_CAST)) report(bu, soa_battle_cast_spell(bu->b, bu->sel[0], sp + 1, bu->cx, bu->cy), NULL);
        break;
    }
    case O_ENTRENCH:
        report(bu, soa_battle_entrench(bu->b, bu->sel, bu->nsel), "Dug in.");
        break;
    case O_SUPPLY: {
        double cost = 0;
        int r = soa_battle_supply(bu->b, bu->sel, bu->nsel, 0, &cost);
        if (r < 0) { report(bu, r, NULL); break; }
        char q[80];
        snprintf(q, sizeof q, "Resupply for %.0f GP from the war chest?", cost);
        if (fe_confirm(bu->a, "SUPPLY", q)) report(bu, soa_battle_supply(bu->b, bu->sel, bu->nsel, 1, &cost), "Supplied.");
        break;
    }
    default: break;
    }
    bu->nsel = 0;
}

/* DeployArea (HEXWAR 1E9Dh): each arriving unit of yours is placed in its 5 x 5 box,
   at random, or (first turn) held back a turn. The cursor starts at the box's second
   row and column; BACK offers the other choices, as the original's menu does. */
static void place_units(bui *bu)
{
    soa_bpending p;
    while (!bu->a->quit && soa_battle_pending(bu->b, &p)) {
        bu->cx = p.box_x + 1; bu->cy = p.box_y + 1;
        scroll_to_cursor(bu);
        fe_set_status(bu->a, "Select position of %s", p.name);
        if (target_mode(bu, M_PLACE)) {
            int r = soa_battle_deploy(bu->b, p.unit, 0, bu->cx, bu->cy);
            if (r == SOA_BERR_RANGE) fe_set_status(bu->a, "Not in %s's deployment area.", p.name);
            else if (r == SOA_BERR_STACK) fe_set_status(bu->a, "No room for %s there.", p.name);
            continue;
        }
        const char *opt[2] = { "Random placement", "Delay until next turn" };
        int k = fe_choose_simple(bu->a, p.name, opt, p.can_delay ? 2 : 1, 0);
        if (k < 0) continue;
        char q[64];
        snprintf(q, sizeof q, "%s placement of %s ?", k == 0 ? "Random" : "Delay", p.name);
        if (fe_confirm(bu->a, k == 0 ? "RANDOM" : "DELAY", q)) soa_battle_deploy(bu->b, p.unit, k == 0 ? 1 : 2, 0, 0);
    }
    bu->a->status[0] = 0;
}

static void status_screen(bui *bu)
{
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    app *a = bu->a;
    a->nmsg = 0;
    for (int sd = 3; sd >= 0; sd--) {
        if (!in.army[sd] || !in.army[sd][0]) continue;
        fe_queue_f(a, "%-16.16s %s  hits %d of %d  VP %d", in.army[sd], sd == 3 ? "(you) " : is_ally(sd, 3) ? "(ally)" : "(foe) ",
                   in.hits[sd], in.hits0[sd], in.vp[sd]);
    }
    fe_queue_f(a, "Visibility %d.  %s", in.visibility, in.can_quit ? "You may quit with a result." : "Quitting now is a retreat.");
    fe_queue_line(a, "");
    fe_queue_f(a, "%-16s %5s %4s %4s %4s %4s", "Your units", "Hits", "Men", "Mv", "Mor", "Ammo");
    for (int i = 0; i < in.units; i++) {
        soa_bunit_info u;
        if (soa_battle_unit(bu->b, i, &u) || !u.alive || u.side != 3) continue;
        fe_queue_f(a, "%-16.16s %5d %4d %4d %4d %4d%s", u.name, u.hits, u.men, u.moves, u.morale, u.ammo,
                   u.x < 0 ? " (arriving)" : "");
    }
    fe_show_queue_quiet(a, "STATUS");
}

static int next_unit(bui *bu)
{
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    int start = bu->cy * BM + bu->cx;
    for (int k = 1; k <= BM * BM; k++) {
        int h = (start + k) % (BM * BM), x = h % BM, y = h / BM;
        int ids[16], n = units_here(bu, x, y, ids, 16, 1);
        for (int i = 0; i < n; i++) {
            soa_bunit_info u;
            soa_battle_unit(bu->b, ids[i], &u);
            if (u.moves > 0) { bu->cx = x; bu->cy = y; scroll_to_cursor(bu); return 1; }
        }
    }
    return 0;
}

/* returns 1 to end the turn, 2 to quit the battle */
static int battle_menu(bui *bu)
{
    const char *opt[] = { "End Turn", "Next Unit", "Auto Move", "Status", "Battle Log", "Quit Battle",
                          bu->classic ? "Overview Map" : "Classic Map", "Back" };
    if (!bu->a->pics) opt[6] = "Back";
    int k = fe_choose_simple(bu->a, "BATTLE", opt, bu->a->pics ? 8 : 7, 0);
    if (k == 6 && bu->a->pics) { bu->classic = !bu->classic; bu->win.init = 0; scroll_to_cursor(bu); return 0; }
    switch (k) {
    case 0: return 1;
    case 1: if (!next_unit(bu)) set_status_battle(bu->a, "Everyone has moved."); return 0;
    case 2: {
        static const char *const st[] = { "Fanatic", "Aggressive", "Normal", "Defensive" };
        int s = fe_choose_simple(bu->a, "AUTO MOVE: HOW BOLD?", st, 4, 2);
        if (s < 0) return 0;
        soa_battle_automove(bu->b, s);
        show_events(bu, "");
        return 1;
    }
    case 3: status_screen(bu); return 0;
    case 4: {
        int from = bu->nlog > 200 ? bu->nlog - 200 : 0;
        fe_popup(bu->a, "BATTLE LOG", bu->log + from, bu->nlog - from);
        return 0;
    }
    case 5: {
        int cq = soa_battle_can_quit(bu->b);
        if (cq == 0) {
            char m[64];
            snprintf(m, sizeof m, "You cannot QUIT until Turn %d", bu->b ? bu->s->bset.quit_turn : 0);
            fe_message(bu->a, "QUIT", "%s", m);
            return 0;
        }
        if (fe_confirm(bu->a, "QUIT", cq == 2 ? "Leave the field now? The battle is scored as it stands."
                                              : "RETREAT from Battle? Your side's victory points are halved.")) {
            soa_battle_quit(bu->b);
            return 2;
        }
        return 0;
    }
    default: return 0;
    }
}

int fe_battle(app *a, soa_state *s, const soa_data *d, soa_battle_result *res)
{
    bui *bu = &g_bui;
    memset(bu, 0, sizeof *bu);
    bu->a = a; bu->s = s; bu->d = d;
    bu->classic = a->classic;                    /* battles open in the world map's view */
    bu->io = a->io;
    bu->io.user = bu;
    bu->io.text = b_text;
    bu->io.chronicle = b_text;
    bu->io.menu = b_menu;
    bu->io.battle = NULL;
    fe_show_queue(a, "");

    char head[3][MSG_W + 1];
    snprintf(head[0], sizeof head[0], "Battle on %s against %s.", s->bset.map[0] ? s->bset.map : "open ground",
             s->bset.name[0][0] ? s->bset.name[0] : "the enemy");
    snprintf(head[1], sizeof head[1], "Lead the army yourself, or leave it to your commanders?");
    static const char *const how[] = { "Lead the army", "Let the commanders fight" };
    int k = fe_choose(a, "BATTLE", head, 2, how, 2, 0);
    if (k == 1) {
        soa_io quiet;
        memset(&quiet, 0, sizeof quiet);
        if (soa_battle_run(s, d, &quiet, res)) return 0;
        fe_queue_f(a, "Battle over after %d turns: %s (%d).", res->turns, soa_victory_name(res->score), res->score);
        return 1;
    }

    bu->b = soa_battle_begin(s, d, &bu->io, 3);
    if (!bu->b) return 0;
    void (*old_bg)(app *) = a->bg;
    void *old_ctx = a->bg_ctx;
    a->bg = draw_battle;
    a->bg_ctx = bu;
    a->nmsg = 0;
    /* start on your first unit */
    soa_battle_info in;
    soa_battle_get_info(bu->b, &in);
    bu->cx = 12; bu->cy = 12;
    place_units(bu);                             /* turn 0: yours arrive before anyone moves */
    int my_turn = soa_battle_advance(bu->b);
    for (int i = 0; i < in.units; i++) {
        soa_bunit_info u;
        if (!soa_battle_unit(bu->b, i, &u) && u.alive && u.side == 3 && u.x >= 0) { bu->cx = u.x; bu->cy = u.y; break; }
    }
    scroll_to_cursor(bu);
    show_events(bu, "BEFORE YOUR TURN");
    if (my_turn) { fe_chirp(bu->a); place_units(bu); }   /* your turn; reinforcements due */

    while (my_turn && !a->quit) {
        refresh(bu);
        int key = fe_wait(a);
        a->status[0] = 0;
        int end = 0;
        if (key == FE_OK) {
            if (pick_units(bu, bu->cx, bu->cy)) unit_orders(bu);
            else end = battle_menu(bu);
        } else if (key == FE_MENU || key == FE_BACK) end = battle_menu(bu);
        else cursor_key(bu, key);
        soa_battle_get_info(bu->b, &in);
        if (end == 2 || in.ended) break;
        if (end == 1) {
            my_turn = soa_battle_end_turn(bu->b);
            soa_battle_get_info(bu->b, &in);
            char t[32];
            snprintf(t, sizeof t, "TURN %d", in.turn);
            show_events(bu, my_turn ? t : "");
            if (my_turn) { fe_chirp(bu->a); place_units(bu); }
        }
    }
    if (a->quit) soa_battle_quit(bu->b);
    soa_battle_result_get(bu->b, res);
    soa_battle_free(bu->b);
    bu->b = NULL;
    a->bg = old_bg;
    a->bg_ctx = old_ctx;
    a->nmsg = 0;
    fe_queue_f(a, "Battle over after %d turns: %s (%d).", res->turns, soa_victory_name(res->score), res->score);
    return 1;
}

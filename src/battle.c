/*
 * battle.c - tactical battles (HEXWAR.EXE) and the strategic glue around them
 * (ARAGON.EXE script opcodes 20-29 and the post-battle update at 6A14h).
 *
 * See BATTLES.md. Formulas marked "approx." are stand-ins for code not traced yet;
 * everything else follows the disassembly.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "internal.h"

#define BM 24                    /* map is 24 x 24 hexes, 4 layers */
#define STACK_LIMIT 200          /* 893Eh */
#define MAXU SOA_BATTLE_UNITS

/* 685Ch: the morale a unit loses when hit is (2 + 2*RND) times a value the compiled code
   reads from a temporary last written inside FN STACKPTS (field 6 x field 0 of the last unit
   it looked at), which looks like a bug. Default: a tenth of the percentage of hits lost.
   Set to 1 for the literal behaviour. */
#ifndef SOA_LITERAL_MORALE_HIT
#define SOA_LITERAL_MORALE_HIT 0
#endif

typedef struct bunit {
    int type, side;
    int hits, moves, stamina, morale, ammo, status;   /* roster words 2-7 */
    int x, y, alive, placed;
    int pending;                 /* yours, waiting to be placed: its entry + 1 */
    int stamp;                   /* place in its hex's list (HEX/RO chain): higher = nearer the top */
} bunit;


struct soa_battle {
    soa_state *s; const soa_data *d; const soa_io *io;
    int map[4][BM][BM];
    bunit u[MAXU]; int nu;
    int turn, side;
    int caution[4], radius[4], weight[4], bless[4], prayer[4];
    int hits0[4], hitsnow[4], figs[4], vp[4];
    double pos[4];
    int attempts;                /* 8AAAh / 8AACh: actions taken by the current group */
    double stale_tmp;            /* 8C48h, see SOA_LITERAL_MORALE_HIT */
    int vis;                     /* 8848h: visibility (the Light spell raises it) */
    int human;                   /* side played by the front end, -1 none */
    int started, quit, opened[4];
    char map_name[13];
    int ended, retreated;
    int asked;                   /* 8940h: times the computer offered to quit */
    int contact;                 /* 89F2h: attack strength from moves left, 0 = any */
    int last_fire_hits;          /* 8B38h */
    unsigned char hidden[BM][BM];/* HEX() < 0: no one hostile to the stack there sees it */
    int top_stamp, bottom_stamp; /* for the stacks' order, see on_top() */
    int face;                    /* 89F6h: the hexside walls are judged from; set by the
                                    last step taken (back toward where it came from) and by
                                    ThreatEstimate, so missile fire sees a stale value */
};

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int ally(int a, int b) { return ((a ^ b) & 1) == 0; }      /* FN 1B1h: sides 0+2, 1+3 */

/* The original keeps each hex's units as a list (HEX() the first, RO() the next). A group
   that moves onto a hex goes on top (MoveStack); one that steps into an enemy hex goes
   under the enemy, and defenders falling back go under whoever is already there. The
   port keeps the order as a stamp per unit; a group keeps its own order either way. */
static void on_top(soa_battle *b, const int *idx, int n)
{
    for (int i = n - 1; i >= 0; i--) b->u[idx[i]].stamp = ++b->top_stamp;
}
static void on_bottom(soa_battle *b, const int *idx, int n)
{
    for (int i = 0; i < n; i++) b->u[idx[i]].stamp = --b->bottom_stamp;
}
static void stack_sort(const soa_battle *b, int *idx, int n)      /* top first */
{
    for (int i = 1; i < n; i++) {
        int v = idx[i], j = i;
        while (j > 0 && b->u[idx[j - 1]].stamp < b->u[v].stamp) { idx[j] = idx[j - 1]; j--; }
        idx[j] = v;
    }
}
static int stat(const soa_battle *b, const bunit *u, int f) { return b->s->f.types[u->type][f]; }
static double rnd(soa_battle *b) { return soa_rnd(b->s); }
static int opposite(int dir) { return dir > 3 ? dir - 3 : dir + 3; }   /* FN 1CEh */

/* ---------------- hex geometry (FN 1EEh) ----------------
   Odd columns sit half a hex higher. Directions: 1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW. */
int soa_hex_distance(int x1, int y1, int x2, int y2)
{
    int dx = abs(x1 - x2), dy = abs(y1 - y2);
    if (dx >= 2 * dy) return dx;
    int adj = ((x1 + x2) & 1) && (((x2 & 1) == 0 && y2 > y1) || ((x2 & 1) && y2 < y1));
    return dx / 2 + dy + adj;
}

static int neighbour(int x, int y, int dir, int *nx, int *ny)
{
    int odd = x & 1;
    switch (dir) {
    case 1: *nx = x;     *ny = y - 1; break;
    case 4: *nx = x;     *ny = y + 1; break;
    case 2: *nx = x + 1; *ny = odd ? y - 1 : y; break;
    case 3: *nx = x + 1; *ny = odd ? y : y + 1; break;
    case 6: *nx = x - 1; *ny = odd ? y - 1 : y; break;
    default:*nx = x - 1; *ny = odd ? y : y + 1; break;
    }
    return *nx >= 0 && *ny >= 0 && *nx < BM && *ny < BM;
}

/* USERLIB 0183h picks the direction toward a goal; nearest neighbour does the same job */
static int dir_toward(int x, int y, int gx, int gy)
{
    int best = 0, bd = 1 << 30;
    for (int dir = 1; dir <= 6; dir++) {
        int nx, ny;
        if (!neighbour(x, y, dir, &nx, &ny)) continue;
        int dd = soa_hex_distance(nx, ny, gx, gy);
        if (dd < bd) { bd = dd; best = dir; }
    }
    return best;
}

/* LOSDIR (WINDOW 0000:0B91h): the direction from (x,y) toward (gx,gy). The rise is
   counted in half rows (odd columns sit half a row higher); a target straight across
   on the same level is reached by a coin toss between the two hexsides that face it. */
static int losdir(soa_battle *b, int x, int y, int gx, int gy)
{
    int dx = gx - x, dy = (gy - y) * 2 - (gx & 1) + (x & 1);
    if (dx == 0 && dy == 0) return 0;
    if (dy < 0) return -dy <= dx ? 2 : dy >= dx ? 6 : 1;
    if (dy > 0) return dy <= dx ? 3 : -dy >= dx ? 5 : 4;
    return soa_cint((dx > 0 ? 2.0 : 5.0) + rnd(b));      /* 0C76h: CINT(2 + RND) */
}

/* ---------------- map ---------------- */

static void cell_split(int cell, int *t, int *a, int *bb) { *t = cell >> 8; *a = cell & 15; *bb = (cell >> 4) & 15; }

/* FN 452h: elevation */
static int elevation(const soa_battle *b, int x, int y)
{
    int c = b->map[0][y][x];
    int e = (c >> 8) * 3 + (c & 15) - (c >= 0x200 ? 2 : 0);
    for (int l = 1; l < 4; l++) {
        int t, a, bb; cell_split(b->map[l][y][x], &t, &a, &bb);
        if (t == 2 || t == 6) e += a / 2 + 1;
        if (t == 7) e += a + 3;
        if (t == 17) e += 1;
        if (t == 18) e += 2;
    }
    return e;
}

/* LineOfFire (BC11h): Cover, how exposed the units in (x,y) are to someone standing at
   elevation from_e, attacking across hexside face (0: none) in an attack of type contact
   (0 for missiles). Higher is more exposed: twice the height difference, less what
   grows or stands in the hex. Walls count only on the hexside faced; roads, rivers and
   the rest only away from it. Type 12 is counted twice for missiles, as compiled. */
static int cover_at(const soa_battle *b, int x, int y, int from_e, int face, int contact)
{
    int to_e = elevation(b, x, y);
    if (b->map[0][y][x] == 0x500 && from_e == 1 && contact > 0) from_e = to_e;
    int cv = (from_e - to_e) * 2, C = contact;
    for (int l = 1; l < 4; l++) {
        int cell = b->map[l][y][x];
        if (cell < 0x100) continue;
        int t, a, bb; cell_split(cell, &t, &a, &bb);
        int f = face > 0 && (bb == face || a == face);
        if (C <= 0) {
            if (t < 3) cv -= (a + t) * 2;
            if (t == 6) cv -= 5 * a + 10;
            if (t == 7) cv -= 8 * a + 16;
            if (f && t == 16) cv -= 10;
            if (f && t == 17) cv -= 12;
            if (f && t == 18) cv -= 16;
            if (!f && t == 12) cv -= 4 + 6;
            if (!f && (t == 21 || t == 22)) cv += 80 - 4 * t;
            if (!f && t == 23) cv -= 10;
        } else {
            if (t < 3) cv -= (a + t) * C;
            if (t == 6) cv -= 2 * a + 2 * C;
            if (t == 7) cv -= 5 * a + 5 * C;
            if (!f && t == 11) cv -= 2 * C + 2;
            if (!f && (t == 12 || t == 21)) cv -= 4 * C + 4;
            if (!f && (t == 22 || t == 23)) cv -= 6 * C + 6;
            if (f && t == 16) cv -= 6 * C + 6;
            if (f && t == 17) cv -= 8 * C + 8;
            if (f && t == 18) cv -= 10 * C + 10;
        }
    }
    return cv;
}

/* HeightCheck (C345h): walk the hexes from (x,y), at elevation lo_e, toward (gx,gy), at
   hi_e. The sight line starts half a step above lo_e and climbs (hi_e - lo_e)/(dist + 1)
   a hex; a hex higher than it blocks. The hex next to (gx,gy) is never looked at. */
static int height_blocked(const soa_battle *b, int x, int y, int lo_e, int gx, int gy, int hi_e)
{
    int range = soa_hex_distance(x, y, gx, gy);
    if (!range) return 0;
    double slope = (double)(hi_e - lo_e) / (range + 1), h = lo_e + 0.5 * slope;
    int dx = (gx - x) * 2, dy = (x & 1) + (gy - y) * 2 - (gx & 1), n = 1;
    if (abs(dx) < abs(dy) * 2) {                       /* steep: step in y */
        int sy = (gy > y) - (gy < y);
        dy = abs(dy);
        int dy2 = dy * 2, err = -dx, dx2 = dx * 2;
        while (range > n) {
            y += sy; err += dx2;
            int moved = 0;
            if (-dy > err) { x--; err += dy2; moved = 1; }
            else if (dy < err) { x++; err -= dy2; moved = 1; }
            if (moved && sy > 0 && !(x & 1)) y--;
            if (moved && sy < 0 && (x & 1)) y++;
            n++; h += slope;
            if (range > n && x >= 0 && y >= 0 && x < BM && y < BM && elevation(b, x, y) > soa_cint(h)) return 1;
        }
    } else if (dx) {                                    /* shallow: step in x */
        int sx = (gx > x) - (gx < x);
        dx = abs(dx);
        int dx2 = dx * 2, err = -dy, dy2 = dy * 2;
        while (range > n) {
            x += sx; err += dy2;
            err += (x & 1) ? dx : -dx;
            if (-dx > err) { y--; err += dx2; }
            else if (dx < err) { y++; err -= dx2; }
            n++; h += slope;
            if (range > n && x >= 0 && y >= 0 && x < BM && y < BM && elevation(b, x, y) > soa_cint(h)) return 1;
        }
    }
    return 0;
}

/* B4B3h: cost to step from (x,y) in direction dir. -1 blocked, -2 water.
   The ground and what grows or stands on it are paid for in the hex being LEFT;
   walls and roads count on the hexside crossed, on both sides of it. k = 100, +20 per
   grade of the group's pace (4113h). A road (or a town) on the way out makes the step
   cost base - road + 1. A river or water ahead stops a group without a road. */
static int step_cost(const soa_battle *b, int x, int y, int dir, int k, int *nxp, int *nyp)
{
    int nx, ny;
    if (!neighbour(x, y, dir, &nx, &ny)) return -1;
    *nxp = nx; *nyp = ny;
    int t, a, bb;
    cell_split(b->map[0][y][x], &t, &a, &bb);
    int base = (t > 1 && t < 5) ? soa_cint((a + t) * k / 100.0) + 3 : 4;
    int price = base, road = 0;
    for (int l = 1; l < 4; l++) {                              /* the hex left */
        if (!b->map[l][y][x]) continue;
        cell_split(b->map[l][y][x], &t, &a, &bb);
        int side = (bb == dir || a == dir);
        if (t < 6) price += soa_cint((a + 1) * k / 200.0 + t * 0.5);
        if (t >= 11 && t <= 13 && side) road = imax(t - 10, road);
        if (t == 6) road = imax(1, road);
        if (t >= 16 && t <= 18 && road == 0 && side) price += soa_cint((t - 14) * k / 100.0);
        if (t == 19 && side) return -1;                        /* "Blocked Hexside." */
        if (t >= 21 && t <= 23) price += soa_cint((t - 20) * k / (side ? 150.0 : 100.0));
    }
    if (road >= 1) price = base - road + 1;
    int entry = opposite(dir);
    for (int l = 1; l < 4; l++) {                              /* the hex entered */
        cell_split(b->map[l][ny][nx], &t, &a, &bb);
        int side = (bb == entry || a == entry);
        if (t == 6) road = imax(1, road);
        if (side && t >= 11 && t <= 13) road = imax(t - 10, road);
        if (t >= 16 && t <= 18 && road == 0 && side) price += soa_cint((t - 14) * k / 50.0);
        if (t == 19 && side) return -3;                        /* blocked, cursor moved on */
    }
    /* B93Dh: "These Units cannot move into Water!" */
    if ((b->map[3][ny][nx] >= 0x1700 || b->map[0][ny][nx] < 0x100) && road == 0) return -2;
    return price;
}

/* ---------------- units ---------------- */

static int figures(const soa_battle *b, const bunit *u)
{
    return imax(1, soa_cint((double)stat(b, u, 0) * u->hits / imax(1, stat(b, u, 1))));
}

static int stack_points(soa_battle *b, int x, int y)   /* FN 376h */
{
    int sp = 0;
    for (int i = 0; i < b->nu; i++) {
        const bunit *u = &b->u[i];
        if (u->alive && u->placed && u->x == x && u->y == y) {
            b->stale_tmp = (double)stat(b, u, 6) * stat(b, u, 0);
            sp = soa_cint(sp + b->stale_tmp * u->hits / imax(1, stat(b, u, 1)));
        }
    }
    return sp;
}

static int hex_side(const soa_battle *b, int x, int y)   /* side holding a hex, -1 empty */
{
    for (int i = 0; i < b->nu; i++)
        if (b->u[i].alive && b->u[i].placed && b->u[i].x == x && b->u[i].y == y) return b->u[i].side;
    return -1;
}

static void say(soa_battle *b, const char *fmt, ...)
{
    if (!b->io || !b->io->text) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    b->io->text(b->io->user, buf);
}

/* 6726h: damage to one unit. Fear may disperse (shake) units; missiles can't. */
static void damage(soa_battle *b, bunit *u, int dmg, int can_disperse)
{
    if (dmg <= 0 || !u->alive) return;
    if (dmg > u->hits) dmg = u->hits;
    int pct = imax(1, soa_cint((double)dmg / imax(1, stat(b, u, 1)) * 100));
    u->hits = imax(0, u->hits - dmg);
    u->stamina = imax(0, soa_cint(u->stamina - pct / 10.0));
    double f = SOA_LITERAL_MORALE_HIT ? b->stale_tmp : pct / 10.0;
    u->morale = imax(-50, soa_cint(u->morale - (2 + rnd(b) * 2) * f));
    b->hitsnow[u->side] -= dmg;
    if (u->hits > 0) {
        if (u->morale < 25 && !(u->status & 2) && can_disperse) {
            u->status = (u->status & ~3) | 2;
            say(b, "%s Dispersed.", b->s->f.name[u->type]);
        }
    } else {
        u->alive = 0;
        say(b, "%s Eliminated!", b->s->f.name[u->type]);
    }
}

/* ---------------- deployment (1DB8h, 1E9Dh, 23AAh) ---------------- */

static void place_random(soa_battle *b, bunit *u, int x0, int y0)
{
    int x = 0, y = 0;
    for (int tries = 1; tries <= 3; tries++) {
        x = clampi(soa_cint(x0 + rnd(b) * 4.9), 0, BM - 1);
        int off = clampi((stat(b, u, 2) + 5) / 3, 0, 4);
        if ((rnd(b) < 0.5 && y0 <= 14) || y0 <= 9) y = y0 - off + 4;
        else y = off + y0;
        y = clampi(y, 1, BM - 2);                   /* 1 .. MapMaxY - 1 */
        /* 24DFh: SIDE() of an empty hex reads roster entry 0, which is side 0, so to
           sides 1 and 3 an empty hex looks like an enemy and all three tries are used */
        int hs = hex_side(b, x, y);
        if (hs < 0) hs = 0;
        if (ally(hs, u->side)) break;
    }
    u->x = x; u->y = y; u->placed = 1;
}

static void deploy_side(soa_battle *b, int side)
{
    soa_battle_setup *bs = &b->s->bset;
    for (int e = 0; e < bs->n; e++) {
        soa_battle_entry *en = &bs->e[e];
        if (en->side != side || en->turn != b->turn || en->done) continue;
        en->done = 1;
        for (int c = 0; c < en->count && b->nu < MAXU; c++) {
            bunit *u = &b->u[b->nu++];
            memset(u, 0, sizeof *u);
            u->type = en->type; u->side = side; u->alive = 1;
            u->hits = stat(b, u, 1);       /* 2208h */
            u->moves = stat(b, u, 5);
            u->stamina = 100; u->morale = 100; u->ammo = 9; u->status = 4;
            if (side == b->human) { u->pending = e + 1; continue; }   /* 1EBBh: you place yours */
            b->hits0[side] += u->hits;
            place_random(b, u, en->x, en->y);
        }
    }
}

/* ---------------- side turn housekeeping (24E7h, 2842h, 2ACFh) ---------------- */

static void leadership(soa_battle *b, bunit *c)
{
    int rank = stat(b, c, 18), cls = rank >> 8, L = rank & 127;
    int radius = soa_cint(1 + L * (11 - cls) * 0.25);
    int bonus = soa_cint((cls - 4) * L * 0.25);
    if (cls == 9) bonus *= 2;
    else if (cls == 10) bonus = soa_cint(bonus * 0.5);
    for (int i = 0; i < b->nu; i++) {
        bunit *u = &b->u[i];
        if (!u->alive || !u->placed || u->side != c->side) continue;
        if (soa_hex_distance(u->x, u->y, c->x, c->y) > radius) continue;
        int cap = soa_cint(50 + (double)u->hits / imax(1, stat(b, u, 1)) * 100);
        u->morale = clampi(soa_cint(u->morale + (double)c->morale * bonus / 100), -50, cap);
        if ((u->status & 2) && u->morale > 50) u->status &= ~3;
    }
}

/* 24E7h: at the end of a side's turn, every unit of the side, hex by hex (column by
   column), recovers; each leader (type 1-39) inspires its neighbours as soon as it has
   recovered itself, so units met later in the sweep get the bonus before their own
   recovery. */
static void recover_unit(soa_battle *b, bunit *u, int boost);
static void recover_side(soa_battle *b, int side)
{
    int boost = b->bless[side] + b->prayer[side];
    for (int x = 0; x < BM; x++)
        for (int y = 0; y < BM; y++)
            for (int i = 0; i < b->nu; i++) {
                bunit *u = &b->u[i];
                if (!u->alive || !u->placed || u->side != side || u->x != x || u->y != y) continue;
                recover_unit(b, u, boost);
                if (u->type <= 39) leadership(b, u);
            }
}

static void recover_unit(soa_battle *b, bunit *u, int boost)
{
    {
        if (stat(b, u, 17) > 0) u->hits = imin(stat(b, u, 1), u->hits + stat(b, u, 17));
        int mv = imax(1, stat(b, u, 5));
        u->stamina = imin(100, soa_cint(u->moves * 20.0 / mv) + u->stamina);
        int cap = soa_cint(50 + (double)u->hits / imax(1, stat(b, u, 1)) * 100);
        u->morale = clampi(soa_cint(u->morale + boost * 0.5), -50, cap);
        u->status |= 4;
        if (u->moves > stat(b, u, 5) * 0.5) {
            u->stamina = imin(100, u->stamina + 20);
            if (u->morale < 100) u->morale = clampi(u->morale + 10, -50, 100);
        }
        u->moves = soa_cint(imin(100, u->stamina + 25) * (double)stat(b, u, 5) / 100);
    }
}

/* 2ACFh: victory points for every side */
static void score(soa_battle *b)
{
    b->bless[b->side] = 0;
    b->prayer[b->side] = (int)floor(b->prayer[b->side] * 0.75);
    for (int s = 0; s < 4; s++) { b->figs[s] = 0; b->hitsnow[s] = 0; b->pos[s] = 0; }
    for (int i = 0; i < b->nu; i++) {
        bunit *u = &b->u[i];
        if (!u->alive || !u->placed) continue;
        int s = u->side, R = b->radius[s];
        b->figs[s] += imax(1, figures(b, u));
        b->hitsnow[s] += u->hits;
        int w = imin(R, R - soa_hex_distance(u->x, u->y, 12, 12) + 1);
        if (w > 0) b->pos[s] += (double)u->hits * w / imax(1, R * R);
    }
    for (int s = 0; s < 4; s++) {
        int e1 = (s + 1) & 3, e3 = (s + 3) & 3, al = (s + 2) & 3;
        double own0 = imax(1, b->hits0[s] + b->hits0[al]);
        double en0 = imax(1, b->hits0[e1] + b->hits0[e3]);
        double ratio = (b->hits0[e1] + b->hits0[e3]) / own0;
        double factor = ratio > 0.5 ? ratio * 2 : 1.0;   /* RT 3F ABh 01: ratio * 2^1 */
        double ownf = (b->hitsnow[s] + b->hitsnow[al]) / own0;
        double enf = (b->hitsnow[e1] + b->hitsnow[e3]) / en0;
        double adv = ownf > enf ? (ownf - enf) * factor : 0;
        double posv = b->pos[s] * (1 - (b->turn - 16) * 0.03125) / imax(1, b->hits0[s]);
        b->vp[s] = soa_cint((posv + adv) * b->weight[s] * 0.5);
    }
}

static int soa_battle_side_score(const soa_battle *b, int s)   /* 16FDh */
{
    return soa_cint(b->vp[s] - b->vp[(s + 3) & 3] - b->vp[(s + 1) & 3] + b->vp[(s + 2) & 3] * 0.5);
}

const char *soa_victory_name(int score)
{
    if (score >= 250) return "*Total* Victory";
    if (score >= 150) return "Conclusive Victory";
    if (score >= 75) return "Decisive Victory";
    if (score >= 0) return "Marginal Victory";
    if (score >= -75) return "Marginal Defeat";
    if (score >= -150) return "Decisive Defeat";
    if (score >= -250) return "Conclusive Defeat";
    return "*Total* Defeat";
}

/* ---------------- groups ---------------- */

typedef struct { int idx[MAXU]; int n; int x, y, side; } group;

static int group_k(const soa_battle *b, const group *g)   /* 4113h: worst terrain penalty */
{
    int pen = 0;
    for (int i = 0; i < g->n; i++) {
        int cls = stat(b, &b->u[g->idx[i]], 18) >> 8;
        int p = (cls <= 1) ? 0 : (cls == 3 || cls == 5 || cls == 7) ? 2 : 1;
        pen = imax(pen, p);
    }
    return 100 + 20 * pen;
}

static int group_moves(const soa_battle *b, const group *g)
{
    int m = 1 << 30;
    for (int i = 0; i < g->n; i++) m = imin(m, b->u[g->idx[i]].moves);
    return g->n ? m : 0;
}

static int group_morale(const soa_battle *b, const group *g)   /* 4213h: -25 if dispersed */
{
    int sum = 0;
    for (int i = 0; i < g->n; i++) sum += b->u[g->idx[i]].morale - ((b->u[g->idx[i]].status & 2) ? 25 : 0);
    return g->n ? sum / g->n : 0;
}

/* 3F19h: the group's weight, sum of hits^2 / full hits */
static int group_weight(const soa_battle *b, const group *g)
{
    int w = 0;
    for (int i = 0; i < g->n; i++) {
        const bunit *u = &b->u[g->idx[i]];
        w += soa_cint((double)u->hits * u->hits / imax(1, stat(b, u, 1)));
    }
    return w;
}

static int hex_weight(const soa_battle *b, int x, int y)
{
    int w = 0;
    for (int i = 0; i < b->nu; i++) {
        const bunit *u = &b->u[i];
        if (u->alive && u->placed && u->x == x && u->y == y)
            w += soa_cint((double)u->hits * u->hits / imax(1, stat(b, u, 1)));
    }
    return w;
}

/* 3DA4h / 4D22h / 4F66h: monsters (types 100-109 loot, 100-117 kill) standing in
   buildings of a city that isn't the enemy's. */
static int town_size(const soa_battle *b, int x, int y, int lo, int hi, int plus)
{
    int n = 0;
    for (int l = 1; l < 4; l++) {
        int t, a, bb;
        cell_split(b->map[l][y][x], &t, &a, &bb);
        if (t >= lo && t <= hi) n += a + plus;
    }
    return n;
}

static int group_all_types(const soa_battle *b, const group *g, int lo, int hi)
{
    for (int i = 0; i < g->n; i++) {
        int t = b->u[g->idx[i]].type;
        if (t < lo || t > hi) return 0;
    }
    return g->n > 0;
}

static void group_stop(soa_battle *b, group *g)   /* 510Bh: no more moves this turn */
{
    for (int i = 0; i < g->n; i++) b->u[g->idx[i]].moves = 0;
}

static void monsters_loot(soa_battle *b, group *g)   /* 4D22h */
{
    int c = b->s->bset.city, dmg = 0;
    for (int l = 1; l < 4; l++) {                    /* buildings, forts and gates lose a level */
        int *cell = &b->map[l][g->y][g->x], t, a, bb;
        cell_split(*cell, &t, &a, &bb);
        if (t >= 6 && t < 9) {
            dmg += a + 1;
            *cell = a <= 1 ? 0 : (t << 8) + a - 1;
        }
    }
    int dm = 0;
    int *manuf = &b->s->t[T_DEVEL][SEC_MANUF][c], *comm = &b->s->t[T_DEVEL][SEC_COMMERCE][c];
    double r1 = rnd(b);
    if (25 * dmg > r1 * 100 && *manuf > 0) { (*manuf)--; dm = soa_cint(dm - rnd(b) * 5); }
    double r2 = rnd(b);
    if (30 * dmg > r2 * 100 && *comm > 0) { (*comm)--; dm = soa_cint(dm - rnd(b) * 8); }
    b->s->v10[ROW_MORALE][c] += dm; b->s->v11[ROW_MORALE][c] += dm;
    say(b, "Monsters Looting.");
    group_stop(b, g);
}

static void monsters_kill(soa_battle *b, group *g)   /* 4F66h */
{
    int c = b->s->bset.city;
    int size = town_size(b, g->x, g->y, 6, 6, 1);
    double *pop = &b->s->population[c];
    int k = imax(0, soa_cint((rnd(b) * 2 + size) * *pop * group_weight(b, g) / (STACK_LIMIT * 100.0)));
    *pop -= k;
    b->s->v11[0][c] -= k;
    int dm = soa_cint(-10.0 * k / (20 + *pop));
    b->s->v10[ROW_MORALE][c] += dm; b->s->v11[ROW_MORALE][c] += dm;
    /* (loyalty: -20 k / [8C58h], which is not a sensible number; 0 in effect) */
    say(b, "Monsters kill %d people.", k);
    group_stop(b, g);
}

static void hex_units(const soa_battle *b, int x, int y, int side, group *g, int want_ally)
{
    g->n = 0; g->x = x; g->y = y; g->side = side;
    for (int i = 0; i < b->nu; i++) {
        const bunit *u = &b->u[i];
        if (u->alive && u->placed && u->x == x && u->y == y && (want_ally ? ally(u->side, side) : !ally(u->side, side))) {
            g->idx[g->n++] = i;
        }
    }
    stack_sort(b, g->idx, g->n);
    if (g->n) g->side = b->u[g->idx[0]].side;
}

/* ---------------- spotting (BFF8h, B9BFh, C2B9h) ---------------- */

/* How far off a stack on (x,y) can be seen, in thirds of a hex: open ground and hill
   tops (type 5, or below 2) add 3, other ground takes off its grade; growth, buildings
   and forts on top take off more (BFF8h; SpotAround starts from 3 r instead). */
static int sight_at(const soa_battle *b, int x, int y, int vis)
{
    int t, a, bb;
    cell_split(b->map[0][y][x], &t, &a, &bb);
    if (t == 5 || t < 2) vis += 3; else vis -= a;
    for (int l = 1; l < 4; l++) {
        if (b->map[l][y][x] <= 0) continue;
        cell_split(b->map[l][y][x], &t, &a, &bb);
        if (t < 3) vis -= a + t;
        if (t < 9 && t > 5) vis = vis - a - t * 2 + 8;
    }
    return vis;
}

/* Spotting (BFF8h): is the stack on (x,y) seen by any stack not allied to it? Next
   door always counts as close enough; the view must clear the height check. */
static void spotting(soa_battle *b, int x, int y)
{
    int s = hex_side(b, x, y);
    if (s < 0) { b->hidden[y][x] = 0; return; }
    int vis = sight_at(b, x, y, b->vis);
    int r = imax(0, (int)floor(vis / 3.0)), myh = elevation(b, x, y);
    for (int sx = imax(0, x - r - 1); sx <= imin(BM - 1, r + x + 1); sx++)
        for (int sy = imax(0, y - r - 1); sy <= imin(BM - 1, r + y + 1); sy++) {
            int w = hex_side(b, sx, sy);
            if (w < 0 || ally(s, w)) continue;
            int d = soa_hex_distance(sx, sy, x, y);
            if (d * 3 > vis && d > 1) continue;
            if (!height_blocked(b, x, y, myh, sx, sy, elevation(b, sx, sy))) { b->hidden[y][x] = 0; return; }
        }
    b->hidden[y][x] = 1;
}

static void spot_all(soa_battle *b)                     /* Recovery's pass (2ACFh) */
{
    for (int y = 0; y < BM; y++)
        for (int x = 0; x < BM; x++) spotting(b, x, y);
}

/* SpotAround (B9BFh): a group that has just stepped onto (cx,cy) looks r hexes about
   it; a hidden stack not allied to it shows if it is close enough for its ground and
   in sight. r = INT(1 + visibility / 3). */
static void spot_around(soa_battle *b, int side, int cx, int cy)
{
    int r = imax(0, (int)floor(1 + b->vis / 3.0)), from = elevation(b, cx, cy);
    for (int sx = imax(0, cx - r - 1); sx <= imin(BM - 1, r + cx + 1); sx++)
        for (int sy = imax(0, cy - r - 1); sy <= imin(BM - 1, r + cy + 1); sy++) {
            if (!b->hidden[sy][sx]) continue;
            int w = hex_side(b, sx, sy);
            if (w < 0 || ally(w, side)) continue;
            int vis = sight_at(b, sx, sy, 3 * r);
            if (soa_hex_distance(sx, sy, cx, cy) * 3 > vis) continue;
            if (!height_blocked(b, sx, sy, elevation(b, sx, sy), cx, cy, from)) b->hidden[sy][sx] = 0;
        }
}

static void show_stack(soa_battle *b, int x, int y) { b->hidden[y][x] = 0; }   /* C2B9h */

/* The Hex command's readout (1985h): Cover from each of the six hexsides, looking from
   elevation 0, averaged and turned round so that more is better, for missiles and for
   hand to hand (strength 1); and how far the hex can be seen, in thirds of a hex
   (buildings count 2 less against it here than in spotting, as compiled). */
void soa_battle_hex_cover(const soa_battle *b, int x, int y, int *miss, int *hand, int *vis)
{
    int m = 0, h = 0;
    for (int d = 1; d <= 6; d++) {
        m = soa_cint(m - cover_at(b, x, y, 0, d, 0) / 6.0);
        h = soa_cint(h - cover_at(b, x, y, 0, d, 1) / 6.0);
    }
    int t, a, bb, v;
    cell_split(b->map[0][y][x], &t, &a, &bb);
    v = (t == 5 || t < 2) ? 3 : -a;
    for (int l = 1; l < 4; l++) {
        if (b->map[l][y][x] <= 0) continue;
        cell_split(b->map[l][y][x], &t, &a, &bb);
        if (t < 3) v -= a + t;
        if (t > 5 && t < 9) v = v - a - t * 2 + 10;
    }
    if (miss) *miss = m;
    if (hand) *hand = h;
    if (vis) *vis = v + b->vis;
}

int soa_battle_hex_hidden(const soa_battle *b, int x, int y)
{
    if (!b || x < 0 || y < 0 || x >= BM || y >= BM || !b->hidden[y][x]) return 0;
    int s = hex_side(b, x, y);
    return s >= 0 && !ally(s, b->human >= 0 ? b->human : 3);
}

/* ---------------- missile fire (5D5Bh-6544h) ---------------- */

static int can_fire(const soa_battle *b, const bunit *u)
{
    return u->ammo > 0 && stat(b, u, 12) > 0 && stat(b, u, 16) > 0;
}

/* FireCommand (5D5Ah-6544h). Every unit of the group shoots (and pays: half its
   movement, up to 2 stamina, one round), but only those with ammunition and a hit
   chance above 0 do harm. Hit chance: 0-50 + terrain + morale/20 + field 11 + the
   target's defence, less 15 past short range, 50 past medium, 150 past long; at most
   100. The target's defence is its armour (field 4) weighted by hits^2/full hits,
   2 less for each entrenched one. */
static int fire(soa_battle *b, group *g, int tx, int ty)
{
    group tgt;
    hex_units(b, tx, ty, g->side, &tgt, 0);
    if (!tgt.n) return 0;
    int dist = soa_hex_distance(g->x, g->y, tx, ty);
    int range = imax(0, dist * 3 - 1);
    int ter = cover_at(b, tx, ty, elevation(b, g->x, g->y), b->face, 0);
    if (height_blocked(b, tx, ty, elevation(b, tx, ty), g->x, g->y, elevation(b, g->x, g->y))) {
        if (b->side == b->human) say(b, "Line of Fire Blocked.");
        return 0;
    }
    double defsum = 0;
    int wsum = 0;
    for (int i = 0; i < tgt.n; i++) {
        bunit *v = &b->u[tgt.idx[i]];
        int w = soa_cint((double)v->hits * v->hits / imax(1, stat(b, v, 1)));
        defsum += (double)stat(b, v, 4) * w;
        if (v->status & 1) defsum -= w * 2;
        wsum += imax(1, w);
    }
    int def = soa_cint(defsum / imax(1, wsum) * 10);
    int tstack = stack_points(b, tx, ty);
    double total = 0;
    for (int i = 0; i < g->n; i++) {
        bunit *u = &b->u[g->idx[i]];
        int mod = soa_cint(10.0 * tstack / STACK_LIMIT);
        if (range < 3) mod += 10 * stat(b, u, 13);
        if (b->vis < range) mod -= 50;
        double hit = rnd(b) * 50 + ter + u->morale / 20.0 + stat(b, u, 11) + def;
        if (stat(b, u, 14) < range) hit -= 15;
        if (stat(b, u, 15) < range) hit -= 50;
        if (stat(b, u, 16) < range) hit -= 150;
        if (hit > 100) hit = 100;
        if (u->ammo > 0 && hit > 0) {
            double dmg = (mod / 256.0 + 0.390625) * stat(b, u, 12) * u->hits / imax(1, stat(b, u, 1)) * hit / 256.0;
            if (dmg > 0) total += dmg;
        }
        u->moves = imax(0, u->moves - soa_cint(stat(b, u, 5) * 0.5));
        u->stamina = imax(0, soa_cint(u->stamina - rnd(b) * 2));
        u->ammo = imax(0, u->ammo - 1);
    }
    int dealt = 0;
    for (int i = 0; i < tgt.n; i++) {                       /* 6340h: each target's share */
        bunit *v = &b->u[tgt.idx[i]];
        int a = b->bless[v->side] + b->prayer[v->side];
        int share = soa_cint(floor((20 + stat(b, v, 4) * 10 + ter - a + rnd(b) * 60 - def) / imax(5, ter + 50) * total));
        if (share > 0) {
            int got = imin(share, v->hits);
            say(b, "%d Hits to %s", got, b->s->f.name[v->type]);
            dealt += got;
            damage(b, v, share, 0);
        }
    }
    if (dealt > 0) say(b, "Total %d Hits to %s Units.", dealt, b->s->bset.name[tgt.side]);
    else say(b, "%s is unharmed.", b->s->bset.name[tgt.side]);
    b->last_fire_hits = dealt;
    if (dealt > 0) show_stack(b, tx, ty);                    /* 644Eh: they are found */
    return 1;
}

/* ---------------- hand to hand (9AA0h-B038h) ---------------- */

static int fell_x, fell_y;   /* where the defenders fell back to, -1 none */

static void melee_fight(soa_battle *b, group *att, int tx, int ty, int dir, int forced)
{
    group def;
    hex_units(b, tx, ty, att->side, &def, 0);
    if (!def.n || !att->n) return;
    /* 9ABBh: each unit counts by its weight w = hits^2 / full hits */
    #define MW(u) soa_cint((double)(u)->hits * (u)->hits / imax(1, stat(b, (u), 1)))
    int ah = 0, as = 0, dh = 0, ds = 0, aw = 0, dw = 0;
    for (int i = 0; i < att->n; i++) { bunit *u = &b->u[att->idx[i]]; ah += u->hits; as += stat(b, u, 6) * MW(u); aw += MW(u); }
    for (int i = 0; i < def.n; i++)  { bunit *u = &b->u[def.idx[i]]; dh += u->hits; ds += stat(b, u, 6) * MW(u); dw += MW(u); }
    aw = imax(1, aw); dw = imax(1, dw);
    double R = (double)(ah + as) / (dh + ds + 1);
    if (R > 100) R = 100;
    if (R < 0.01) R = 0.01;

    /* the AI's choice of attack (9D60h) */
    int G = b->caution[att->side];
    double a = (24 - G + rnd(b) * 12) / (G + 12) * R;
    int atype;
    /* the strongest attack allowed comes from the moves left when the group stepped
       in (Contact, 5A95h): 1, or 2 with more than 2 left, 3 with more than 4 */
    int cap = b->contact > 0 ? b->contact : 3;
    if (forced < 0 || (!forced && a < 0.5 + rnd(b) * 0.5)) {   /* "None", or called off: */
        if (!forced) b->attempts++;                             /* back out (AB00h), */
        for (int i = 0; i < att->n; i++) {                      /* 2 moves lost */
            bunit *u = &b->u[att->idx[i]];
            u->moves = imax(0, u->moves - 2);
        }
        return;
    }
    if (forced) atype = forced;
    else if (a < 1 + rnd(b)) atype = 1;
    else if (a < 2 + rnd(b)) atype = imin(2, cap);
    else atype = cap;
    static const char *const tname[4] = { "", "Hand", "Charge", "Overrun" };

    double aArm = 0, aSk = 0, aPool = 0, dArm = 0, dSk = 0, dPool = 0;
    for (int i = 0; i < att->n; i++) {                       /* 9F76h */
        bunit *u = &b->u[att->idx[i]];
        int w = MW(u);
        int bonus = imin(10 * atype + 20, 10 * (stat(b, u, 10) + atype));
        aArm += w * (10.0 * stat(b, u, 3) - (b->bless[u->side] + b->prayer[u->side]));
        aSk += w * (u->morale / 10.0 + stat(b, u, 8) + bonus) - ((u->status & 2) ? 20.0 * w : 0);
        aPool += (2 + R) * stat(b, u, 9) * (bonus + 100.0) * u->hits / (500.0 * imax(1, stat(b, u, 1)));
    }
    for (int i = 0; i < def.n; i++) {
        bunit *u = &b->u[def.idx[i]];
        int w = MW(u);
        int bonus = imin(10 * atype + 20, 10 * (stat(b, u, 10) + atype));
        dArm += w * (10.0 * stat(b, u, 3) - (b->bless[u->side] + b->prayer[u->side]));
        if (u->status & 1) dArm -= 2.0 * w;
        dSk += w * (u->morale / 10.0 + stat(b, u, 8) + bonus) - ((u->status & 2) ? 20.0 * w : 0);
        dPool += 2.0 * stat(b, u, 9) * (bonus + 100.0) * u->hits / ((100 * R + 200) * imax(1, stat(b, u, 1)));
    }
    aArm = soa_cint(aArm / aw); dArm = soa_cint(dArm / dw);
    aSk = soa_cint(aSk / aw); dSk = soa_cint(dSk / dw);
    b->face = opposite(dir);                              /* A400h: from the attacker's side */
    dArm += cover_at(b, tx, ty, elevation(b, att->x, att->y), b->face, atype);

    /* A510h: blows land; morale is totalled after them (weighted; a defender's
       entrenchment +50, dispersal -50, once each) */
    int tod = 0, toa = 0;
    double aMor = 0, dMor = 0;
    for (int i = 0; i < def.n; i++) {
        bunit *u = &b->u[def.idx[i]];
        int w = imax(1, MW(u));
        double ch = imin(100, soa_cint(80 + dArm + aSk - rnd(b) * 80));
        int dmg = soa_cint((double)w / dw * aPool * ch / 256);
        if (dmg > 0) {
            tod += imin(dmg, u->hits);
            u->moves = imax(0, u->moves - 2);
            damage(b, u, dmg, 1);
        }
        dMor += (double)u->morale * w;
        if (u->status & 1) dMor += 50; else if (u->status & 2) dMor -= 50;
    }
    for (int i = 0; i < att->n; i++) {
        bunit *u = &b->u[att->idx[i]];
        int w = imax(1, MW(u));
        double ch = imin(100, soa_cint(60 + aArm + dSk - rnd(b) * 80));
        int dmg = soa_cint((double)w / aw * dPool * ch / 256);
        if (dmg > 0) { toa += imin(dmg, u->hits); damage(b, u, dmg, 1); }
        aMor += (double)u->morale * w;
        if (atype > 1) u->moves = imax(0, soa_cint(u->moves - floor(stat(b, u, 5) * 0.25)));
        else u->moves = imax(0, soa_cint(u->moves - floor(1 + stat(b, u, 5) * 0.5)));
        u->stamina = imax(0, u->stamina - 5 * atype);
    }
    aMor /= aw; dMor /= dw;
    #undef MW
    say(b, "%s %s Attack: %d Hits to %s, %d Hits to %s.", b->s->bset.name[att->side], tname[atype],
        tod, b->s->bset.name[def.side], toa, b->s->bset.name[att->side]);

    /* AA1Eh: the aftermath */
    int alive_att = 0;
    for (int i = 0; i < att->n; i++) alive_att += b->u[att->idx[i]].alive;
    hex_units(b, tx, ty, att->side, &def, 0);
    if (!def.n) return;   /* hex taken: the attackers are already in it */
    if (!alive_att) { say(b, "All Attackers Eliminated!"); return; }
    /* AAFBh: the defenders hold, and the attackers are pushed back out (AB03h) */
    int hold = 50 + dMor + 50 / R - rnd(b) * 100 >= aMor;
    /* AC82h: or they fall back, close to the direction of the attack; the three
       hexsides facing the attacker are barred, and each try strays further */
    int rd = dir, nx = tx, ny = ty;
    for (int tries = 1; !hold; tries++) {
        if (tries > 8) { hold = 1; break; }               /* nowhere to go: they hold */
        rd = soa_cint(rd + (0.5 - rnd(b)) * tries);
        rd = (rd + 12) % 6;
        if (rd == 0) rd = 6;
        if (dir > 0 && (rd == opposite(dir) || rd == opposite(dir - 1) || rd == opposite(dir + 1))) continue;
        int c = step_cost(b, tx, ty, rd, group_k(b, att), &nx, &ny);   /* the attackers' pace, stale */
        if (c == -1) continue;                            /* edge, or blocked on leaving */
        int hs = hex_side(b, nx, ny);
        if (c < 0 || (hs >= 0 && ally(hs, att->side))) { rd = 0; continue; }   /* AE10h: step back */
        for (int i = 0; i < def.n; i++) {
            bunit *u = &b->u[def.idx[i]];
            u->x = nx; u->y = ny;
            if (u->status & 1) u->status &= ~3;           /* dug-in units lose it */
        }
        on_bottom(b, def.idx, def.n);                     /* AE40h: under those already there */
        fell_x = nx; fell_y = ny;
        return;
    }
    for (int i = 0; i < att->n; i++) {                    /* AB9Dh: back out, 2 moves lost */
        bunit *u = &b->u[att->idx[i]];
        if (u->alive) u->moves = imax(0, u->moves - 2);
    }
}

/* The fight is in the open (5A0Bh: both stacks shown). Afterwards the hexes are
   spotted again (AC43h); a fall-back leaves both stacks shown (AFC4h). */
static void melee(soa_battle *b, group *att, int tx, int ty, int dir, int forced)
{
    int ax = att->x, ay = att->y;
    show_stack(b, tx, ty); show_stack(b, ax, ay);
    fell_x = -1;
    /* MoveStack: the attackers step in, under the enemy on top (Contact = 1) */
    for (int i = 0; i < att->n; i++) { b->u[att->idx[i]].x = tx; b->u[att->idx[i]].y = ty; }
    on_bottom(b, att->idx, att->n);
    melee_fight(b, att, tx, ty, dir, forced);    /* (att->x, y: where they came from, FromElev) */
    group def;
    hex_units(b, tx, ty, att->side, &def, 0);
    if (def.n) {        /* AB00h: the enemy still holds it: out again, on top of their old hex */
        int live[MAXU], n = 0;
        for (int i = 0; i < att->n; i++) {
            bunit *u = &b->u[att->idx[i]];
            u->x = ax; u->y = ay;
            if (u->alive) live[n++] = att->idx[i];
        }
        on_top(b, live, n);
    } else { att->x = tx; att->y = ty; }
    if (fell_x >= 0) { show_stack(b, fell_x, fell_y); show_stack(b, tx, ty); spotting(b, ax, ay); }
    else { spotting(b, tx, ty); spotting(b, ax, ay); }
}

/* ---------------- Supply and Entrench (B213h, 4C14h) ---------------- */

static int supply_units(soa_battle *b, const int *idx, int n, int per, int commit, double *cost)
{
    if (n <= 0) return SOA_BERR_NO_UNITS;
    int side = b->u[idx[0]].side;
    double chest = b->s->bset.gold[side], total = 0;
    int done = 0;
    /* B23Eh: the rounds wanted shrink to 9 - ammunition for the first unit that has
       some left, and stay shrunk for the units after it (the original never resets
       them). Cost: field 7 x weight (hits^2 / full, at least 1) x rounds / 10. */
    for (int i = 0; i < n; i++) {
        bunit *u = &b->u[idx[i]];
        if (!u->alive || !ally(u->side, side)) continue;
        if (9 - u->ammo < per) per = 9 - u->ammo;
        int a = per;
        if (a <= 0) continue;
        int w = imax(1, soa_cint((double)u->hits * u->hits / imax(1, stat(b, u, 1))));
        double c = (double)stat(b, u, 7) * w * a / 10.0;
        if (c <= 0) continue;
        if (c > chest - total) { if (!done) { if (cost) *cost = c; return SOA_BERR_FUNDS; } continue; }
        total += c;
        if (commit) {
            u->ammo = imin(10, u->ammo + a);
            u->morale = imin(150, u->morale + 5 * a);
        }
        done++;
    }
    if (cost) *cost = total;
    if (commit) b->s->bset.gold[side] -= total;
    return done ? 0 : SOA_BERR_NOTHING;
}

static void entrench_units(soa_battle *b, const int *idx, int n)
{
    for (int i = 0; i < n; i++) {
        bunit *u = &b->u[idx[i]];
        if (!u->alive || (u->status & 3)) continue;
        u->moves = imax(0, soa_cint(u->moves - stat(b, u, 5) * 0.5));
        u->status |= 1;
    }
    say(b, "Entrenching Units.");
}

/* ---------------- spells (6A5Ah-9C0Eh, SPELLS.md) ---------------- */

static const char *const spell_names[3][12] = {
    { "Grow", "Dry", "Light", "Wither", "Mud", "Vigor", "Rally", "Exhaust", "Heal", "Fear", "Bridge", "Tower" },
    { "Vigor", "Light", "Rally", "Exhaust", "Bless", "Heal", "Fear", "Prayer", "Tower", "Quake", "Cure", "Disintegrate" },
    { "Light", "Slow", "Confuse", "Fear", "Mud", "Bridge", "Haste", "Pyro", "Quake", "Teleport", "Disintegrate", "Gate" },
};

const char *soa_spell_name(int cls, int n)
{
    if (cls < 8 || cls > 10 || n < 1 || n > 12) return "?";
    return spell_names[cls - 8][n - 1];
}

static int spell_power(int L)   /* 6A5Ah */
{
    int P = imin(L, 12);
    if (L > 12) P += (imin(L, 36) - 12) / 2;
    if (L > 36) P += (L - 36) / 3;
    return P;
}

int soa_spells_known(const soa_state *s, int type, int spell_points)
{
    int rank = s->f.types[type][18], cls = rank >> 8, L = rank & 127;
    if (cls < 8 || cls > 10) return 0;
    return imin(L, 2 * spell_points);
}

static void each_in_hex(soa_battle *b, int x, int y, int (*fn)(soa_battle *, bunit *, int, int), int side, int v)
{
    for (int i = 0; i < b->nu; i++) {
        bunit *u = &b->u[i];
        if (u->alive && u->placed && u->x == x && u->y == y) fn(b, u, side, v);
    }
}

static int fx_rally(soa_battle *b, bunit *u, int side, int v)
{
    (void)b; (void)side;
    u->morale = imin(150, u->morale + v);
    if (u->morale >= 75 && (u->status & 2)) u->status &= ~3;
    return 0;
}
static int fx_vigor(soa_battle *b, bunit *u, int side, int v) { (void)b; (void)side; u->stamina = imin(100, u->stamina + v); return 0; }
/* The aimed spells act on every unit in the target hex, whoever's it is. */
static int fx_fear(soa_battle *b, bunit *u, int side, int v)      /* 80B2h */
{
    (void)side;
    u->morale = imax(-50, u->morale - v);
    if (u->morale < 25 && !(u->status & 2)) { u->status |= 2; say(b, "%s Dispersed.", b->s->f.name[u->type]); }
    return 0;
}
/* 823Ah: as compiled only a unit that is already dispersed (status bit 2) can be
   confused, which clears its entrenchment; probably meant "not dispersed". */
static int fx_confuse(soa_battle *b, bunit *u, int side, int v)
{
    (void)side;
    double r = rnd(b);
    if (r * v > u->morale && (u->status & 2)) {
        u->status = (u->status & ~3) | 2;
        say(b, "%s Confused.", b->s->f.name[u->type]);
    }
    return 0;
}
static int fx_exhaust(soa_battle *b, bunit *u, int side, int v) { (void)b; (void)side; u->stamina = imax(0, u->stamina - v); return 0; }
static int fx_slow(soa_battle *b, bunit *u, int side, int v) { (void)b; (void)side; u->moves = imax(0, soa_cint(u->moves - u->moves * (double)v / 100)); return 0; }

/* Aimed spells (AimAt): fail past long range (3P + 6); weaker past medium and short.
   Range is in thirds of a hex: 3 x hexes - 1. */
static int aimed(int P, const bunit *c, int tx, int ty, int v, int med_pen, int short_pen)
{
    int range = imax(0, soa_hex_distance(c->x, c->y, tx, ty) * 3 - 1);
    int lng = 3 * P + 6, sh = soa_cint(lng / 3.0), med = sh * 2;
    if (lng < range) return -1;
    if (med < range) v -= med_pen;
    if (sh < range) v -= short_pen;
    return v;
}
static int fx_disint(soa_battle *b, bunit *u, int side, int v) { (void)side; damage(b, u, v, 0); return 0; }

/* range check in the missile metric: 3 x hexes - 1 against long range 3P + 6 */
static int in_range(int P, int x0, int y0, int x1, int y1, int short_only)
{
    int r = imax(0, soa_hex_distance(x0, y0, x1, y1) * 3 - 1);
    int lng = 3 * P + 6;
    return r <= (short_only ? lng / 3 : lng);
}

/* returns 1 when the spell took effect */
static int soa_battle_cast(soa_battle *b, int caster, int n, int tx, int ty)
{
    bunit *c = &b->u[caster];
    int rank = stat(b, c, 18), cls = rank >> 8, L = rank & 127, P = spell_power(L);
    if (cls < 8 || cls > 10 || !(c->status & 4) || n < 1 || n > soa_spells_known(b->s, c->type, c->ammo)) return 0;
    const char *nm = soa_spell_name(cls, n);
    int ok = 1, side = c->side;
    if (!strcmp(nm, "Light")) {
        b->vis = P + 8;
        say(b, "Light Cast.");
    } else if (!strcmp(nm, "Bless") || !strcmp(nm, "Prayer")) {
        int v = imin(100, soa_cint(10 + rnd(b) * P * 2));
        int *slot = nm[0] == 'B' ? &b->bless[side] : &b->prayer[side];
        *slot = imin(100, v + *slot);
        say(b, "%s Cast.", nm);
    } else if (!strcmp(nm, "Rally")) {
        int v = cls == 8 ? imin(100, soa_cint(10 + rnd(b) * P * 2)) : imin(100, soa_cint(15 + rnd(b) * P * 5));
        each_in_hex(b, c->x, c->y, fx_rally, side, v);
        say(b, "Units Rallied.");
    } else if (!strcmp(nm, "Vigor")) {
        int v = cls == 8 ? imin(100, soa_cint(10 + rnd(b) * P * 3)) : imin(100, soa_cint(20 + rnd(b) * P * 5));
        each_in_hex(b, c->x, c->y, fx_vigor, side, v);
        say(b, "Units Envigored.");
    } else if (!strcmp(nm, "Heal")) {
        bunit *best = NULL;
        for (int i = 0; i < b->nu; i++) {
            bunit *u = &b->u[i];
            if (u->alive && u->placed && u->x == c->x && u->y == c->y && u->side == side &&
                (!best || stat(b, u, 1) - u->hits > stat(b, best, 1) - best->hits)) best = u;
        }
        if (best) {
            int v = cls == 8 ? soa_cint((rnd(b) + 1) * P + 2) : soa_cint((rnd(b) + 2) * P + 4);
            int nh = imin(stat(b, best, 1), best->hits + v);
            say(b, "%s Healed %d hits.", b->s->f.name[best->type], nh - best->hits);
            b->hitsnow[best->side] += nh - best->hits;
            best->hits = nh;
        } else ok = 0;
    } else if (!strcmp(nm, "Cure")) {                    /* 7DFEh: each unit rolls */
        for (int i = 0; i < b->nu; i++) {
            bunit *u = &b->u[i];
            if (!u->alive || !u->placed || u->x != c->x || u->y != c->y) continue;
            int v = imin(100, soa_cint(P * (0.75 + rnd(b) * 0.75)));
            int add = imin(soa_cint(v * (double)stat(b, u, 1) / 100), stat(b, u, 1) - u->hits);
            if (add > 0) {
                b->hitsnow[u->side] += add;
                u->hits = imin(stat(b, u, 1), u->hits + add);
                say(b, "%s Healed %d hits.", b->s->f.name[u->type], add);
            }
        }
        say(b, "Cure spell cast.");
    } else if (!strcmp(nm, "Haste")) {                   /* 77AAh */
        int w = 0;
        for (int i = 0; i < b->nu; i++) {
            bunit *u = &b->u[i];
            if (u->alive && u->placed && u->x == c->x && u->y == c->y && u->side == side)
                w += soa_cint((double)u->hits * u->hits / imax(1, stat(b, u, 1)));
        }
        if (!w) ok = 0;
        else {
            int v = cls == 8 ? imin(75, soa_cint(16 + 16.0 * P / w)) : imin(100, soa_cint(20 + 20.0 * P / w));
            for (int i = 0; i < b->nu; i++) {
                bunit *u = &b->u[i];
                if (!u->alive || !u->placed || u->x != c->x || u->y != c->y || u->side != side) continue;
                u->moves = soa_cint(u->moves * (v + 100) / 100.0);
                double r1 = rnd(b), r2 = rnd(b);
                u->stamina = soa_cint(u->stamina - (r1 * 2 + r2) * v / 3);
                int hurt = 0;
                if (u->stamina < 0) { hurt = soa_cint(-u->stamina * 0.5); u->stamina = 0; }
                damage(b, u, hurt, 1);                     /* overworked: hurt */
            }
            say(b, "Units Hasted %d%%.", v);
        }
    } else if (!strcmp(nm, "Gate")) {
        if (b->nu >= MAXU) ok = 0;
        else {   /* 8EB6h: a type 110-113 unit appears beside the caster */
            bunit *u = &b->u[b->nu++];
            memset(u, 0, sizeof *u);
            u->type = 110 + soa_cint(rnd(b)) + (L > 36 ? 2 : 0);
            u->side = side; u->alive = 1; u->placed = 1; u->x = c->x; u->y = c->y;
            u->hits = stat(b, u, 1); u->moves = 0; u->stamina = 100; u->morale = 150; u->ammo = 9;
            b->hits0[side] += u->hits;
            say(b, "Unit Gated.");
        }
    } else {   /* spells aimed at a hex */
        int short_only = !strcmp(nm, "Disintegrate");
        if (hex_side(b, tx, ty) < 0 && strcmp(nm, "Mud") && strcmp(nm, "Dry") && strcmp(nm, "Grow") &&
            strcmp(nm, "Wither") && strcmp(nm, "Bridge") && strcmp(nm, "Tower") && strcmp(nm, "Teleport")) ok = 0;
        else if (!in_range(P, c->x, c->y, tx, ty, short_only)) ok = 0;
        else if (!strcmp(nm, "Fear")) {
            int v = cls == 8 ? soa_cint(20 + 4 * P * rnd(b)) : cls == 9 ? soa_cint(20 + 3 * P * rnd(b)) : soa_cint(15 + 5 * P * rnd(b));
            v = aimed(P, c, tx, ty, v, 10, 5);
            if (v < 1) ok = 0;
            else { each_in_hex(b, tx, ty, fx_fear, side, v); say(b, "Units Frightened %d.", v); }
        } else if (!strcmp(nm, "Confuse")) {
            int v = aimed(P, c, tx, ty, 5 * P + 35, 10, 5);
            if (v < 1) ok = 0;
            else { each_in_hex(b, tx, ty, fx_confuse, side, v); say(b, "Units Confused. %d", v); }
        } else if (!strcmp(nm, "Exhaust")) {
            int v = aimed(P, c, tx, ty, imax(0, soa_cint(20 + rnd(b) * P * 2)), 10, 5);
            if (v < 1) ok = 0;
            else { each_in_hex(b, tx, ty, fx_exhaust, side, v); say(b, "Units Exhausted. %d", v); }
        } else if (!strcmp(nm, "Slow")) {
            int v = cls == 8 ? imin(80, soa_cint(15 + rnd(b) * P * 3)) : imin(80, soa_cint(25 + rnd(b) * P * 4));
            v = aimed(P, c, tx, ty, v, 10, 5);
            int hs = hex_side(b, tx, ty);
            if (v < 1 || (hs >= 0 && ally(hs, side))) ok = 0;
            else { each_in_hex(b, tx, ty, fx_slow, side, v); say(b, "Units Slowed %d%%.", v); }
        } else if (!strcmp(nm, "Pyro")) {
            int radius = P / 6;
            int dealt = 0;
            for (int i = 0; i < b->nu; i++) {
                bunit *u = &b->u[i];
                if (!u->alive || !u->placed || ally(u->side, side)) continue;
                if (soa_hex_distance(u->x, u->y, tx, ty) > radius) continue;
                int h = soa_cint((0.25 + 0.25 * rnd(b)) * P);
                dealt += imin(h, u->hits);
                damage(b, u, h, 0);
            }
            say(b, "Pyro %d hits.", dealt);
        } else if (!strcmp(nm, "Disintegrate")) {
            /* 9781h: short range. D = 10 + 2 P RND; buildings lose D/20 levels and
               walls D/20 grades (gone if less); the city may lose Structure (4D %, not
               below 1) and Fortification (3D %); every unit in the hex takes D hits. */
            int D = soa_cint(10 + rnd(b) * P * 2), q = soa_cint(D / 20.0);
            for (int l = 3; l >= 1; l--) {
                int *cell = &b->map[l][ty][tx], t, a2, bb;
                cell_split(*cell, &t, &a2, &bb);
                if (t >= 6 && t < 9) *cell = q > a2 ? 0 : (t << 8) - q + a2;
                if (t >= 16 && t < 19) *cell = t - 16 < q ? 0 : (bb << 4) + ((t - q) << 8) + a2;
            }
            int city = b->s->bset.city;
            if (city >= 0 && city < SOA_CITIES) {
                int *st = &b->s->t[T_DEVEL][SEC_STRUCT][city], *fo = &b->s->t[T_DEVEL][SEC_FORT][city];
                double r1 = rnd(b);
                if (D * 4 > r1 * 100 && *st > 1) (*st)--;
                double r2 = rnd(b);
                if (3 * D > r2 * 100 && *fo > 0) (*fo)--;
            }
            each_in_hex(b, tx, ty, fx_disint, side, D);
            say(b, "Disintegrate: %d Hits.", D);
        } else if (!strcmp(nm, "Quake")) {                /* 905Dh: short range, one hex */
            if (!in_range(P, c->x, c->y, tx, ty, 1)) ok = 0;
            else {
                int q = cls == 9 ? soa_cint(1 + rnd(b) * P * 0.25) : soa_cint(1 + rnd(b) * P / 5.0);
                for (int l = 3; l >= 1; l--) {             /* buildings and walls crack */
                    int *cell = &b->map[l][ty][tx], t, a, bb;
                    cell_split(*cell, &t, &a, &bb);
                    if (t >= 6 && t < 9) *cell = q > a ? 0 : (t << 8) - q + a;
                    if (t >= 16 && t < 19) *cell = t - 16 < q ? 0 : (bb << 4) + ((t - q) << 8) + a;
                }
                int city = b->s->bset.city;
                if (city >= 0 && city < SOA_CITIES) {
                    int *st = &b->s->t[T_DEVEL][SEC_STRUCT][city], *fo = &b->s->t[T_DEVEL][SEC_FORT][city];
                    double r1 = rnd(b);
                    if (25 * q > r1 * 100 && *st > 1) (*st)--;
                    double r2 = rnd(b);
                    if (20 * q > r2 * 100 && *fo > 0) (*fo)--;
                }
                say(b, "Earthquake %d.", q);
            }
        } else if (!strcmp(nm, "Mud") || !strcmp(nm, "Dry") || !strcmp(nm, "Grow") || !strcmp(nm, "Wither")) {
            /* 844Ch / 8618h / 8810h / 89A1h. Amount by class, 1 less past medium and
               past short. Grow and Wither change every brush or forest layer (Wither
               clears one it exceeds); Mud thickens the first mud or empty layer from the
               top; Dry thins every mud layer. Levels stay within 0-5. */
            int grow = !strcmp(nm, "Grow"), wither = !strcmp(nm, "Wither"), mud = !strcmp(nm, "Mud");
            int r = soa_cint(rnd(b) * P), A;
            if (grow) A = cls == 8 ? r / 2 + 1 : cls == 9 ? r / 4 : r / 5 + 1;
            else if (wither) A = cls == 8 ? r / 2 + 1 : cls == 9 ? r / 2 : r / 5;
            else if (mud) A = cls == 8 ? r / 2 + 1 : r / 5 + 1;
            else A = cls == 8 ? r / 2 + 1 : r / 5;
            A = aimed(P, c, tx, ty, A, 1, 1);
            int done = 0;
            if (A >= 1)
                for (int l = 3; l >= 1; l--) {
                    int *cell = &b->map[l][ty][tx], t, a2, bb;
                    cell_split(*cell, &t, &a2, &bb);
                    if ((grow || wither) && (t == 1 || t == 2)) {
                        if (grow) *cell = clampi(A + a2, 0, 5) + (t << 8);
                        else *cell = A <= a2 ? clampi(a2 - A, 0, 5) + (t << 8) : 0;
                        done = 1;
                    } else if (mud && (t == 3 || t == 0)) {
                        *cell = clampi(A + a2, 0, 5) + 0x300;
                        done = 1;
                        break;
                    } else if (!grow && !wither && !mud && t == 3) {
                        *cell = A <= a2 ? clampi(a2 - A, 0, 5) + (t << 8) : 0;
                        done = 1;
                    }
                }
            if (!done) ok = 0;
            else say(b, "%s.", grow ? "Plant Growth" : wither ? "Plants Wither" : mud ? "Create Mud" : "Dry ground");
        } else if (!strcmp(nm, "Bridge")) {   /* 8B57h: a path across the river, short range */
            if (!in_range(P, c->x, c->y, tx, ty, 1)) ok = 0;
            else {
                /* from the top layer down to the first empty one: anything of types 6-20
                   stops it; water courses (21+) bar their two hexsides */
                int barred[7] = { 0 }, layer;
                for (layer = 3; layer >= 1; layer--) {
                    int t, a, bb; cell_split(b->map[layer][ty][tx], &t, &a, &bb);
                    if (t > 5 && t < 21) { ok = 0; break; }
                    if (t > 20) { if (a <= 6) barred[a] = 1; if (bb <= 6) barred[bb] = 1; }
                    if (!t) break;
                }
                /* the path: the first open hexside, and the first open one past the water */
                if (ok && layer < 1) ok = 0;
                if (ok) {
                    int e1 = 0, e2 = 0, d;
                    for (d = 1; d <= 6; d++) if (!e1 && !barred[d]) e1 = d;
                    for (d = e1 + 1; d <= 6 && !barred[d]; d++) ;
                    if (d > 6) ok = 0;                                 /* no water past it */
                    else {
                        for (; d <= 6; d++) if (!e2 && !barred[d]) e2 = d;
                        b->map[layer][ty][tx] = 0xC00 + (e2 << 4) + e1;
                        say(b, "Bridge Placed.");
                    }
                }
            }
        } else if (!strcmp(nm, "Tower")) {    /* 8D45h: a fort on the caster's own hex (no aiming) */
            tx = c->x; ty = c->y;
            int t0, a0, b0; cell_split(b->map[0][ty][tx], &t0, &a0, &b0);
            int layer;
            if (a0 > 1 && t0 != 5 && t0 != 1) ok = 0;
            else {
                /* from the top down to the first empty layer (layer 1 if none):
                   buildings, walls or deep water above it stop it */
                for (layer = 3; layer >= 1; layer--) {
                    int t = b->map[layer][ty][tx] >> 8;
                    if ((t > 5 && t < 9) || (t > 15 && t < 19) || t > 21) { ok = 0; break; }
                    if (!t) break;
                }
                if (layer < 1) layer = 1;
                if (ok) {
                    int v = cls == 8 ? (P - 12) / 6 : (P - 9) / 5;
                    b->map[layer][ty][tx] = 0x700 + v;
                    say(b, "Tower Placed. %d", v);
                }
            }
        } else if (!strcmp(nm, "Teleport")) { /* 933Eh: the caster's hex jumps to an empty or friendly hex */
            int hs = hex_side(b, tx, ty);
            if (!in_range(P, c->x, c->y, tx, ty, 0) || (tx == c->x && ty == c->y) || (hs >= 0 && !ally(hs, side)) ||
                hex_weight(b, tx, ty) + hex_weight(b, c->x, c->y) > STACK_LIMIT) ok = 0;
            else {   /* the whole stack goes, and dug-in units lose it */
                int ox = c->x, oy = c->y;
                for (int i = 0; i < b->nu; i++) {
                    bunit *u = &b->u[i];
                    if (u->alive && u->placed && u->x == ox && u->y == oy) {
                        u->x = tx; u->y = ty;
                        if (u->status & 1) u->status &= ~3;
                    }
                }
                spotting(b, ox, oy); spotting(b, tx, ty);
                spot_around(b, side, tx, ty);              /* they look around */
                say(b, "Units Teleported.");
            }
        } else ok = 0;
    }
    if (!ok) { say(b, "%s spell failure.", nm); return 0; }
    /* 72C8h: the cost */
    c->moves = imax(0, c->moves - soa_cint(stat(b, c, 5) * 2 / 3.0));
    c->ammo = imax(0, soa_cint(c->ammo - n * 0.5));
    c->status &= ~4;
    return 1;
}

/* 6B72h-7124h: the computer's choice of spell for one caster */
static int ai_pick_spell(soa_battle *b, bunit *c, int have_target, int mor, int sta)
{
    int rank = stat(b, c, 18), cls = rank >> 8;
    int N = soa_spells_known(b->s, c->type, c->ammo);
    int fresh = b->attempts == 0;
    int own_city = b->s->bset.city >= 0 && b->s->v10[ROW_STATUS][b->s->bset.city] < 100;
    double r;
#define PICK(cond, prob, need, spell) do { r = rnd(b); if ((cond) && r < (prob) && N >= (need)) return (spell); } while (0)
    if (cls == 8) {
        PICK(!have_target, 0.25, 3, 3);
        PICK(have_target && sta < 75, 0.2, 6, 6);
        PICK(have_target && mor < 75, 0.25, 7, 7);
        PICK(have_target, 0.35, 10, 10);
        PICK(have_target, 0.4, 5, 5);
        PICK(have_target, 0.45, 8, 8);
    } else if (cls == 9) {
        PICK(fresh, 0.5, 12, 12);
        PICK(own_city && fresh, 0.35, 11, 11);
        PICK(have_target, 0.5, 7, 7);
        PICK(have_target, 0.25, 4, 4);
        PICK(1, 0.3, 8, 8);
        PICK(have_target, 0.35, 5, 5);
        PICK(mor < 75, 0.5, 3, 3);
        PICK(have_target && sta < 75, 0.5, 1, 1);
    } else if (cls == 10) {
        PICK(1, 0.25, 12, 12);
        PICK(!have_target, 0.25, 1, 1);
        PICK(fresh, 0.25, 11, 11);
        PICK(own_city && fresh, 0.25, 9, 9);
        PICK(have_target, 0.4, 4, 4);
        PICK(1, 0.4, 8, 8);
        PICK(have_target, 0.5, 5, 5);
        PICK(have_target, 0.5, 2, 2);
        PICK(have_target, 0.5, 3, 3);
        PICK(fresh, 0.5, 7, 7);
    }
#undef PICK
    return 0;
}

static int ai_cast(soa_battle *b, group *g, int have_target, int tx, int ty, int mor)
{
    int cast = 0, sta = 0;
    for (int i = 0; i < g->n; i++) sta += b->u[g->idx[i]].stamina;
    sta = g->n ? sta / g->n : 0;
    for (int i = 0; i < g->n; i++) {
        bunit *c = &b->u[g->idx[i]];
        int cls = stat(b, c, 18) >> 8;
        if (cls < 8 || cls > 10 || !(c->status & 4) || c->ammo <= 0 || !c->alive) continue;
        int n = ai_pick_spell(b, c, have_target, mor, sta);
        if (n) {
            say(b, "%s casts %s.", b->s->f.name[c->type], soa_spell_name(cls, n));
            cast |= soa_battle_cast(b, g->idx[i], n, tx, ty);
        }
    }
    return cast;
}

/* ---------------- the AI (369Bh-5AC4h) ---------------- */

/* 369Bh: the enemy stack to go for. Every hex within sight (3 x distance <= the
   visibility) whose top unit is hostile is weighed by its hits, give or take a quarter;
   a cautious group wants the weakest, a bold one the strongest, and a nearer hex is
   preferred (a farther one wins only by less than 5 x RND x RND thirds of a hex).
   SIDE() of an empty hex reads roster entry 0 (side 0), so for sides 1 and 3 an empty
   hex counts as an enemy with no hits: a cautious ally may "attack" an empty hex. */
static int find_target(soa_battle *b, const group *g, int cautious, int *tx, int *ty)
{
    int r = soa_cint(0.5 + b->vis / 3.0);
    int bestD = 999;
    double bestS = cautious ? 32767 : 0;
    *tx = g->x; *ty = g->y;
    for (int y = imax(0, g->y - r); y <= imin(BM - 1, g->y + r); y++)
        for (int x = imax(0, g->x - r); x <= imin(BM - 1, g->x + r); x++) {
            int d = 3 * soa_hex_distance(x, y, g->x, g->y);
            if (d > b->vis) continue;
            int hs = hex_side(b, x, y);
            if (hs < 0) hs = 0;
            if (ally(hs, g->side)) continue;
            double S = 0;                                   /* a hidden stack counts 0 (37B6h): */
            if (!b->hidden[y][x])                           /* a bold group may go for it */
                for (int i = 0; i < b->nu; i++)
                    if (b->u[i].alive && b->u[i].placed && b->u[i].x == x && b->u[i].y == y) S += b->u[i].hits;
            double r1 = rnd(b), r2 = rnd(b), r3 = rnd(b);      /* all three are drawn */
            double E = S * (0.75 + r3 * 0.5);
            int better = cautious ? E < bestS : E > bestS;
            if (d - bestD < r1 * r2 * 5 && better) {
                bestD = d; *tx = x; *ty = y; bestS = S;
            }
        }
    return bestD <= 950;
}


/* 5897h-59F6h: what a move costs each unit of the group: the moves, stamina (3 x the
   share of its moves used), an entrenchment (and with it a dispersal), and on a forced
   march morale (10 x the share of its own movement). */
static void move_costs(soa_battle *b, group *g, int spent, int budget, int force)
{
    for (int i = 0; i < g->n; i++) {
        bunit *u = &b->u[g->idx[i]];
        u->moves = imax(0, u->moves - spent);
        u->stamina = imax(1, soa_cint(u->stamina - 3.0 * spent / imax(1, budget)));
        if (u->status & 1) u->status &= ~3;
        if (force) u->morale = imax(1, soa_cint(u->morale - 10.0 * spent / imax(1, stat(b, u, 5))));
    }
}

static void destination(soa_battle *b, const group *g, int G, int tx, int ty, int d, int *gxp, int *gyp);

/* ThreatEstimate (B03Bh): how exposed the group is. Its cover from direction dir
   (0: none), then every stack within 1 + G/3 hexes, by its strength (FN STACKPTS)
   over distance + 1: friends add (G + 5) each, enemies (8 - G) x 5, or, for a group
   running away, take off 10 G. */
static int threat_estimate(soa_battle *b, const group *g, int G, int dir, int flee)
{
    b->face = dir;                                        /* B04Dh: as from elevation 2 */
    int cover = cover_at(b, g->x, g->y, 2, dir, 0);
    double acc = (5.0 - cover + G) * 1000;
    int r = soa_cint(1 + G / 3.0);
    for (int y = imax(0, g->y - r); y <= imin(BM - 1, g->y + r); y++)
        for (int x = imax(0, g->x - r); x <= imin(BM - 1, g->x + r); x++) {
            int hs = hex_side(b, x, y);
            if (hs < 0) continue;
            double sp = (double)stack_points(b, x, y) / (soa_hex_distance(x, y, g->x, g->y) + 1);
            if (ally(hs, g->side)) acc += (G + 5) * sp;
            else if (flee) acc -= 10.0 * G * sp;
            else acc += (8 - G) * 5.0 * sp;
        }
    return soa_cint(acc / 1000);
}

/* MoveUnits for the computer (5159h-5AC1h). Step by step toward the destination,
   re-aimed now and then (a quarter of the steps look for a new target). A step's
   direction wobbles more with each failed try (20 at most); the way just come is
   barred, and early in the hex's orders the two ways beside it too. A frightened
   group (20 - 30 RND above its morale) runs instead, and off the map if it reaches
   the edge. Stepping into an enemy hex is an attack. */
static int threat_estimate(soa_battle *b, const group *g, int G, int dir, int flee);
static void ai_move(soa_battle *b, group *g, int G, int mor, int force, int tx, int ty, int reach,
                    int all_dug_in, int early, int threat)
{
    int s = g->side, k = group_k(b, g);
    int budget = group_moves(b, g);
    if (force) budget = soa_cint(budget * 1.5);
    int spent = 0, blocked[7] = { 0 }, nblocked = 0, flee = 0;
    for (;;) {
        if (rnd(b) < 0.25) find_target(b, g, G < 5, &tx, &ty);           /* 51A9h */
        int d = 3 * soa_hex_distance(g->x, g->y, tx, ty);
        int gx, gy;
        destination(b, g, G, tx, ty, d, &gx, &gy);
        if (20 - rnd(b) * 30 > mor) {                                      /* 51D5h */
            if (!flee && ally(s, 3)) say(b, "Units Retreating.");
            flee = 1;
        }
        if (!flee && d <= reach * 0.5 && d > 0 && !all_dug_in) break;     /* in range: stay */
        int dir = 0, tries = 0;
        while (tries < 20 && (dir == 0 || blocked[dir])) {                /* 52B0h */
            int d0 = losdir(b, g->x, g->y, gx, gy);
            dir = soa_cint(d0 + 12 + (0.5 - rnd(b)) * tries / 3) % 6;
            if (dir == 0) dir = 6;
            if (G + 12 >= d && d > 0 && flee) dir = opposite(dir);
            tries++;
        }
        if (tries >= 20 || nblocked > 3 || budget <= spent) break;
        int nx, ny;
        if (!neighbour(g->x, g->y, dir, &nx, &ny)) {
            if (flee) {                                                    /* 5847h: gone */
                for (int i = 0; i < g->n; i++) b->u[g->idx[i]].placed = 0;
                say(b, "%s units leave the field.", b->s->bset.name[s]);
                return;
            }
            blocked[dir] = 1; nblocked++; continue;
        }
        int c = step_cost(b, g->x, g->y, dir, k, &nx, &ny);
        int hs = hex_side(b, nx, ny);
        int hostile = hs >= 0 && !ally(hs, s);
        if (c < 0 || (flee && hostile)) { blocked[dir] = 1; nblocked++; continue; }
        if (!hostile && hs >= 0 && hex_weight(b, nx, ny) + group_weight(b, g) > STACK_LIMIT) {
            blocked[dir] = 1; nblocked++; continue;
        }
        if (G + 10 > d && d > 0 && !flee) {                               /* 5682h */
            group there = *g; there.x = nx; there.y = ny;
            int t2 = threat_estimate(b, &there, G, opposite(dir), 0);
            if (t2 < threat - 5 * (early ? 1 : 2)) { blocked[dir] = 1; nblocked++; continue; }
            threat = t2;
        }
        spent += c;
        if (hostile) {                                                     /* contact: attack */
            move_costs(b, g, spent, budget, force);
            b->contact = 1 + (budget - spent > 2) + (budget - spent > 4);
            melee(b, g, nx, ny, dir, 0);
            b->contact = 0;
            return;
        }
        for (int i = 0; i < g->n; i++) { bunit *u = &b->u[g->idx[i]]; u->x = nx; u->y = ny; }
        on_top(b, g->idx, g->n);
        int ox = g->x, oy = g->y;
        g->x = nx; g->y = ny; b->face = opposite(dir);
        spot_around(b, s, nx, ny);                                         /* 5711h */
        spotting(b, ox, oy); spotting(b, nx, ny);                          /* MoveStack */
        for (int i = 1; i <= 6; i++) blocked[i] = 0;                       /* 575Eh */
        nblocked = 0;
        if (early) { blocked[opposite(dir % 6 + 1)] = 1; blocked[opposite(dir == 1 ? 6 : dir - 1)] = 1; }
        blocked[opposite(dir)] = 1;
    }
    move_costs(b, g, spent, budget, force);
}

static void ai_group(soa_battle *b, group *g)
{
    int s = g->side;
    /* 468Fh: caution */
    int own = b->hitsnow[s] + b->hitsnow[(s + 2) & 3], own0 = b->hits0[s] + b->hits0[(s + 2) & 3];
    int en = b->hitsnow[(s + 1) & 3] + b->hitsnow[(s + 3) & 3], en0 = b->hits0[(s + 1) & 3] + b->hits0[(s + 3) & 3];
    int ownpct = soa_cint(own * 100.0 / imax(1, own0)), enpct = soa_cint(en * 100.0 / imax(1, en0));
    int adj = soa_cint((enpct - ownpct) / 5.0 - b->turn / 2);
    int mor = group_morale(b, g);
    /* 46F6h: the side's strategy, less for high morale, more when losing, plus the
       units' field 2; a light group is more careful */
    int G = soa_cint(b->caution[s] - mor / 50.0 + adj + stat(b, &b->u[g->idx[0]], 2));
    int wgt = group_weight(b, g);
    if (wgt < STACK_LIMIT * 0.5) G += 3;
    if (wgt < STACK_LIMIT * 0.25) G += 3;
    if (wgt < STACK_LIMIT / 10.0) G += 4;
    G = clampi(G, -10, 20);
    (void)ownpct;

    int tx = 12, ty = 12;
    int found = find_target(b, g, G < 5, &tx, &ty);   /* 478Eh: a bold group seeks the weakest */

    /* 4812h-4870h: monsters in a city that isn't the enemy's loot it or kill people */
    {
        int c = b->s->bset.city;
        int town = c >= 0 && c <= 19 && b->s->v10[ROW_STATUS][c] < 300
                   && town_size(b, g->x, g->y, 6, 6, 0) > 0;
        double r = rnd(b);
        if (r * 100 > 35 && town && group_all_types(b, g, 100, 109)) { monsters_loot(b, g); return; }
        if (c >= 0 && c <= 19) {
            double r2 = rnd(b);
            if (r2 * 100 > 50 && b->s->population[c] > 50 && town && group_all_types(b, g, 100, 117)) {
                monsters_kill(b, g); return;
            }
        }
    }
    if (!found) return;
    int dist = soa_hex_distance(g->x, g->y, tx, ty);
    int d = 3 * dist;

    int gx, gy;
    destination(b, g, G, tx, ty, d, &gx, &gy);

    /* 47C2h: close to the target, how exposed is the group here? */
    int T = (G + 10 > d && d > 0) ? threat_estimate(b, g, G, 0, 0) : 0;
    int supplied = 0;
    {   /* 47EBh: a missile group (all with a long range, 2+ moves) tops up first */
        int ml = 29999, mv = 29999;
        for (int i = 0; i < g->n; i++) { ml = imin(ml, stat(b, &b->u[g->idx[i]], 16)); mv = imin(mv, b->u[g->idx[i]].moves); }
        if (ml > 0 && mv >= 2) { supply_units(b, g->idx, g->n, 5, 1, NULL); supplied = 1; }
    }
    {   /* 4873h: threatened with the enemy close: dig in (needs half the moves left and
           no entrenchment or dispersal yet) */
        int can = 1;
        for (int i = 0; i < g->n; i++) {
            bunit *u = &b->u[g->idx[i]];
            if (u->moves < stat(b, u, 5) * 0.5 || (u->status & 3)) can = 0;
        }
        if (G * 2 - 10 * supplied < T && d > 0 && d <= G * 0.5 + 5 && can) {
            entrench_units(b, g->idx, g->n);
            return;
        }
    }
    /* 4D22h / 4918h: casters work their spells before anything else */
    if (ai_cast(b, g, 1, tx, ty, mor)) return;
    /* 4918h: Reach = the shortest short range + 0-(5 + G/2). A group that can supply
       (every unit has a long range, 2+ moves) and is armed fires if the target is within
       Reach; FireCommand then aims at the strongest stack in sight (WantWeak 0), as long
       as it is within the group's shortest long range. */
    int minshort = 29999, minlong = 29999, armed = 1, mv = 29999;
    for (int i = 0; i < g->n; i++) {
        bunit *u = &b->u[g->idx[i]];
        minshort = imin(minshort, stat(b, u, 14));
        minlong = imin(minlong, stat(b, u, 16));
        mv = imin(mv, u->moves);
        if (u->ammo < 1) armed = 0;
    }
    int reach = soa_cint(minshort + rnd(b) * (5 + G * 0.5));
    if (minlong > 0 && mv >= 2 && armed && reach >= d && d > 0) {
        int fx, fy;
        find_target(b, g, 0, &fx, &fy);
        int range = imax(0, soa_hex_distance(g->x, g->y, fx, fy) * 3 - 1);
        if (range > 0 && range <= minlong && fire(b, g, fx, fy)) return;
    }
    if (dist == 1) {   /* adjacent and no shot: attack */
        melee(b, g, tx, ty, dir_toward(g->x, g->y, tx, ty), 0);
        return;
    }
    /* 49E3h: a forced march if the group is fresh enough (stamina) and able (morale
       50+, nearly full moves) */
    int stam = 0, can_force = 1, dug_in = 1;
    for (int i = 0; i < g->n; i++) {
        bunit *u = &b->u[g->idx[i]];
        stam += u->stamina;
        if (u->morale < 50 || u->moves < stat(b, u, 5) * 0.9) can_force = 0;
        if (!(u->status & 1)) dug_in = 0;
    }
    int force = 50 + rnd(b) * 50 <= (double)stam / g->n && can_force;
    (void)gx; (void)gy;
    ai_move(b, g, G, mor, force, tx, ty, reach, dug_in, b->attempts < 2, T);
}

static void destination(soa_battle *b, const group *g, int G, int tx, int ty, int d, int *gxp, int *gyp)
{
    int s = g->side;
    /* 391Eh: where to head, a blend of target and the map centre */
    /* In a city the defenders (the enemy in its own city, you and your ally in yours)
       hold toward the centre as caution rises; attackers close in only on a target
       within 15 - G/2 thirds of a hex. In the open the same reach applies. */
    int gx = tx, gy = ty;   /* 47A2h: far away, head straight for it */
    int c = b->s->bset.city, near = d > 0 && d < 15 - G * 0.5;
    if (!(G + 10 > d && d > 0)) { /* keep the target */ }
    else if (c >= 0 && c <= 19) {
        gx = 12; gy = 12;
        int status = b->s->v10[ROW_STATUS][c];
        int defending = (!ally(s, 3) && status >= 300) || (ally(s, 3) && status < 300);
        if (defending) {
            if (G < 10) { gx = soa_cint(((10 - G) * tx + 12.0 * G) / 10); gy = soa_cint(((10 - G) * ty + 12.0 * G) / 10); }
        } else if (near) {
            gx = soa_cint(((15 - G) * tx + (G * 12.0 + 60)) / 20); gy = soa_cint(((15 - G) * ty + (G * 12.0 + 60)) / 20);
        }
    } else if (near) {
        if (G > 5) { gx = soa_cint(((15 - G) * tx + (G * 12.0 - 60)) / 10); gy = soa_cint(((15 - G) * ty + (G * 12.0 - 60)) / 10); }
        else { gx = tx; gy = ty; }
    } else { gx = 12; gy = 12; }
    gx = clampi(gx, 0, BM - 1); gy = clampi(gy, 0, BM - 1);
    *gxp = gx; *gyp = gy;
}

static void ai_side(soa_battle *b, int side)
{
    /* 335Ch: outward from the centre (12, 12), one quarter at a time: SE, SW, NW, NE;
       each hex gets two visits in a row, so two groups can leave it */
    for (int q = 0; q < 4; q++)
        for (int yy = 0; yy < BM; yy++)
            for (int xx = 0; xx < BM; xx++)
                for (int pass = 0; pass < 2; pass++) {
                int y = q < 2 ? 12 + yy : 11 - yy;
                int x = (q == 0 || q == 3) ? 12 + xx : 11 - xx;
                if (x < 0 || y < 0 || x >= BM || y >= BM) continue;
                /* 346Eh: a group = units of this side in the hex sharing field 2, with moves */
                group g; g.n = 0; g.x = x; g.y = y; g.side = side;
                int key = -9999, sp = 0;
                for (int i = 0; i < b->nu; i++) {
                    bunit *u = &b->u[i];
                    if (!u->alive || !u->placed || u->side != side || u->x != x || u->y != y || u->moves < 1) continue;
                    if (key == -9999) key = stat(b, u, 2);
                    if (stat(b, u, 2) != key) continue;
                    sp += stat(b, u, 6) * figures(b, u);
                    if (g.n && sp > STACK_LIMIT) break;
                    g.idx[g.n++] = i;
                }
                if (!g.n) continue;
                b->attempts = pass;
                ai_group(b, &g);
                if (b->ended) return;
            }
}

static int alliance_alive(const soa_battle *b, int side)
{
    for (int i = 0; i < b->nu; i++) if (b->u[i].alive && b->u[i].placed && ally(b->u[i].side, side)) return 1;
    return 0;
}

/* ---------------- running a battle ---------------- */

static int load_map(soa_battle *b, const char *dir, const char *name)
{
    char path[512];
    int ok = 0;
    for (int pass = 0; pass < 6 && !ok; pass++) {
        char fn[64];
        snprintf(fn, sizeof fn, "%s.HTZ", name);
        for (char *p = fn; *p; p++) {
            if (pass % 3 == 1 && *p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
            if (pass % 3 == 2 && *p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
        }
        snprintf(path, sizeof path, "%s/%s%s", dir, pass < 3 ? "TERRAIN/" : "", fn);
        FILE *fp = fopen(path, "rb");
        if (!fp) { snprintf(path, sizeof path, "%s/%s%s", dir, pass < 3 ? "terrain/" : "", fn); fp = fopen(path, "rb"); }
        if (!fp) continue;
        unsigned char buf[7 + 4608];
        size_t n = fread(buf, 1, sizeof buf, fp);
        fclose(fp);
        if (n < sizeof buf || buf[0] != 0xFD) continue;
        for (int i = 0; i < 4 * BM * BM; i++) {
            int v = buf[7 + 2 * i] | (buf[8 + 2 * i] << 8);
            if (v > 0x7fff) v -= 0x10000;
            b->map[i / (BM * BM)][(i / BM) % BM][i % BM] = v;
        }
        ok = 1;
    }
    return ok ? 0 : -1;
}

/* 065Eh-0B6Fh: a city's walls and buildings follow its Structure and Fortification levels */
static void city_features(soa_battle *b)
{
    int c = b->s->bset.city;
    if (c < 0 || c >= SOA_CITIES) return;
    int st = b->s->t[T_DEVEL][SEC_STRUCT][c], fo = b->s->t[T_DEVEL][SEC_FORT][c];
    for (int l = 1; l < 4; l++)
        for (int y = 0; y < BM; y++)
            for (int x = 0; x < BM; x++) {
                int *cell = &b->map[l][y][x], t, a, bb;
                cell_split(*cell, &t, &a, &bb);
                int low = a + (bb << 4);
                if (t == 8) *cell = 0x800 + (int)floor(fo / 5.0);
                else if (t == 18) *cell = fo < 1 ? 0 : ((18 - (fo < 3) - (fo < 6)) << 8) + low;
                else if (t == 17) *cell = fo < 2 ? 0 : ((17 - (fo < 5) - (fo < 8)) << 8) + low;
                else if (t == 16) *cell = fo < 4 ? 0 : ((16 - (fo < 7) - (fo < 10)) << 8) + low;
                else if (t == 6) {
                    static const int need[5] = { 5, 4, 3, 2, 0 }, div10[5] = { 10, 7, 5, 3, 2 }, top[5] = { 2, 3, 3, 4, 4 };
                    if (a > 4) continue;
                    if (st < need[a]) { *cell = 0; continue; }
                    *cell = 0x600 + clampi(soa_cint(st / (double)div10[a]), 0, top[a]);
                }
            }
}

/* ---------------- running a battle (0B6Fh-3438h) ---------------- */

soa_battle *soa_battle_begin(soa_state *s, const soa_data *d, const soa_io *io, int human_side)
{
    soa_battle *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->s = s; b->d = d; b->io = io;
    b->human = human_side;
    soa_battle_setup *bs = &s->bset;
    snprintf(b->map_name, sizeof b->map_name, "%s", bs->map[0] ? bs->map : "Plain");
    if (load_map(b, d->dir, b->map_name)) {
        soa_debugf(io, "battle map %s.HTZ not found, using PLAIN", b->map_name);
        snprintf(b->map_name, sizeof b->map_name, "Plain");
        if (load_map(b, d->dir, "PLAIN")) { free(b); return NULL; }
    }
    city_features(b);
    b->vis = bs->visibility > 0 ? bs->visibility : 24;
    for (int sd = 0; sd < 4; sd++) {
        b->caution[sd] = bs->caution[sd];
        b->radius[sd] = bs->radius[sd] ? bs->radius[sd] : 6;
        b->weight[sd] = bs->weight[sd] ? bs->weight[sd] : 100;
    }
    for (int e = 0; e < bs->n; e++) bs->e[e].done = 0;
    say(b, "BATTLE on %s: %s", b->map_name, bs->name[3]);
    b->turn = 0;
    for (int sd = 0; sd < 4; sd++) deploy_side(b, sd);
    score(b);
    b->turn = 1;
    b->side = -1;
    return b;
}

void soa_battle_free(soa_battle *b) { free(b); }

static void check_end(soa_battle *b)
{
    if (!alliance_alive(b, 1) || !alliance_alive(b, 0)) b->ended = 1;
    if (b->turn > 24) b->ended = 1;
}

static void retreat_side(soa_battle *b, int s);
static int pct_effective(const soa_battle *b, int s1, int s2);
static int soa_battle_side_score(const soa_battle *b, int s);

/* 3098h-335Bh: before side 0 (the main enemy) moves, it may give up or claim the
   victory. Its score is adjusted in its favour early in the battle and when it is
   defending its own city. */
static void computer_quit_check(soa_battle *b)
{
    int s = b->side, al = (s + 2) & 3;
    if (s != 0) return;
    int score_now = soa_battle_side_score(b, s);
    int own = pct_effective(b, s, al), en = pct_effective(b, (s + 1) & 3, (s + 3) & 3);
    double w = b->weight[s] + b->weight[al], adj = score_now;
    if (b->turn < 8) adj += (8 - b->turn) * w * 0.125;
    int c = b->s->bset.city;
    int status = c >= 0 && c < SOA_CITIES ? b->s->v10[ROW_STATUS][c] : 400;
    if (status >= 300 && status < 400) adj += w * 0.5;
    if (((own < en * 0.5 && own < 10) || (b->s->bset.quit_turn <= b->turn && adj < 0)) && score_now < 0) {
        int go = 1;
        if (b->asked < 1 && b->human >= 0 && b->io && b->io->menu) {   /* 3282h: ask once */
            static const char *const yn[2] = { "Yes", "No" };
            say(b, "QUIT?  The enemy is defeated!");
            if (b->io->menu(b->io->user, 2, yn) != 0) { go = 0; b->asked++; }
        }
        if (go) { retreat_side(b, s); b->ended = 1; return; }
    }
    if ((score_now >= b->weight[s] && (en < 50 || b->turn >= 8))
        || (score_now >= b->weight[s] * 0.5 && en < 10)) {      /* 3318h */
        say(b, "You are defeated by the enemy!");
        b->quit = 1;
        b->ended = 1;
    }
}

static void finish_side(soa_battle *b)
{
    if (b->side >= 0) recover_side(b, b->side);
    check_end(b);
}

/* runs computer sides until the human side is to move (returns 1) or the battle is over (0) */
static void place_pending(soa_battle *b);

int soa_battle_advance(soa_battle *b)
{
    soa_battle_setup *bs = &b->s->bset;
    place_pending(b);                            /* any not placed by hand */
    while (!b->ended) {
        int next = b->side + 1;
        if (next > 3) {
            next = 0;
            b->turn++;
            check_end(b);
            if (b->ended) break;
        }
        b->side = next;
        if (!bs->name[b->side][0]) continue;
        b->opened[b->side] = 0;
        deploy_side(b, b->side);
        spot_all(b);                                   /* Recovery's spotting (2ACFh) */
        score(b);
        if (b->side == b->human) return 1;
        computer_quit_check(b);
        if (b->ended) break;
        ai_side(b, b->side);
        finish_side(b);
    }
    return 0;
}

static void place_pending(soa_battle *b)      /* any still waiting go in at random */
{
    for (int i = 0; i < b->nu; i++)
        if (b->u[i].pending) soa_battle_deploy(b, i, 1, 0, 0);
}

int soa_battle_end_turn(soa_battle *b)
{
    if (b->ended) return 0;
    place_pending(b);
    finish_side(b);
    return soa_battle_advance(b);
}

/* AutoMV: the computer plays the rest of the human side's turn with this strategy
   (0 Fanatic, 1 Attack, 2 Moderate, 3 Defense) */
void soa_battle_automove(soa_battle *b, int strategy)
{
    if (b->ended || b->side < 0) return;
    place_pending(b);
    b->caution[b->side] = 5 * clampi(strategy, 0, 3);
    ai_side(b, b->side);
}

static int pct_effective(const soa_battle *b, int s1, int s2)
{
    return soa_cint((double)(b->hitsnow[s1] + b->hitsnow[s2]) / imax(1, b->hits0[s1] + b->hits0[s2]) * 100);
}

/* Quit (1039h): 0 = not allowed yet ("You cannot QUIT until Turn n"), 1 = it would be a
   retreat, 2 = an ordinary quit. A retreat is leaving in the first 7 turns while the
   enemy still stands at 10% or more; it is refused before the quit turn unless your own
   side is already wiped out. */
int soa_battle_can_quit(const soa_battle *b)
{
    int s = b->side < 0 ? 3 : b->side;
    int own = pct_effective(b, s, (s + 2) & 3), enemy = pct_effective(b, (s + 1) & 3, (s + 3) & 3);
    if (b->turn < 8 && enemy >= 10) {
        if (own > 0 && b->s->bset.quit_turn > b->turn) return 0;
        return 1;
    }
    return 2;
}

/* 11B1h: a retreat. Your side's and your ally's victory points are halved, and each enemy
   is scored as if it had held the field: its own hits, plus any lead it has in strength. */
void soa_battle_quit(soa_battle *b)
{
    int how = soa_battle_can_quit(b);
    if (how == 0) return;
    score(b);
    if (how == 1) {
        say(b, "RETREAT from Battle.");
        retreat_side(b, b->side < 0 ? 3 : b->side);
    } else b->quit = 1;
    b->ended = 1;
}

static void retreat_side(soa_battle *b, int s)
{
    {
        int al = (s + 2) & 3, e1 = (s + 1) & 3, e3 = (s + 3) & 3;
        b->vp[s] = soa_cint(b->vp[s] * 0.5);
        b->vp[al] = soa_cint(b->vp[al] * 0.5);
        double ratio = (double)(b->hits0[s] + b->hits0[al]) / imax(1, b->hits0[e1] + b->hits0[e3]);
        double factor = ratio > 0.5 ? ratio * 2 : 1.0;   /* RT 3F ABh 01: ratio * 2^1 */
        double enf = (double)(b->hitsnow[e1] + b->hitsnow[e3]) / imax(1, b->hits0[e1] + b->hits0[e3]);
        double ownf = (double)(b->hitsnow[s] + b->hitsnow[al]) / imax(1, b->hits0[s] + b->hits0[al]);
        double adv = enf > ownf ? (enf - ownf) * factor : 0;
        double late = 1 - (b->turn - 16) * 0.03125;
        b->vp[e1] = soa_cint(((double)b->hitsnow[e1] * late / imax(1, b->hits0[e1]) + adv) * b->weight[e1] * 0.5);
        b->vp[e3] = soa_cint(((double)b->hitsnow[e3] * late / imax(1, b->hits0[e3]) + adv) * b->weight[e3] * 0.5);
        b->quit = 2;
    }
}

int soa_battle_result_get(soa_battle *b, soa_battle_result *res)
{
    if (b->quit != 2) score(b);
    memset(res, 0, sizeof *res);
    for (int sd = 0; sd < 4; sd++) { res->vp[sd] = b->vp[sd]; res->hits0[sd] = b->hits0[sd]; res->hits[sd] = b->hitsnow[sd]; }
    res->score = soa_battle_side_score(b, 3);
    res->turns = b->turn > 24 ? 24 : b->turn;
    for (int i = 0; i < b->nu && res->n < MAXU; i++) {
        bunit *u = &b->u[i];
        if (u->side != 3) continue;
        res->type[res->n] = u->type;
        res->hits_left[res->n] = u->alive ? u->hits : 0;
        res->n++;
    }
    say(b, "Battle over after %d turns: %s (%d)", res->turns, soa_victory_name(res->score), res->score);
    return b->ended;
}

int soa_battle_run(soa_state *s, const soa_data *d, const soa_io *io, soa_battle_result *res)
{
    soa_battle *b = soa_battle_begin(s, d, io, -1);
    if (!b) return -1;
    soa_battle_advance(b);
    if (res) soa_battle_result_get(b, res);
    free(b);
    return 0;
}

/* ---------------- queries and orders for a front end ---------------- */

void soa_battle_get_info(const soa_battle *b, soa_battle_info *in)
{
    memset(in, 0, sizeof *in);
    in->turn = b->turn; in->side = b->side; in->human_side = b->human; in->ended = b->ended;
    in->visibility = b->vis; in->quit_turn = b->s->bset.quit_turn; in->can_quit = soa_battle_can_quit(b);
    for (int sd = 0; sd < 4; sd++) {
        in->vp[sd] = b->vp[sd]; in->hits[sd] = b->hitsnow[sd]; in->hits0[sd] = b->hits0[sd];
        in->bless[sd] = b->bless[sd]; in->prayer[sd] = b->prayer[sd]; in->gold[sd] = b->s->bset.gold[sd];
        in->army[sd] = b->s->bset.name[sd];
    }
    in->map = b->map_name;
    in->units = b->nu;
}

int soa_battle_unit(const soa_battle *b, int i, soa_bunit_info *o)
{
    if (i < 0 || i >= b->nu) return -1;
    const bunit *u = &b->u[i];
    memset(o, 0, sizeof *o);
    o->type = u->type; o->side = u->side; o->x = u->x; o->y = u->y; o->alive = u->alive && u->placed;
    o->icon = stat(b, u, 19);
    o->hits = u->hits; o->max_hits = stat(b, u, 1); o->men = figures(b, u);
    o->moves = u->moves; o->max_moves = stat(b, u, 5);
    o->stamina = u->stamina; o->morale = u->morale; o->ammo = u->ammo; o->status = u->status;
    int rank = stat(b, u, 18);
    o->cls = rank >> 8; o->level = rank & 127;
    o->spells = soa_spells_known(b->s, u->type, u->ammo);
    o->can_cast = o->cls >= 8 && o->cls <= 10 && (u->status & 4) && o->spells > 0 && u->moves >= o->max_moves / 2;
    o->can_fire = can_fire(b, u) && u->moves >= 2;
    o->range_short = stat(b, u, 14); o->range_medium = stat(b, u, 15); o->range_long = stat(b, u, 16);
    o->name = b->s->f.name[u->type];
    return 0;
}

int soa_battle_units_at(const soa_battle *b, int x, int y, int *out, int max)
{
    int n = 0;
    for (int i = 0; i < b->nu && n < max; i++)
        if (b->u[i].alive && b->u[i].placed && b->u[i].x == x && b->u[i].y == y) out[n++] = i;
    stack_sort(b, out, n);
    return n;
}

int soa_battle_cell(const soa_battle *b, int layer, int x, int y)
{
    if (layer < 0 || layer > 3 || x < 0 || y < 0 || x >= BM || y >= BM) return 0;
    return b->map[layer][y][x];
}

int soa_battle_elevation(const soa_battle *b, int x, int y)
{
    if (x < 0 || y < 0 || x >= BM || y >= BM) return 0;
    return elevation(b, x, y);
}

const char *soa_terrain_name(int layer, int type)
{
    static const char *const base[6] = { "Water", "Plain", "Rough", "Hill", "Mtn", "Top" };
    static const char *const feat[24] = { "", "Brush", "Forest", "Mud", "Sand", "Ice", "Town", "Fort", "VPts", "City",
        "", "Trail", "Path", "Road", "", "", "Entrnch", "Sh.Wall", "Wall", "Block", "Current", "Stream", "Brook", "River" };
    if (layer == 0) return type >= 0 && type < 6 ? base[type] : "";
    return type >= 0 && type < 24 ? feat[type] : "";
}

static int pick_group(const soa_battle *b, const int *units, int n, group *g)
{
    if (b->ended || n <= 0 || n > MAXU) return SOA_BERR_NO_UNITS;
    g->n = 0;
    for (int i = 0; i < n; i++) {
        int k = units[i];
        if (k < 0 || k >= b->nu) return SOA_BERR_NO_UNITS;
        const bunit *u = &b->u[k];
        if (!u->alive || !u->placed || u->side != b->side) return SOA_BERR_NOT_YOURS;
        if (g->n && (u->x != g->x || u->y != g->y)) return SOA_BERR_NOT_TOGETHER;
        if (!g->n) { g->x = u->x; g->y = u->y; g->side = u->side; }
        g->idx[g->n++] = k;
    }
    return 0;
}

/* cost to step the units one hex in direction dir: >0 cost, -1 blocked, -2 water, -3 enemy */
int soa_battle_step_cost(const soa_battle *b, const int *units, int n, int dir)
{
    group g;
    if (pick_group(b, units, n, &g)) return -1;
    int nx, ny;
    int c = step_cost(b, g.x, g.y, dir, group_k(b, &g), &nx, &ny);
    if (c < 0) return c;
    int hs = hex_side(b, nx, ny);
    if (hs >= 0 && !ally(hs, g.side)) return -3;
    return c;
}

int soa_battle_step_cost_from(const soa_battle *b, const int *units, int n, int x, int y, int dir)
{
    group g;
    if (pick_group(b, units, n, &g)) return -1;
    int nx, ny;
    int c = step_cost(b, x, y, dir, group_k(b, &g), &nx, &ny);
    if (c < 0) return c;
    int hs = hex_side(b, nx, ny);
    if (hs >= 0 && !ally(hs, g.side)) return -3;
    return c;
}

/* Move (5159h): walk the units along dirs[] (1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW). A step is
   allowed while the moves spent so far are below the budget (the smallest moves left,
   x1.5 when forced). Force march costs morale. Returns the number of steps taken or an error. */
int soa_battle_move(soa_battle *b, const int *units, int n, const int *dirs, int ndirs, int force)
{
    group g;
    int err = pick_group(b, units, n, &g);
    if (err) return err;
    int k = group_k(b, &g);
    int budget = group_moves(b, &g);
    if (budget <= 0) return SOA_BERR_NO_MOVES;
    if (force) budget = soa_cint(budget * 1.5);
    int sp = 0;
    for (int i = 0; i < g.n; i++) { bunit *u = &b->u[g.idx[i]]; sp += soa_cint((double)stat(b, u, 6) * stat(b, u, 0) * u->hits / imax(1, stat(b, u, 1))); }
    int spent = 0, steps = 0;
    for (int s = 0; s < ndirs && spent < budget; s++) {
        int nx, ny;
        int c = step_cost(b, g.x, g.y, dirs[s], k, &nx, &ny);
        if (c < 0) { if (!steps) return c == -2 ? SOA_BERR_WATER : SOA_BERR_BLOCKED; break; }
        int hs = hex_side(b, nx, ny);
        if (hs >= 0 && !ally(hs, g.side)) { if (!steps) return SOA_BERR_ENEMY; break; }
        if (hs >= 0 && stack_points(b, nx, ny) + sp > STACK_LIMIT) { if (!steps) return SOA_BERR_STACK; break; }
        for (int i = 0; i < g.n; i++) { bunit *u = &b->u[g.idx[i]]; u->x = nx; u->y = ny; }
        on_top(b, g.idx, g.n);
        int ox = g.x, oy = g.y;
        g.x = nx; g.y = ny; b->face = opposite(dirs[s]);
        spot_around(b, g.side, nx, ny);
        spotting(b, ox, oy); spotting(b, nx, ny);
        spent += c; steps++;
    }
    move_costs(b, &g, spent, budget, force);
    return steps;
}

int soa_battle_fire(soa_battle *b, const int *units, int n, int tx, int ty)
{
    group g;
    int err = pick_group(b, units, n, &g);
    if (err) return err;
    if (tx < 0 || ty < 0 || tx >= BM || ty >= BM) return SOA_BERR_RANGE;
    int hs = hex_side(b, tx, ty);
    if (hs < 0 || ally(hs, g.side)) return SOA_BERR_NO_TARGET;
    int range = imax(0, soa_hex_distance(g.x, g.y, tx, ty) * 3 - 1), any = 0;
    for (int i = 0; i < g.n; i++) {
        bunit *u = &b->u[g.idx[i]];
        if (can_fire(b, u) && u->moves >= 2 && range <= stat(b, u, 16)) any = 1;
    }
    if (!any) return SOA_BERR_RANGE;
    if (height_blocked(b, tx, ty, elevation(b, tx, ty), g.x, g.y, elevation(b, g.x, g.y))) return SOA_BERR_LINE;
    fire(b, &g, tx, ty);
    return 0;
}

/* Attack: the group steps into the enemy hex (paying the step) and the menu offers
   None, Hand, and Charge with more than 2 moves left after the step, Overrun with more
   than 4 (5A95h, 9DF3h). None backs out again with 2 moves lost (AB00h). */
int soa_battle_attack_cap(const soa_battle *b, const int *units, int n, int dir)
{
    group g;
    if (pick_group(b, units, n, &g)) return 0;
    int nx, ny;
    if (!neighbour(g.x, g.y, dir, &nx, &ny)) return 0;
    int hs = hex_side(b, nx, ny);
    if (hs < 0 || ally(hs, g.side)) return 0;
    int budget = group_moves(b, &g);
    int c = step_cost(b, g.x, g.y, dir, group_k(b, &g), &nx, &ny);
    if (c < 0 || budget <= 0) return 0;
    return 1 + (budget - c > 2) + (budget - c > 4);
}

int soa_battle_attack(soa_battle *b, const int *units, int n, int dir, int type)
{
    group g;
    int err = pick_group(b, units, n, &g);
    if (err) return err;
    int nx, ny;
    if (!neighbour(g.x, g.y, dir, &nx, &ny)) return SOA_BERR_NO_TARGET;
    int hs = hex_side(b, nx, ny);
    if (hs < 0 || ally(hs, g.side)) return SOA_BERR_NO_TARGET;
    int cap = soa_battle_attack_cap(b, units, n, dir);
    if (!cap) return SOA_BERR_NO_MOVES;
    if (type > cap) return SOA_BERR_NO_MOVES;
    int budget = group_moves(b, &g);
    int c = step_cost(b, g.x, g.y, dir, group_k(b, &g), &nx, &ny);
    move_costs(b, &g, c, budget, 0);
    b->face = opposite(dir);
    b->contact = cap;
    melee(b, &g, nx, ny, dir, type < 1 ? -1 : type);
    b->contact = 0;
    return 0;
}

int soa_battle_attack_types(const soa_battle *b, const int *units, int n)
{
    group g;
    if (pick_group(b, units, n, &g)) return 0;
    int best = 3;
    for (int i = 0; i < g.n; i++) {
        const bunit *u = &b->u[g.idx[i]];
        int mv = stat(b, u, 5), cls = stat(b, u, 18) >> 8;
        int mounted = cls == 2 || cls == 3 || cls == 5 || cls == 7 || cls == 8 || (stat(b, u, 19) & 0x80);
        int t = 0;
        if (u->moves >= 1) t = 1;
        if (u->moves >= mv / 2) t = 2;
        if (u->moves >= mv * 3 / 4 && mounted) t = 3;
        best = imin(best, t);
    }
    return best;
}

int soa_battle_entrench(soa_battle *b, const int *units, int n)
{
    group g;
    int err = pick_group(b, units, n, &g);
    if (err) return err;
    for (int i = 0; i < g.n; i++)
        if (b->u[g.idx[i]].moves < stat(b, &b->u[g.idx[i]], 5) / 2) return SOA_BERR_NO_MOVES;
    entrench_units(b, g.idx, g.n);
    return 0;
}

int soa_battle_supply(soa_battle *b, const int *units, int n, int commit, double *cost)
{
    group g;
    int err = pick_group(b, units, n, &g);
    if (err) return err;
    return supply_units(b, g.idx, g.n, 9, commit, cost);
}

int soa_battle_cast_spell(soa_battle *b, int caster, int spell, int tx, int ty)
{
    if (caster < 0 || caster >= b->nu || b->ended) return SOA_BERR_NO_UNITS;
    bunit *c = &b->u[caster];
    if (!c->alive || c->side != b->side) return SOA_BERR_NOT_YOURS;
    if (c->moves < stat(b, c, 5) / 2) return SOA_BERR_NO_MOVES;
    return soa_battle_cast(b, caster, spell, tx, ty) ? 0 : SOA_BERR_SPELL_FAILED;
}

/* DeployArea (1E9Dh): your units arrive one at a time and wait for a place: a hex in
   the entry's 5 x 5 box with room (men x field 6 + what is there, up to the stacking
   limit; nothing else is checked), random placement, or, on the first turn only, a
   delay to the next turn. A delay re-arms the whole entry (every entry of yours holds
   one unit, so that is one unit). */
int soa_battle_pending(const soa_battle *b, soa_bpending *out)
{
    if (!b) return 0;            /* (turn 0's arrive before anyone moves: 0F1Ch) */
    for (int i = 0; i < b->nu; i++) {
        const bunit *u = &b->u[i];
        if (!u->pending) continue;
        const soa_battle_entry *en = &b->s->bset.e[u->pending - 1];
        if (out) {
            out->unit = i;
            snprintf(out->name, sizeof out->name, "%s", b->s->f.name[u->type]);
            out->box_x = en->x; out->box_y = en->y;
            out->can_delay = b->turn < 2;
        }
        return 1;
    }
    return 0;
}

int soa_battle_deploy(soa_battle *b, int unit, int how, int x, int y)
{
    if (unit < 0 || unit >= b->nu || !b->u[unit].pending) return SOA_BERR_NO_UNITS;
    bunit *u = &b->u[unit];
    soa_battle_entry *en = &b->s->bset.e[u->pending - 1];
    if (how == 2) {                                        /* 1FEEh: Delay */
        if (b->turn >= 2) return SOA_BERR_RANGE;
        say(b, "Delay placement of %s", b->s->f.name[u->type]);
        en->turn = en->turn == 0 ? 2 : en->turn + 1;
        en->done = 0;
        u->pending = 0; u->alive = 0;                      /* it comes again with the entry */
        return 0;
    }
    if (how == 0) {                                        /* 20B7h: the hex picked */
        if (x < en->x || x > en->x + 4 || y < en->y || y > en->y + 4 || x < 0 || y < 0 || x >= BM || y >= BM)
            return SOA_BERR_RANGE;
        if (stat(b, u, 0) * stat(b, u, 6) + hex_weight(b, x, y) > STACK_LIMIT) return SOA_BERR_STACK;
        u->x = x; u->y = y; u->placed = 1;
        say(b, "%s placed.", b->s->f.name[u->type]);
    } else {                                               /* 1F63h: Random placement */
        say(b, "Random placement of %s", b->s->f.name[u->type]);
        place_random(b, u, en->x, en->y);
    }
    u->pending = 0;
    b->hits0[u->side] += u->hits;                          /* 22BCh */
    spotting(b, u->x, u->y);
    return 0;
}

/* ---------------- after the battle (ARAGON 6A14h-7421h) ---------------- */

/* 6A14h-7416h. ARAGON is restarted after HEXWAR and reads the outcome back: VP per side
   (889Ch), each side's "% effective" (88ACh = hits now / hits at the start), and what is
   left of each of your units. In order: the battle summary with a line per unit, totals,
   the city's fate and any treasure, a check that the ruler lived, and perhaps a free
   character for a good showing. */
void soa_battle_aftermath(soa_state *s, const soa_data *d, const soa_io *io, const soa_battle_result *r)
{
    int score = r->score;              /* CINT(VP3 - VP2 - VP0 + VP1 / 2) */
    int city = s->bset.city;
    int status = city >= 0 && city <= 19 ? s->v10[ROW_STATUS][city] : -1;   /* 76F8h */
    int killed = 0, commanders = 0;
    char line[96];

    s->battle_score = score;
    soa_textf(io, "*****   BATTLE SUMMARY   *****");          /* 748Dh */
    soa_textf(io, "Battle Score: %d points.", score);
    for (int i = 0; i < r->n; i++) {
        int t = r->type[i];
        if (t < 1 || t > SOA_LAST_UNIT || (t > 20 && t < SOA_FIRST_UNIT)) continue;
        int idx = soa_type_index(t);
        int *ds = s->f.design[idx];
        int men = s->f.types[t][TY_MEN];
        int oldL = ds[DS_LEVEL], cls = ds[DS_CLASS];
        /* 6B44h: losses grow with the hits lost, shrink with level */
        int pct = soa_cint((double)r->hits_left[i] / imax(1, s->f.types[t][TY_HITS]) * 100);
        int loss = soa_cint((0.5 + soa_rnd(s)) * (100 - pct) * men / (oldL * 2 + 150.0));
        if (score < 0) loss = clampi(soa_cint(soa_rnd(s) * (1 - score / 100.0) * loss), 0, men);
        loss = clampi(loss, 0, imax(men, 0));
        if (t < SOA_FIRST_UNIT) {                   /* 6C0Fh: any loss kills a character, */
            if (loss > 0) {                         /*        the ruler included          */
                snprintf(line, sizeof line, "%s died from wounds.", s->f.name[t]);
                commanders++;
                s->f.types[t][TY_MEN] = 0;
            } else {
                snprintf(line, sizeof line, "%.16s: ", s->f.name[t]);
            }
        } else {                                    /* 6C77h */
            s->f.types[t][TY_MEN] = men - loss;
            if (men > 0) s->f.xp[idx] *= 1.0 - (double)loss / men;
            int n = snprintf(line, sizeof line, "%d %.12s:", men - loss, s->f.name[t]);
            if (loss > 0 && n > 0) snprintf(line + n, sizeof line - (size_t)n, " %d killed", loss);
            killed += loss;
        }
        men = s->f.types[t][TY_MEN];
        if (men >= 1) {                             /* 6D6Bh: experience */
            double g = score * men * (1 + soa_rnd(s));
            if (g < 0) g = 0;
            if (t >= SOA_FIRST_UNIT) g *= 0.7;
            else if (t > 1) g *= 0.85;
            if (status >= 300) g *= 1.25;           /* fighting for an enemy city */
            s->f.xp[idx] += g;
            if (s->f.xp[idx] < 0) s->f.xp[idx] = 0;
            int per = t < SOA_FIRST_UNIT ? (cls >= 6 && cls <= 10 ? d->eq[6][cls - 5][9] : 0)
                                         : (cls >= 1 && cls <= 5 ? d->eq[6][cls][0] : 0);
            int L = per > 0 ? soa_cint(floor(s->f.xp[idx] / ((double)per * men))) : oldL;
            L = clampi(L, 0, 127);
            int dl = L - oldL;
            size_t n = strlen(line);
            if (dl > 0)                             /* 6EE6h; spell-casters below 13 learn */
                snprintf(line + n, sizeof line - n, " gains %d%s", dl,
                         L <= 12 && cls >= 8 ? " spell!" : " level.");
            else if (dl < 0)
                snprintf(line + n, sizeof line - n, " loses %d level", -dl);
            else if (loss == 0)
                snprintf(line + n, sizeof line - n, " okay.");
            ds[DS_LEVEL] = L;
        }
        soa_textf(io, "%s", line);
        soa_design_unit(s, d, t);
    }
    if (killed > 0) soa_textf(io, "     Total Men Killed: %d", killed);     /* 700Ah */
    if (commanders > 0) soa_textf(io, "     Commanders Killed: %d", commanders);

    s->gold = s->bset.gold[3];                      /* 7071h: the treasury after the battle */
    /* 71B6h: the treasure is the beaten sides' gold (sides 0 and 2), in proportion to how
       much of them was destroyed */
    double eff[4];
    for (int sd = 0; sd < 4; sd++)
        eff[sd] = r->hits0[sd] > 0 ? soa_cint((double)r->hits[sd] / r->hits0[sd] * 100) : 100;
    double treasure = 0;
    double spoils = (100 - eff[0]) * s->bset.gold[0] / 100 + (100 - eff[2]) * s->bset.gold[2] / 100;
    if (city >= 0 && city <= 19) {
        int target = s->v11[ROW_STATUS][city];      /* what the scripts said the city becomes */
        if (score >= 50) {
            if ((target < 100 && status >= 100) || (target < 300 && status >= 300)) {
                s->v10[ROW_STATUS][city] = target;
                soa_textf(io, "You have CONQUERED %s!", s->city_name[city]);
            } else if (target >= 300 && target < 400 && status < 100) {
                soa_textf(io, "Successful DEFENSE of %s!", s->city_name[city]);
            } else {
                soa_textf(io, "You have WON the battle for %s!", s->city_name[city]);
            }
            treasure = spoils;
        } else if (target >= 300 && target < 400 && status < 300 && score <= -50) {
            s->v10[ROW_STATUS][city] = target;     /* 723Ch */
            soa_textf(io, "%s has FALLEN!", s->city_name[city]);
        }
    } else if (score >= 50) {                       /* 727Dh: in open country */
        soa_textf(io, "You have WON the BATTLE!");
        treasure = spoils;
    } else if (score < -50) {
        soa_textf(io, "You have LOST the BATTLE!");
    }
    if (treasure < 32000) treasure = soa_cint(treasure);
    s->gold += treasure;
    if (treasure > 0) soa_textf(io, "You capture a treasure of %.0f GP!", treasure);

    /* drop the dead from the armies (74F5h rebuilds the map's stacks) */
    for (int a = 0; a < s->f.army_count; a++) {
        soa_army *ar = &s->f.army[a];
        int n = 0;
        for (int i = 0; i < ar->count; i++)
            if (s->f.types[ar->unit[i]][TY_MEN] > 0) ar->unit[n++] = ar->unit[i];
        ar->count = n;
    }

    /* 73DAh: the game ends if the ruler died (or has no level) */
    if (s->f.design[1][DS_LEVEL] < 1 || s->f.types[1][TY_MEN] == 0) {
        soa_game_over(s, d, io);
        return;
    }
    /* 73DFh: a good showing at a city may attract a character, free */
    double edge = score - 100;
    if (edge > soa_rnd(s) * 150 && city >= 0 && city <= 19) {
        int t = 0;
        if (soa_hire(s, d, 0, NULL, 1, 1, NULL, &t) == 0) {
            soa_textf(io, "Your good showing has attracted");
            soa_textf(io, "a Character who will serve you: %s.", s->f.name[t]);
        }
    }
}

/* ---------------- script opcodes 20-29 (ARAGON 7D91h-7F40h) ---------------- */

void soa_battle_reset(soa_state *s, int visibility, int quit_turn)
{
    soa_battle_setup *bs = &s->bset;
    int keep_city = bs->city;
    memset(bs, 0, sizeof *bs);
    bs->visibility = visibility;
    bs->quit_turn = quit_turn;
    bs->city = keep_city;
    for (int i = 0; i < 4; i++) { bs->radius[i] = 6; bs->weight[i] = 100; bs->caution[i] = 10; }
}

void soa_battle_add(soa_state *s, int side, int count, int type, int turn, int x, int y)
{
    soa_battle_setup *bs = &s->bset;
    if (bs->n >= SOA_BATTLE_ENTRIES) return;
    soa_battle_entry *e = &bs->e[bs->n++];
    e->side = side; e->count = count; e->type = type; e->turn = turn; e->x = x; e->y = y; e->done = 0;
}

/* opcode 25/26: the ruler's army joins as side 3 (26: characters only) */
void soa_battle_add_party(soa_state *s, int x, int y, int heroes_only)
{
    int a = soa_ruler_army(s);
    if (a < 0) return;
    soa_army *ar = &s->f.army[a];
    s->bset.city = ar->city;
    s->bset.gold[3] = s->gold;          /* 81A1h: 2A30h = treasury */
    snprintf(s->bset.name[3], sizeof s->bset.name[3], "%.16s", s->player_name);
    for (int i = 0; i < ar->count; i++) {
        int t = ar->unit[i];
        if (heroes_only && t >= SOA_FIRST_UNIT) continue;
        soa_battle_add(s, 3, 1, t, 0, x, y);
    }
}

/* opcode 29 / ARAGON 27CBh: losses to the ruler's army from an event */
void soa_party_losses(soa_state *s, const soa_data *d, const soa_io *io, int amount)
{
    int a = soa_ruler_army(s);
    if (a < 0 || amount <= 0) return;
    soa_army *ar = &s->f.army[a];
    int total = 0;
    for (int i = 0; i < ar->count; i++) {
        int t = ar->unit[i], men = s->f.types[t][TY_MEN];
        int lost = soa_cint((double)men * amount / (50 + men + men * soa_rnd(s)));
        if (amount > soa_rnd(s) * 100) lost++;
        if (t == 1) lost = 0;
        if (lost <= 0) continue;
        lost = imin(men, lost);
        total += lost;
        s->f.types[t][TY_MEN] -= lost;
        soa_design_unit(s, d, t);
        if (t < SOA_FIRST_UNIT) soa_textf(io, "%s has died.", s->f.name[t]);
    }
    int n = 0;
    for (int i = 0; i < ar->count; i++) if (s->f.types[ar->unit[i]][TY_MEN] > 0) ar->unit[n++] = ar->unit[i];
    ar->count = n;
    if (total) soa_textf(io, "%d men lost.", total);
}

const char *soa_battle_error_text(int err)
{
    switch (err) {
    case SOA_BERR_NO_UNITS:      return "Select Unit.";
    case SOA_BERR_NOT_YOURS:     return "Not your unit.";
    case SOA_BERR_NOT_TOGETHER:  return "Units must share a hex.";
    case SOA_BERR_NO_MOVES:      return "No Move Available.";
    case SOA_BERR_BLOCKED:       return "Blocked Hexside.";
    case SOA_BERR_WATER:         return "These Units cannot move into Water!";
    case SOA_BERR_ENEMY:         return "Enemy in that hex.";
    case SOA_BERR_STACK:         return "Stacking Limit Exceeded.";
    case SOA_BERR_RANGE:         return "Over Long range.";
    case SOA_BERR_NO_TARGET:     return "No enemy there.";
    case SOA_BERR_LINE:          return "Line of Fire Blocked.";
    case SOA_BERR_FUNDS:         return "Insufficient Funds.";
    case SOA_BERR_NOTHING:       return "Nothing to supply.";
    case SOA_BERR_SPELL_FAILED:  return "Spell failure.";
    default:                     return "";
    }
}

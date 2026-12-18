/*
 * The world (strategic) map: ARAGON.EXE 228Fh-2E62h (Move), 21AAh (Camp), 27CBh (march
 * attrition), 76F8h (what stands on a hex), 05C0h (hex names) and A2F0h (.HT save).
 * See WORLD_MAP.md.
 */
#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W SOA_MAP_W
#define H SOA_MAP_H
#define LAYERS 2               /* ARAGON 6A14h: [22CEh] = 2 on the world map */

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static int opposite(int d) { return d > 3 ? d - 3 : d + 3; }   /* 2C11h */

/* A9ADh: type = cell \ 256, a = cell AND 15, b = (cell \ 16) AND 15 (QB \ truncates like C) */
static void split(int v, int *t, int *a, int *b)
{
    *t = v / 256;
    *a = v & 15;
    *b = (v / 16) & 15;
}

int soa_hex_neighbour(int x, int y, int dir, int *nx, int *ny)
{
    int odd = x & 1;
    switch (dir) {
    case 1: *nx = x;     *ny = y - 1; break;
    case 2: *nx = x + 1; *ny = odd ? y - 1 : y; break;
    case 3: *nx = x + 1; *ny = odd ? y : y + 1; break;
    case 4: *nx = x;     *ny = y + 1; break;
    case 5: *nx = x - 1; *ny = odd ? y : y + 1; break;
    case 6: *nx = x - 1; *ny = odd ? y - 1 : y; break;
    default: return 0;
    }
    return *nx >= 0 && *ny >= 0 && *nx < W && *ny < H;
}

static int on_map(int x, int y) { return x >= 0 && y >= 0 && x < W && y < H; }

static int code_at(const soa_state *s, int x, int y)
{
    int v = s->map[3][y][x];
    return v < 0 ? -v : v;
}

/* 76F8h */
static int city_at(const soa_state *s, int x, int y)
{
    int c = code_at(s, x, y) / 100;
    return c <= 19 ? c : -1;
}

int soa_world_army_at(const soa_state *s, int x, int y)
{
    for (int a = 0; a < s->f.army_count; a++)
        if (s->f.army[a].count > 0 && s->f.army[a].x == x && s->f.army[a].y == y) return a;
    return -1;
}

const char *soa_hex_kind_name(soa_hex_kind k)
{
    static const char *const n[] = { "Unexplored Hex", "Undeveloped Hex", "Undeveloped Hex",
        "Player City", "Vassal City", "Ally City", "Defeated City", "Under Siege", "Oppon City" };
    return (unsigned)k < sizeof n / sizeof n[0] ? n[k] : "";
}

int soa_world_hex(const soa_state *s, int x, int y, soa_hex_info *o)
{
    memset(o, 0, sizeof *o);
    o->city = -1; o->army = -1;
    if (!on_map(x, y)) return -1;
    int v3 = s->map[3][y][x];
    o->explored = v3 >= 0;
    o->code = code_at(s, x, y) / 100;
    o->chance = code_at(s, x, y) % 100;
    int t, a, b;
    split(s->map[0][y][x], &t, &a, &b);
    o->base = t; o->detail = a;
    for (int l = 1; l <= 2; l++) {
        split(s->map[l][y][x], &t, &a, &b);
        o->feature[l - 1] = s->map[l][y][x] ? t : 0;
        o->side_a[l - 1] = a; o->side_b[l - 1] = b;
    }
    o->army = soa_world_army_at(s, x, y);
    /* 05D4h-0733h */
    if (!o->explored) o->kind = SOA_HEX_UNEXPLORED;
    else if (o->code <= 19) {
        int st = s->v10[ROW_STATUS][o->code];
        o->city = o->code;
        if (st < 100) o->kind = SOA_HEX_PLAYER_CITY;
        else if (st < 200) o->kind = SOA_HEX_VASSAL_CITY;
        else if (st < 300) o->kind = SOA_HEX_ALLY_CITY;
        else if (st < 310) o->kind = SOA_HEX_DEFEATED_CITY;
        else if (st < 330) o->kind = SOA_HEX_SIEGE_CITY;
        else o->kind = SOA_HEX_OPPONENT_CITY;
    } else o->kind = o->code < 100 ? SOA_HEX_SPECIAL : SOA_HEX_OPEN;
    return 0;
}

const char *soa_world_error_text(int err)
{
    switch (err) {
    case SOA_WERR_BAD_ARMY:  return "No such army.";
    case SOA_WERR_NOT_YOURS: return "Not your army.";
    case SOA_WERR_NO_MOVES:  return "No Movement Remaining.";
    case SOA_WERR_OFF_MAP:   return "Edge of the map.";
    case SOA_WERR_BLOCKED:   return "Movement Blocked.";
    case SOA_WERR_TERRAIN:   return "Impassable Terrain.";
    case SOA_WERR_WATER:     return "Impassable Water.";
    case SOA_WERR_BAD_UNITS: return "Those units are not in this army.";
    case SOA_WERR_FULL:      return "Too many armies.";
    default:                 return "";
    }
}

int soa_world_moves_left(const soa_state *s, int army)
{
    if (army < 0 || army >= s->f.army_count || s->f.army[army].count <= 0) return 0;
    const soa_army *a = &s->f.army[army];
    int m = 999;                                         /* 22A7h-22FDh */
    for (int i = 0; i < a->count; i++)
        m = imin(m, s->f.design[soa_type_index(a->unit[i])][DS_MOVES]);
    return m;
}

/* 2A17h-2E62h. dir is the direction pressed (8A20h); mode 8BCAh is always 0 for the Move
   command, so the river and road exceptions for modes 2 and 3 are left out. */
int soa_world_step_cost(const soa_state *s, int x, int y, int dir)
{
    int nx, ny, t, a, b;
    if (dir < 1 || dir > 6 || !on_map(x, y)) return SOA_WERR_OFF_MAP;
    if (!soa_hex_neighbour(x, y, dir, &nx, &ny)) return SOA_WERR_OFF_MAP;
    const int weather_move = s->g16_19[0];   /* 7A44h, script kind 16 */
    const int mtn_limit = s->g16_19[2];      /* 7A48h, kind 18 */
    const int river_limit = s->g16_19[3];    /* 7A4Ah, kind 19 */

    /* leaving: the hex you stand on sets the cost */
    split(s->map[0][y][x], &t, &a, &b);
    int base = (t > 1 && t < 5) ? t + a + weather_move + 1 : weather_move + 2;
    int cost = base, road = 0;
    for (int l = 1; l <= LAYERS; l++) {
        int v = s->map[l][y][x];
        if (v == 0) continue;
        split(v, &t, &a, &b);
        int side = (b == dir) || (a == dir);
        if (t < 6) cost += a + 1;                         /* brush, forest, mud, sand, ice */
        if (t == 6 || t == 7) road = imax(1, road);       /* town, fort */
        if (t >= 11 && t <= 13 && side) road = imax(t - 10, road);
        if (t == 19 && side) return SOA_WERR_BLOCKED;     /* 2B60h "Movement Blocked." */
        if (t >= 21 && t <= 23) cost += side ? t - 20 : t - 18;
    }
    if (road >= 1) cost = base - 1;                       /* 2BEEh */

    /* entering (2C33h) */
    int entry = opposite(dir);
    split(s->map[0][ny][nx], &t, &a, &b);
    if (mtn_limit <= a && t >= 2 && t <= 4) return SOA_WERR_TERRAIN;
    road = 0;
    for (int l = 1; l <= LAYERS; l++) {
        int v = s->map[l][ny][nx];
        split(v, &t, &a, &b);
        int side = (b == entry) || (a == entry);
        if (t == 6 || t == 7) road = imax(1, road);
        if (t >= 11 && t <= 13 && side) road = imax(t - 10, road);
        if (t == 19 && side) return SOA_WERR_BLOCKED;     /* 2D7Dh "Blocked Hexside." */
    }
    /* 2DB2h: rivers on the top layer at or over the weather's limit, or open water, need a road */
    if (road == 0 && (s->map[LAYERS][ny][nx] >= river_limit * 256 + 5120 || s->map[0][ny][nx] < 256))
        return SOA_WERR_WATER;
    if (cost <= 0) return SOA_WERR_BLOCKED;               /* 24E7h: treated as no move */
    return cost;
}

/* 2406h-24E4h: everything within one hex becomes explored */
void soa_world_reveal(soa_state *s, int x, int y)
{
    for (int i = imax(0, x - 1); i <= imin(W - 1, x + 1); i++)
        for (int j = imax(0, y - 1); j <= imin(H - 1, y + 1); j++)
            if (soa_hex_distance(i, j, x, y) <= 1)
                for (int l = 0; l < 4; l++)
                    if (s->map[l][j][i] < 0) s->map[l][j][i] = (short)-s->map[l][j][i];
}

static void place_units(soa_state *s, soa_army *a)
{
    for (int i = 0; i < a->count; i++) {
        int *ds = s->f.design[soa_type_index(a->unit[i])];
        ds[DS_X] = a->x; ds[DS_Y] = a->y;
    }
}

/* units arriving on a hex join the list already there (2578h-25B7h, 7CDDh) */
static int merge_into_hex(soa_state *s, int army)
{
    soa_army *a = &s->f.army[army];
    for (int o = 0; o < s->f.army_count; o++) {
        soa_army *b = &s->f.army[o];
        if (o == army || b->count <= 0 || b->side != a->side || b->x != a->x || b->y != a->y) continue;
        if (b->count + a->count > SOA_ARMY_UNITS) continue;
        /* keep the ruler's army in front, so the ruler stays its leader */
        soa_army *into = b, *from = a;
        int keep = o;
        for (int i = 0; i < a->count; i++) if (a->unit[i] == 1) { into = a; from = b; keep = army; }
        for (int i = 0; i < from->count; i++) into->unit[into->count++] = from->unit[i];
        from->count = 0;
        int n = 0, res = -1;
        for (int k = 0; k < s->f.army_count; k++) {
            if (s->f.army[k].count <= 0) continue;
            if (k == keep) res = n;
            s->f.army[n++] = s->f.army[k];
        }
        s->f.army_count = n;
        return res;
    }
    return army;
}

static void remove_at(soa_army *a, int i)
{
    for (int j = i; j + 1 < a->count; j++) a->unit[j] = a->unit[j + 1];
    a->count--;
}

/* 27CBh: march attrition with severity r = CINT((0.25 + RND) * 7A46h) */
static void march_attrition(soa_state *s, const soa_data *d, const soa_io *io, soa_army *a, int r)
{
    if (r <= 0) return;
    int total = 0;
    for (int i = 0; i < a->count; i++) {
        int t = a->unit[i];
        int *ty = s->f.types[t];
        int lvl = ty[TY_RANK] & 127;
        double den = 50.0 + lvl * soa_rnd(s) * 10.0;
        den += ty[TY_MEN] * soa_rnd(s);
        int lost = den > 0 ? soa_cint(ty[TY_MEN] * (double)r / den) : 0;
        if (r > soa_rnd(s) * 100.0) lost++;
        if (t == 1) lost = 0;
        if (lost <= 0) continue;
        lost = imin(ty[TY_MEN], lost);
        total += lost;
        ty[TY_MEN] -= lost;
        soa_design_unit(s, d, t);                         /* AC8Ch */
        if (t < SOA_FIRST_UNIT) soa_textf(io, "%s has died.", s->f.name[t]);
        if (ty[TY_MEN] <= 0) { ty[TY_MEN] = 0; remove_at(a, i); i--; }
    }
    if (total > 0) soa_textf(io, "Attrition: %d men.", total);
}

static void arrive(soa_state *s, int army)
{
    soa_army *a = &s->f.army[army];
    a->city = city_at(s, a->x, a->y);
    place_units(s, a);
    s->party[2] = a->x; s->party[3] = a->y;               /* 22D0h/22D2h, saved as 7A3Ch/7A3Eh */
}

int soa_world_move(soa_state *s, const soa_data *d, const soa_io *io, int army, int dir, int *stopped)
{
    if (stopped) *stopped = 0;
    if (army < 0 || army >= s->f.army_count || s->f.army[army].count <= 0) return SOA_WERR_BAD_ARMY;
    if (s->f.army[army].side != 0) return SOA_WERR_NOT_YOURS;
    if (soa_world_moves_left(s, army) <= 0) return SOA_WERR_NO_MOVES;   /* 2304h */
    soa_army *a = &s->f.army[army];
    int cost = soa_world_step_cost(s, a->x, a->y, dir);
    if (cost < 0) return cost;
    int nx, ny;
    soa_hex_neighbour(a->x, a->y, dir, &nx, &ny);
    soa_world_reveal(s, nx, ny);
    a->x = nx; a->y = ny;

    /* 25F4h-26B9h */
    int r = soa_cint((0.25 + soa_rnd(s)) * s->g16_19[1]);
    march_attrition(s, d, io, a, r);
    for (int i = 0; i < a->count; i++) {
        int *ds = s->f.design[soa_type_index(a->unit[i])];
        ds[DS_STATE] = 0;
        ds[DS_MOVES] = imax(0, ds[DS_MOVES] - cost);
    }
    if (a->count <= 0) {                                  /* everyone died on the march */
        int n = 0;
        for (int k = 0; k < s->f.army_count; k++) if (s->f.army[k].count > 0) s->f.army[n++] = s->f.army[k];
        s->f.army_count = n;
        return cost;
    }
    army = merge_into_hex(s, army);
    arrive(s, army);
    s->g7a40 = -1;                                        /* 26E2h */

    /* 26F4h-276Ch: what happens on arrival */
    int code = code_at(s, nx, ny), place = code / 100, chance = code % 100;
    int city = place <= 19 ? place : -1;
    s->move_army = army;
    s->move_stop = 0;
    if (city < 0) {
        int hit = (double)chance > soa_rnd(s) * 100.0 || chance == 0;
        if (hit) soa_run_script(s, d, io, place >= 100 ? "RANDOM" : "SPECIAL", 20);
    } else if (s->v10[ROW_STATUS][city] >= 100) {
        soa_run_script(s, d, io, "BATTLE", city);
    }
    if (stopped) *stopped = s->move_stop;
    s->move_army = -1;
    return cost;
}

/* script op 27 (7C37h): push the moving army one hex, free; 0 ends the move */
void soa_world_push(soa_state *s, int dir)
{
    s->move_stop = 1;
    if (dir <= 0) return;
    int army = s->move_army >= 0 ? s->move_army : soa_ruler_army(s);
    if (army < 0 || army >= s->f.army_count) return;
    soa_army *a = &s->f.army[army];
    int nx, ny;
    if (!soa_hex_neighbour(a->x, a->y, dir, &nx, &ny)) return;
    a->x = nx; a->y = ny;
    army = merge_into_hex(s, army);
    arrive(s, army);
    s->move_army = army;
}

int soa_world_split(soa_state *s, int army, const int *types, int n)
{
    if (army < 0 || army >= s->f.army_count || s->f.army[army].count <= 0) return SOA_WERR_BAD_ARMY;
    if (s->f.army_count >= SOA_MAX_ARMIES) return SOA_WERR_FULL;
    soa_army *a = &s->f.army[army];
    if (n <= 0 || n >= a->count) return SOA_WERR_BAD_UNITS;
    for (int k = 0; k < n; k++) {
        int found = 0;
        for (int i = 0; i < a->count; i++) if (a->unit[i] == types[k]) found = 1;
        for (int j = 0; j < k; j++) if (types[j] == types[k]) found = 0;
        if (!found) return SOA_WERR_BAD_UNITS;
    }
    soa_army *b = &s->f.army[s->f.army_count];
    memset(b, 0, sizeof *b);
    b->x = a->x; b->y = a->y; b->city = a->city; b->side = a->side;
    for (int k = 0; k < n; k++) {
        for (int i = 0; i < a->count; i++)
            if (a->unit[i] == types[k]) { remove_at(a, i); break; }
        b->unit[b->count++] = types[k];
    }
    /* the ruler leads whichever army has them */
    for (int i = 1; i < b->count; i++)
        if (b->unit[i] == 1) { b->unit[i] = b->unit[0]; b->unit[0] = 1; }
    return s->f.army_count++;
}

int soa_world_camp(soa_state *s, int army)
{
    if (army < 0 || army >= s->f.army_count || s->f.army[army].count <= 0) return SOA_WERR_BAD_ARMY;
    soa_army *a = &s->f.army[army];
    /* 2136h: every unit needs at least half its full movement left, or
       "Not Enough Movement Remaining." */
    for (int i = 0; i < a->count; i++) {
        int t = a->unit[i];
        if (s->f.design[soa_type_index(t)][DS_MOVES] < (int)(s->f.types[t][TY_MOVE] * 0.5)) return SOA_WERR_NO_MOVES;
    }
    for (int i = 0; i < a->count; i++) {
        int *ds = s->f.design[soa_type_index(a->unit[i])];
        ds[DS_STATE] = 1;                                 /* 21DBh */
        ds[DS_MOVES] = 0;
    }
    return 0;
}

/* ---- .HT: BSAVE of MAP() (A2ECh-A307h), 4 x 24 x 24 integers ---- */
#define HT_LEN (4 * W * H * 2)

int soa_save_ht(const soa_state *s, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    unsigned char hdr[7] = { 0xFD, 0x22, 0x38, 0x00, 0x00, HT_LEN & 255, HT_LEN >> 8 };
    int ok = fwrite(hdr, 1, 7, f) == 7;
    for (int l = 0; l < 4 && ok; l++)
        for (int y = 0; y < H && ok; y++)
            for (int x = 0; x < W && ok; x++) {
                unsigned v = (unsigned short)s->map[l][y][x];
                unsigned char b2[2] = { (unsigned char)(v & 255), (unsigned char)(v >> 8) };
                ok = fwrite(b2, 1, 2, f) == 2;
            }
    if (ok) ok = fputc(0x1A, f) != EOF;   /* BSAVE ends with an EOF mark, as ARAGON.HTZ does */
    if (fclose(f)) ok = 0;
    return ok ? 0 : -1;
}

int soa_load_ht(soa_state *s, const char *path, char *errbuf, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(errbuf, errlen, "cannot open %s", path); return -1; }
    unsigned char buf[7 + HT_LEN];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n < sizeof buf || buf[0] != 0xFD) { snprintf(errbuf, errlen, "%s is not a map file", path); return -1; }
    const unsigned char *p = buf + 7;
    for (int l = 0; l < 4; l++)
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++, p += 2) {
                int v = p[0] | p[1] << 8;
                s->map[l][y][x] = (short)(v > 0x7fff ? v - 0x10000 : v);
            }
    return 0;
}

/* ---- .HI: the chronicle (A349h-A37Eh). ARAGON writes it with WRITE #, which puts it in
   quotes; SWORD reads it back with LINE INPUT #, which keeps them, so in the original the
   chronicle gains a pair of quote marks with every save. The port drops them on loading. */
int soa_save_hi(const soa_state *s, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fprintf(f, "\"%s\"\r\n", s->chronicle) > 0;
    if (fclose(f)) ok = 0;
    return ok ? 0 : -1;
}

int soa_load_hi(soa_state *s, const char *path, char *errbuf, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(errbuf, errlen, "cannot open %s", path); return -1; }
    char *buf = s->chronicle;
    size_t n = fread(buf, 1, sizeof s->chronicle - 1, f);
    fclose(f);
    buf[n] = 0;
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    size_t from = 0;
    while (from < n && buf[from] == '"' && buf[n - 1] == '"' && n - from >= 2) { from++; buf[--n] = 0; }
    memmove(buf, buf + from, n - from + 1);
    return 0;
}

/* 7624h, at the start of the army phase: every city hex is visited, row by row, with the
   cursor (22D0h/22D2h) on it. A city that is not yours, with your army standing in it,
   runs its BATTLE script again (the siege goes on); each of your own cities runs
   INVASION, where the scripts decide whether someone attacks it. */
void soa_world_month_scripts(soa_state *s, const soa_data *d, const soa_io *io)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int city = city_at(s, x, y);
            if (city < 0) continue;
            int status = s->v10[ROW_STATUS][city];
            if (soa_world_army_at(s, x, y) < 0 && status >= 100) continue;
            s->party[2] = x; s->party[3] = y;
            s->cur_city = city;
            soa_run_script(s, d, io, status >= 100 ? "BATTLE" : "INVASION", city);
        }
    s->party[2] = 0; s->party[3] = H;                     /* the loop leaves it off the map */
}

/* ---- what the WINDOW library draws in a world hex (DRAWHEX 0000:1C97h) ----
   Hexes sit on a 32-pixel grid: column x at (x - ScrollX) * 32, row y at
   (y - ScrollY) * 32, odd columns 16 higher (0000:0277h, 028Fh). Pictures are FEATURE
   pictures placed at the hex centre (+16, +16) plus an offset, with their own offsets
   on top. The grade A (0-3) of the cell adds more of them. Layers are drawn from the
   top one down. decomp/clean/WINDOW/drawhex.bas has the code this follows. */
typedef struct { int pic, dx, dy, min_a; } hexpic;

static const hexpic rough[] = {          /* ground type 2, rough (1D91h): mounds 21 */
    { 21, -16, 8, 0 }, { 21, 0, -13, 0 }, { 21, -13, -6, 3 }, { 21, -8, 7, 3 },
    { 21, -16, 0, 1 }, { 21, -5, -3, 1 }, { 21, -16, -16, 2 }, { 21, 0, 8, 2 } };
static const hexpic hills[] = {          /* ground type 3, hills (1E5Ch): 23, 24 */
    { 23, -14, -18, 1 }, { 23, -16, -13, 2 }, { 23, 0, -10, 0 }, { 24, -14, -4, 3 }, { 23, -5, -1, 3 },
    { 24, 0, -1, 2 }, { 24, -16, 4, 0 }, { 24, -2, 6, 1 } };
static const hexpic mountains[] = {      /* ground type 4, mountains (1F69h): 25, 26 */
    { 26, -16, -10, 3 }, { 26, 0, -7, 3 }, { 25, -16, -20, 1 }, { 25, 0, -17, 0 }, { 25, -16, -4, 0 },
    { 25, -6, 0, 2 }, { 26, -14, -14, 2 }, { 25, 0, 2, 1 } };
static const hexpic brush_pics[] = {     /* layer type 1, brush (2131h): tufts 27, 28 */
    { 27, -8, -15, 0 }, { 27, 6, 0, 0 }, { 28, -14, 5, 0 },
    { 27, 8, -11, 1 }, { 27, -14, -8, 1 }, { 28, 8, 7, 1 },
    { 27, 3, -5, 2 }, { 28, -7, -3, 2 }, { 28, -9, 8, 2 },
    { 27, 6, -12, 3 }, { 27, -3, -10, 3 }, { 28, 2, 6, 3 } };
static const hexpic forest_pics[] = {    /* layer type 2, forest (2279h): crown 29 and trunk 30 */
    { 29, -3, -19, 2 }, { 29, -10, -17, 1 }, { 29, 3, -13, 1 }, { 29, -16, -10, 0 },
    { 29, 2, -7, 3 }, { 29, -7, -4, 3 }, { 29, 3, -1, 0 }, { 29, -13, 2, 2 } };
static const hexpic town_pics[] = {      /* layer type 6, town (25B4h): houses 31, 32 */
    { 32, -15, -18, 1 }, { 31, -15, -10, 0 }, { 32, 0, -18, 2 }, { 31, 0, -10, 3 },
    { 32, -15, -2, 3 }, { 32, 0, -2, 0 }, { 31, -15, 6, 2 }, { 31, 0, 6, 1 } };

static int add_set(soa_world_pic *out, int n, int max, const hexpic *set, int count, int a, int pair)
{
    for (int i = 0; i < count && n < max; i++) {
        if (a < set[i].min_a) continue;
        out[n].pic = set[i].pic; out[n].x = 16 + set[i].dx; out[n].y = 16 + set[i].dy; n++;
        if (pair && n < max) { out[n] = out[n - 1]; out[n].pic = set[i].pic + 1; n++; }
    }
    return n;
}

/* the pictures of one cell type: layer 0 (ground) or a layer above it */
int soa_cell_pictures(int layer, int cell, soa_world_pic *out, int max)
{
    int n = 0, t = cell >> 8 & 255, a = cell & 15, b = cell >> 4 & 15;
    if (cell <= 0 && layer > 0) return 0;
    if (layer == 0) {
        if (t == 2) n = add_set(out, n, max, rough, (int)(sizeof rough / sizeof *rough), a, 0);
        if (t == 3) n = add_set(out, n, max, hills, (int)(sizeof hills / sizeof *hills), a, 0);
        if (t == 4) n = add_set(out, n, max, mountains, (int)(sizeof mountains / sizeof *mountains), a, 0);
        return n;
    }
    if (t == 1) n = add_set(out, n, max, brush_pics, (int)(sizeof brush_pics / sizeof *brush_pics), a, 0);
    if (t == 2) n = add_set(out, n, max, forest_pics, (int)(sizeof forest_pics / sizeof *forest_pics), a, 1);
    if (t == 6) n = add_set(out, n, max, town_pics, (int)(sizeof town_pics / sizeof *town_pics), a, 0);
    if (t == 14 || t == 15) {                      /* 284Fh / 2813h: a bank piece per hexside */
        int base = t == 14 ? 38 : 32;
        if (a > 0 && n < max) { out[n].pic = base + a; out[n].x = 16; out[n].y = 16; n++; }
        if (b > 0 && n < max) { out[n].pic = base + b; out[n].x = 16; out[n].y = 16; n++; }
    }
    return n;
}

int soa_world_hex_pictures(const soa_state *s, int x, int y, soa_world_pic *out, int max)
{
    if (!s || x < 0 || y < 0 || x >= SOA_MAP_W || y >= SOA_MAP_H || max <= 0) return 0;
    if (s->map[0][y][x] < 0 || s->map[3][y][x] < 0) return 0;   /* unexplored (CHKDRAW 1863h) */
    int n = soa_cell_pictures(0, s->map[0][y][x], out, max);
    for (int l = LAYERS; l >= 1; l--)              /* 205Ch: top layer first */
        n += soa_cell_pictures(l, s->map[l][y][x], out + n, max - n);
    int code = code_at(s, x, y) / 100;             /* CHKDRAW 192Dh: a city's own picture */
    if (code <= 19 && n < max) { out[n].pic = code + 1; out[n].x = 16; out[n].y = 16; n++; }
    return n;
}

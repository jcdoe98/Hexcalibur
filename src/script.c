/*
 * script.c - interpreter for the message/event scripts
 * (AFTER BATTLE EVENT GENERIC INFO INVASION RANDOM SPECIAL WEATHER).
 *
 * A port of the loader/dispatcher at ARAGON 7955h. Scripts run line by line;
 * branching means skipping N lines forward. See SCRIPT_FORMAT.md.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

/* The original applies WEATHER writes to every city you own, but only for
 * operand kinds 1-6, 10, 11, 14 and 15 (ARAGON 81C9h). Kind 0 (Agriculture)
 * is left out, so weather effects on harvests land in a wrong slot in the
 * original. Set to 0 for bug-compatible behaviour. */
#ifndef SOA_FIX_WEATHER_AGRIC
#define SOA_FIX_WEATHER_AGRIC 1
#endif

#define MAX_VALS 16

typedef struct vm {
    soa_state *s;
    const soa_io *io;
    const soa_script *sc;
    int pc;
    int city;
    int weather;
    double last_amount;   /* stand-in for the '#' placeholder */
    int bside, bx, by;    /* battle setup: current side (2A0Ah) and deploy box */
    const soa_data *d;
} vm;

/* ---- operands ---- */

static int city_ok(int c) { return c >= 0 && c < SOA_CITIES; }

static double eval_kind(vm *m, int kind, int p)
{
    soa_state *s = m->s;
    int c = m->city;
    if (kind < 0) return 0;
    if (kind <= 6) {
        if (!city_ok(c) || p < 0 || p >= SOA_PARAMS) return 0;
        return s->t[p][kind][c];
    }
    switch (kind) {
    case 8:  return c;
    case 10: return (p >= 0 && p < SOA_ROWS && c >= 0 && c < SOA_COLS) ? s->v10[p][c] : 0;
    case 11: return (p >= 0 && p < SOA_ROWS && c >= 0 && c < SOA_COLS) ? s->v11[p][c] : 0;
    case 12: return (p >= 0 && p < SOA_COLS) ? s->v10[ROW_STATUS][p] : 0;
    case 13: return (p >= 0 && p < SOA_COLS) ? s->v11[ROW_STATUS][p] : 0;
    case 14: return city_ok(c) ? s->population[c] : 0;
    case 15: return city_ok(c) ? s->income[c] : 0;
    case 16: case 17: case 18: case 19: return s->g16_19[kind - 16];
    case 20: return p;
    case 21: return soa_rnd(s) * p;          /* ARAGON: CSNG(p) * RND */
    case 22: return s->month + p;
    case 23: return s->year + p;
    case 24: return s->year * 12 + s->month + p;
    case 25: return s->g7a42 + p;
    case 30: return s->gold;
    case 31: return s->g7a50;
    case 9: {                                           /* MAP(3, 22D2h, 22D0h): code of the current hex */
        int x = s->party[2], y = s->party[3];
        if (x < 0 || y < 0 || x >= SOA_MAP_W || y >= SOA_MAP_H) return 0;
        int v = s->map[3][y][x];
        return v < 0 ? -v : v;
    }
    case 42: return s->battle_score;                    /* 8D20h */
    case 43: return s->bset.caution[p & 3];             /* 884Ch */
    case 44: return s->bset.radius[p & 3];
    case 45: return s->bset.weight[p & 3];
    case 46: return s->bset.gold[p & 3];
    default:
        soa_debugf(m->io, "%s:%d operand kind %d(%d) not implemented, using 0",
                   m->sc->name, m->pc, kind, p);
        return 0;
    }
}

static void store_kind_city(vm *m, int kind, int p, int c, double v)
{
    soa_state *s = m->s;
    if (kind <= 6 && kind >= 0) {
        if (city_ok(c) && p >= 0 && p < SOA_PARAMS) s->t[p][kind][c] = soa_cint(v);
        return;
    }
    switch (kind) {
    case 10: if (p >= 0 && p < SOA_ROWS && c >= 0 && c < SOA_COLS) s->v10[p][c] = soa_cint(v); return;
    case 11: if (p >= 0 && p < SOA_ROWS && c >= 0 && c < SOA_COLS) s->v11[p][c] = soa_cint(v); return;
    case 12: if (p >= 0 && p < SOA_COLS) s->v10[ROW_STATUS][p] = soa_cint(v); return;
    case 13: if (p >= 0 && p < SOA_COLS) s->v11[ROW_STATUS][p] = soa_cint(v); return;
    case 14: if (city_ok(c)) s->population[c] = v; return;
    case 15: if (city_ok(c)) s->income[c] = v; return;
    case 16: case 17: case 18: case 19: s->g16_19[kind - 16] = soa_cint(v); return;
    case 25: s->g7a42 = soa_cint(v - p); return;
    case 9:                                             /* 922Dh */
        if (s->party[2] >= 0 && s->party[3] >= 0 && s->party[2] < SOA_MAP_W && s->party[3] < SOA_MAP_H)
            s->map[3][s->party[3]][s->party[2]] = (short)soa_cint(v);
        return;
    case 30: s->gold = v; return;
    case 31: s->g7a50 = soa_cint(v); return;
    case 42: s->battle_score = soa_cint(v); return;
    case 43: s->bset.caution[p & 3] = soa_cint(v); return;
    case 44: s->bset.radius[p & 3] = soa_cint(v); return;
    case 45: s->bset.weight[p & 3] = soa_cint(v); return;
    case 46: s->bset.gold[p & 3] = v; return;
    default:
        soa_debugf(m->io, "%s:%d cannot store to kind %d(%d)", m->sc->name, m->pc, kind, p);
    }
}

static int weather_broadcast(int kind)
{
    if (kind == 0) return SOA_FIX_WEATHER_AGRIC;
    return (kind >= 1 && kind <= 6) || kind == 10 || kind == 11 || kind == 14 || kind == 15;
}

/* op: 10 set, 11 add, 12 add percent */
static void assign(vm *m, int op, int ka, int pa, int kb, int pb)
{
    if (kb < 0) return;
    if (kb == 8) {   /* select the current city (scripts pick a city, then act on it) */
        double a = eval_kind(m, ka, pa), b = m->city;
        double r = op == 10 ? a : op == 11 ? b + a : b + a * b / 100.0;
        m->city = soa_cint(r);
        if (m->city < 0 || m->city > SOA_GLOBAL_COL) m->city = SOA_GLOBAL_COL;
        return;
    }
    int first = m->city, last = m->city;
    int broadcast = m->weather && (op == 11 || op == 12 || op == 10) && weather_broadcast(kb);
    if (broadcast) { first = 0; last = SOA_CITIES - 1; }
    for (int c = first; c <= last; c++) {
        if (broadcast && m->s->v10[ROW_STATUS][c] >= 100) continue;   /* only your cities */
        int save = m->city;
        m->city = c;
        double a = eval_kind(m, ka, pa);
        double b = eval_kind(m, kb, pb);
        double r = op == 10 ? a : op == 11 ? b + a : b + a * b / 100.0;
        m->last_amount = a < 0 ? -a : a;
        store_kind_city(m, kb, pb, c, r);
        m->city = save;
    }
}

/* ---- lines ---- */

static int next_line(vm *m, const char **raw, int *len)
{
    if (m->pc >= m->sc->count) return 0;
    *raw = m->sc->lines[m->pc];
    *len = m->sc->lens[m->pc];
    m->pc++;
    return 1;
}

static void fill_placeholders(vm *m, const char *in, char *out, size_t outlen)
{
    size_t n = 0;
    for (const char *p = in; *p && n + 1 < outlen; p++) {
        const char *rep = NULL;
        char num[32];
        if (*p == '&') rep = m->s->player_name;
        else if (*p == '$') rep = city_ok(m->city) ? m->s->city_name[m->city] : m->s->city_name[0];
        else if (*p == '#') { snprintf(num, sizeof num, "%d", soa_cint(m->last_amount)); rep = num; }
        if (rep) { while (*rep && n + 1 < outlen) out[n++] = *rep++; }
        else out[n++] = *p;
    }
    out[n] = 0;
}

static void emit_lines(vm *m, int count, int chronicle)
{
    char dec[512], full[640];
    for (int i = 0; i < count; i++) {
        const char *raw; int len;
        if (!next_line(m, &raw, &len)) return;
        soa_decode_text(raw, len, dec, sizeof dec);
        fill_placeholders(m, dec, full, sizeof full);
        const char *line = full;
        if (chronicle && line[0] == '~' && line[1] == ':') line += 2;
        if (chronicle && m->io && m->io->chronicle) m->io->chronicle(m->io->user, line);
        else if (m->io && m->io->text) m->io->text(m->io->user, line);
    }
}

static void skip_lines(vm *m, int n) { if (n > 0) m->pc += n; }

/* Read "a,b" plain decimal lines (SWITCH tables) */
static void read_pair(vm *m, int *a, int *b)
{
    const char *raw; int len;
    *a = *b = 0;
    if (!next_line(m, &raw, &len)) return;
    char tmp[64];
    int n = len < 63 ? len : 63;
    memcpy(tmp, raw, n); tmp[n] = 0;
    *a = atoi(tmp);
    char *comma = strchr(tmp, ',');
    if (comma) *b = atoi(comma + 1);
}

static void name_line(vm *m, char *out, size_t outlen)
{
    const char *raw; int len;
    out[0] = 0;
    if (!next_line(m, &raw, &len)) return;
    /* an empty control line stands for "no name" (the battle map then comes from the
       terrain); decoding it as text gave "$" */
    if (len > 0 && !soa_is_text_line(raw, len)) return;
    soa_decode_text(raw, len, out, outlen);
    if (!strcmp(out, "$")) out[0] = 0;
}

/* ---- dispatcher ---- */

int soa_run_script(soa_state *s, const soa_data *d, const soa_io *io, const char *file, int city)
{
    vm m = { s, io, soa_find_script(d, file), 0, city, strcmp(file, "WEATHER") == 0, 0, 1, 0, 0, d };
    if (!m.sc) { soa_debugf(io, "no script %s", file); return -1; }
    int restarts = 0, steps = 0;

    while (m.pc < m.sc->count) {
        if (++steps > 100000) { soa_debugf(io, "%s: runaway script stopped", file); return -1; }
        const char *raw; int len;
        int at = m.pc;
        next_line(&m, &raw, &len);
        if (len == 0) continue;
        if (soa_is_text_line(raw, len)) {
            soa_debugf(io, "%s:%d stray text line skipped", file, at);
            continue;
        }
        int v[MAX_VALS];
        int n = soa_parse_ctl(raw, len, v, MAX_VALS);
        if (n == 0) continue;
        int op = v[0];
        int arg = n > 1 ? v[1] : 0;
        int ka = n >= 3 ? v[2] : -1, pa = n >= 4 ? v[3] : 0;
        int kb = n >= 5 ? v[4] : -1, pb = n >= 6 ? v[5] : 0;

        switch (op) {
        case -1:                                   /* END */
            return 0;
        case 0:                                    /* PRINT n lines */
            emit_lines(&m, arg, 0);
            break;
        case 1:                                    /* CHRONICLE n lines */
            emit_lines(&m, arg, 1);
            break;
        case 2: {                                  /* MENU: n lines "skip,label" */
            int count = arg > 0 && arg <= 16 ? arg : 0;
            int skips[16];
            char labels[16][128];
            const char *ptrs[16];
            for (int i = 0; i < count; i++) {
                const char *lr; int ll;
                skips[i] = 0; labels[i][0] = 0; ptrs[i] = labels[i];
                if (!next_line(&m, &lr, &ll)) break;
                char dec[128];
                soa_decode_text(lr, ll, dec, sizeof dec);
                skips[i] = atoi(dec);
                const char *comma = strchr(dec, ',');
                snprintf(labels[i], sizeof labels[i], "%s", comma ? comma + 1 : dec);
            }
            int pick = 0;
            if (count && io && io->menu) pick = io->menu(io->user, count, ptrs);
            if (pick < 0 || pick >= count) pick = 0;
            if (count) skip_lines(&m, skips[pick]);
            break;
        }
        case 3: {                                  /* SWITCH on A+B */
            double value = eval_kind(&m, ka, pa) + eval_kind(&m, kb, pb);
            int chosen = -1;
            for (int i = 0; i < arg; i++) {
                int skip, limit;
                read_pair(&m, &skip, &limit);
                if (chosen < 0 && limit >= value) chosen = skip;
            }
            if (chosen > 0) skip_lines(&m, chosen);
            break;
        }
        case 4:                                    /* SKIP n IF A > B */
            if (arg > 0 && (ka < 0 || eval_kind(&m, ka, pa) > eval_kind(&m, kb, pb)))
                skip_lines(&m, arg);
            break;
        case 5:                                    /* restart file IF A > B (or A absent) */
            if (ka < 0 || eval_kind(&m, ka, pa) > eval_kind(&m, kb, pb)) {
                if (++restarts > 50) { soa_debugf(io, "%s: too many restarts", file); return -1; }
                m.pc = 0;
            }
            break;
        case 6: {                                  /* PICTURE: next line names it */
            char name[64];
            name_line(&m, name, sizeof name);
            if (io && io->picture) io->picture(io->user, name);
            break;
        }
        case 7: case 8:                            /* draw an icon (front end) */
            soa_debugf(io, "%s:%d icon %d at %d,%d (not drawn)", file, at, arg, ka, pa);
            break;
        case 10: case 11: case 12:                 /* B := A, B += A, B += A% */
            assign(&m, op, ka, pa, kb, pb);
            break;
        case 20:                                   /* battle: new setup, visibility A, quit turn B */
            soa_battle_reset(s, soa_cint(eval_kind(&m, ka, pa)), soa_cint(eval_kind(&m, kb, pb)));
            break;
        case 21: {                                 /* army: side ARG, deploy box at (ka, pa), name line */
            char name[64];
            name_line(&m, name, sizeof name);
            m.bside = arg & 3; m.bx = ka; m.by = pa;
            snprintf(s->bset.name[m.bside], sizeof s->bset.name[0], "%.16s", name);
            break;
        }
        case 24:                                   /* new deploy box */
            m.bx = ka; m.by = pa;
            break;
        case 22: {                                 /* units: type ARG, count A, arrival turn B */
            int count = soa_cint(eval_kind(&m, ka, pa));
            if (count > 0)
                soa_battle_add(s, m.bside, count, arg, soa_cint(eval_kind(&m, kb, pb)), m.bx, m.by);
            break;
        }
        case 23: {                                 /* hero: type ARG, class ka, level pa, turn B */
            char name[64];
            name_line(&m, name, sizeof name);
            if (arg >= 1 && arg < SOA_TYPES && d) {
                int idx = soa_type_index(arg);
                memset(s->f.design[idx], 0, sizeof s->f.design[idx]);
                s->f.design[idx][DS_CLASS] = ka;
                s->f.design[idx][DS_LEVEL] = pa;
                soa_character_kit(s, d, arg);
                soa_design_unit(s, d, arg);
                snprintf(s->f.name[arg], sizeof s->f.name[arg], "%.16s", name);
                soa_battle_add(s, m.bside, 1, arg, soa_cint(eval_kind(&m, kb, pb)), m.bx, m.by);
            }
            break;
        }
        case 25: case 26: {                        /* fight: your army joins at (ka, pa); map name line */
            char name[64];
            name_line(&m, name, sizeof name);
            soa_battle_add_party(s, ka, pa, op == 26);
            if (name[0]) snprintf(s->bset.map, sizeof s->bset.map, "%.12s", name);
            else {   /* 7F64h: by the terrain code under the army, or the city's own map */
                int code = (int)eval_kind(&m, 9, 0) / 100;
                if (code >= 100) snprintf(s->bset.map, sizeof s->bset.map, "%.12s", d->terrain_map[(code - 100) & 31]);
                else if (code <= 19) snprintf(s->bset.map, sizeof s->bset.map, "%.12s", s->city_name[code]);
                else snprintf(s->bset.map, sizeof s->bset.map, "Plain");
            }
            soa_battle_result res;
            int done = io && io->battle ? io->battle(io->user, s, d, &res) : 0;
            if (!done && soa_battle_run(s, d, io, &res)) { soa_debugf(io, "%s:%d battle failed", file, at); break; }
            soa_battle_aftermath(s, d, io, &res);
            /* ARAGON leaves for HEXWAR here, so the script stops; back on the map the
               AFTER script deals with the outcome (score in kind 42) */
            if (strcmp(file, "AFTER") != 0) soa_run_script(s, d, io, "AFTER", m.city);
            return 0;
        }
        case 28:                                   /* the ruler's men (0 = gone) */
            s->f.types[1][TY_MEN] = arg;
            break;
        case 29:                                   /* losses to your army */
            if (d) soa_party_losses(s, d, io, soa_cint(eval_kind(&m, ka, pa) + eval_kind(&m, kb, pb)));
            break;
        case 27: {                                 /* push the moving army: direction A + B, 0 = stop */
            int dir = soa_cint(eval_kind(&m, ka, pa) + eval_kind(&m, kb, pb));
            soa_world_push(s, dir < 0 ? 0 : dir > 6 ? 6 : dir);
            break;
        }
        case 13:
            soa_debugf(io, "%s:%d op %d not implemented", file, at, op);
            break;
        default:
            soa_debugf(io, "%s:%d unknown op %d", file, at, op);
            break;
        }
    }
    return 0;
}

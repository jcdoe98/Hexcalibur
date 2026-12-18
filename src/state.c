/*
 * state.c - new game setup and .HS save files.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "internal.h"

/*
 * New game: a port of SWORD.EXE 10FBh-1290h (RESTORE 4074).
 *   READ year, month, party(4)          line 4074
 *   READ globals 7A44h-7A4Ah            line 4075
 *   READ gold                           line 4076
 *   for each of 20 cities:
 *     READ name$, population, income
 *     READ V10 rows 0..10
 *     for each sector: READ T params 0..4
 *       T1 and T4 are multiplied by (difficulty + 3) \ 5   (integer division, as compiled)
 *       T5, T6, T7 = 0
 */
/* ShortName$ (2A20h, SWORD 1758h and 2300h): the ruler's name up to the first space,
   at most 8 letters; no space, or one past the 9th letter, takes the first 8. Scripts'
   & and the game-over text use it. */
void soa_short_name(const soa_state *s, char out[9])
{
    const char *nm = s->player_name, *sp = strchr(nm, ' ');
    int n = sp ? (int)(sp - nm) : -1;
    if (n > 8 || n < 1) n = 8;
    snprintf(out, 9, "%.*s", n, nm);
}

int soa_new_game(soa_state *s, const soa_data *d, const soa_setup *setup, char *errbuf, size_t errlen)
{
    qb_reader r;
    soa_setup def = { "Player", 2, 2, 6, 1, 1 };
    if (!setup) setup = &def;
    memset(s, 0, sizeof *s);
    s->rng = setup->seed ? setup->seed : 1;
    s->difficulty = setup->difficulty >= 1 && setup->difficulty <= 3 ? setup->difficulty : 2;
    s->opp_difficulty = setup->opp_difficulty >= 1 && setup->opp_difficulty <= 3 ? setup->opp_difficulty : 2;
    snprintf(s->player_name, sizeof s->player_name, "%s",
             setup->player_name ? setup->player_name : "Player");

    qb_restore(&r, d->sword_data, d->sword_count, 4074);
    s->year = qb_read_int(&r);
    s->month = qb_read_int(&r);
    for (int i = 0; i < 4; i++) s->party[i] = qb_read_int(&r);
    for (int i = 0; i < 4; i++) s->g16_19[i] = qb_read_int(&r);
    s->gold = qb_read_num(&r);
    s->g7a50 = 0;
    s->income_total = 0;
    s->expenses = 0;

    int q = (s->difficulty + 3) / 5;
    for (int c = 0; c < SOA_CITIES; c++) {
        qb_read_str(&r, s->city_name[c], sizeof s->city_name[c]);
        s->population[c] = qb_read_num(&r);
        s->income[c] = qb_read_num(&r);
        for (int row = 0; row < SOA_ROWS; row++) s->v10[row][c] = qb_read_int(&r);
        for (int sec = 0; sec < SOA_SECTORS; sec++) {
            for (int p = 0; p <= 4; p++) s->t[p][sec][c] = qb_read_int(&r);
            s->t[T_COSTF][sec][c] *= q;
            s->t[T_PEOPLE][sec][c] *= q;
            s->t[T_SPEND][sec][c] = s->t[T_PROD][sec][c] = s->t[T_TAX][sec][c] = 0;
        }
    }
    if (r.error) {
        snprintf(errbuf, errlen, "ran out of DATA while building the new game");
        return -1;
    }
    s->cur_city = 0;
    memcpy(s->map, d->world, sizeof s->map);   /* ARAGON.HTZ */
    s->move_army = -1;

    /* SWORD 098Bh: fixed unit types; 1640h: the ruler; 1870h: the standard units */
    soa_fixed_types(s, d);
    {   /* 1862h: the chronicle's first entry */
        char sn[9];
        soa_short_name(s, sn);
        snprintf(s->chronicle, sizeof s->chronicle,
                 "April 871 QJ: %s becomes|ruler of the small city called Aladda|"
                 "after the death of the child's father.||", sn);
    }
    if (soa_build_party(s, d, setup->player_class, setup->standard_units)) {
        snprintf(errbuf, errlen, "ran out of DATA while building the starting army");
        return -1;
    }
    /* the first month's moves (the army phase normally sets them; assumed for the start) */
    for (int a = 0; a < s->f.army_count; a++)
        for (int i = 0; i < s->f.army[a].count; i++) {
            int t = s->f.army[a].unit[i];
            s->f.design[soa_type_index(t)][DS_MOVES] = s->f.types[t][TY_MOVE];
        }
    return 0;
}

/* ---- .HS files: plain text, written with BASIC WRITE # ---- */

static void put_num(FILE *f, double v, int last)
{
    if (fabs(v) < 2e9 && v == floor(v)) fprintf(f, "%ld", (long)v);
    else fprintf(f, "%.7g", v);
    fputs(last ? "\r\n" : ",", f);
}

/* Layout from ARAGON's saver (A4EAh) and SWORD's loader (2346h) */
int soa_save_hs(const soa_state *s, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    put_num(f, s->year, 0); put_num(f, s->month, 0);
    for (int i = 0; i < 4; i++) put_num(f, s->party[i], i == 3);
    put_num(f, s->g7a40, 0); put_num(f, s->g7a42, 0);
    for (int i = 0; i < 4; i++) put_num(f, s->g16_19[i], i == 3);
    put_num(f, s->gold, 0); put_num(f, s->g7a50, 0);
    put_num(f, s->income_total, 0); put_num(f, s->expenses, 1);
    for (int c = 0; c < SOA_CITIES; c++) {
        fprintf(f, "\"%s\",", s->city_name[c]);
        put_num(f, s->population[c], 0); put_num(f, s->income[c], 1);
        for (int row = 0; row < SOA_ROWS; row++)
            put_num(f, s->v10[row][c], row == 3 || row == 7 || row == 10);
        for (int row = 0; row < 10; row++)
            put_num(f, s->v11[row][c], row == 3 || row == 7 || row == 9);
        for (int sec = 0; sec < SOA_SECTORS; sec++)
            for (int p = 0; p < SOA_PARAMS; p++) put_num(f, s->t[p][sec][c], p == 7);
    }
    for (int row = 8; row <= 10; row++) put_num(f, s->v10[row][SOA_GLOBAL_COL], row == 10);
    for (int row = 8; row <= 9; row++) put_num(f, s->v11[row][SOA_GLOBAL_COL], row == 9);
    return fclose(f) == 0 ? 0 : -1;
}

/* Tokenizer for INPUT #: items separated by commas or line breaks */
typedef struct { const char *p; int error; } hs_in;

static int hs_item(hs_in *in, char *tok, size_t len)
{
    const char *p = in->p;
    while (*p == ' ' || *p == '\r' || *p == '\n' || *p == ',') {
        if (*p == ',') { p++; break; }
        p++;
    }
    while (*p == ' ') p++;
    if (!*p) { in->error = 1; tok[0] = 0; in->p = p; return 0; }
    size_t n = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') { if (n + 1 < len) tok[n++] = *p; p++; }
        if (*p) p++;
    } else {
        while (*p && *p != ',' && *p != '\r' && *p != '\n') { if (n + 1 < len) tok[n++] = *p; p++; }
        while (n && tok[n - 1] == ' ') n--;
    }
    tok[n] = 0;
    in->p = p;
    return 1;
}

static double hs_num(hs_in *in) { char t[64]; hs_item(in, t, sizeof t); return strtod(t, NULL); }
static int hs_int(hs_in *in) { return soa_cint(hs_num(in)); }

int soa_load_hs(soa_state *s, const char *path, char *errbuf, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(errbuf, errlen, "cannot open %s", path); return -1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;

    soa_state keep = *s;   /* keep player name, difficulty, rng */
    memset(s, 0, sizeof *s);
    memcpy(s->player_name, keep.player_name, sizeof s->player_name);
    s->difficulty = keep.difficulty;
    s->opp_difficulty = keep.opp_difficulty;
    s->rng = keep.rng;
    s->f = keep.f;          /* armies live in the .HR file */

    hs_in in = { buf, 0 };
    s->year = hs_int(&in); s->month = hs_int(&in);
    for (int i = 0; i < 4; i++) s->party[i] = hs_int(&in);
    s->g7a40 = hs_int(&in); s->g7a42 = hs_int(&in);
    for (int i = 0; i < 4; i++) s->g16_19[i] = hs_int(&in);
    s->gold = hs_num(&in); s->g7a50 = hs_int(&in);
    s->income_total = hs_num(&in); s->expenses = hs_num(&in);
    for (int c = 0; c < SOA_CITIES; c++) {
        hs_item(&in, s->city_name[c], sizeof s->city_name[c]);
        s->population[c] = hs_num(&in); s->income[c] = hs_num(&in);
        for (int row = 0; row < SOA_ROWS; row++) s->v10[row][c] = hs_int(&in);
        for (int row = 0; row < 10; row++) s->v11[row][c] = hs_int(&in);
        for (int sec = 0; sec < SOA_SECTORS; sec++)
            for (int p = 0; p < SOA_PARAMS; p++) s->t[p][sec][c] = hs_int(&in);
    }
    for (int row = 8; row <= 10; row++) s->v10[row][SOA_GLOBAL_COL] = hs_int(&in);
    for (int row = 8; row <= 9; row++) s->v11[row][SOA_GLOBAL_COL] = hs_int(&in);
    free(buf);
    if (in.error) { snprintf(errbuf, errlen, "%s: file ended early", path); return -1; }
    return 0;
}

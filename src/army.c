/*
 * army.c - unit types, unit designs, the starting party and the monthly army phase.
 *
 * Sources (see ARMIES.md):
 *   SWORD.EXE 2769h  equipment table        RESTORE 10029
 *   SWORD.EXE 2818h  fixed unit types       RESTORE 10843
 *   SWORD.EXE 1870h  standard units         RESTORE 7465 / 7475 / 7484 / 7493 / 7501 by class
 *   SWORD.EXE 491Ch  character kit
 *   SWORD.EXE 2D79h  unit design calculator (only the cost, upkeep, level and move parts so far)
 *   ARAGON.EXE 559Bh army phase of the month (upkeep, training, move reset, attrition)
 *   ARAGON.EXE CE23h .HR record writer
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "internal.h"

/* Note on 8BA2h/8BAAh (SWORD) and 8EB6h/8EBEh (ARAGON): these are not variables but the
   runtime's floating-point temporaries tmp[80] and tmp[81], which hold the last partial
   result saved by the expression code. Each use below reads back a value computed a few
   instructions earlier. */

/* ARAGON 33EBh / SWORD 1BEBh: a ruler's favoured classes, which start with extra XP:
   Warrior - Infantry, Mtd.Inf; Knight - Mtd.Inf, Cavalry; Ranger - Bowmen, H.Bowmen. */
int soa_favoured_class(int ruler_cls, int c)
{
    return ((c == 1 || c == 2) && ruler_cls == 6) || ((c == 2 || c == 3) && ruler_cls == 7)
        || ((c == 4 || c == 5) && ruler_cls == 8);
}

int soa_type_index(int t) { return t > 39 ? t - 19 : t; }

static int imax(int a, int b) { return a > b ? a : b; }

/* ---------------- tables from SWORD.EXE ---------------- */

int soa_load_army_tables(soa_data *d)
{
    qb_reader r;
    memset(d->eq, 0, sizeof d->eq);
    qb_restore(&r, d->sword_data, d->sword_count, 10029);
    for (int cat = 0; cat < SOA_EQ_CAT; cat++) {
        qb_read_str(&r, d->eq_cat[cat], sizeof d->eq_cat[cat]);
        int n = qb_read_int(&r);
        if (n < 0 || n >= SOA_EQ_ITEM) return -1;
        d->eq_count[cat] = n;
        for (int item = 1; item <= n; item++) {
            qb_read_str(&r, d->eq_name[item][cat], sizeof d->eq_name[item][cat]);
            size_t l = strlen(d->eq_name[item][cat]);
            while (l && d->eq_name[item][cat][l - 1] == ' ') d->eq_name[item][cat][--l] = 0;
            for (int k = 0; k < SOA_EQ_K; k++) d->eq[k][item][cat] = qb_read_int(&r);
        }
    }
    for (int c = 0; c <= 10; c++) {
        qb_read_str(&r, d->class_name[c], sizeof d->class_name[c]);
        qb_read_str(&r, d->class_abbr[c], sizeof d->class_abbr[c]);
    }
    qb_restore(&r, d->sword_data, d->sword_count, 10843);
    for (int i = 0; i < SOA_FIXED; i++) {
        qb_read_str(&r, d->fixed_name[i], sizeof d->fixed_name[i]);
        for (int f = 0; f < SOA_FIELDS; f++) d->fixed[i][f] = qb_read_int(&r);
    }
    if (r.error) return -1;
    qb_restore(&r, d->sword_data, d->sword_count, 11272);
    for (int i = 0; i < 35; i++) {
        qb_read_str(&r, d->tmpl_name[i], sizeof d->tmpl_name[i]);
        for (int f = 0; f < 11; f++) d->tmpl[i][f] = qb_read_int(&r);
    }
    return r.error ? -1 : 0;
}

const char *soa_class_name(const soa_data *d, int cls)
{
    return (cls >= 0 && cls <= 10) ? d->class_name[cls] : "?";
}

const char *soa_item_name(const soa_data *d, int slot, int item)
{
    if (slot == 0 || slot == 9) {   /* the class: EQNAME$(10 * class + 0), characters + 9 */
        if (item < 1 || item >= SOA_EQ_ITEM || !d->eq_name[item][slot][0]) return "-";
        return d->eq_name[item][slot];
    }
    if (slot < 1 || slot > 8 || item < 1 || item > d->eq_count[slot]) return "-";
    return d->eq_name[item][slot];
}

const char *soa_item_slot_name(const soa_data *d, int slot)
{
    return slot >= 0 && slot < SOA_EQ_CAT ? d->eq_cat[slot] : "";
}

/* SWORD 2818h: types 100-124 */
void soa_fixed_types(soa_state *s, const soa_data *d)
{
    for (int i = 0; i < SOA_FIXED; i++) {
        int t = SOA_FIRST_FIXED + i, idx = soa_type_index(t);
        memset(s->f.design[idx], 0, sizeof s->f.design[idx]);   /* GOSUB 2C2Eh */
        s->f.xp[idx] = 0;
        snprintf(s->f.name[t], sizeof s->f.name[t], "%s", d->fixed_name[i]);
        for (int f = 0; f < SOA_FIELDS; f++) s->f.types[t][f] = d->fixed[i][f];
        s->f.types[t][TY_HITS] = soa_cint(d->fixed[i][TY_HITS] * (s->opp_difficulty + 1) * 0.25);
        /* 2A28h: field 17 scales with difficulty like the hits (tmp[81] = difficulty + 1) */
        s->f.types[t][17] = soa_cint(d->fixed[i][17] * (s->opp_difficulty + 1) * 0.25);
    }
    /* SWORD 2A7Ah: types 125-159 from templates, designed in scratch row 0. Their XP is
       (XP per level x level + 500) x men (2B95h: tmp[80] = the template's men). */
    for (int i = 0; i < 35; i++) {
        int t = 125 + i;
        int *ds = s->f.design[0];
        memset(ds, 0, sizeof s->f.design[0]);
        snprintf(s->f.name[t], sizeof s->f.name[t], "%s", d->tmpl_name[i]);
        int men = d->tmpl[i][0], c = d->tmpl[i][1], L = d->tmpl[i][2];
        for (int k = 1; k <= 8; k++) ds[k] = d->tmpl[i][2 + k];
        ds[DS_CLASS] = c;
        s->f.types[t][TY_MEN] = soa_cint(men * (s->opp_difficulty + 2) / 5.0);
        s->f.xp[0] = (c >= 1 && c <= 5 ? d->eq[6][c][0] * L + 500.0 : 0) * men;
        soa_design_unit_row(s, d, t, 0);
    }
    memset(s->f.design[0], 0, sizeof s->f.design[0]);
    s->f.xp[0] = 0;
}

/* ---------------- design calculator (SWORD 2D79h = ARAGON AC8Ch) ---------------- */


static int imin(int a, int b) { return a < b ? a : b; }
#define MIN3D(a, b) imin((a), (b))      /* FN 3Dh */

/*
 * Full port of the design calculator. From a unit's class, equipment, men and experience
 * it derives the level, the costs (DESIGN 10-12) and every TYPES field 1-19.
 * The two programs carry the same routine (SWORD 2D79h, ARAGON AC8Ch).
 */
void soa_design_unit(soa_state *s, const soa_data *d, int t)
{
    soa_design_unit_row(s, d, t, soa_type_index(t));
}

void soa_design_unit_row(soa_state *s, const soa_data *d, int t, int idx)
{
    soa_forces *f = &s->f;
    if (t < 0 || t >= SOA_TYPES || idx < 0 || idx >= SOA_DESIGNS) return;
    int *ds = f->design[idx], *ty = f->types[t];
    int c = ds[DS_CLASS], men = ty[TY_MEN];
    if (c < 1 || c > 10) return;

    /* level from experience */
    double per = c < 6 ? (double)d->eq[6][c][0] * imax(1, men) : (double)d->eq[6][c - 5][9];
    int L = per > 0 ? soa_cint(floor(f->xp[idx] / per)) : 0;
    ds[DS_LEVEL] = L;

    ds[DS_COST] = ds[DS_TRAIN] = ds[DS_UPKEEP] = 0;
    for (int i = 1; i < SOA_FIELDS; i++) ty[i] = 0;

    int load = 0, carry = 0;   /* 8AF6h, 8AF4h */
    for (int slot = 0; slot <= 8; slot++) {
        int item = ds[slot], cat = slot;
        if (slot == 0 && item > 5) { item -= 5; cat += 9; }
        if (item < 0 || item >= SOA_EQ_ITEM) continue;
        for (int k = 2; k <= 4; k++) ds[8 + k] += d->eq[k][item][cat];
        int e = d->eq[5][item][cat];
        if (e < 0) carry -= e; else load += e;
    }

    /* the ruler's class makes some unit classes cheaper */
    int ruler = f->design[1][DS_CLASS];
    double k = 1.0;
    if (ruler == 6 && (c == 1 || c == 2)) k = 0.5;
    else if ((ruler == 7 && (c == 2 || c == 3)) || (ruler == 8 && (c == 4 || c == 5))) k = 0.75;
    if (k != 1.0)
        for (int i = DS_COST; i <= DS_UPKEEP; i++) ds[i] = soa_cint(ds[i] * k);

    ty[TY_RANK] = c * 256 + L;

    int armor = ds[DS_ARMOR], shield = ds[DS_SHIELD], weapon = ds[DS_WEAPON], pole = ds[DS_POLE];
    int missile = ds[DS_MISSILE], bow = ds[DS_BOW], horse = ds[DS_HORSE], barding = ds[DS_BARDING];

    /* 3126h-35B0h: hits (1) and field 2 by class */
    if (c >= 6) {
        int hpl = soa_cint(7 - c * 0.5);
        int cap = soa_cint(15 - c * 0.5);     /* B070h: tmp[80] = c * 0.5 */
        ty[1] = MIN3D(cap, L + 1) * hpl + L * hpl;
        switch (c) {
        case 6:  ty[2] = 4 - 2 * pole + 2 * missile; break;
        case 7:  ty[2] = 8 - 2 * armor; break;
        case 8:  ty[2] = bow + 4; break;
        case 9:  ty[2] = 4; break;
        default: ty[2] = L / 5 + 6; break;
        }
    } else switch (c) {
        case 1:
            ty[1] = (MIN3D(L, 10) + 3) * men;
            ty[2] = 4 - armor - 2 * pole - L / 3 + 3 * missile;
            break;
        case 2:
            ty[1] = (MIN3D(L, 12) + 4) * men;
            ty[2] = 6 - armor - L / 4 + 4 * missile;
            break;
        case 3:
            ty[1] = (MIN3D(L, 12) + 5) * men;
            ty[2] = 4 - 2 * armor - L / 4;
            break;
        case 4:
            ty[1] = soa_cint(men * (MIN3D(L + 1, 10) / 3.0 + 1.0));
            ty[2] = 6 - L / 5 + bow;
            break;
        default:
            ty[1] = soa_cint(men * (MIN3D(L + 2, 10) * 0.5 + 2.0));
            ty[2] = 8 - L / 5 + bow;
            break;
    }

    /* 35B1h: fields 3 and 4 from armour and shield */
    int sh = (shield > 0 ? -1 : 0) + (shield > 1 ? -1 : 0);
    ty[3] = 9 - 2 * armor + sh;
    sh = (shield > 0 ? -1 : 0) + (shield == 2 ? -1 : 0);
    ty[4] = 9 - 2 * armor + 2 * sh;

    /* 3680h: weapon */
    if (weapon >= 4) {
        ty[9] = (MIN3D(10, L) + weapon - 1) * men;
        if (weapon == 4) ty[10] += 4;
    } else if (weapon > 0) {
        ty[9] = soa_cint(men * (weapon * 0.5 + MIN3D(10, L) * 0.5 + 1.0));
    }
    /* 376Ah: field 8 */
    if (c < 6) ty[8] = (MIN3D(8, L) + 5) * (8 - c);
    else       ty[8] = (MIN3D(8, L) + 5) * (12 - c) + 10;
    if (c == 6 || c == 7) ty[9] = soa_cint(ty[9] * (MIN3D(10, L) * 0.5 + 1.0));
    if (c >= 9) ty[10] = ty[10] - c + 11;

    /* 3888h: pole arm */
    if (pole > 0) {
        ty[9] += men * (pole + 1);
        ty[10] += 2;
    }
    if (pole == 2) ty[10] += 4;
    if (pole == 3) {
        if (c == 3) ty[9] = ty[9] + MIN3D(12, L) + 4;
        else if (c == 7) ty[9] += men * (MIN3D(8, L) / 2 + 2);
    }

    /* 39BCh: field 11 */
    if (c >= 9) ty[11] = MIN3D(15, L) * (c - 6) + 12;
    else if (c >= 4) ty[11] = MIN3D(10, L) * 2 + 20;
    else ty[11] = MIN3D(15, L) + 15;

    /* 3A7Fh: missile weapon */
    if (missile == 1)      { ty[12] = soa_cint(men * 1.5);  ty[7] = 3; }
    else if (missile == 2) { ty[12] = men;                  ty[7] = 2; }
    else if (missile == 3) { ty[12] = soa_cint(men * 0.75); ty[7] = 1; }
    if (c == 6) ty[12] = soa_cint(ty[12] + MIN3D(20, 2 * L) * 0.5);
    if (missile == 1) ty[13] += 1;
    else if (missile == 2) ty[13] += 2;
    if (missile > 0) { ty[14] = missile; ty[15] = 2 * missile; ty[16] = 3 * missile; }

    /* 3C52h: bow */
    if (bow > 0) {
        ty[7] = soa_cint(bow * 0.5);
        ty[12] += soa_cint(men * (0.25 * bow + 1.0));   /* BBC9h: tmp[80] = bow */
    }
    static const int bow_range[5][3] = { {0,0,0}, {5,11,26}, {2,8,17}, {5,14,29}, {8,17,32} };
    if (bow >= 1 && bow <= 4) {
        ty[14] = bow_range[bow][0]; ty[15] = bow_range[bow][1]; ty[16] = bow_range[bow][2];
    }

    /* 3DDBh: character classes */
    if (c == 8) {
        ty[7] += MIN3D(20, L);
        ty[9] = ty[9] * 5 + 2;
        ty[12] += 2 * MIN3D(12, L) + 4;
        if (bow == 0) { ty[14] = soa_cint(L * 0.5 + 2); ty[15] = L + 3; ty[16] = 2 * L + 5; }
    } else if (c == 9) {
        ty[7] = MIN3D(20, L) * 6 + 10;
        ty[17] = soa_cint(MIN3D(20, L) * 0.5 + 1);
        ty[9] = ty[9] * 5 + 2 * MIN3D(20, 2 * L);
        ty[12] = MIN3D(15, L) + 10;
        ty[13] += 3;
        ty[14] = soa_cint(L * 0.5 + 2); ty[15] = L + 4; ty[16] = ty[15];
    } else if (c == 10) {
        ty[7] = MIN3D(20, L) * 8 + 10;
        ty[9] += MIN3D(10, L) * 5;
        ty[12] = MIN3D(15, L) * 2 + 10;
        ty[13] += 2;
        ty[14] = soa_cint(2 * L / 3.0 + 2); ty[15] = L + 3; ty[16] = soa_cint(L * 1.5 + 4);
    }

    /* 4119h: horse. The compiled code adds (horse + 1) / 2 to field 4, so a unit with no
       horse still gets +0.5 before rounding (CINT rounds halves to even). */
    ty[4] = soa_cint(ty[4] + (horse + 1) * 0.5);
    if ((c == 3 || c == 7 || c == 8) && horse > 1) ty[9] = soa_cint(ty[9] + men * horse * 0.5);
    ty[6] = 2;                                  /* stacking points per man */
    if (horse > 0) {
        ty[6] = horse + 3;
        if (c == 3 || c >= 6) ty[1] = soa_cint(ty[1] + men * horse * 0.25);
    }
    /* 4270h: barding */
    if (barding > 0) { ty[3] -= barding; ty[4] -= 1; }
    if (barding == 3) ty[3] -= 1;

    /* 42DFh: movement. 16 on foot, 39 - 3 * horse when mounted, reduced by load / carry */
    int base = horse == 0 ? 16 : 39 - 3 * horse;
    ty[TY_MOVE] = imax(2, soa_cint(base * (1.0 - (double)load / imax(1, carry))));

    /* 43BCh: field 19, class and ability bits */
    int fl = c << 8;
    if (c == 3 || c == 5 || c == 7 || c == 8) {
        if (barding > 1) fl |= 0x80;
        if (shield == 1) fl |= 0x10;
        else if (shield == 3) fl |= 0x20;
        if (bow > 0) fl |= 5;
        else if (pole == 3) fl |= 4;
        else fl |= weapon;
    } else {
        if (horse > 0) fl |= 0x80;
        if (shield > 0) fl |= shield << 4;
        if (bow > 0) fl |= bow > 2 ? 9 : 8;
        else if (pole > 0) fl |= pole + 5;
        else fl |= weapon;
    }
    if (t == 1 || t == 21 || t == 31) fl += 0x500;
    ty[TY_FLAGS] = fl;

    /* 471Ch: the ruler's special items, DESIGN(9, 1) bits */
    if (t == 1) {
        int items = ds[DS_ITEMS];
        if (items & 1) { ty[3] -= 2; ty[4] -= 4; }
        if (items & 2) ty[17] += 5;
        if (items & 4) ty[1] = soa_cint(ty[1] * 1.2);
        if (items & 8) switch (c) {
            case 6:  ty[8] += 20; ty[9] += 10; break;
            case 7:  ty[8] += 10; ty[9] += 8;  break;
            case 8:  ty[11] += 20; ty[12] += 5; break;
            case 9:  ty[3] -= 4; ty[4] -= 2;  break;
            default: ty[11] += 20; ty[12] += 10; break;
        }
    }
}

/* ---------------- starting party (SWORD 1870h) ---------------- */

/* SWORD 491Ch: a character's equipment by class and level */
static void kit(soa_state *s, int t)
{
    int idx = soa_type_index(t), *ds = s->f.design[idx];
    int c = ds[DS_CLASS], L = ds[DS_LEVEL];
    s->f.types[t][TY_MEN] = 1;
    for (int i = 1; i <= 8; i++) ds[i] = 0;

    ds[DS_ARMOR] = 1;                                     /* Robe */
    if (c == 8) ds[DS_ARMOR] = 3;                         /* Ranger: Chain */
    if (c == 9) ds[DS_ARMOR] = (L > soa_rnd(s) * 2 + 1) ? 3 : 2;
    if (c <= 7) ds[DS_ARMOR] = 4;                         /* Mail */
    /* C97Fh: BASIC evaluates both sides of AND, so the RND is drawn for every class */
    double r_plate = soa_rnd(s);
    if (c == 7 && L > r_plate * 3 + 3) ds[DS_ARMOR] = 5;   /* Plate */
    if (c == 6) ds[DS_SHIELD] = 1;
    if (c == 7) ds[DS_SHIELD] = 3;
    ds[DS_WEAPON] = 3;                                    /* Sword */
    if (c == 7 || c == 9) ds[DS_WEAPON] = 2;              /* Mace */
    if (c == 10) ds[DS_WEAPON] = 1;                       /* Dagger */
    switch (c) {
    case 6:
        ds[DS_POLE] = 1; ds[DS_MISSILE] = 1; ds[DS_HORSE] = 2; ds[DS_BARDING] = 1;
        break;
    case 7:
        ds[DS_POLE] = 3;
        if (L >= 2) { ds[DS_HORSE] = 3; ds[DS_BARDING] = 2; }
        else        { ds[DS_HORSE] = 2; ds[DS_BARDING] = 1; }
        if (L > soa_rnd(s) * 3 + 2 || t == 1) ds[DS_BARDING] = 3;
        break;
    case 8:
        ds[DS_BOW] = L >= 5 ? 4 : 2;
        ds[DS_HORSE] = 2; ds[DS_BARDING] = 2;
        break;
    case 9:
        ds[DS_HORSE] = 1; ds[DS_BARDING] = 1;
        break;
    }
    /* CC56h: (t = 1 OR L > 2 + 2 RND) AND class 10: again drawn for every class */
    double r_horse = soa_rnd(s);
    if (c == 10 && (L > r_horse * 2 + 2 || t == 1)) { ds[DS_HORSE] = 1; ds[DS_BARDING] = 1; }
}

static double unit_price(const soa_state *s, int t)
{
    const int *ds = s->f.design[soa_type_index(t)];
    int L = ds[DS_LEVEL];
    return ds[DS_COST] + ds[DS_TRAIN] * L * (L + 1) * 0.5;
}

/* SWORD 1CF4h: put the unit with the ruler (map placement itself is not ported) */
static void join_army(soa_state *s, int army, int t)
{
    soa_army *a = &s->f.army[army];
    int *ds = s->f.design[soa_type_index(t)];
    ds[DS_X] = a->x; ds[DS_Y] = a->y;
    if (a->count < SOA_ARMY_UNITS) a->unit[a->count++] = t;
}

/* SWORD 491Ch / ARAGON C82Eh: one man, XP for the level, equipment */
void soa_character_kit(soa_state *s, const soa_data *d, int t)
{
    int idx = soa_type_index(t), c = s->f.design[idx][DS_CLASS];
    kit(s, t);
    s->f.xp[idx] = (double)s->f.design[idx][DS_LEVEL] * d->eq[6][c - 5][9];
}

int soa_build_party(soa_state *s, const soa_data *d, int pclass, int standard)
{
    soa_forces *f = &s->f;
    if (pclass < 6 || pclass > 10) pclass = 6;

    /* the ruler, type 1 (1640h-1688h) */
    snprintf(f->name[1], sizeof f->name[1], "%.16s", s->player_name);
    f->design[1][DS_CLASS] = pclass;
    f->design[1][DS_LEVEL] = 12 - pclass;
    soa_character_kit(s, d, 1);
    soa_design_unit(s, d, 1);

    /* one army at Aladda; v10 row 10 holds city locations as x * 100 + y (checked against
       the city layer of ARAGON.HTZ) */
    f->army_count = 1;
    soa_army *a = &f->army[0];
    memset(a, 0, sizeof *a);
    a->city = 0;
    a->x = s->v10[ROW_10][0] / 100;
    a->y = s->v10[ROW_10][0] % 100;
    join_army(s, 0, 1);
    if (!standard) return 0;

    static const int start_line[5] = { 7465, 7475, 7484, 7493, 7501 };
    qb_reader r;
    qb_restore(&r, d->sword_data, d->sword_count, start_line[pclass - 6]);

    int plvl = f->design[1][DS_LEVEL];
    int heroes = qb_read_int(&r);
    for (int t = 2; t <= heroes + 1 && t <= 20; t++) {
        int idx = soa_type_index(t);
        qb_read_str(&r, f->name[t], sizeof f->name[t]);
        int c = qb_read_int(&r);
        int L = soa_cint(floor(soa_rnd(s) * plvl / 3.0 + 1.0));
        if (c == pclass) L++;
        L = soa_clampi(L, 1, plvl - 1);
        f->design[idx][DS_CLASS] = c;
        f->design[idx][DS_LEVEL] = L;
        soa_character_kit(s, d, t);
        soa_design_unit(s, d, t);
        join_army(s, 0, t);
        s->gold -= unit_price(s, t);
    }

    int units = qb_read_int(&r);
    for (int t = SOA_FIRST_UNIT; t < SOA_FIRST_UNIT + units && t <= SOA_LAST_UNIT; t++) {
        int idx = soa_type_index(t);
        qb_read_str(&r, f->name[t], sizeof f->name[t]);
        int men = qb_read_int(&r);
        int c = qb_read_int(&r);
        for (int i = 1; i <= 8; i++) f->design[idx][i] = qb_read_int(&r);
        f->design[idx][DS_CLASS] = c;
        f->design[idx][DS_LEVEL] = 0;
        f->types[t][TY_MEN] = men;
        f->xp[idx] = men * d->eq[6][c][0] * 0.5;
        /* 1C48h: + tmp[81] = men x XP per level for the ruler's favoured classes */
        if (soa_favoured_class(f->design[1][DS_CLASS], c)) f->xp[idx] += men * d->eq[6][c][0];
        soa_design_unit(s, d, t);
        join_army(s, 0, t);
        s->gold -= men * unit_price(s, t);
        s->v10[ROW_RECRUIT][0] -= men;
    }
    return r.error ? -1 : 0;
}

/* ---------------- army phase (ARAGON 559Bh) ---------------- */

double soa_unit_upkeep(const soa_state *s, int t)
{
    const int *ds = s->f.design[soa_type_index(t)];
    return (double)ds[DS_UPKEEP] * s->f.types[t][TY_MEN] * (ds[DS_LEVEL] + 10) / 100.0;
}

static void remove_unit(soa_army *a, int i)
{
    memmove(&a->unit[i], &a->unit[i + 1], sizeof a->unit[0] * (size_t)(a->count - i - 1));
    a->count--;
}

void soa_army_phase(soa_state *s, const soa_data *d, const soa_io *io)
{
    soa_forces *f = &s->f;
    s->g7a40 = 0;
    int prev_level = -1;
    s->expenses = 0;                 /* 55ACh: 7A56h = 0 */
    int lost_total = 0;

    for (int ai = 0; ai < f->army_count; ai++) {
        soa_army *a = &f->army[ai];
        /* 5604h: attrition outside a city, or in a city whose status is over 299 */
        int att = 0;
        if (a->city < 0 || a->city >= SOA_CITIES || s->v10[ROW_STATUS][a->city] > 299)
            att = soa_cint(s->g16_19[1] * 0.5);         /* 7A46h, script kind 17 */

        for (int i = 0; i < a->count; i++) {
            int t = a->unit[i], idx = soa_type_index(t);
            int *ds = f->design[idx], *ty = f->types[t];

            s->expenses += soa_unit_upkeep(s, t);

            if (ds[DS_TRAINING] > 0) {
                ds[DS_TRAINING] = 0;
                /* 570Bh: 500 XP per man */
                f->xp[idx] += ty[TY_MEN] * 500.0;
            }

            int mv = ty[TY_MOVE];
            if (ds[DS_STATE] & 1) mv = imax(1, soa_cint(mv * 0.5));
            ds[DS_MOVES] = mv;

            if (att > 0) {
                int lost = 0;
                if (t != 1) {
                    /* 57D0h: the level in 8BEAh is whatever the last design calculation
                       left there, which is the previous unit's (the calculator runs at the
                       end of each unit's step). The first unit uses its own. */
                    int lvl = prev_level >= 0 ? prev_level : (ty[TY_RANK] & 0x7f);
                    double den = soa_rnd(s) * lvl * 15.0 + soa_rnd(s) * 60.0 + 75.0;
                    lost = soa_cint(ty[TY_MEN] * att / den);
                    if (ds[DS_STATE] & 1) lost = soa_cint(lost * 0.5);
                    if (att > soa_rnd(s) * 100.0) lost++;
                }
                if (lost > 0) {
                    lost_total += lost;
                    ty[TY_MEN] -= lost;
                    if (t < SOA_FIRST_UNIT) soa_textf(io, "%s has died.", f->name[t]);
                }
            }
            /* 596Ch: every unit is recalculated (new level after training or losses) */
            soa_design_unit(s, d, t);
            prev_level = ds[DS_LEVEL];
            if (ty[TY_MEN] <= 0) {
                ty[TY_MEN] = 0;
                remove_unit(a, i);
                i--;
            }
        }
    }
    /* drop empty armies */
    int n = 0;
    for (int ai = 0; ai < f->army_count; ai++)
        if (f->army[ai].count > 0) f->army[n++] = f->army[ai];
    f->army_count = n;

    s->last_attrition = lost_total;
    if (lost_total > 0) soa_textf(io, "Attrition: %d men.", lost_total);
}

/* ---------------- .HR files ---------------- */

/* Microsoft Binary Format single (MKS$ / CVS) */
static void to_mbf(double v, unsigned char b[4])
{
    memset(b, 0, 4);
    if (v == 0) return;
    int neg = v < 0, e;
    double m = frexp(fabs(v), &e);          /* 0.5 <= m < 1 */
    unsigned long man = (unsigned long)floor(m * 16777216.0 + 0.5);
    if (man >= 16777216UL) { man >>= 1; e++; }
    if (e + 128 <= 0) return;
    if (e + 128 > 255) e = 127;
    b[0] = man & 0xff; b[1] = (man >> 8) & 0xff;
    b[2] = ((man >> 16) & 0x7f) | (neg ? 0x80 : 0);
    b[3] = (unsigned char)(e + 128);
}

static double from_mbf(const unsigned char b[4])
{
    if (b[3] == 0) return 0;
    unsigned long man = (unsigned long)b[0] | ((unsigned long)b[1] << 8) | ((unsigned long)(b[2] | 0x80) << 16);
    double v = ldexp((double)man / 16777216.0, b[3] - 128);
    return (b[2] & 0x80) ? -v : v;
}

static int saved_type(int t) { return (t >= 1 && t <= 20) || (t >= SOA_FIRST_UNIT && t <= SOA_LAST_UNIT); }

int soa_save_hr(const soa_state *s, const char *path)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    soa_state tmp = *s;          /* CDC7h copies roster data into the design rows */
    for (int ai = 0; ai < tmp.f.army_count; ai++) {
        const soa_army *a = &tmp.f.army[ai];
        for (int i = 0; i < a->count; i++) {
            int *ds = tmp.f.design[soa_type_index(a->unit[i])];
            ds[DS_X] = a->x; ds[DS_Y] = a->y;
        }
    }
    for (int t = 1; t <= SOA_LAST_UNIT; t++) {
        if (!saved_type(t)) continue;
        int idx = soa_type_index(t);
        unsigned char rec[100];
        memset(rec, ' ', 16);
        size_t l = strlen(tmp.f.name[t]);
        memcpy(rec, tmp.f.name[t], l > 16 ? 16 : l);
        to_mbf(tmp.f.xp[idx], rec + 16);
        for (int i = 0; i < SOA_FIELDS; i++) {
            unsigned v = (unsigned)tmp.f.design[idx][i] & 0xffff;
            rec[20 + 2 * i] = (unsigned char)(v & 0xff); rec[21 + 2 * i] = (unsigned char)(v >> 8);
            v = (unsigned)tmp.f.types[t][i] & 0xffff;
            rec[60 + 2 * i] = (unsigned char)(v & 0xff); rec[61 + 2 * i] = (unsigned char)(v >> 8);
        }
        fseek(fp, (long)(idx - 1) * 100, SEEK_SET);     /* PUT #1, idx */
        fwrite(rec, 1, sizeof rec, fp);
    }
    return fclose(fp) == 0 ? 0 : -1;
}

static int s16(const unsigned char *p) { int v = p[0] | (p[1] << 8); return v > 0x7fff ? v - 0x10000 : v; }

int soa_load_hr(soa_state *s, const soa_data *d, const char *path, char *errbuf, size_t errlen)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(errbuf, errlen, "cannot open %s", path); return -1; }
    memset(&s->f, 0, sizeof s->f);
    for (int t = 1; t <= SOA_LAST_UNIT; t++) {
        if (!saved_type(t)) continue;
        int idx = soa_type_index(t);
        unsigned char rec[100];
        if (fseek(fp, (long)(idx - 1) * 100, SEEK_SET) || fread(rec, 1, sizeof rec, fp) != sizeof rec) continue;
        int l = 16;
        while (l > 0 && (rec[l - 1] == ' ' || rec[l - 1] == 0)) l--;
        memcpy(s->f.name[t], rec, (size_t)l);
        s->f.name[t][l] = 0;
        s->f.xp[idx] = from_mbf(rec + 16);
        for (int i = 0; i < SOA_FIELDS; i++) {
            s->f.design[idx][i] = s16(rec + 20 + 2 * i);
            s->f.types[t][i] = s16(rec + 60 + 2 * i);
        }
    }
    fclose(fp);
    soa_fixed_types(s, d);

    /* rebuild armies from unit positions (type 1 first so the ruler leads) */
    for (int t = 1; t <= SOA_LAST_UNIT; t++) {
        if (!saved_type(t) || s->f.types[t][TY_MEN] <= 0) continue;
        int *ds = s->f.design[soa_type_index(t)];
        int ai;
        for (ai = 0; ai < s->f.army_count; ai++)
            if (s->f.army[ai].x == ds[DS_X] && s->f.army[ai].y == ds[DS_Y]) break;
        if (ai == s->f.army_count) {
            if (ai == SOA_MAX_ARMIES) continue;
            soa_army *a = &s->f.army[s->f.army_count++];
            memset(a, 0, sizeof *a);
            a->x = ds[DS_X]; a->y = ds[DS_Y]; a->city = -1;
            for (int c = 0; c < SOA_CITIES; c++)
                if (s->v10[ROW_10][c] == a->x * 100 + a->y) { a->city = c; break; }
        }
        soa_army *a = &s->f.army[ai];
        if (a->count < SOA_ARMY_UNITS) a->unit[a->count++] = t;
    }
    return 0;
}

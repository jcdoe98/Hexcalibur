/*
 * units.c - the unit menu of ARAGON.EXE (2F82h): Make, Hire, Reinforce, Decommission,
 * Join, Equip, Train and Name. See ARMIES.md.
 *
 * Every command works on the army the ruler (type 1) is in, the same as the original,
 * which only lists the units on the ruler's hex. Each takes a `commit` flag: with 0 it
 * only checks the order and reports the price, leaving the game untouched.
 * A positive price is paid; a negative one is a refund.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "internal.h"

#define STACK_LIMIT 200          /* 89F4h */

static const char *const err_text[] = {
    "",
    "Select a unit in your army.",
    "You may only have 60 different units.",
    "You do not have that many recruits.",
    "Insufficient Funds.",
    "This would exceed Stacking Limit.",
    "Cannot do that after Training.",
    "Unit has already been Trained.",
    "Unit cannot exceed Commander Level.",
    "Cannot Join units of differing Class.",
    "Cannot Join with the same unit.",
    "Cannot Join Characters.",
    "That equipment is not allowed.",
    "You cannot Hire any more leaders.",
    "You need a level to Hire more.",
    "ERROR: Enter a name!",
    "Your ruler has no army.",
};

const char *soa_unit_error_text(int err)
{
    if (err < 0 || err >= (int)(sizeof err_text / sizeof err_text[0])) return "?";
    return err_text[err];
}

/* ---------------- helpers ---------------- */

typedef struct {
    int    t;
    int    types[SOA_FIELDS], design[SOA_FIELDS];
    double xp;
    char   name[17];
} saved_row;

static void save_row(const soa_state *s, int t, saved_row *r)
{
    int idx = soa_type_index(t);
    r->t = t;
    memcpy(r->types, s->f.types[t], sizeof r->types);
    memcpy(r->design, s->f.design[idx], sizeof r->design);
    r->xp = s->f.xp[idx];
    memcpy(r->name, s->f.name[t], sizeof r->name);
}

static void restore_row(soa_state *s, const saved_row *r)
{
    int idx = soa_type_index(r->t);
    memcpy(s->f.types[r->t], r->types, sizeof r->types);
    memcpy(s->f.design[idx], r->design, sizeof r->design);
    s->f.xp[idx] = r->xp;
    memcpy(s->f.name[r->t], r->name, sizeof r->name);
}

int soa_ruler_army(const soa_state *s)
{
    for (int a = 0; a < s->f.army_count; a++)
        for (int i = 0; i < s->f.army[a].count; i++)
            if (s->f.army[a].unit[i] == 1) return a;
    return -1;
}

static int in_ruler_army(const soa_state *s, int t)
{
    int a = soa_ruler_army(s);
    if (a < 0) return 0;
    for (int i = 0; i < s->f.army[a].count; i++)
        if (s->f.army[a].unit[i] == t) return 1;
    return 0;
}

/* recruits of the city the ruler's army stands in (column 20 when in open country, as the original) */
static int *recruit_pool(soa_state *s)
{
    int a = soa_ruler_army(s);
    int c = a >= 0 ? s->f.army[a].city : -1;
    if (c < 0 || c >= SOA_CITIES) c = SOA_CITIES;
    return &s->v10[ROW_RECRUIT][c];
}

int soa_recruits_here(const soa_state *s)
{
    return *recruit_pool((soa_state *)s);
}

static void add_to_ruler_army(soa_state *s, int t)
{
    int a = soa_ruler_army(s);
    soa_army *ar = &s->f.army[a];
    int *ds = s->f.design[soa_type_index(t)];
    ds[DS_X] = ar->x; ds[DS_Y] = ar->y;
    ds[DS_MOVES] = s->f.types[t][TY_MOVE];     /* roster word 3 = TYPES 5 */
    if (ar->count < SOA_ARMY_UNITS) ar->unit[ar->count++] = t;
}

static void remove_from_armies(soa_state *s, int t)
{
    for (int a = 0; a < s->f.army_count; a++) {
        soa_army *ar = &s->f.army[a];
        for (int i = 0; i < ar->count; i++)
            if (ar->unit[i] == t) {
                memmove(&ar->unit[i], &ar->unit[i + 1], sizeof ar->unit[0] * (size_t)(ar->count - i - 1));
                ar->count--;
                return;
            }
    }
}

static int is_unit(int t)  { return t >= SOA_FIRST_UNIT && t <= SOA_LAST_UNIT; }
static int usable(int t)   { return (t >= 1 && t <= 20) || is_unit(t); }
static int xp_per_level(const soa_data *d, int cls) { return d->eq[6][cls][0]; }

/* ---------------- equipment choices (ARAGON 5188h / 5101h) ---------------- */

static int class_mask(const soa_data *d, int cls)
{
    return cls < 6 ? d->eq[0][cls][0] : d->eq[0][cls - 5][9];
}

/* The ruler's class item (DESIGN(9, 1) bit 8) keeps one slot fixed. Returns the item or -1. */
static int forced_item(const soa_state *s, int t, int cat)
{
    if (t != 1 || !(s->f.design[1][DS_ITEMS] & 8)) return -1;
    int c = s->f.design[1][DS_CLASS];
    if (cat == 2 && c == 9) return 1;   /* Priest: Small shield */
    if (cat == 3 && c == 6) return 3;   /* Warrior: Sword */
    if (cat == 4 && c == 7) return 3;   /* Knight: Lance */
    if (cat == 6 && c == 8) return 4;   /* Ranger: Compound bow */
    return -1;
}

static int item_ok(const soa_data *d, int cat, int item, int mask, int level)
{
    if (item == 0) return 1;
    if (item < 1 || item > d->eq_count[cat]) return 0;
    if (d->eq[1][item][cat] & mask) return 0;
    if (cat != 0 && cat != 9 && d->eq[6][item][cat] > level) return 0;
    return 1;
}

int soa_unit_items(const soa_state *s, const soa_data *d, int t, int cat, const int sel[9], int out[6])
{
    if (cat < 1 || cat > 8 || !usable(t)) return 0;
    int idx = soa_type_index(t);
    int mask = class_mask(d, s->f.design[idx][DS_CLASS]);
    for (int k = 1; k < cat; k++)
        if (sel[k] > 0 && sel[k] < SOA_EQ_ITEM) mask |= d->eq[0][sel[k]][k];
    int n = 0;
    int forced = forced_item(s, t, cat);
    if (forced >= 0) { out[n++] = forced; return n; }
    if (cat == 8 && sel[DS_HORSE] <= 0) { out[n++] = 0; return n; }
    out[n++] = 0;
    for (int item = 1; item <= d->eq_count[cat]; item++)
        if (item_ok(d, cat, item, mask, s->f.design[idx][DS_LEVEL])) out[n++] = item;
    return n;
}

/* ---------------- commands ---------------- */

/* Make (ARAGON 3183h): a new unit of a class, filled from the recruits here. The original
   then goes straight on to Equip; call soa_unit_equip for that. */
int soa_unit_make(soa_state *s, const soa_data *d, int cls, int men, const char *name,
                  int commit, double *cost, int *out_type)
{
    if (cost) *cost = 0;
    if (soa_ruler_army(s) < 0) return SOA_UERR_NO_ARMY;
    if (cls < 1 || cls > 5) return SOA_UERR_EQUIP;
    int t;
    for (t = SOA_FIRST_UNIT; t <= SOA_LAST_UNIT; t++)
        if (s->f.types[t][TY_MEN] <= 0) break;
    if (t > SOA_LAST_UNIT) return SOA_UERR_TOO_MANY_UNITS;
    int *pool = recruit_pool(s);
    if (men <= 0) men = *pool;                 /* blank answer = all recruits */
    if (men < 1 || men > *pool) return SOA_UERR_RECRUITS;

    saved_row keep;
    save_row(s, t, &keep);
    int idx = soa_type_index(t);
    memset(s->f.design[idx], 0, sizeof s->f.design[idx]);
    memset(s->f.types[t], 0, sizeof s->f.types[t]);
    s->f.design[idx][DS_CLASS] = cls;
    s->f.types[t][TY_MEN] = men;
    s->f.xp[idx] = men * xp_per_level(d, cls) * 0.5;
    /* 346Bh: + tmp[81] = men x XP per level for the ruler's favoured classes */
    if (soa_favoured_class(s->f.design[1][DS_CLASS], cls)) s->f.xp[idx] += men * xp_per_level(d, cls);
    soa_design_unit(s, d, t);

    int err = 0;
    double price = (double)s->f.design[idx][DS_COST] * men;
    if (s->f.types[t][TY_STACK] * men > STACK_LIMIT) err = SOA_UERR_STACK;
    else if (price > s->gold) err = SOA_UERR_FUNDS;
    else if (commit && (!name || !*name)) err = SOA_UERR_NAME;
    if (cost) *cost = price;
    if (err || !commit) { restore_row(s, &keep); return err; }

    *pool -= men;
    s->gold -= price;
    snprintf(s->f.name[t], sizeof s->f.name[t], "%.16s", name);
    add_to_ruler_army(s, t);
    if (out_type) *out_type = t;
    return 0;
}

/* Equip (ARAGON 4A45h): new equipment for slots 1-8. Pays or refunds the difference in
   recruiting cost for every man. */
int soa_unit_equip(soa_state *s, const soa_data *d, int t, const int equip[8], int commit, double *cost)
{
    if (cost) *cost = 0;
    if (!usable(t) || s->f.types[t][TY_MEN] <= 0 || !in_ruler_army(s, t)) return SOA_UERR_BAD_UNIT;
    int idx = soa_type_index(t);
    int *ds = s->f.design[idx];
    if (ds[DS_TRAINING] > 0) return SOA_UERR_TRAINING;

    int sel[9] = { ds[DS_CLASS] };
    int mask = class_mask(d, ds[DS_CLASS]);
    for (int cat = 1; cat <= 8; cat++) {
        int item = equip[cat - 1];
        int forced = forced_item(s, t, cat);
        if (forced >= 0) item = forced;
        if (cat == 8 && sel[DS_HORSE] <= 0) item = 0;
        if (!item_ok(d, cat, item, mask, ds[DS_LEVEL])) return SOA_UERR_EQUIP;
        sel[cat] = item;
        if (item > 0) mask |= d->eq[0][item][cat];
    }

    saved_row keep;
    save_row(s, t, &keep);
    int men = s->f.types[t][TY_MEN];
    int old_cost = ds[DS_COST], old_move = s->f.types[t][TY_MOVE];
    double frac = (double)ds[DS_MOVES] / (old_move ? old_move : 1);
    for (int cat = 1; cat <= 8; cat++) ds[cat] = sel[cat];
    soa_design_unit(s, d, t);

    int err = 0;
    double price = (double)(ds[DS_COST] - old_cost) * men;
    if (s->f.types[t][TY_STACK] * men > STACK_LIMIT) err = SOA_UERR_STACK;
    else if (price > 0 && price > s->gold) err = SOA_UERR_FUNDS;
    if (cost) *cost = price;
    if (err || !commit) { restore_row(s, &keep); return err; }

    s->gold -= price;
    ds[DS_MOVES] = soa_cint(s->f.types[t][TY_MOVE] * frac);
    return 0;
}

/* Train (ARAGON 4852h): one month of training, 500 XP per man at the next army phase. */
int soa_unit_train(soa_state *s, const soa_data *d, int t, int commit, double *cost)
{
    (void)d;
    if (cost) *cost = 0;
    if (!is_unit(t) || s->f.types[t][TY_MEN] <= 0 || !in_ruler_army(s, t)) return SOA_UERR_BAD_UNIT;
    int *ds = s->f.design[soa_type_index(t)];
    int L = ds[DS_LEVEL];
    if (s->f.design[1][DS_LEVEL] <= L) return SOA_UERR_LEVEL;
    if (ds[DS_TRAINING] > 0) return SOA_UERR_TRAINED;
    double price = (double)ds[DS_TRAIN] * (L + 10) * s->f.types[t][TY_MEN] / 10.0;
    if (cost) *cost = price;
    if (price > s->gold) return SOA_UERR_FUNDS;
    if (!commit) return 0;
    s->gold -= price;
    ds[DS_TRAINING] = 1;
    ds[DS_MOVES] = 0;
    return 0;
}

/* Reinforce (ARAGON 3D2Fh): add recruits. n <= 0 takes all available. */
int soa_unit_reinforce(soa_state *s, const soa_data *d, int t, int n, int commit, double *cost)
{
    if (cost) *cost = 0;
    if (!is_unit(t) || s->f.types[t][TY_MEN] <= 0 || !in_ruler_army(s, t)) return SOA_UERR_BAD_UNIT;
    int idx = soa_type_index(t), *ds = s->f.design[idx];
    if (ds[DS_TRAINING] > 0) return SOA_UERR_TRAINING;
    int *pool = recruit_pool(s);
    if (n <= 0 || n > *pool) n = *pool;
    if (n < 1) return SOA_UERR_RECRUITS;
    int men = s->f.types[t][TY_MEN];
    if (s->f.types[t][TY_STACK] * (n + men) > STACK_LIMIT) return SOA_UERR_STACK;
    double per = (double)xp_per_level(d, ds[DS_CLASS]) * (n + men);
    int L2 = per > 0 ? soa_cint(floor(s->f.xp[idx] / per)) : 0;
    double price = n * (ds[DS_COST] + ds[DS_TRAIN] * (L2 + 1.0) * (L2 + 2.0) / 20.0);
    if (cost) *cost = price;
    if (price > s->gold) return SOA_UERR_FUNDS;
    if (!commit) return 0;
    s->f.types[t][TY_MEN] = men + n;
    *pool -= n;
    s->gold -= price;
    soa_design_unit(s, d, t);
    return 0;
}

/* Decommission (ARAGON 4068h): send men home. n <= 0 sends them all. Units refund their
   recruiting cost; characters refund nothing. */
int soa_unit_decom(soa_state *s, const soa_data *d, int t, int n, int commit, double *cost)
{
    if (cost) *cost = 0;
    if (t < 2 || !usable(t) || s->f.types[t][TY_MEN] <= 0 || !in_ruler_army(s, t)) return SOA_UERR_BAD_UNIT;
    int idx = soa_type_index(t), *ds = s->f.design[idx];
    if (ds[DS_TRAINING] > 0) return SOA_UERR_TRAINING;
    int men = s->f.types[t][TY_MEN];
    if (n <= 0 || n > men) n = men;
    double price = is_unit(t) ? -(double)ds[DS_COST] * n : 0.0;
    if (cost) *cost = price;
    if (!commit) return 0;
    s->f.types[t][TY_MEN] = men - n;
    s->f.xp[idx] *= 1.0 - (double)n / men;
    *recruit_pool(s) += n;
    s->gold -= price;
    soa_design_unit(s, d, t);
    if (s->f.types[t][TY_MEN] <= 0) remove_from_armies(s, t);
    return 0;
}

/* Join (ARAGON 4355h): merge unit `from` into unit `into` (same class). Pays the
   equipment difference for the incoming men and their training up to the new level. */
int soa_unit_join(soa_state *s, const soa_data *d, int from, int into, int commit, double *cost)
{
    if (cost) *cost = 0;
    if (from < 1 || from > SOA_LAST_UNIT || into < 1 || into > SOA_LAST_UNIT) return SOA_UERR_BAD_UNIT;
    if (!is_unit(from) || !is_unit(into)) return SOA_UERR_CHARACTER;
    if (s->f.types[from][TY_MEN] <= 0 || !in_ruler_army(s, from)) return SOA_UERR_BAD_UNIT;
    if (s->f.types[into][TY_MEN] <= 0 || !in_ruler_army(s, into)) return SOA_UERR_BAD_UNIT;
    int ia = soa_type_index(from), ib = soa_type_index(into);
    int *da = s->f.design[ia], *db = s->f.design[ib];
    if (da[DS_TRAINING] > 0) return SOA_UERR_TRAINING;
    if (from == into) return SOA_UERR_SAME;
    if (da[DS_CLASS] != db[DS_CLASS]) return SOA_UERR_CLASS;
    if (db[DS_TRAINING] > 0) return SOA_UERR_TRAINING;
    int ma = s->f.types[from][TY_MEN], mb = s->f.types[into][TY_MEN];
    if (s->f.types[into][TY_STACK] * (ma + mb) > STACK_LIMIT) return SOA_UERR_STACK;

    /* The original takes the incoming count from 8C68h, a leftover from Reinforce; the
       joining unit's men are used here. */
    double per = (double)xp_per_level(d, db[DS_CLASS]) * (ma + mb);
    int L2 = per > 0 ? soa_cint(floor(s->f.xp[ib] / per)) : 0;
    double price = (double)ma * (db[DS_COST] - da[DS_COST]);
    if (L2 > da[DS_LEVEL])
        for (int l = da[DS_LEVEL]; l <= L2; l++)
            price += (double)ma * (l + 10) * db[DS_TRAIN] / 10.0;
    if (cost) *cost = price;
    if (price > s->gold) return SOA_UERR_FUNDS;
    if (!commit) return 0;
    s->f.types[from][TY_MEN] = 0;
    s->f.xp[ib] += s->f.xp[ia];
    s->f.types[into][TY_MEN] = ma + mb;
    s->gold -= price;
    soa_design_unit(s, d, into);
    remove_from_armies(s, from);
    return 0;
}

/* Hire (ARAGON 3707h). cls 6-10. With `free_hire` this is the "Your good showing has
   attracted a Character" event: no cost, no level limit, and cls 0 rolls the class.
   A NULL name gets one of the original's random names. */
int soa_hire(soa_state *s, const soa_data *d, int cls, const char *name, int free_hire,
             int commit, double *cost, int *out_type)
{
    if (cost) *cost = 0;
    if (soa_ruler_army(s) < 0) return SOA_UERR_NO_ARMY;
    int t;
    for (t = 2; t <= 20; t++)
        if (s->f.types[t][TY_MEN] <= 0) break;
    if (t > 20) return SOA_UERR_LEADERS;
    int rl = s->f.design[1][DS_LEVEL];
    if (!free_hire && rl * 2 + 1 < t) return SOA_UERR_NEED_LEVEL;

    unsigned long rng = s->rng;
    saved_row keep;
    save_row(s, t, &keep);

    if (free_hire && (cls < 6 || cls > 10)) {
        int r = soa_cint(soa_rnd(s) * 100);
        cls = r < 30 ? s->f.design[1][DS_CLASS] : r < 50 ? 6 : r < 70 ? 7 : r < 85 ? 8 : r < 95 ? 9 : 10;
    }
    if (cls < 6 || cls > 10) return SOA_UERR_EQUIP;
    int idx = soa_type_index(t);
    memset(s->f.design[idx], 0, sizeof s->f.design[idx]);
    memset(s->f.types[t], 0, sizeof s->f.types[t]);
    s->f.xp[idx] = 0;
    int L = soa_cint(floor(soa_rnd(s) * rl / 3.0 + 1.0));
    if (cls == s->f.design[1][DS_CLASS]) L++;
    L = soa_clampi(L, 1, rl - 1);
    s->f.design[idx][DS_CLASS] = cls;
    s->f.design[idx][DS_LEVEL] = L;
    soa_character_kit(s, d, t);
    soa_design_unit(s, d, t);

    double price = free_hire ? 0.0
                 : s->f.design[idx][DS_COST] + s->f.design[idx][DS_TRAIN] * L * (L + 1) * 0.5;
    if (cost) *cost = price;
    int err = price > s->gold ? SOA_UERR_FUNDS : 0;
    if (err || !commit) { restore_row(s, &keep); s->rng = rng; return err; }

    if (name && *name) {
        snprintf(s->f.name[t], sizeof s->f.name[t], "%.16s", name);
    } else {   /* 3B1Ah */
        static const char a[] = "AshEthOldUll", b[] = "furywardringinia";
        int i = (int)floor(soa_rnd(s) * 3.99) * 3;
        int j = (int)floor(soa_rnd(s) * 3.99) * 4;
        snprintf(s->f.name[t], sizeof s->f.name[t], "%.3s%.4s", a + i, b + j);
    }
    s->gold -= price;
    add_to_ruler_army(s, t);
    if (out_type) *out_type = t;
    return 0;
}

/* Name (ARAGON 3091h) */
int soa_unit_rename(soa_state *s, int t, const char *name)
{
    if (!usable(t) || s->f.types[t][TY_MEN] <= 0) return SOA_UERR_BAD_UNIT;
    if (!name || !*name) return SOA_UERR_NAME;
    snprintf(s->f.name[t], sizeof s->f.name[t], "%.16s", name);
    return 0;
}

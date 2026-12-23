/*
 * The army screen and the unit menu (ARAGON 2F82h): Make, Hire, Equip, Train, Reinforce,
 * Decommission, Join, Name. Orders work on the ruler's army, with recruits from the city
 * it stands in, as in the original; other armies can be looked at and renamed.
 *
 * Up/Down pick a unit, Left/Right pick an order, OK gives it, Back leaves.
 */
#include <stdarg.h>
#include "fe_internal.h"
#include <stdio.h>
#include <string.h>

enum { U_MAKE, U_HIRE, U_EQUIP, U_TRAIN, U_REINF, U_DECOM, U_JOIN, U_NAME, U_DONE, U_COUNT };
static const char *const order_name[U_COUNT] = { "Make", "Hire", "Equip", "Train", "Reinf", "Decom", "Join", "Name", "Done" };

/* what the number pickers price (their info callback has no context of its own) */
static int g_type, g_cls;

/* dialogs opened from here draw over the army screen */
static struct { int ai, sel, top, order; void (*old_bg)(app *); void *old_ctx; } g_view;


static const soa_army *army_of(app *a, int ai) { return &a->s->f.army[ai]; }

static int *design(app *a, int t) { return a->s->f.design[soa_type_index(t)]; }

static void draw_units(app *a, int ai, int sel, int top, int order)
{
    soa_state *s = a->s;
    const soa_army *ar = army_of(a, ai);
    int ruler = ai == soa_ruler_army(s);
    fe_draw_bg(a);
    int x = 10, y = 28, w = FE_W - 20, h = FE_H - 44;
    fe_panel(a, x, y, w, h, ruler ? "YOUR RULER'S ARMY" : "ARMY");
    fe_text(a, x + 12, y + 12, C_TEXT, "%s  hex %d,%d", ar->city >= 0 ? s->city_name[ar->city] : "Open country", ar->x, ar->y);
    fe_text(a, x + 300, y + 12, C_HI, "Gold %.0f", s->gold);
    if (ruler) fe_text(a, x + 430, y + 12, C_TEXT, "Recruits %d", soa_recruits_here(s));
    fe_text(a, x + 12, y + 34, C_DIM, "%-15s %-8s %4s %2s %3s", "Name", "Class", "Men", "Lv", "Mv");
    fe_text(a, x + 12, y + h - 46, C_DIM, "MENU: the unit's data screen");
    const int vis = 13;
    for (int i = 0; i < vis && top + i < ar->count; i++) {
        int k = top + i, t = ar->unit[k], yy = y + 52 + i * 16;
        const int *ds = design(a, t);
        if (k == sel) gfx_fill(&a->g, x + 6, yy - 1, 330, 17, C_SEL);
        fe_text(a, x + 12, yy, k == sel ? C_HI : C_TEXT, "%-15.15s %-8.8s %4d %2d %3d", s->f.name[t],
                soa_class_name(a->d, ds[DS_CLASS]), s->f.types[t][TY_MEN], ds[DS_LEVEL], ds[DS_MOVES]);
    }
    if (top > 0) fe_text(a, x + 320, y + 52, C_DIM, "^");
    if (top + vis < ar->count) fe_text(a, x + 320, y + 52 + (vis - 1) * 16, C_DIM, "v");

    /* the chosen unit */
    if (sel >= 0 && sel < ar->count) {
        int t = ar->unit[sel], dx = x + 350, yy = y + 34;
        const int *ds = design(a, t);
        fe_text(a, dx, yy, C_HI, "%.16s", s->f.name[t]); yy += 16;
        fe_text(a, dx, yy, C_TEXT, "%s, level %d%s", soa_class_name(a->d, ds[DS_CLASS]), ds[DS_LEVEL],
                ds[DS_TRAINING] ? " (training)" : ""); yy += 16;
        fe_text(a, dx, yy, C_TEXT, "Men %d  Hits %d", s->f.types[t][TY_MEN], s->f.types[t][TY_HITS]); yy += 16;
        fe_text(a, dx, yy, C_TEXT, "Moves %d of %d", ds[DS_MOVES], s->f.types[t][TY_MOVE]); yy += 16;
        fe_text(a, dx, yy, C_TEXT, "Upkeep %.1f GP", soa_unit_upkeep(s, t)); yy += 20;
        for (int slot = 1; slot <= 8; slot++, yy += 15) {
            int it = ds[slot];
            fe_text(a, dx, yy, it ? C_TEXT : C_DIM, "%-8s %s", soa_item_slot_name(a->d, slot), it ? soa_item_name(a->d, slot, it) : "-");
        }
    }
    /* orders */
    int oy = y + h - 26;
    gfx_fill(&a->g, x + 8, oy - 4, w - 16, 1, 0x404868);
    for (int i = 0; i < U_COUNT; i++) {
        int px = x + 14 + i * 68;
        int usable = ruler || i == U_NAME || i == U_DONE;
        if (i == order) gfx_fill(&a->g, px - 5, oy - 1, 62, 18, C_SEL);
        gfx_text(&a->g, px, oy, order_name[i], i == order ? C_HI : usable ? C_TEXT : 0x505870);
    }
}

static void say(app *a, const char *title, int err)
{
    if (err) fe_message(a, title, "%s", soa_unit_error_text(err));
}

static int price_ok(app *a, const char *title, const char *what, double cost)
{
    char q[120];
    if (cost >= 0) snprintf(q, sizeof q, "%s for %.0f GP?", what, cost);
    else snprintf(q, sizeof q, "%s? You get %.0f GP back.", what, -cost);
    return fe_confirm(a, title, q);
}

/* ---- Equip: one slot after another, then the price ---- */
static void equip(app *a, int t)
{
    soa_state *s = a->s;
    const int *ds = design(a, t);
    int sel[9] = { 0 };
    for (int k = 1; k <= 8; k++) sel[k] = ds[k];
    int slot = 1;
    while (slot <= 8 && !a->quit) {
        int out[6], n = soa_unit_items(s, a->d, t, slot, sel, out);
        if (n <= 1) { sel[slot] = 0; slot++; continue; }       /* nothing to choose */
        char lab[6][40], title[40];
        const char *opt[6];
        int cur = 0;
        for (int i = 0; i < n; i++) {
            snprintf(lab[i], sizeof lab[i], "%s", out[i] ? soa_item_name(a->d, slot, out[i]) : "none");
            opt[i] = lab[i];
            if (out[i] == sel[slot]) cur = i;
        }
        snprintf(title, sizeof title, "%s: %s", s->f.name[t], soa_item_slot_name(a->d, slot));
        int k = fe_choose_simple(a, title, opt, n, cur);
        if (k < 0) {
            /* Back: the slot before that had a choice, or give up */
            int p = slot - 1;
            while (p >= 1) { int o2[6]; if (soa_unit_items(s, a->d, t, p, sel, o2) > 1) break; p--; }
            if (p < 1) return;
            slot = p;
            continue;
        }
        sel[slot] = out[k];
        slot++;
    }
    int e[8];
    for (int k = 0; k < 8; k++) e[k] = sel[k + 1];
    double cost = 0;
    int err = soa_unit_equip(s, a->d, t, e, 0, &cost);
    if (err) { say(a, "EQUIP", err); return; }
    int same = 1;
    for (int k = 1; k <= 8; k++) if (sel[k] != ds[k]) same = 0;
    if (same) return;
    if (price_ok(a, "EQUIP", "Equip them so", cost)) say(a, "EQUIP", soa_unit_equip(s, a->d, t, e, 1, &cost));
}

/* ---- number pickers' prices ---- */
static void make_info(app *a, int v, char *out, size_t len)
{
    double cost = 0;
    int err = soa_unit_make(a->s, a->d, g_cls, v, "x", 0, &cost, NULL);
    if (err) snprintf(out, len, "%s", soa_unit_error_text(err));
    else snprintf(out, len, "Costs %.0f GP", cost);
}

static void reinf_info(app *a, int v, char *out, size_t len)
{
    double cost = 0;
    int err = soa_unit_reinforce(a->s, a->d, g_type, v, 0, &cost);
    if (err) snprintf(out, len, "%s", soa_unit_error_text(err));
    else snprintf(out, len, "Costs %.0f GP", cost);
}

static void decom_info(app *a, int v, char *out, size_t len)
{
    double cost = 0;
    int err = soa_unit_decom(a->s, a->d, g_type, v, 0, &cost);
    if (err) snprintf(out, len, "%s", soa_unit_error_text(err));
    else if (cost < 0) snprintf(out, len, "Refund %.0f GP", -cost);
    else snprintf(out, len, "They return to the recruits");
}

static void make_unit(app *a)
{
    soa_state *s = a->s;
    int pool = soa_recruits_here(s);
    if (pool < 1) { fe_message(a, "MAKE", "%s", soa_unit_error_text(SOA_UERR_RECRUITS)); return; }
    const char *cls[5];
    for (int c = 1; c <= 5; c++) cls[c - 1] = soa_class_name(a->d, c);
    int c = fe_choose_simple(a, "MAKE: WHAT KIND?", cls, 5, 0);
    if (c < 0) return;
    g_cls = c + 1;
    char lab[64];
    snprintf(lab, sizeof lab, "How many recruits? (%d here)", pool);
    int n = fe_ask_number(a, "MAKE", lab, 1, pool, 1, 10, pool, make_info);
    if (n < 1) return;
    double cost = 0;
    int err = soa_unit_make(s, a->d, g_cls, n, "x", 0, &cost, NULL);
    if (err) { say(a, "MAKE", err); return; }
    char name[17];
    snprintf(name, sizeof name, "%.16s", soa_class_name(a->d, g_cls));
    if (!fe_enter_text(a, "NAME THE UNIT", name, sizeof name)) return;
    char what[80];
    snprintf(what, sizeof what, "Make %d %s", n, soa_class_name(a->d, g_cls));
    if (!price_ok(a, "MAKE", what, cost)) return;
    int t = 0;
    err = soa_unit_make(s, a->d, g_cls, n, name, 1, &cost, &t);
    if (err) { say(a, "MAKE", err); return; }
    tut_event(a, TUT_EV_MAKE);
    int ra = soa_ruler_army(s);
    if (ra >= 0) g_view.sel = s->f.army[ra].count - 1;   /* show the new unit while equipping */
    equip(a, t);
}

static void hire(app *a)
{
    soa_state *s = a->s;
    char lab[5][48];
    const char *opt[5];
    for (int c = 6; c <= 10; c++) {
        double cost = 0;
        int err = soa_hire(s, a->d, c, NULL, 0, 0, &cost, NULL);
        if (err && err != SOA_UERR_FUNDS) snprintf(lab[c - 6], sizeof lab[c - 6], "%-8s  -", soa_class_name(a->d, c));
        else snprintf(lab[c - 6], sizeof lab[c - 6], "%-8s %6.0f GP", soa_class_name(a->d, c), cost);
        opt[c - 6] = lab[c - 6];
    }
    int k = fe_choose_simple(a, "HIRE A CHARACTER", opt, 5, 0);
    if (k < 0) return;
    int cls = k + 6;
    double cost = 0;
    int err = soa_hire(s, a->d, cls, NULL, 0, 0, &cost, NULL);
    if (err) { say(a, "HIRE", err); return; }
    static const char *const nm[] = { "Give a name", "Let them name themselves" };
    int how = fe_choose_simple(a, "HIRE", nm, 2, 0);
    if (how < 0) return;
    char name[17] = "";
    if (how == 0 && !fe_enter_text(a, "NAME", name, sizeof name)) return;
    char what[60];
    snprintf(what, sizeof what, "Hire a %s", soa_class_name(a->d, cls));
    if (!price_ok(a, "HIRE", what, cost)) return;
    int t = 0;
    err = soa_hire(s, a->d, cls, name[0] ? name : NULL, 0, 1, &cost, &t);
    if (err) say(a, "HIRE", err);
    else fe_message(a, "HIRE", "%s, a level %d %s, joins you.", s->f.name[t], design(a, t)[DS_LEVEL], soa_class_name(a->d, cls));
}

static void join(app *a, int ai, int from)
{
    soa_state *s = a->s;
    const soa_army *ar = army_of(a, ai);
    char lab[SOA_ARMY_UNITS][48];
    const char *opt[SOA_ARMY_UNITS];
    int idx[SOA_ARMY_UNITS], n = 0;
    for (int i = 0; i < ar->count; i++) {
        int t = ar->unit[i];
        if (t == from || t < 40) continue;
        if (design(a, t)[DS_CLASS] != design(a, from)[DS_CLASS]) continue;
        double cost = 0;
        int err = soa_unit_join(s, a->d, from, t, 0, &cost);
        snprintf(lab[n], sizeof lab[n], "%-16.16s %s", s->f.name[t], err ? soa_unit_error_text(err) : "");
        if (!err) snprintf(lab[n], sizeof lab[n], "%-16.16s %6.0f GP", s->f.name[t], cost);
        opt[n] = lab[n]; idx[n++] = t;
    }
    if (!n) { fe_message(a, "JOIN", "There's no other unit of that kind here to join."); return; }
    int k = fe_choose_simple(a, "JOIN WHICH UNIT?", opt, n, 0);
    if (k < 0) return;
    double cost = 0;
    int err = soa_unit_join(s, a->d, from, idx[k], 0, &cost);
    if (err) { say(a, "JOIN", err); return; }
    char what[80];
    snprintf(what, sizeof what, "Join %s into %s", s->f.name[from], s->f.name[idx[k]]);
    if (price_ok(a, "JOIN", what, cost)) say(a, "JOIN", soa_unit_join(s, a->d, from, idx[k], 1, &cost));
}

static void give_order(app *a, int ai, int order, int t)
{
    soa_state *s = a->s;
    double cost = 0;
    int err;
    g_type = t;
    switch (order) {
    case U_MAKE: make_unit(a); break;
    case U_HIRE: hire(a); break;
    case U_EQUIP:
        if (design(a, t)[DS_TRAINING]) { say(a, "EQUIP", SOA_UERR_TRAINING); break; }
        equip(a, t);
        break;
    case U_TRAIN:
        err = soa_unit_train(s, a->d, t, 0, &cost);
        if (err) { say(a, "TRAIN", err); break; }
        if (price_ok(a, "TRAIN", "Train them this month (no moves until then)", cost)) say(a, "TRAIN", soa_unit_train(s, a->d, t, 1, &cost));
        break;
    case U_REINF: {
        int pool = soa_recruits_here(s);
        if (pool < 1) { say(a, "REINFORCE", SOA_UERR_RECRUITS); break; }
        char lab[64];
        snprintf(lab, sizeof lab, "How many recruits? (%d here)", pool);
        int n = fe_ask_number(a, "REINFORCE", lab, 1, pool, 1, 10, pool, reinf_info);
        if (n < 1) break;
        err = soa_unit_reinforce(s, a->d, t, n, 0, &cost);
        if (err) { say(a, "REINFORCE", err); break; }
        char what[60];
        snprintf(what, sizeof what, "Add %d men", n);
        if (price_ok(a, "REINFORCE", what, cost)) say(a, "REINFORCE", soa_unit_reinforce(s, a->d, t, n, 1, &cost));
        break;
    }
    case U_DECOM: {
        if (t == 1) { fe_message(a, "DECOMMISSION", "Your ruler can't be sent home."); break; }
        int men = s->f.types[t][TY_MEN];
        int n = men > 1 ? fe_ask_number(a, "DECOMMISSION", "How many go home?", 1, men, 1, 10, men, decom_info) : men;
        if (n < 1) break;
        err = soa_unit_decom(s, a->d, t, n, 0, &cost);
        if (err) { say(a, "DECOMMISSION", err); break; }
        char what[80];
        if (n >= men) snprintf(what, sizeof what, "Disband %s", s->f.name[t]);
        else snprintf(what, sizeof what, "Send %d of %s home", n, s->f.name[t]);
        if (cost == 0) { if (fe_confirm(a, "DECOMMISSION", what)) say(a, "DECOMMISSION", soa_unit_decom(s, a->d, t, n, 1, &cost)); }
        else if (price_ok(a, "DECOMMISSION", what, cost)) say(a, "DECOMMISSION", soa_unit_decom(s, a->d, t, n, 1, &cost));
        break;
    }
    case U_JOIN:
        if (t < 40) { fe_message(a, "JOIN", "Only units can join each other."); break; }
        join(a, ai, t);
        break;
    case U_NAME: {
        char name[17];
        snprintf(name, sizeof name, "%.16s", s->f.name[t]);
        if (fe_enter_text(a, "NEW NAME", name, sizeof name)) say(a, "NAME", soa_unit_rename(s, t, name));
        break;
    }
    default: break;
    }
}


static void army_bg(app *a)
{
    a->bg = g_view.old_bg;
    a->bg_ctx = g_view.old_ctx;
    draw_units(a, g_view.ai, g_view.sel, g_view.top, g_view.order);
    a->bg = army_bg;
}


/* SHOWUNIT (WINDOW 3F13h, decomp/clean/WINDOW/units.bas): the original's unit data screen,
   on its own 40 x 25 text grid at twice the size, in its EGA colours (7 grey, 3 cyan) */
static int g_show_type;
#define SU_GREY 0xaaaaaau
#define SU_CYAN 0x00aaaau
static void su_at(app *a, int row, int col, uint32_t c, const char *fmt, ...)
{
    char buf[96];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    gfx_text(&a->g, col * 16, row * 16 + 4, buf, c);
}
static void show_unit_bg(app *a)
{
    soa_state *s = a->s;
    int t = g_show_type;
    const int *ty = s->f.types[t];
    static const int none[SOA_FIELDS];
    const int *ds = (t > 20 && t < 40) ? none : design(a, t);
    int cls = ds[DS_CLASS], lv = ds[DS_LEVEL];
    gfx_fill(&a->g, 0, 0, FE_W, FE_H, 0x000000);
    if (t < 40) su_at(a, 1, 6, SU_GREY, "%s %s Lv %d", s->f.name[t], soa_class_name(a->d, cls), lv);
    else su_at(a, 1, 6, SU_GREY, "%s %d %s Lv %d", s->f.name[t], ty[TY_MEN], soa_class_name(a->d, cls), lv);
    int x0, y0, x1, y1;                                   /* the picture, by its own origin */
    if (a->pics && soa_pics_bounds(a->pics, SOA_PIC_UNIT, ty[19], 3, &x0, &y0, &x1, &y1))
        fe_draw_pic(a, SOA_PIC_UNIT, ty[19], 3, (4 + x0) * 2, y0 * 2, 2);
    int maint = soa_cint((double)ds[DS_UPKEEP] * ty[TY_MEN] * (lv + 10) / 100);
    int train = soa_cint((double)ty[TY_MEN] * ds[DS_TRAIN] * (lv + 10) / 10);
    int range = soa_cint(1 + (11 - cls) * lv * 0.25), morale = soa_cint((cls - 4) * lv * 0.25);
    if (cls == 9) morale *= 2;
    if (cls == 10) morale = soa_cint(morale * 0.5);
    for (int k = 0; k <= 8; k++) {                        /* the equipment, rows 4-12 */
        int v = ds[k], j = k;
        if (k == 0 && v > 5) { j = 9; v -= 5; }
        char lab[16];
        snprintf(lab, sizeof lab, "%s:", soa_item_slot_name(a->d, j));
        su_at(a, k + 4, 0, SU_GREY, "%-10.10s%s", lab, v ? soa_item_name(a->d, j, v) : "None");
    }
    su_at(a, 4, 20, SU_GREY, "Make:   %d GP ea.", ds[DS_COST]);
    su_at(a, 5, 20, SU_GREY, "Maint:  %d GP/Mo", maint);
    if (t >= 40) su_at(a, 6, 20, SU_GREY, "Train:  %d GP/Lv", train);
    su_at(a, 7, 20, SU_CYAN, "TACTICAL DATA");
    su_at(a, 8, 20, SU_GREY, "Supply: %d GP", ty[TY_MEN] * ty[7]);
    su_at(a, 9, 20, SU_GREY, "Size:   %d (200)", ty[TY_MEN] * ty[6]);
    if (t < 40) {
        su_at(a, 10, 20, SU_CYAN, "COMMAND ABILITY");
        su_at(a, 11, 20, SU_GREY, "Range:  %d", range);
        su_at(a, 12, 20, SU_GREY, "Morale: %d", morale);
    }
    su_at(a, 14, 0, SU_CYAN, "COMBAT DATA");
    su_at(a, 15, 0, SU_GREY, "Hits:  %d", ty[1]);
    su_at(a, 15, 28, SU_GREY, "Move:   %d", ty[5]);
    su_at(a, 16, 0, SU_GREY, "AC:    %d hand, %d miss.", ty[3], ty[4]);
    if (ty[17] > 0) su_at(a, 16, 28, SU_GREY, "Regen:  %d", ty[17]);
    su_at(a, 17, 0, SU_GREY, "Hand:  %d%% %d dam, %d spec.", ty[8], ty[9], ty[10]);
    if (ty[12] > 0) {
        su_at(a, 18, 0, SU_GREY, "Miss:  %d%% %d dam, %d spec.", ty[11], ty[12], ty[13]);
        su_at(a, 19, 0, SU_GREY, "Range: %d short, %d medium, %d long.", ty[14], ty[15], ty[16]);
    }
    if (t < 40 && cls >= 8 && cls <= 10) {                /* a letter a spell, one per level */
        static const char *const sp[3] = { "GDLWMVRXHFBT", "VLRXBHFPTQCD", "LSCFMBHPQTDG" };
        int n = lv < 1 ? 1 : lv > 12 ? 12 : lv;
        su_at(a, 20, 0, SU_GREY, "Spell:  %.*s", n, sp[cls - 8]);
    }
    if (t == 1 && (ds[DS_ITEMS] & 15)) {                  /* the ruler's magic items */
        static const char *const own[5] = { " Sword", " Lance", " Bow", " Shield", " Wand" };
        char m[96] = "Magic:";
        if ((ds[DS_ITEMS] & 8) && cls >= 6 && cls <= 10) strcat(m, own[cls - 6]);
        if (ds[DS_ITEMS] & 1) strcat(m, " Amulet");
        if (ds[DS_ITEMS] & 2) strcat(m, " Sceptre");
        if (ds[DS_ITEMS] & 4) strcat(m, " Crown");
        su_at(a, 21, 0, SU_GREY, "%s", m);
    }
}

void fe_show_unit(app *a, int t)
{
    void (*old_bg)(app *) = a->bg; void *old_ctx = a->bg_ctx;
    g_show_type = t;
    a->bg = show_unit_bg;
    fe_draw_bg(a); fe_present(a);
    fe_wait(a);                                            /* WAITANYKEY */
    a->bg = old_bg; a->bg_ctx = old_ctx;
}

static void army_loop(app *a, int ai);

void fe_army_screen(app *a, int ai)
{
    g_view.old_bg = a->bg;
    g_view.old_ctx = a->bg_ctx;
    a->bg = army_bg;
    tut_lesson(a, TUT_ARMY);
    army_loop(a, ai);
    a->bg = g_view.old_bg;
    a->bg_ctx = g_view.old_ctx;
}

static void army_loop(app *a, int ai)
{
    soa_state *s = a->s;
    int sel = 0, top = 0, order = U_EQUIP;
    int leader = s->f.army[ai].count > 0 ? s->f.army[ai].unit[0] : 0;
    while (!a->quit) {
        /* orders can merge or empty armies: follow the leader */
        int cur = -1;
        for (int i = 0; i < s->f.army_count && cur < 0; i++)
            for (int k = 0; k < s->f.army[i].count; k++) if (s->f.army[i].unit[k] == leader) { cur = i; break; }
        if (cur < 0) cur = soa_ruler_army(s);
        if (cur < 0) return;
        ai = cur;
        const soa_army *ar = army_of(a, ai);
        if (sel >= ar->count) sel = ar->count - 1;
        if (sel < 0) sel = 0;
        if (sel < top) top = sel;
        if (sel >= top + 13) top = sel - 12;
        g_view.ai = ai; g_view.sel = sel; g_view.top = top; g_view.order = order;
        fe_draw_bg(a);
        fe_present(a);
        int k = fe_wait(a);
        int ruler = ai == soa_ruler_army(s);
        if (k == FE_UP && sel > 0) sel--;
        else if (k == FE_DOWN && sel < ar->count - 1) sel++;
        else if (k == FE_LEFT) order = (order + U_COUNT - 1) % U_COUNT;
        else if (k == FE_RIGHT) order = (order + 1) % U_COUNT;
        else if (k == FE_BACK) return;
        else if (k == FE_MENU && ar->count > 0) fe_show_unit(a, ar->unit[sel]);   /* SHOWUNIT */
        else if (k == FE_OK) {
            if (order == U_DONE) return;
            if (!ruler && order != U_NAME) { fe_message(a, "UNITS", "Orders need your ruler with this army."); continue; }
            int t = ar->count > 0 ? ar->unit[sel] : 0;
            int before = ar->count;
            give_order(a, ai, order, t);
            if (army_of(a, ai)->count > before) sel = army_of(a, ai)->count - 1;   /* the new unit */
        }
    }
}

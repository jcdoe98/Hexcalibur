/*
 * month.c - the end-of-month sequence (ARAGON 5574h-5BF0h) and the city economy.
 * Formulas follow ECONOMY.md; original addresses are noted for each step.
 * RND is soa_rnd(); CINT is soa_cint() (round half to even).
 */
#include <stdio.h>
#include <string.h>

#include "internal.h"

#define V10(row) s->v10[row][c]
#define V11(row) s->v11[row][c]
#define T(p, sec) s->t[p][sec][c]

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }

/* Potential = Population / T4 + 1, capped per sector (ARAGON 1DEBh) */
int soa_city_potential(const soa_state *s, int c, int sec)
{
    int people = T(T_PEOPLE, sec);
    if (people <= 0) return 0;
    int p = soa_cint(s->population[c] / people + 1.0);
    if (sec <= SEC_COMMERCE) p = min_i(60 - 10 * sec, p);
    else if (sec == SEC_STRUCT) p = min_i(16, p);
    else p = min_i(10, p);
    return p;
}

/* Cost column of the develop screen (ARAGON 1E87h) */
int soa_city_dev_cost(const soa_state *s, int c, int sec)
{
    int devel = T(T_DEVEL, sec), resrc = T(T_RESRC, sec);
    if (resrc > devel) return soa_cint(T(T_COSTF, sec) * (devel + 3) / 3.0);
    if (soa_city_potential(s, c, sec) > 0) return soa_cint(T(T_COSTF, sec) * (devel + 4) * 0.5);
    return 0;
}

/* ---- the City menu (ARAGON 096Ah, 0A17h): Develop, Conscript, Tax ----
   Offered on a city hex whose status is under 100 (yours); vassals and allies only get a
   status screen. No army has to be there. */
static int own_city(const soa_state *s, int c)
{
    return c >= 0 && c < SOA_CITIES && V10(ROW_STATUS) < 100;
}

/* 1990h-1BD6h: one development per sector per month; the Cost goes into Spend */
int soa_develop_sector(soa_state *s, int c, int sec)
{
    if (!own_city(s, c)) return SOA_CERR_NOT_YOURS;
    if (sec < 0 || sec >= SOA_SECTORS) return SOA_CERR_CANNOT_DEVELOP;
    int cost = soa_city_dev_cost(s, c, sec);
    if (cost <= 0) return SOA_CERR_CANNOT_DEVELOP;          /* "You cannot develop ..." */
    if (cost > s->gold) return SOA_CERR_FUNDS;              /* "You only have ... for development." */
    if (T(T_SPEND, sec) > 0) return SOA_CERR_ALREADY;       /* 1B0Bh: back to the menu */
    T(T_SPEND, sec) = cost;
    s->gold -= cost;
    return cost;
}

/* 15D3h-16B9h */
int soa_set_tax(soa_state *s, int c, int percent)
{
    if (!own_city(s, c)) return SOA_CERR_NOT_YOURS;
    if (percent < 0 || percent > 80) return SOA_CERR_BAD_RATE;   /* "You must use a RATE from 0 to 80 percent." */
    V10(ROW_TAX) = percent;
    return 0;
}

/* 16BCh-1724h: the Conscript screen's numbers */
int soa_conscript_info(const soa_state *s, int c, soa_conscript_quote *q)
{
    memset(q, 0, sizeof *q);
    if (!own_city(s, c)) return SOA_CERR_NOT_YOURS;
    q->batch = soa_cint(s->population[c] / 20.0);                                  /* "Number:" */
    q->each = soa_cint(20.0 - (V10(ROW_MORALE) + V10(ROW_LOYALTY) + V10(ROW_HEALTH)) / 50.0);  /* "Cost:" */
    q->max = (int)(s->population[c] * 0.5);
    return 0;
}

/* the price of n men: the per-man cost times one more for each full batch (1828h) */
static double conscript_cost(const soa_conscript_quote *q, int n)
{
    int mult = q->batch > 0 ? soa_cint((double)n / q->batch) : n;
    if (mult < 1) mult = 1;
    return (double)mult * n * q->each;
}

int soa_conscript_price(const soa_state *s, int c, int n, double *cost)
{
    soa_conscript_quote q;
    int e = soa_conscript_info(s, c, &q);
    if (e) return e;
    if (n <= 0) n = q.batch;                                /* "ALL" = one batch */
    if (n < 1) return SOA_CERR_NONE;
    if (n > s->population[c] * 0.5) return SOA_CERR_TOO_MANY;   /* "You cannot Conscript that many." */
    *cost = conscript_cost(&q, n);
    if (*cost > s->gold) return SOA_CERR_FUNDS;              /* "You cannot afford that many." */
    return n;
}

/* 1881h-1943h. n <= 0 means the default batch ("ALL"). Returns the men raised. */
int soa_conscript(soa_state *s, int c, int n)
{
    double cost = 0;
    n = soa_conscript_price(s, c, n, &cost);
    if (n < 0) return n;
    s->gold -= cost;
    V10(ROW_RECRUIT) += n;
    V11(ROW_TRIBUTE) -= n;              /* V11 row 0: this month's population change */
    s->population[c] -= n;
    /* 18B3h: unrest = CLAMP(CINT((2.5 + 5 RND) * n * (250 - loyalty) / population), -50, 50)
       (tmp[80] = n); morale loses twice that and loyalty once. */
    double f = (2.5 + soa_rnd(s) * 5.0) * n * (250 - V10(ROW_LOYALTY));
    int d = s->population[c] > 0 ? soa_clampi(soa_cint(f / s->population[c]), -50, 50) : 0;
    V10(ROW_MORALE) -= d * 2; V11(ROW_MORALE) -= d * 2;
    V10(ROW_LOYALTY) -= d;    V11(ROW_LOYALTY) -= d;
    return n;
}

const char *soa_city_error_text(int err)
{
    switch (err) {
    case SOA_CERR_NOT_YOURS:       return "That is not your city.";
    case SOA_CERR_CANNOT_DEVELOP:  return "You cannot develop that.";
    case SOA_CERR_FUNDS:           return "You cannot afford that.";
    case SOA_CERR_ALREADY:         return "Already developing that this month.";
    case SOA_CERR_BAD_RATE:        return "You must use a RATE from 0 to 80 percent.";
    case SOA_CERR_TOO_MANY:        return "You cannot Conscript that many.";
    case SOA_CERR_NONE:            return "No one to conscript.";
    default:                       return "";
    }
}

/* Mood update, run first for each city you own (ARAGON 5C10h) */
static void mood_update(soa_state *s, int c)
{
    int m = V10(ROW_MORALE), l = V10(ROW_LOYALTY), h = V10(ROW_HEALTH), tax = V10(ROW_TAX);
    s->mood_scratch = l;                                   /* 5C31h */

    int dm = soa_cint((soa_rnd(s) * 80 - tax - m - h) * 0.25 + 40);
    if (tax < 30) dm = soa_cint(dm + (35 - tax) * 0.5);
    V11(ROW_MORALE) = dm;
    V10(ROW_MORALE) = m + dm;

    int dl = soa_cint(((m - l) - tax + soa_rnd(s) * 30) * 0.125);
    if (tax < 25) dl = soa_cint(dl + (40 - tax) * 0.25);
    V11(ROW_LOYALTY) = dl;
    V10(ROW_LOYALTY) = l + dl;

    int dh = soa_cint((m - h + l - 100) * 0.0625 + soa_rnd(s) * 2);
    V11(ROW_HEALTH) = dh;
    V10(ROW_HEALTH) = h + dh;

    V11(ROW_TRIBUTE) = 0;
    V11(ROW_STORE) = 0;
    V11(ROW_TRADE) = 0;
    V11(ROW_RECRUIT) = 0;
}

/* Development and production (ARAGON 5DE7h-618Ah) */
static void develop(soa_state *s, int c)
{
    int E = soa_cint(V10(ROW_HEALTH) - soa_rnd(s) * V10(ROW_TAX) + soa_rnd(s) * V10(ROW_LOYALTY)
                     + soa_rnd(s) * V10(ROW_MORALE) + 50);

    for (int sec = 0; sec < SOA_SECTORS; sec++) {
        int devel = T(T_DEVEL, sec), resrc = T(T_RESRC, sec);
        int pot = soa_city_potential(s, c, sec);
        int spend = T(T_SPEND, sec);
        if (soa_city_dev_cost(s, c, sec) >= 1) {
            int dr = 0, gain = 0;
            if (spend > 0) gain++;
            if (devel == resrc && spend > 0) dr++;
            if (pot < resrc) {
                if (soa_rnd(s) * 100 < (resrc - pot) * (10 - sec)) dr--;
            } else {
                if (soa_rnd(s) * 100 < (10 - sec)) dr++;
            }
            if (soa_rnd(s) * 150 < (devel - resrc) * (10 - sec)) gain--;
            if (s->month < 2 && soa_rnd(s) < 0.1 - sec * 0.01) gain--;
            /* 5FA6h-5FEFh: resources drift, then the developed level moves by
               'gain' but can never exceed the resources available */
            T(T_RESRC, sec) = resrc + dr;
            T(T_DEVEL, sec) = min_i(T(T_RESRC, sec), max_i(0, devel + gain));

            int dm = gain > 0 ? soa_cint((soa_rnd(s) + 3) * gain) : 0;
            V11(ROW_MORALE) += dm;
            V10(ROW_MORALE) += dm;
            int dl = gain > 0 ? soa_cint((soa_rnd(s) + 0.5) * gain) : soa_cint(soa_rnd(s) * gain * 0.5);
            V11(ROW_LOYALTY) += dl;
            V10(ROW_LOYALTY) += dl;
            s->mood_scratch = dl;                          /* 6064h/6087h */
        }
        T(T_SPEND, sec) = 0;
    }

    for (int sec = 0; sec <= SEC_COMMERCE; sec++) {
        double season = soa_clampi(2 * sec + s->month - 2, 0, 16) * 0.0625;
        if (s->month == 10) season *= 0.5;
        else if (s->month == 11) season *= 0.25;
        int prod = soa_cint(E * T(T_DEVEL, sec) * season);
        T(T_WORK, sec) = prod;
        T(T_PROD, sec) = prod;
    }
}

/* Taxes (ARAGON 68BFh) */
static void taxes(soa_state *s, int c)
{
    int tax = V10(ROW_TAX);
    s->income[c] = 0;
    for (int sec = 0; sec <= SEC_COMMERCE; sec++) {
        double v = T(T_PROD, sec) * (double)tax / 100.0;
        if (v > 0) { s->income[c] += v; T(T_TAX, sec) = soa_cint(v); }
        else T(T_TAX, sec) = 0;
    }
    s->income_total += s->income[c];
}

/* Food, trade, stores, recruits and population (ARAGON 63B5h-68BCh) */
static void food(soa_state *s, int c, soa_city_report *rep)
{
    double pop = s->population[c];
    int store = V10(ROW_STORE);
    int tax = V10(ROW_TAX);
    int agric = T(T_WORK, SEC_AGRIC);
    double need = (pop + V10(ROW_RECRUIT)) / 10.0;
    double surplus = (100 - tax) * agric / 100.0 - need;
    double cap = (T(T_WORK, SEC_MANUF) + T(T_WORK, SEC_COMMERCE)) / (1 + 2 * soa_rnd(s));

    int trade;
    if (-cap > surplus) trade = soa_cint(-cap);
    else if (surplus > cap) trade = soa_cint(cap);
    else trade = soa_cint(surplus);
    V11(ROW_TRADE) = trade - V10(ROW_TRADE);
    V10(ROW_TRADE) = trade;
    if (trade < 0) {   /* imports are paid from manufacturing and commerce */
        T(T_WORK, SEC_MANUF) = max_i(0, T(T_WORK, SEC_MANUF) + trade);
        T(T_WORK, SEC_COMMERCE) = max_i(0, T(T_WORK, SEC_COMMERCE) + 2 * trade);
    }

    int sc = soa_cint(V11(ROW_STORE) - trade + surplus);
    if (-sc > store) sc = -store;
    V11(ROW_STORE) = sc;

    int lost = 0;
    if (store - trade + surplus < 0) {
        lost = soa_cint(soa_rnd(s) * -surplus / 20.0);
        if (pop > 0) {
            int dm = soa_cint((soa_rnd(s) * 50 + 25) * lost / pop);
            int dl = soa_cint((soa_rnd(s) * 60 + 30) * lost / pop);
            s->mood_scratch = dl;                          /* 6632h */
            int dh = soa_cint((soa_rnd(s) * 40 + 20) * lost / pop);
            V11(ROW_MORALE) -= dm; V10(ROW_MORALE) -= dm;
            V11(ROW_LOYALTY) -= dl; V10(ROW_LOYALTY) -= dl;
            V11(ROW_HEALTH) -= dh; V10(ROW_HEALTH) -= dh;
        }
    }

    double capacity = T(T_DEVEL, SEC_STRUCT) * (s->month < 3 ? 800.0 : 800.0 + soa_rnd(s) * 1600.0);
    int spoil = 0;
    if (store > capacity) spoil = soa_cint(soa_rnd(s) * (store - capacity));
    V11(ROW_STORE) -= spoil;
    V10(ROW_STORE) = V11(ROW_STORE) + store;

    int rec = V10(ROW_RECRUIT);
    /* 6739h: + (25 + RND * [8CC6h]) / 50, where 8CC6h is the last loyalty change written
       by the month code (this city's famine, else the last developed sector this month,
       else a mood update: see mood_scratch). */
    double r1 = soa_rnd(s), r2 = soa_rnd(s);
    int dr = soa_cint(r1 * (pop - 50.0 * rec) / 500.0 + (25.0 + r2 * s->mood_scratch) / 50.0);
    dr = max_i(-rec, dr);
    V11(ROW_RECRUIT) = dr;
    V10(ROW_RECRUIT) = rec + dr;

    double rate = (soa_rnd(s) * (V10(ROW_MORALE) - 50) + 2 * soa_rnd(s) * (V10(ROW_LOYALTY) - 50)
                   + soa_rnd(s) * (V10(ROW_HEALTH) - 80)) / 10240.0;
    int growth = soa_cint(rate * pop - dr - lost);
    if (pop < 10) growth += 10;
    V11(ROW_TRIBUTE) += growth;   /* V11 row 0 = population change */
    s->population[c] = pop + growth;

    rep->storage_change = sc;
    rep->trade = trade;
    rep->people_lost = lost;
    rep->spoiled = spoil;
}

void soa_end_month(soa_state *s, const soa_data *d, const soa_io *io)
{
    /* 5574h: mood update for every city you own */
    for (int c = 0; c < SOA_CITIES; c++)
        if (s->v10[ROW_STATUS][c] < 100) mood_update(s, c);

    /* 55A7h: BATTLE / INVASION scripts for the cities, then 55ACh-59E0h: the army phase
       (upkeep into expenses, training, moves, attrition) */
    soa_world_month_scripts(s, d, io);
    if (s->game_over) return;              /* a battle or a script ended the reign */
    soa_army_phase(s, d, io);

    /* 59E4h: advance the calendar */
    if (++s->month > 11) { s->month = 0; s->year++; }
    /* 5A07h: past year 907 (0 = 871) January and February each have a 10% chance of the
       ruler dying (the pox). Out of reach in practice, but kept. */
    if (s->year > 907 && s->month < 2 && soa_rnd(s) < 0.1) {
        s->f.types[1][TY_MEN] = -1;
        soa_game_over(s, d, io);
        return;
    }

    s->income_total = 0;                 /* 5A2Ah */
    for (int c = 0; c < SOA_CITIES; c++)
        if (s->v10[ROW_STATUS][c] < 100) develop(s, c);

    s->g16_19[0] = 0; s->g16_19[1] = 0; s->g16_19[2] = 2; s->g16_19[3] = 2;   /* 5A65h */

    soa_run_script(s, d, io, "WEATHER", SOA_GLOBAL_COL);
    soa_run_script(s, d, io, "INFO", SOA_GLOBAL_COL);
    soa_run_script(s, d, io, "EVENT", SOA_GLOBAL_COL);
    if (s->game_over) return;

    for (int c = 0; c < SOA_CITIES; c++) {
        int status = s->v10[ROW_STATUS][c];
        s->cur_city = c;
        if (status >= 100 && status < 200) {           /* vassal tribute, 5AE9h */
            s->income[c] = s->v10[ROW_TRIBUTE][c];
            s->income_total += s->income[c];
        } else if (status < 100) {                     /* your city, 5B19h */
            soa_city_report rep;
            memset(&rep, 0, sizeof rep);
            soa_run_script(s, d, io, "GENERIC", c);
            taxes(s, c);
            food(s, c, &rep);
            if (io && io->report) io->report(io->user, c, s->city_name[c], &rep);
        }
    }

    /* 5B4Bh: gold */
    s->gold = s->gold - s->expenses + s->income_total;
    s->cur_city = 0;

    /* 5B7Ch: the cursor goes back to the ruler */
    int ra = soa_ruler_army(s);
    if (ra >= 0) { s->party[2] = s->f.army[ra].x; s->party[3] = s->f.army[ra].y; }
}

/* 9D0Bh: the ending. The ruler's men (types[1][0]) say how the reign ended: 0 died of
   wounds, -1 the Probean Pox, -2 an assassin; anything else (alive, level 0) is a
   deposition. The ruler is 20 at the start. A GAMEOVER script runs first, if there is
   one (the game doesn't ship one). */
void soa_game_over(soa_state *s, const soa_data *d, const soa_io *io)
{
    if (s->game_over) return;
    if (d && soa_find_script(d, "GAMEOVER")) soa_run_script(s, d, io, "GAMEOVER", s->cur_city);
    s->game_over = 1;
    char nm[9];
    soa_short_name(s, nm);                         /* ShortName$ */
    int age = s->year + 20, men = s->f.types[1][TY_MEN];
    soa_textf(io, "*****   G A M E   O V E R   *****");
    if (men == 0) {
        soa_textf(io, "   %s died from wounds at", nm);
        soa_textf(io, "the age of %d.", age);
        soa_textf(io, "Many a song might be sung about the");
        soa_textf(io, "skill and bravery of %s", nm);
        soa_textf(io, "Or not.");
    } else if (men == -1) {
        soa_textf(io, "   %s died at the age of", nm);
        soa_textf(io, "%d.", age);
        soa_textf(io, "   Some people think that the cause");
        soa_textf(io, "was the Probean Pox.");
    } else if (men == -2) {
        soa_textf(io, "   %s was killed at the age", nm);
        soa_textf(io, "of %d by a cowardly assassin,", age);
        soa_textf(io, "who escaped capture.");
    } else {
        soa_textf(io, "   %s is deposed by popular", nm);
        soa_textf(io, "demand (because of terrible luck in");
        soa_textf(io, "battle).  All levels were lost.");
    }
    soa_textf(io, "Your wealth is %.0f GP", s->gold);
    soa_textf(io, "Your score is %d points", s->g7a50);
    soa_textf(io, "out of a possible 500 points.");
    if (s->g7a50 < 250) soa_textf(io, "Better luck next time . . .");
}

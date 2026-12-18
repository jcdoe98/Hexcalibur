/*
 * soa_cli.c - text-mode test driver for the core.
 *
 *   soa_cli GAME_DIR [options]
 *     -m N        run N months (default 3)
 *     -s SEED     random seed
 *     -n NAME     player name
 *     -d 1|2|3    economic difficulty (Easy, Average, Expert)
 *     -o 1|2|3    opponent difficulty
 *     -k CLASS    ruler class: 6 Warrior, 7 Knight, 8 Ranger, 9 Priest, 10 Mage (default 6)
 *     -u          no standard units (answer "no" at the start)
 *     -r FILE.HR  load armies (with -l); -W FILE.HR writes them at the end
 *     -l FILE.HS  load a save instead of starting a new game
 *     -w FILE.HS  write a save at the end
 *     -i          interactive: pick menu options yourself
 *     -v          show debug messages from the core
 *     -c CITY     show the status and develop screens for this city at the end
 *     -a          auto-develop: each month pay for the cheapest affordable sector in each city you own
 *     -A          show the army screen at the start and the end
 *     -F N        test: march army 1 into open country, with weather severity N (script kind 17) each month
 *     -x "CMDS"   unit orders before the first month, separated by ';' (prefix '?' to only price):
 *                   make CLASS MEN NAME | equip TYPE a,s,w,p,m,b,h,d | train TYPE | reinf TYPE N
 *                   decom TYPE N | join FROM INTO | hire CLASS [NAME] | free [CLASS] | name TYPE NAME
 *                   items TYPE   (list what each slot may hold)
 *     -S FILE     run one script file (e.g. BATTLE) before the first month
 *     -P X,Y      test: put your army on world map hex X,Y first
 *     -p          play battles yourself with typed commands (otherwise the computer fights them)
 *     -b "MAP TYPE COUNT [TYPE COUNT...]"   test battle before the first month: your army
 *                 against fixed unit types (100-124) on TERRAIN\MAP.HTZ, computer moving both sides
 *     -G          show the world map at the start and the end
 *     -M "CMDS"   world map orders for your ruler's army before the first month, separated by
 *                 spaces: 1-6 step (1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW), c camp, h describe the hex,
 *                 s TYPE,TYPE leave those units behind, m show the map, e end the month
 *     -C "CMDS"   City menu orders before the first month, separated by ';':
 *                 tax CITY RATE | dev CITY SECTOR (0 Agric .. 6 Fort) | con CITY [N] (no N = ALL)
 *                 | quote CITY (the Conscript screen's numbers)
 *     With -l X.HS the map is read from X.HT if there is one; -w X.HS also writes X.HT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "soa.h"

static int verbose = 0, interactive = 0, autodev = 0, armies = 0, field = -1;
static const char *orders = NULL, *test_battle = NULL, *run_file = NULL;
static int play_battles = 0;
static int posx = -1, posy = -1;
static int show_world = 0;
static const char *world_orders = NULL, *city_orders = NULL;

/* ---- text battle controls (stdin) ---- */
static int parse_list(const char *t, int *out, int max)
{
    int n = 0;
    char buf[128];
    snprintf(buf, sizeof buf, "%s", t);
    for (char *p = strtok(buf, ","); p && n < max; p = strtok(NULL, ",")) out[n++] = atoi(p);
    return n;
}

static void draw_map(soa_battle *b)
{
    static const char base_ch[6] = { '~', '.', ',', 'h', 'M', 'T' };
    printf("     ");
    for (int x = 0; x < 24; x++) printf("%2d", x % 100);
    printf("\n");
    for (int y = 0; y < 24; y++) {
        for (int half = 0; half < 2; half++) {   /* odd columns sit half a hex higher */
            if (half == 0) printf("  %2d ", y); else printf("     ");
            for (int x = 0; x < 24; x++) {
                if ((x & 1) != (half == 0)) { printf("  "); continue; }
                int ids[64], n = soa_battle_units_at(b, x, y, ids, 64);
                char c = base_ch[(soa_battle_cell(b, 0, x, y) >> 8) % 6];
                for (int l = 1; l < 4; l++) {
                    int t = soa_battle_cell(b, l, x, y) >> 8;
                    if (t == 2) c = 'F'; else if (t == 1 && c == '.') c = ':'; else if (t >= 6 && t <= 9) c = '#';
                    else if (t >= 11 && t <= 13) c = '='; else if (t >= 21) c = '~';
                    else if (t >= 16 && t <= 19) c = '|';
                }
                if (n) { soa_bunit_info ui; soa_battle_unit(b, ids[0], &ui); c = (char)('0' + ui.side); }
                printf(" %c", c);
            }
            printf("\n");
        }
    }
    printf("  digits = units by side (3 is you); . plain , rough h hill M mtn ~ water/river F forest : brush # town/fort = road | wall\n");
}

static void list_units(soa_battle *b, int side_only)
{
    soa_battle_info in;
    soa_battle_get_info(b, &in);
    for (int i = 0; i < in.units; i++) {
        soa_bunit_info u;
        soa_battle_unit(b, i, &u);
        if (!u.alive || (side_only >= 0 && u.side != side_only)) continue;
        printf("  %3d %-14s side %d at %2d,%-2d hits %3d/%-3d men %3d move %2d/%-2d stam %3d mor %4d ammo %2d%s%s%s\n",
               i, u.name, u.side, u.x, u.y, u.hits, u.max_hits, u.men, u.moves, u.max_moves, u.stamina, u.morale, u.ammo,
               (u.status & 1) ? " entrenched" : "", (u.status & 2) ? " shaken" : "",
               u.can_cast ? " [can cast]" : "");
    }
}

static void report(int err) { if (err < 0) printf("  %s\n", soa_battle_error_text(err)); else printf("  ok\n"); }

static int text_battle(void *user, soa_state *s, const soa_data *d, soa_battle_result *res)
{
    const soa_io *io = user;
    soa_battle *b = soa_battle_begin(s, d, io, 3);
    if (!b) return 0;
    printf("  Battle controls: map | units [all] | hex X Y | move LIST DIRS.. | force LIST DIRS.. | fire LIST X Y\n"
           "  attack LIST DIR TYPE(1 Hand 2 Charge 3 Overrun) | cast UNIT SPELL X Y | spells UNIT | entrench LIST\n"
           "  supply LIST | pending | place UNIT X Y|r|d | auto [0-3] | end | quit | info   (LIST = 3,4,5; DIRS 1 N 2 NE 3 SE 4 S 5 SW 6 NW)\n");
    char line[256];
    int my_turn = soa_battle_advance(b), quit = 0;
    while (my_turn && !quit) {
        soa_battle_info in;
        soa_battle_get_info(b, &in);
        printf("== Turn %d: your move. VP %d/%d/%d/%d, treasury %.0f\n", in.turn, in.vp[0], in.vp[1], in.vp[2], in.vp[3], in.gold[3]);
        int done = 0;
        while (!done) {
            printf("battle> ");
            fflush(stdout);
            if (!fgets(line, sizeof line, stdin)) { soa_battle_automove(b, 2); break; }
            char cmd[16] = "", a1[64] = "", a2[64] = "", a3[64] = "", a4[64] = "";
            int k = sscanf(line, "%15s %63s %63s %63s %63[^\n]", cmd, a1, a2, a3, a4);
            if (k < 1) continue;
            int ids[64], n = parse_list(a1, ids, 64);
            if (!strcmp(cmd, "map")) draw_map(b);
            else if (!strcmp(cmd, "units")) list_units(b, strcmp(a1, "all") ? 3 : -1);
            else if (!strcmp(cmd, "info")) {
                soa_battle_get_info(b, &in);
                for (int sd = 0; sd < 4; sd++) if (in.army[sd][0])
                    printf("  side %d %-16s hits %d of %d, VP %d, bless %d prayer %d\n", sd, in.army[sd], in.hits[sd], in.hits0[sd], in.vp[sd], in.bless[sd], in.prayer[sd]);
                printf("  turn %d, visibility %d, %s\n", in.turn, in.visibility, in.can_quit ? "you may quit with a result" : "quitting now is a retreat");
            }
            else if (!strcmp(cmd, "hex")) {
                int x = atoi(a1), y = atoi(a2);
                printf("  %d,%d: %s", x, y, soa_terrain_name(0, soa_battle_cell(b, 0, x, y) >> 8));
                for (int l = 1; l < 4; l++) { int t = soa_battle_cell(b, l, x, y) >> 8; if (t) printf(" %s", soa_terrain_name(l, t)); }
                printf(", elevation %d\n", soa_battle_elevation(b, x, y));
                int u[64], m = soa_battle_units_at(b, x, y, u, 64);
                for (int i = 0; i < m; i++) { soa_bunit_info ui; soa_battle_unit(b, u[i], &ui); printf("    %d %s (side %d) hits %d\n", u[i], ui.name, ui.side, ui.hits); }
            }
            else if (!strcmp(cmd, "move") || !strcmp(cmd, "force")) {
                int dirs[32], nd = 0;
                char rest[200];
                snprintf(rest, sizeof rest, "%s %s %s", a2, a3, a4);
                for (char *p = strtok(rest, " "); p && nd < 32; p = strtok(NULL, " ")) dirs[nd++] = atoi(p);
                int r = soa_battle_move(b, ids, n, dirs, nd, cmd[0] == 'f');
                if (r < 0) report(r); else printf("  moved %d steps\n", r);
            }
            else if (!strcmp(cmd, "fire")) report(soa_battle_fire(b, ids, n, atoi(a2), atoi(a3)));
            else if (!strcmp(cmd, "attack")) {
                int t = a3[0] ? atoi(a3) : soa_battle_attack_types(b, ids, n);
                report(soa_battle_attack(b, ids, n, atoi(a2), t));
            }
            else if (!strcmp(cmd, "spells")) {
                soa_bunit_info u;
                if (!soa_battle_unit(b, atoi(a1), &u))
                    for (int i = 1; i <= u.spells; i++) printf("  %d %s\n", i, soa_spell_name(u.cls, i));
            }
            else if (!strcmp(cmd, "cast")) report(soa_battle_cast_spell(b, atoi(a1), atoi(a2), atoi(a3), atoi(a4)));
            else if (!strcmp(cmd, "entrench")) report(soa_battle_entrench(b, ids, n));
            else if (!strcmp(cmd, "supply")) {
                double cost = 0;
                int r = soa_battle_supply(b, ids, n, 1, &cost);
                if (r < 0) report(r); else printf("  supplied for %.0f GP\n", cost);
            }
            else if (!strcmp(cmd, "place")) {   /* place UNIT X Y | place UNIT r | place UNIT d */
                int how = a2[0] == 'r' ? 1 : a2[0] == 'd' ? 2 : 0;
                report(soa_battle_deploy(b, atoi(a1), how, atoi(a2), atoi(a3)));
            }
            else if (!strcmp(cmd, "pending")) {
                soa_bpending p;
                if (soa_battle_pending(b, &p)) printf("  %d %s: box %d,%d%s\n", p.unit, p.name, p.box_x, p.box_y, p.can_delay ? " (may delay)" : "");
                else printf("  none\n");
            }
            else if (!strcmp(cmd, "auto")) { soa_battle_automove(b, a1[0] ? atoi(a1) : 2); done = 1; }
            else if (!strcmp(cmd, "end")) done = 1;
            else if (!strcmp(cmd, "quit")) { soa_battle_quit(b); quit = done = 1; }
            else printf("  ?\n");
        }
        if (!quit) my_turn = soa_battle_end_turn(b);
    }
    soa_battle_result_get(b, res);
    soa_battle_free(b);
    return 1;
}

static void run_test_battle(soa_state *s, const soa_data *d, const soa_io *io, const char *spec)
{
    char map[32] = "PLAIN";
    int pos = 0;
    sscanf(spec, "%31s%n", map, &pos);
    soa_battle_reset(s, 24, 8);
    snprintf(s->bset.name[0], sizeof s->bset.name[0], "Enemy");
    const char *p = spec + pos;
    int type, count, used;
    while (sscanf(p, "%d %d%n", &type, &count, &used) == 2) {
        soa_battle_add(s, 0, count, type, 0, 3, 8);
        p += used;
    }
    soa_battle_add_party(s, 16, 8, 0);
    snprintf(s->bset.map, sizeof s->bset.map, "%.12s", map);
    soa_battle_result res;
    if (io->battle) io->battle(io->user, s, d, &res);
    else if (soa_battle_run(s, d, io, &res)) { printf("  battle could not start (map?)\n"); return; }
    printf("  VP: %d %d %d %d   score %d: %s\n", res.vp[0], res.vp[1], res.vp[2], res.vp[3], res.score, soa_victory_name(res.score));
    soa_battle_aftermath(s, d, io, &res);
}

static void on_text(void *u, const char *line) { (void)u; printf("    %s\n", line); }
static void on_chronicle(void *u, const char *line) { (void)u; printf("  [chronicle] %s\n", line); }
static void on_picture(void *u, const char *name) { (void)u; printf("  [picture: %s]\n", name); }
static void on_debug(void *u, const char *msg) { (void)u; if (verbose) printf("  (debug) %s\n", msg); }

static int on_menu(void *u, int count, const char *const *labels)
{
    (void)u;
    for (int i = 0; i < count; i++) printf("  %d) %s\n", i + 1, labels[i]);
    if (!interactive) { printf("  -> %s\n", labels[0]); return 0; }
    char buf[32];
    printf("  choice: ");
    fflush(stdout);
    if (!fgets(buf, sizeof buf, stdin)) return 0;
    int k = atoi(buf) - 1;
    return (k >= 0 && k < count) ? k : 0;
}

static void on_report(void *u, int city, const char *name, const soa_city_report *r)
{
    (void)u; (void)city;
    printf("  REPORT: %s\n", name);
    if (r->storage_change < 0) printf("    Consuming %d GP storage.\n", -r->storage_change);
    if (r->storage_change > 0) printf("    Storing %d GP surplus.\n", r->storage_change);
    if (r->trade < 0) printf("    Importing %d GP agric prod.\n", -r->trade);
    if (r->trade > 0) printf("    Exporting %d GP agric surplus.\n", r->trade);
    if (r->people_lost > 0) printf("    Food Shortage: lose %d people.\n", r->people_lost);
    if (r->spoiled > 0) printf("    Lose %d GP stores.\n", r->spoiled);
}

static void city_screen(const soa_state *s, int c)
{
    const char *st = s->v10[8][c] < 100 ? "yours" : s->v10[8][c] < 200 ? "vassal" : "independent";
    printf("\nCITY STATUS: %s (%s)\n", s->city_name[c], st);
    printf("  Population: %8.0f %+d\n", s->population[c], s->v11[0][c]);
    printf("  Morale: %4d %+d    Tax: %d%%\n", s->v10[1][c], s->v11[1][c], s->v10[4][c]);
    printf("  Loyalty: %3d %+d    Store: %d GP %+d\n", s->v10[2][c], s->v11[2][c], s->v10[5][c], s->v11[5][c]);
    printf("  Health: %4d %+d    Trade: %d GP %+d\n", s->v10[3][c], s->v11[3][c], s->v10[6][c], s->v11[6][c]);
    printf("  Recruit: %3d %+d    Income: %.0f GP\n", s->v10[7][c], s->v11[7][c], s->income[c]);
    printf("\nCITY DEVELOP: %s\n          Prod   Tax Devel Resrc  Cost Spend  (Pot)\n", s->city_name[c]);
    for (int sec = 0; sec < 7; sec++) {
        printf("  %-8s", soa_sector_name(sec));
        if (sec <= 4) printf("%5d %5d", s->t[6][sec][c], s->t[7][sec][c]);
        else printf("%5s %5s", "", "");
        printf(" %5d %5d %5d %5d  (%d)\n", s->t[0][sec][c], s->t[2][sec][c],
               soa_city_dev_cost(s, c, sec), s->t[5][sec][c], soa_city_potential(s, c, sec));
    }
}

static void unit_orders(soa_state *s, const soa_data *d, const char *cmds)
{
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", cmds);
    for (char *cmd = strtok(buf, ";"); cmd; cmd = strtok(NULL, ";")) {
        while (*cmd == ' ') cmd++;
        int commit = 1;
        if (*cmd == '?') { commit = 0; cmd++; }
        char op[16] = "", a1[64] = "", a2[64] = "", a3[64] = "";
        if (sscanf(cmd, "%15s %63s %63s %63[^\n]", op, a1, a2, a3) < 1) continue;
        double cost = 0;
        int err = -1, t = 0;
        if (!strcmp(op, "make")) err = soa_unit_make(s, d, atoi(a1), atoi(a2), a3, commit, &cost, &t);
        else if (!strcmp(op, "equip")) {
            int e[8] = { 0 };
            sscanf(a2, "%d,%d,%d,%d,%d,%d,%d,%d", &e[0], &e[1], &e[2], &e[3], &e[4], &e[5], &e[6], &e[7]);
            err = soa_unit_equip(s, d, atoi(a1), e, commit, &cost);
        }
        else if (!strcmp(op, "train")) err = soa_unit_train(s, d, atoi(a1), commit, &cost);
        else if (!strcmp(op, "reinf")) err = soa_unit_reinforce(s, d, atoi(a1), atoi(a2), commit, &cost);
        else if (!strcmp(op, "decom")) err = soa_unit_decom(s, d, atoi(a1), atoi(a2), commit, &cost);
        else if (!strcmp(op, "join"))  err = soa_unit_join(s, d, atoi(a1), atoi(a2), commit, &cost);
        else if (!strcmp(op, "hire"))  err = soa_hire(s, d, atoi(a1), *a2 ? a2 : NULL, 0, commit, &cost, &t);
        else if (!strcmp(op, "free"))  err = soa_hire(s, d, atoi(a1), NULL, 1, commit, &cost, &t);
        else if (!strcmp(op, "name"))  err = soa_unit_rename(s, atoi(a1), a2);
        else if (!strcmp(op, "items")) {
            int ty = atoi(a1), sel[9] = { 0 }, out[6];
            for (int k = 1; k <= 8; k++) sel[k] = s->f.design[soa_type_index(ty)][k];
            for (int cat = 1; cat <= 8; cat++) {
                int n = soa_unit_items(s, d, ty, cat, sel, out);
                printf("  slot %d:", cat);
                for (int i = 0; i < n; i++) printf(" %d=%s", out[i], out[i] ? soa_item_name(d, cat, out[i]) : "none");
                printf("\n");
            }
            continue;
        }
        else { printf("  ? unknown order: %s\n", op); continue; }
        printf("  %s%s: %s%s", commit ? "" : "(price) ", cmd, err ? "REFUSED - " : "ok",
               err ? soa_unit_error_text(err) : "");
        if (!err) printf(", %s %.1f GP%s", cost < 0 ? "refund" : "cost", cost < 0 ? -cost : cost,
                         t ? "" : "");
        if (!err && t) printf(" (type %d)", t);
        printf("   [gold %.0f, recruits %d]\n", s->gold, soa_recruits_here(s));
    }
}


/* ---- City menu ---- */
static void city_commands(soa_state *s, const char *cmds)
{
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", cmds);
    for (char *tok = strtok(buf, ";"); tok; tok = strtok(NULL, ";")) {
        char w[16] = ""; int c = -1, v = 0;
        int n = sscanf(tok, "%15s %d %d", w, &c, &v);
        if (n < 2 || c < 0 || c >= SOA_CITIES) { printf("  bad city order '%s'\n", tok); continue; }
        if (!strcmp(w, "tax")) {
            int r = soa_set_tax(s, c, v);
            if (r < 0) printf("  tax %s: %s\n", s->city_name[c], soa_city_error_text(r));
            else printf("  %s tax now %d%%\n", s->city_name[c], v);
        } else if (!strcmp(w, "dev")) {
            int cost = soa_city_dev_cost(s, c, v);
            int r = soa_develop_sector(s, c, v);
            if (r == SOA_CERR_CANNOT_DEVELOP) printf("  You cannot develop %s.\n", soa_sector_name(v));
            else if (r == SOA_CERR_FUNDS) printf("  You only have %.0f for development (%s costs %d).\n", s->gold, soa_sector_name(v), cost);
            else if (r < 0) printf("  develop: %s\n", soa_city_error_text(r));
            else printf("  Spending %d to develop %s in %s. Gold left %.0f\n", r, soa_sector_name(v), s->city_name[c], s->gold);
        } else if (!strcmp(w, "con")) {
            double cost = 0;
            int p = soa_conscript_price(s, c, n >= 3 ? v : 0, &cost);
            int r = soa_conscript(s, c, n >= 3 ? v : 0);
            if (r < 0) printf("  conscript: %s\n", soa_city_error_text(r));
            else printf("  Conscripted %d in %s for %.0f GP (recruits %d, people %.0f, gold %.0f)\n", p, s->city_name[c],
                        cost, s->v10[ROW_RECRUIT][c], s->population[c], s->gold);
        } else if (!strcmp(w, "quote")) {
            soa_conscript_quote q;
            int r = soa_conscript_info(s, c, &q);
            if (r < 0) printf("  quote: %s\n", soa_city_error_text(r));
            else printf("  %s: Number %d  Cost %d GP ea.  (most %d)\n", s->city_name[c], q.batch, q.each, q.max);
        } else printf("  unknown city order '%s'\n", w);
    }
}

/* ---- world map ---- */
static char hex_char(const soa_state *s, int x, int y)
{
    soa_hex_info h;
    soa_world_hex(s, x, y, &h);
    if (h.army >= 0) return s->f.army[h.army].unit[0] == 1 ? '@' : 'a';
    if (!h.explored) return ' ';
    if (h.city >= 0) return (char)((h.kind == SOA_HEX_PLAYER_CITY ? 'A' : 'a') + h.city);
    if (h.kind == SOA_HEX_SPECIAL) return '*';
    for (int l = 1; l >= 0; l--) {
        int f = h.feature[l];
        if (f >= 21 && f <= 23) return '=';
        if (f >= 11 && f <= 13) return '+';
        if (f == 2) return 'T';
        if (f == 1) return '"';
    }
    switch (h.base) { case 0: return '~'; case 1: return '.'; case 2: return ','; case 3: return 'n'; case 4: return '^'; case 5: return 'M'; }
    return '?';
}

static void world_screen(const soa_state *s)
{
    printf("\n     WORLD MAP  (@ you, A-T cities: capital = yours, ~ water, . plain, , rough,\n"
           "     n hill, ^ mtn, T forest, \" brush, + road, = river, * site, blank unexplored)\n     ");
    for (int x = 0; x < SOA_MAP_W; x++) printf("%c", x % 10 == 0 ? '0' + x / 10 : ' ');
    printf("\n     ");
    for (int x = 0; x < SOA_MAP_W; x++) printf("%d", x % 10);
    printf("\n");
    for (int y = 0; y < SOA_MAP_H; y++) {
        /* odd columns sit half a hex higher: draw them on the line above */
        printf("  %2d ", y);
        for (int x = 0; x < SOA_MAP_W; x++) putchar(x & 1 ? hex_char(s, x, y) : ' ');
        printf("\n     ");
        for (int x = 0; x < SOA_MAP_W; x++) putchar(x & 1 ? ' ' : hex_char(s, x, y));
        printf("\n");
    }
    for (int c = 0; c < SOA_CITIES; c++)
        printf("%c %-9s%s", 'A' + c, s->city_name[c], c % 5 == 4 ? "\n" : " ");
}

static void describe_hex(const soa_state *s, int x, int y)
{
    soa_hex_info h;
    soa_world_hex(s, x, y, &h);
    printf("  hex %d,%d: %s", x, y, soa_hex_kind_name(h.kind));
    if (h.city >= 0) printf(" %s", s->city_name[h.city]);
    printf(" | %s", soa_terrain_name(0, h.base));
    for (int l = 0; l < 2; l++) if (h.feature[l]) printf(" %s", soa_terrain_name(1, h.feature[l]));
    printf(" | code %d, %d%%\n", h.code, h.chance);
}

static void world_commands(soa_state *s, const soa_data *d, const soa_io *io, const char *cmds)
{
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", cmds);
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        int a = soa_ruler_army(s);
        if (a < 0) { printf("  (your ruler has no army)\n"); return; }
        if (tok[0] >= '1' && tok[0] <= '6' && !tok[1]) {
            int x = s->f.army[a].x, y = s->f.army[a].y, stopped = 0;
            int r = soa_world_move(s, d, io, a, tok[0] - '0', &stopped);
            if (r < 0) printf("  move %c from %d,%d: %s\n", tok[0], x, y, soa_world_error_text(r));
            else {
                a = soa_ruler_army(s);
                if (a >= 0)
                    printf("  move %c: %d,%d -> %d,%d cost %d, %d left%s\n", tok[0], x, y, s->f.army[a].x,
                           s->f.army[a].y, r, soa_world_moves_left(s, a), stopped ? " (stopped)" : "");
            }
        } else if (!strcmp(tok, "c")) {
            int r = soa_world_camp(s, a);
            if (r < 0) printf("  camp: %s\n", r == SOA_WERR_NO_MOVES ? "Not Enough Movement Remaining." : soa_world_error_text(r));
            else printf("  camped at %d,%d\n", s->f.army[a].x, s->f.army[a].y);
        } else if (!strcmp(tok, "h")) describe_hex(s, s->f.army[a].x, s->f.army[a].y);
        else if (!strcmp(tok, "m")) world_screen(s);
        else if (!strcmp(tok, "e")) {
            soa_end_month(s, d, io);
            printf("  === %s %d ===\n", soa_month_name(s->month), s->year + SOA_YEAR_BASE);
        } else if (tok[0] == 's') {
            int types[SOA_ARMY_UNITS], n = 0;
            for (char *q = tok + 1; *q && n < SOA_ARMY_UNITS; ) {
                types[n++] = (int)strtol(q, &q, 10);
                while (*q == ',') q++;
            }
            int r = soa_world_split(s, a, types, n);
            if (r < 0) printf("  split: %s\n", soa_world_error_text(r));
            else printf("  left %d unit(s) behind as army %d\n", n, r + 1);
        } else printf("  unknown world order '%s'\n", tok);
    }
}

static void replace_ext(char *out, size_t n, const char *path, const char *from, const char *to)
{
    snprintf(out, n, "%s", path);
    size_t L = strlen(out);
    for (size_t i = L; i >= 3; i--) {
        if ((out[i - 3] == from[0]) && (out[i - 2] == from[1] || out[i - 2] == from[1] + 32) &&
            (out[i - 1] == from[2] || out[i - 1] == from[2] + 32)) {
            out[i - 2] = (char)(out[i - 2] == from[1] ? to[1] : to[1] + 32);
            out[i - 1] = (char)(out[i - 1] == from[2] ? to[2] : to[2] + 32);
            return;
        }
    }
    snprintf(out, n, "%s%s", path, to);
}

static void army_screen(const soa_state *s, const soa_data *d)
{
    static const char *slot[9] = { "", "Arm", "Shd", "Wpn", "Pol", "Msl", "Bow", "Hrs", "Brd" };
    double total = 0;
    for (int ai = 0; ai < s->f.army_count; ai++) {
        const soa_army *a = &s->f.army[ai];
        printf("\nARMY %d at %s (hex %d,%d)\n", ai + 1,
               a->city >= 0 ? s->city_name[a->city] : "open country", a->x, a->y);
        printf("  %-14s %-9s %4s %3s %4s %4s %4s %4s %7s  equipment\n",
               "Name", "Class", "Men", "Lvl", "Move", "Cost", "Trn", "Upk", "Upkeep");
        for (int i = 0; i < a->count; i++) {
            int t = a->unit[i], idx = soa_type_index(t);
            const int *ds = s->f.design[idx];
            double up = soa_unit_upkeep(s, t);
            total += up;
            printf("  %-14s %-9s %4d %3d %4d %4d %4d %4d %7.1f ", s->f.name[t],
                   soa_class_name(d, ds[0]), s->f.types[t][0], ds[15], s->f.types[t][5],
                   ds[10], ds[11], ds[12], up);
            for (int k = 1; k <= 8; k++)
                if (ds[k]) printf(" %s:%s", slot[k], soa_item_name(d, k, ds[k]));
            printf("\n");
        }
    }
    printf("  Monthly upkeep: %.1f GP\n", total);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s GAME_DIR [-m months] [-s seed] [-n name] [-d 1|2|3] "
                        "[-o 1|2|3] [-k class] [-u] [-l in.HS] [-r in.HR] [-w out.HS] [-W out.HR] [-c city] [-a] [-A] [-i] [-v]\n", argv[0]);
        return 2;
    }
    const char *dir = argv[1], *load = NULL, *save = NULL, *name = "Player";
    const char *load_hr = NULL, *save_hr = NULL;
    int months = 3, diff = 2, opp = 2, cls = 6, standard = 1, city = 0;
    unsigned long seed = 12345;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-m") && i + 1 < argc) months = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) seed = strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) name = argv[++i];
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) diff = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-l") && i + 1 < argc) load = argv[++i];
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) save = argv[++i];
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) city = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-i")) interactive = 1;
        else if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "-a")) autodev = 1;
        else if (!strcmp(argv[i], "-A")) armies = 1;
        else if (!strcmp(argv[i], "-u")) standard = 0;
        else if (!strcmp(argv[i], "-F") && i + 1 < argc) field = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-x") && i + 1 < argc) orders = argv[++i];
        else if (!strcmp(argv[i], "-b") && i + 1 < argc) test_battle = argv[++i];
        else if (!strcmp(argv[i], "-p")) play_battles = 1;
        else if (!strcmp(argv[i], "-G")) show_world = 1;
        else if (!strcmp(argv[i], "-C") && i + 1 < argc) city_orders = argv[++i];
        else if (!strcmp(argv[i], "-M") && i + 1 < argc) world_orders = argv[++i];
        else if (!strcmp(argv[i], "-S") && i + 1 < argc) run_file = argv[++i];
        else if (!strcmp(argv[i], "-P") && i + 1 < argc) { if (sscanf(argv[++i], "%d,%d", &posx, &posy) != 2) posx = -1; }
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) opp = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-k") && i + 1 < argc) cls = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-r") && i + 1 < argc) load_hr = argv[++i];
        else if (!strcmp(argv[i], "-W") && i + 1 < argc) save_hr = argv[++i];
    }

    char err[256];
    soa_data *d = soa_data_load(dir, err, sizeof err);
    if (!d) { fprintf(stderr, "error: %s\n", err); return 1; }

    static soa_state s;
    soa_setup setup = { name, diff, opp, cls, standard, seed };
    if (soa_new_game(&s, d, &setup, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
    if (load && soa_load_hs(&s, load, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
    if (load) {
        char ht[512];
        replace_ext(ht, sizeof ht, load, ".HS", ".HT");
        FILE *f = fopen(ht, "rb");
        if (f) { fclose(f); if (soa_load_ht(&s, ht, err, sizeof err)) fprintf(stderr, "warning: %s\n", err); }
    }
    if (load_hr && soa_load_hr(&s, d, load_hr, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }

    soa_io io = { NULL, on_text, on_chronicle, on_menu, on_picture, on_debug, on_report, NULL, NULL };
    if (play_battles) { io.battle = text_battle; io.user = &io; }

    printf("%s %d. %s rules from %s. Gold: %.0f\n", soa_month_name(s.month), s.year + SOA_YEAR_BASE,
           s.player_name, s.city_name[0], s.gold);
    if (armies) army_screen(&s, d);
    if (orders) { unit_orders(&s, d, orders); if (armies) army_screen(&s, d); }
    if (posx >= 0 && s.f.army_count > 0) {   /* test: put your army on a world map hex */
        s.f.army[0].x = posx; s.f.army[0].y = posy; s.f.army[0].city = -1;
        for (int c = 0; c < SOA_CITIES; c++) if (s.v10[ROW_10][c] == posx * 100 + posy) s.f.army[0].city = c;
    }
    if (show_world) world_screen(&s);
    if (city_orders) city_commands(&s, city_orders);
    if (world_orders) world_commands(&s, d, &io, world_orders);
    if (run_file) { soa_run_script(&s, d, &io, run_file, 0); if (armies) army_screen(&s, d); }
    if (test_battle) { run_test_battle(&s, d, &io, test_battle); if (armies) army_screen(&s, d); }
    for (int m = 0; m < months && !s.game_over; m++) {
        if (autodev) {
            for (int c = 0; c < SOA_CITIES; c++) {
                if (s.v10[8][c] >= 100) continue;
                int best = -1, bestcost = 0;
                for (int sec = 0; sec < 7; sec++) {
                    int cost = soa_city_dev_cost(&s, c, sec);
                    if (cost >= 1 && (best < 0 || cost < bestcost)) { best = sec; bestcost = cost; }
                }
                if (best >= 0 && soa_develop_sector(&s, c, best) > 0)
                    printf("  [develop %s %s for %d GP]\n", s.city_name[c], soa_sector_name(best), bestcost);
            }
        }
        if (field >= 0 && s.f.army_count > 0) { s.f.army[0].city = -1; s.g16_19[1] = field; }
        soa_end_month(&s, d, &io);
        printf("\n=== %s %d   Gold %.0f (income %.0f, expenses %.1f) ===\n", soa_month_name(s.month),
               s.year + SOA_YEAR_BASE, s.gold, s.income_total, s.expenses);
    }
    if (city >= 0 && city < SOA_CITIES) city_screen(&s, city);
    if (armies) army_screen(&s, d);
    if (save_hr && soa_save_hr(&s, save_hr)) fprintf(stderr, "error: could not write %s\n", save_hr);
    if (save && soa_save_hs(&s, save)) fprintf(stderr, "error: could not write %s\n", save);
    if (save) {
        char ht[512];
        replace_ext(ht, sizeof ht, save, ".HS", ".HT");
        if (soa_save_ht(&s, ht)) fprintf(stderr, "error: could not write %s\n", ht);
    }
    if (show_world) world_screen(&s);
    soa_data_free(d);
    return 0;
}

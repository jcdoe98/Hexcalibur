/*
 * soa.h - portable core for a Sword of Aragon (SSI, 1989) reimplementation.
 *
 * Plain C99, no platform code. The core reads the player's own original game
 * files at runtime (SWORD.EXE, ARAGON.EXE, the script files) and never embeds
 * game data. A front end (SDL2, tvOS shell, text console...) supplies the I/O
 * callbacks in soa_io.
 *
 * Names follow the reverse-engineering notes (GAME_STATE.md, ECONOMY.md,
 * SCRIPT_FORMAT.md). Original memory addresses are given in comments so each
 * field can be checked against the disassembly.
 */
#ifndef SOA_H
#define SOA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SOA_CITIES      20   /* cities 0..19; column 20 of V10/V11 is a global slot */
#define SOA_COLS        21
#define SOA_ROWS        11   /* V10/V11 rows 0..10 */
#define SOA_SECTORS     7    /* Agric Lumber Mining Manuf Commerce Struct Fort */
#define SOA_PARAMS      8    /* T table columns per sector */
#define SOA_GLOBAL_COL  20
#define SOA_YEAR_BASE   871  /* ARAGON 02BCh: shown year = year + 871 */

/* V10 / V11 rows (city status screen, ARAGON 0AA0h-0D60h) */
enum {
    ROW_TRIBUTE = 0,  /* V10 row 0: tribute paid by a vassal; V11 row 0: population change */
    ROW_MORALE  = 1,
    ROW_LOYALTY = 2,
    ROW_HEALTH  = 3,
    ROW_TAX     = 4,  /* percent */
    ROW_STORE   = 5,  /* GP of food in storage */
    ROW_TRADE   = 6,  /* GP of agricultural trade (+ export / - import) */
    ROW_RECRUIT = 7,
    ROW_STATUS  = 8,  /* < 100 yours, 100-199 vassal, >= 200 not yours; also script event state */
    ROW_9       = 9,
    ROW_10      = 10  /* new-game data puts the map location here (e.g. 607) */
};

/* T table columns (CITY DEVELOP screen, ARAGON 1DC2h) */
enum {
    T_DEVEL  = 0,  /* developed level: what produces */
    T_COSTF  = 1,  /* cost factor for development */
    T_RESRC  = 2,  /* drifts monthly, limited by potential */
    T_WORK   = 3,  /* working copy of production, used by food and trade */
    T_PEOPLE = 4,  /* people per level: potential = population / T4 + 1 */
    T_SPEND  = 5,  /* GP invested this month */
    T_PROD   = 6,  /* production this month */
    T_TAX    = 7   /* tax collected from the sector */
};

enum { SEC_AGRIC, SEC_LUMBER, SEC_MINING, SEC_MANUF, SEC_COMMERCE, SEC_STRUCT, SEC_FORT };

/* ---- armies (ARMIES.md) ---- */
#define SOA_TYPES       160  /* unit types: 1 = you, 2-20 heroes, 21-39 enemy heroes, 40-99 your units,
                                     100-124 fixed types, 125-159 unit templates */
#define SOA_DESIGNS     106  /* design rows: FN 108h maps type t to t (t <= 39) or t - 19 */
#define SOA_FIELDS      20
#define SOA_MAX_ARMIES  32
#define SOA_ARMY_UNITS  40
#define SOA_FIRST_UNIT  40
#define SOA_LAST_UNIT   99
#define SOA_FIRST_FIXED 100

/* TYPES fields (259Eh, TYPES(t, field)) known so far */
enum {
    TY_MEN   = 0,   /* men in the unit (1 for characters) */
    TY_HITS  = 1,
    TY_MOVE  = 5,   /* movement points per month */
    TY_STACK = 6,   /* stacking points per man (a unit may hold 200) */
    TY_RANK  = 18,  /* class * 256 + level */
    TY_FLAGS = 19   /* class * 256 + ability bits (not derived yet) */
};

/* Design fields (25AAh, DESIGN(idx, field)) */
enum {
    DS_CLASS  = 0,  /* 1-5 Infantry Mtd.Inf Cavalry Bowmen H.Bowmen, 6-10 Warrior Knight Ranger Priest Mage */
    DS_ARMOR  = 1, DS_SHIELD = 2, DS_WEAPON = 3, DS_POLE = 4,
    DS_MISSILE = 5, DS_BOW = 6, DS_HORSE = 7, DS_BARDING = 8,   /* equipment item numbers, 0 = none */
    DS_ITEMS  = 9,  /* the ruler only: special item bits (8 = class item, kept equipped) */
    DS_COST   = 10, /* recruiting cost per man */
    DS_TRAIN  = 11, /* cost per man per level of training */
    DS_UPKEEP = 12, /* monthly upkeep per man at level 0 */
    DS_TRAINING = 14, /* > 0: training ordered (cleared by the army phase) */
    DS_LEVEL  = 15,
    DS_MOVES  = 16, /* roster word 3: moves left (saved here by CDC7h) */
    DS_STATE  = 17, /* roster word 7: bit 0 halves movement and attrition */
    DS_X      = 18, DS_Y = 19
};

typedef struct soa_army {
    int x, y;          /* world map hex (soa_state.map) */
    int city;          /* city standing in, -1 = open country */
    int side;          /* 0 = you */
    int count;
    int unit[SOA_ARMY_UNITS];   /* unit types, first = leader */
} soa_army;

typedef struct soa_forces {
    char   name[SOA_TYPES][17];             /* 231Eh */
    int    types[SOA_TYPES][SOA_FIELDS];     /* 259Eh */
    int    design[SOA_DESIGNS][SOA_FIELDS];  /* 25AAh */
    double xp[SOA_DESIGNS];                 /* 25B6h: experience, level = xp / (XP per level * men) */
    int    army_count;
    soa_army army[SOA_MAX_ARMIES];
} soa_forces;

typedef struct soa_data soa_data;

/* ---- battles (BATTLES.md) ---- */
#define SOA_BATTLE_ENTRIES 256
#define SOA_BATTLE_UNITS   256

typedef struct soa_battle_entry {   /* A2312h rows: side, count, type, arrival turn, x, y */
    int side, count, type, turn, x, y, done;
} soa_battle_entry;

typedef struct soa_battle_setup {
    int  visibility;                 /* 8848h (script op 20, A) */
    int  quit_turn;                  /* 884Ah (op 20, B): earliest turn a winner may quit */
    int  caution[4];                 /* 884Ch: Fanatic 0, Attack 5, Moderate 10, Defense 15 */
    int  radius[4];                  /* 8854h: how far around hex 12,12 counts for position */
    int  weight[4];                  /* 885Ch: victory point weight */
    int  city;                       /* 2A00h: city fought over, -1 none */
    double gold[4];                  /* 2A24h: each side's war chest (side 3 = your treasury) */
    char name[4][17];                /* 2A14h: army names; empty = side not in the battle */
    char map[13];                    /* 29FCh: TERRAIN\<map>.HTZ */
    int  n;
    soa_battle_entry e[SOA_BATTLE_ENTRIES];
} soa_battle_setup;

typedef struct soa_battle_result {
    int vp[4], hits0[4], hits[4];
    int score;                       /* the player's (side 3) score, see soa_victory_name */
    int turns;
    int n;
    int type[SOA_BATTLE_UNITS], hits_left[SOA_BATTLE_UNITS];   /* the player's units */
} soa_battle_result;

typedef struct soa_state {
    /* globals (save file line 1-3) */
    int    year;              /* 7A34h, 0 = 871 */
    int    month;             /* 7A36h, 0 = January */
    int    party[4];          /* 7A38h-7A3Eh, party map position (likely) */
    int    g7a40, g7a42;      /* 7A40h, 7A42h (script kind 25 base) */
    int    g16_19[4];         /* 7A44h-7A4Ah, script kinds 16-19 */
    double gold;              /* 7A4Ch, treasury */
    int    g7a50;             /* 7A50h, script kind 31 */
    double income_total;      /* 7A52h, this month's income */
    double expenses;          /* 7A56h, this month's expenses (army upkeep) */

    /* per city */
    char   city_name[SOA_CITIES][16];   /* 7A5Ah */
    double population[SOA_CITIES];      /* 7AAAh */
    double income[SOA_CITIES];          /* 7AFAh, shown as Tribute for vassals */
    int    v10[SOA_ROWS][SOA_COLS];     /* 7B4Ah */
    int    v11[SOA_ROWS][SOA_COLS];     /* 7D18h */
    int    t[SOA_PARAMS][SOA_SECTORS][SOA_CITIES];  /* 7EBCh: index param*140+sector*20+city */

    /* not saved in .HS */
    char   player_name[32];
    int    difficulty;        /* 22C8h: ECONOMIC difficulty, 1 Easy, 2 Average, 3 Expert */
    int    opp_difficulty;    /* 8966h: OPPONENT difficulty, scales fixed-type hits */
    int    last_attrition;    /* men lost to attrition in the last army phase */
    int    cur_city;          /* 8A0Ch */
    char   chronicle[8192];   /* Chronicle$ (2A02h): history lines, each ending in '|' */
    int    game_over;         /* set once the ending (9D0Bh) has been shown */
    int    mood_scratch;      /* 8CC6h: last loyalty value the month code wrote; feeds recruits */
    unsigned long rng;

    soa_forces f;             /* armies: saved in the .HR file */
    soa_battle_setup bset;    /* the battle being set up by script opcodes 20-26 */
    int battle_score;         /* 8D20h: score of the last battle */

    /* world map (WORLD_MAP.md): ARAGON.HTZ at the start, saved in the .HT file.
       map[layer][y][x]; layers 0-2 terrain, layer 3 city/encounter code. Negative = unexplored.
       The current hex (22D0h/22D2h) is party[2], party[3]. */
    short  map[4][24][24];
    int    move_army;         /* army being moved (script op 27), -1 = none */
    int    move_stop;         /* 8A00h: a script ended the move */
} soa_state;

/* Monthly report figures for one city (what 618Dh prints) */
typedef struct soa_city_report {
    int storage_change;   /* + storing surplus / - consuming storage */
    int trade;            /* + exporting / - importing */
    int people_lost;      /* food shortage */
    int spoiled;          /* GP of stores lost */
} soa_city_report;

/* Front-end callbacks. Any may be NULL. */
typedef struct soa_io {
    void *user;
    /* one line of game text (already decoded, placeholders filled) */
    void (*text)(void *user, const char *line);
    /* chronicle / history entry line */
    void (*chronicle)(void *user, const char *line);
    /* choice menu: return 0-based index of the chosen label */
    int  (*menu)(void *user, int count, const char *const *labels);
    /* named picture (opcode 6), e.g. "magic" */
    void (*picture)(void *user, const char *name);
    /* diagnostic message from the core (unknown opcodes, stubs) */
    void (*debug)(void *user, const char *msg);
    /* end-of-month report for one city */
    void (*report)(void *user, int city, const char *city_name, const soa_city_report *r);
    /* a battle is ready (script opcode 25/26). Return 0 to let the core fight it
       with the computer moving every side, or fill *res yourself and return 1. */
    int  (*battle)(void *user, soa_state *s, const soa_data *d, soa_battle_result *res);
    /* draw a picture at pixel x,y of the 320 x 200 screen (script opcodes 7 and 8):
       unit = 0: picture n of the file last named by picture() (FEATURE at first);
       unit = 1: a unit picture, n = its ICON word, in colour scheme 0-3 */
    void (*icon)(void *user, int unit, int n, int x, int y, int scheme);
} soa_io;

/* The picture files (*.BIN, docs/IMAGES.md), drawn in the EGA colours */
enum { SOA_PIC_CITY, SOA_PIC_FEATURE, SOA_PIC_LOGO, SOA_PIC_MAGIC, SOA_PIC_UNIT, SOA_PIC_FILES };
typedef struct soa_pics soa_pics;
typedef struct soa_canvas { uint32_t *px; int w, h; } soa_canvas;   /* 0xAARRGGBB; drawn pixels get alpha FF */
soa_pics *soa_pics_load(const char *game_dir);           /* NULL if none of the files is there */
void soa_pics_free(soa_pics *p);
int  soa_pics_file(const char *name);                    /* "magic" -> SOA_PIC_MAGIC, -1 unknown */
int  soa_pics_count(const soa_pics *p, int file);
/* file UNIT: n is the ICON word (TYPES field 19) and scheme 0-3 the colours;
   otherwise n is the picture number (1-based) in its own colours */
void soa_pics_draw(const soa_pics *p, int file, int n, int scheme, soa_canvas *c, int x, int y);
void soa_pics_draw_colours(const soa_pics *p, int file, int n, int colour_a, int colour_b, soa_canvas *c, int x, int y);
int  soa_pics_bounds(const soa_pics *p, int file, int n, int scheme, int *x0, int *y0, int *x1, int *y1);
/* the title screen: LOGO picture, x, y per piece (SWORD DATA 23368); returns the count */
int  soa_title_layout(const soa_data *d, int out[][3], int max);

/* Sound: PC-speaker square waves, 16-bit mono at the given rate. Returns samples written. */
int  soa_sound_render(int freq, double ticks, int rate, int16_t *out, int max);  /* SOUND f, ticks */
typedef struct soa_play_state { int octave, length, tempo; double art; } soa_play_state;  /* zero = defaults */
int  soa_play_render(soa_play_state *st, const char *mml, int rate, int16_t *out, int max); /* PLAY */
/* The title's PLAY strings, read from SWORD.EXE: 0 the settings, 1 the fanfare, 2 the
   credits' phrase; NULL if not found */
const char *soa_title_tune(const soa_data *d, int i);

/* Original game data loaded from the player's files */

/* Load from a folder holding SWORD.EXE and the script files. NULL on failure; errbuf gets a reason. */
soa_data *soa_data_load(const char *game_dir, char *errbuf, size_t errlen);
void      soa_data_free(soa_data *d);

/* New-game choices (SWORD.EXE character creation) */
typedef struct soa_setup {
    const char   *player_name;
    int           difficulty;       /* economic, 1-3 */
    int           opp_difficulty;   /* opponent, 1-3 */
    int           player_class;     /* 6 Warrior, 7 Knight, 8 Ranger, 9 Priest, 10 Mage */
    int           standard_units;   /* "Do you want the standard units?" */
    unsigned long seed;
} soa_setup;

/* Game lifecycle */
int  soa_new_game(soa_state *s, const soa_data *d, const soa_setup *setup, char *errbuf, size_t errlen);
int  soa_save_hs(const soa_state *s, const char *path);
int  soa_load_hs(soa_state *s, const char *path, char *errbuf, size_t errlen);
/* .HR: 100-byte records, one per design row (ARAGON CE23h). Needs soa_data for the fixed types. */
int  soa_save_hr(const soa_state *s, const char *path);
int  soa_load_hr(soa_state *s, const soa_data *d, const char *path, char *errbuf, size_t errlen);

/* Run one script file ("GENERIC", "INFO", ...) for the given current city */
int  soa_run_script(soa_state *s, const soa_data *d, const soa_io *io, const char *file, int city);

/* Advance one month (the whole end-of-month sequence) */
void soa_end_month(soa_state *s, const soa_data *d, const soa_io *io);

/* ---- the City menu (ARAGON 096Ah): Develop, Conscript, Tax. Your cities only (status
   under 100); no army needs to be there. Errors are SOA_CERR_*. ---- */
enum {
    SOA_CERR_NOT_YOURS = -300, SOA_CERR_CANNOT_DEVELOP, SOA_CERR_FUNDS, SOA_CERR_ALREADY,
    SOA_CERR_BAD_RATE, SOA_CERR_TOO_MANY, SOA_CERR_NONE
};
/* Develop: pay the sector's Cost (soa_city_dev_cost) into this month's Spend, once per
   sector per month. Returns the GP spent. */
int  soa_develop_sector(soa_state *s, int city, int sector);
/* Tax: 0-80 percent */
int  soa_set_tax(soa_state *s, int city, int percent);
/* Conscript: move people into the Recruit pool (used by Make and Reinforce) */
typedef struct soa_conscript_quote {
    int batch;   /* "Number:" population / 20, what "ALL" raises */
    int each;    /* "Cost:" GP per man, 20 - (morale + loyalty + health) / 50 */
    int max;     /* half the population */
} soa_conscript_quote;
int  soa_conscript_info(const soa_state *s, int city, soa_conscript_quote *q);
/* n <= 0 = one batch ("ALL"). Price: each * n * MAX(1, CINT(n / batch)). Returns n or SOA_CERR_*. */
int  soa_conscript_price(const soa_state *s, int city, int n, double *cost);
int  soa_conscript(soa_state *s, int city, int n);
const char *soa_city_error_text(int err);

/* Armies */
int  soa_type_index(int type);                       /* FN 108h */
int  soa_favoured_class(int ruler_class, int unit_class); /* extra starting XP */
void soa_design_unit(soa_state *s, const soa_data *d, int type);   /* SWORD 2D79h / ARAGON AC8Ch */
/* the same with an explicit design row (the original uses row 0 as scratch for enemy units) */
void soa_design_unit_row(soa_state *s, const soa_data *d, int type, int row);
double soa_unit_upkeep(const soa_state *s, int type);
void soa_army_phase(soa_state *s, const soa_data *d, const soa_io *io);  /* ARAGON 559Bh */
const char *soa_class_name(const soa_data *d, int cls);
const char *soa_item_name(const soa_data *d, int slot, int item);   /* slot 0/9: class names */
const char *soa_item_slot_name(const soa_data *d, int slot);   /* 1 Armor .. 8 Barding */

/* Unit menu (ARAGON 2F82h). These act on units in the ruler's army; recruits come from the
   city it stands in. With commit = 0 they only check and price the order. *cost > 0 is
   paid, < 0 refunded. Return 0 or one of SOA_UERR_*. */
enum {
    SOA_UERR_BAD_UNIT = 1, SOA_UERR_TOO_MANY_UNITS, SOA_UERR_RECRUITS, SOA_UERR_FUNDS,
    SOA_UERR_STACK, SOA_UERR_TRAINING, SOA_UERR_TRAINED, SOA_UERR_LEVEL, SOA_UERR_CLASS,
    SOA_UERR_SAME, SOA_UERR_CHARACTER, SOA_UERR_EQUIP, SOA_UERR_LEADERS, SOA_UERR_NEED_LEVEL,
    SOA_UERR_NAME, SOA_UERR_NO_ARMY
};
const char *soa_unit_error_text(int err);
int  soa_ruler_army(const soa_state *s);
int  soa_recruits_here(const soa_state *s);
/* Items allowed in equipment slot cat (1-8) given the choices already made in sel[1..cat-1];
   0 (none) is always first. Returns the count written to out. */
int  soa_unit_items(const soa_state *s, const soa_data *d, int type, int cat, const int sel[9], int out[6]);
int  soa_unit_make(soa_state *s, const soa_data *d, int cls, int men, const char *name,
                   int commit, double *cost, int *out_type);
int  soa_unit_equip(soa_state *s, const soa_data *d, int type, const int equip[8], int commit, double *cost);
int  soa_unit_train(soa_state *s, const soa_data *d, int type, int commit, double *cost);
int  soa_unit_reinforce(soa_state *s, const soa_data *d, int type, int n, int commit, double *cost);
int  soa_unit_decom(soa_state *s, const soa_data *d, int type, int n, int commit, double *cost);
int  soa_unit_join(soa_state *s, const soa_data *d, int from, int into, int commit, double *cost);
int  soa_hire(soa_state *s, const soa_data *d, int cls, const char *name, int free_hire,
              int commit, double *cost, int *out_type);
int  soa_unit_rename(soa_state *s, int type, const char *name);

/* Battles */
int  soa_hex_distance(int x1, int y1, int x2, int y2);
/* fight a whole battle with the computer moving every side */
int  soa_battle_run(soa_state *s, const soa_data *d, const soa_io *io, soa_battle_result *res);
void soa_battle_aftermath(soa_state *s, const soa_data *d, const soa_io *io, const soa_battle_result *res);
void soa_battle_reset(soa_state *s, int visibility, int quit_turn);
void soa_battle_add(soa_state *s, int side, int count, int type, int turn, int x, int y);
void soa_battle_add_party(soa_state *s, int x, int y, int heroes_only);
void soa_party_losses(soa_state *s, const soa_data *d, const soa_io *io, int amount);
const char *soa_victory_name(int score);
/* ---- playing a battle (BATTLES.md, "Battle controls") ----
   b = soa_battle_begin(s, d, io, 3);           side 3 (you) is played by the front end
   while (soa_battle_advance(b)) {              computer sides move; returns 1 on your turn
       ... soa_battle_move / fire / attack / cast_spell / entrench / supply / place ...
       soa_battle_end_turn(b) -> same as advance, or soa_battle_quit(b)
   }
   soa_battle_result_get(b, &res); soa_battle_free(b); soa_battle_aftermath(s, d, io, &res);
   Unit handles are indices 0 .. info.units-1. Directions: 1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW
   (odd columns sit half a hex higher). Orders return 0 or SOA_BERR_* (move: steps taken). */
typedef struct soa_battle soa_battle;
enum {
    SOA_BERR_NO_UNITS = -100, SOA_BERR_NOT_YOURS, SOA_BERR_NOT_TOGETHER, SOA_BERR_NO_MOVES,
    SOA_BERR_BLOCKED, SOA_BERR_WATER, SOA_BERR_ENEMY, SOA_BERR_STACK, SOA_BERR_RANGE,
    SOA_BERR_NO_TARGET, SOA_BERR_LINE, SOA_BERR_FUNDS, SOA_BERR_NOTHING, SOA_BERR_SPELL_FAILED
};
typedef struct soa_battle_info {
    int turn, side, human_side, ended, visibility, quit_turn, can_quit, units;
    int vp[4], hits[4], hits0[4], bless[4], prayer[4];
    double gold[4];
    const char *army[4], *map;
} soa_battle_info;
typedef struct soa_bunit_info {
    int type, side, x, y, alive;
    int hits, max_hits, men, moves, max_moves, stamina, morale, ammo, status;  /* status 1 entrenched, 2 shaken, 4 fresh */
    int cls, level, spells, can_cast, can_fire, range_short, range_medium, range_long;
    int icon;                 /* TYPES field 19: the UNIT.BIN picture word */
    const char *name;
} soa_bunit_info;
soa_battle *soa_battle_begin(soa_state *s, const soa_data *d, const soa_io *io, int human_side);
int  soa_battle_advance(soa_battle *b);
int  soa_battle_end_turn(soa_battle *b);
void soa_battle_automove(soa_battle *b, int strategy);      /* 0 Fanatic .. 3 Defense */
int  soa_battle_can_quit(const soa_battle *b);   /* 0 not yet, 1 retreat, 2 quit */
void soa_battle_quit(soa_battle *b);                         /* early = retreat */
int  soa_battle_result_get(soa_battle *b, soa_battle_result *res);
void soa_battle_free(soa_battle *b);
void soa_battle_get_info(const soa_battle *b, soa_battle_info *info);
int  soa_battle_unit(const soa_battle *b, int unit, soa_bunit_info *out);
int  soa_battle_units_at(const soa_battle *b, int x, int y, int *out, int max);
int  soa_battle_hex_hidden(const soa_battle *b, int x, int y);
void soa_battle_hex_cover(const soa_battle *b, int x, int y, int *miss, int *hand, int *vis); /* Hex command */   /* a stack hostile to you, unseen */
int  soa_battle_cell(const soa_battle *b, int layer, int x, int y);   /* type*256 + b*16 + a */
int  soa_battle_elevation(const soa_battle *b, int x, int y);
const char *soa_terrain_name(int layer, int type);
int  soa_battle_step_cost(const soa_battle *b, const int *units, int n, int dir);
/* the same for a step from any hex (for route planning); -3 = enemies there */
int  soa_battle_step_cost_from(const soa_battle *b, const int *units, int n, int x, int y, int dir);
int  soa_battle_move(soa_battle *b, const int *units, int n, const int *dirs, int ndirs, int force);
int  soa_battle_fire(soa_battle *b, const int *units, int n, int x, int y);
int  soa_battle_attack_types(const soa_battle *b, const int *units, int n);   /* 0 none .. 3 Overrun */
int  soa_battle_attack_cap(const soa_battle *b, const int *units, int n, int dir); /* 0 none, else 1-3 */
int  soa_battle_attack(soa_battle *b, const int *units, int n, int dir, int type); /* 0 None: back out */
int  soa_battle_entrench(soa_battle *b, const int *units, int n);
int  soa_battle_supply(soa_battle *b, const int *units, int n, int commit, double *cost);
int  soa_battle_cast_spell(soa_battle *b, int caster, int spell, int x, int y);
typedef struct soa_bpending { int unit; char name[17]; int box_x, box_y, can_delay; } soa_bpending;
int  soa_battle_pending(const soa_battle *b, soa_bpending *out);    /* 1: a unit of yours awaits a place */
int  soa_battle_deploy(soa_battle *b, int unit, int how, int x, int y);  /* how: 0 at x,y, 1 random, 2 delay */
const char *soa_battle_error_text(int err);

/* spells: class 8 Ranger, 9 Priest, 10 Mage; n = 1-12 in the class list */
const char *soa_spell_name(int cls, int n);
int  soa_spells_known(const soa_state *s, int type, int spell_points);

/* ---- world map (WORLD_MAP.md) ----
   24 x 24 hexes, same layout as battles: odd columns sit half a hex higher.
   Directions 1 N, 2 NE, 3 SE, 4 S, 5 SW, 6 NW. */
#define SOA_MAP_W 24
#define SOA_MAP_H 24
enum {
    SOA_WERR_BAD_ARMY = -200, SOA_WERR_NOT_YOURS, SOA_WERR_NO_MOVES, SOA_WERR_OFF_MAP,
    SOA_WERR_BLOCKED, SOA_WERR_TERRAIN, SOA_WERR_WATER, SOA_WERR_BAD_UNITS, SOA_WERR_FULL
};
typedef enum {   /* what the map screen calls a hex (ARAGON 05C0h) */
    SOA_HEX_UNEXPLORED, SOA_HEX_OPEN, SOA_HEX_SPECIAL, SOA_HEX_PLAYER_CITY, SOA_HEX_VASSAL_CITY,
    SOA_HEX_ALLY_CITY, SOA_HEX_DEFEATED_CITY, SOA_HEX_SIEGE_CITY, SOA_HEX_OPPONENT_CITY
} soa_hex_kind;
typedef struct soa_hex_info {
    soa_hex_kind kind;
    int  explored;
    int  city;            /* 0-19, or -1 */
    int  code;            /* |layer 3| / 100: city, 20-99 special site, >= 100 terrain (battle map) */
    int  chance;          /* |layer 3| % 100: encounter chance in percent (0 = always) */
    int  base, detail;    /* layer 0: terrain type (soa_terrain_name(0, base)) and roughness */
    int  feature[2], side_a[2], side_b[2];   /* layers 1-2: feature type and hexsides */
    int  army;            /* your army standing here, or -1 */
} soa_hex_info;

int  soa_hex_neighbour(int x, int y, int dir, int *nx, int *ny);   /* 0 if off the map */
int  soa_world_hex(const soa_state *s, int x, int y, soa_hex_info *out);
const char *soa_hex_kind_name(soa_hex_kind k);
/* The FEATURE pictures the original draws in world hex (x,y), in drawing order: x, y
   are where the picture goes in the hex's 32 x 32 cell (WINDOW DRAWHEX 1C97h). On the
   original screen, column x sits at 32 * x, row y at 32 * y, odd columns 16 higher. */
typedef struct soa_world_pic { int pic, x, y; } soa_world_pic;
int soa_world_hex_pictures(const soa_state *s, int x, int y, soa_world_pic *out, int max);
/* the FEATURE pictures one cell value puts in its 32 x 32 cell (layer 0 ground, 1.. above), x/y within the cell */
int soa_cell_pictures(int layer, int cell, soa_world_pic *out, int max);
/* The original's map window (HEXWINDOW): 10 x 6 cells from scroll_x, scroll_y into a
   320 x 176 canvas, ground fills, roads, rivers, walls and pictures, EGA colours. */
void soa_render_world(const soa_state *s, const soa_pics *p, soa_canvas *c, int scroll_x, int scroll_y);
/* the same window's line drawings only (original shapes): trails, paths, roads, rivers, forts
   and walls with each pixel's low byte its layer type (7, 11-13, 16-19, 21-23); mud and sand
   in the original's colours; alpha 0 elsewhere */
void soa_render_world_lines(const soa_state *s, soa_canvas *c, int scroll_x, int scroll_y, int no_mud);   /* no_mud: leave out mud and sand */
/* a mud cell's (layer type 3) spots: top-left x, y within the 32 x 32 cell, each 8 x 3 */
int  soa_mud_spots(int cell, int out[][2], int max);
/* a sand cell's (layer type 4) spots: top-left x, y within the 32 x 32 cell, each 10 x 6 */
int  soa_sand_spots(int cell, int out[][2], int max);
/* a battle map's line drawings, as soa_render_world_lines (cells as map[layer][y][x]) */
void soa_render_cells_lines(const int *map, int w, int h, int layers, soa_canvas *c, int scroll_x, int scroll_y, int no_mud);
/* the same for any map held as map[layer][h][w] (a battle: 3 layers, 24 x 24) */
void soa_render_cells(const int *map, int w, int h, int layers, const soa_pics *p, soa_canvas *c,
                      int scroll_x, int scroll_y);
const char *soa_world_error_text(int err);
int  soa_world_army_at(const soa_state *s, int x, int y);
void soa_game_over(soa_state *s, const soa_data *d, const soa_io *io);   /* 9D0Bh */
void soa_world_month_scripts(soa_state *s, const soa_data *d, const soa_io *io); /* 7624h */
int  soa_world_moves_left(const soa_state *s, int army);      /* the slowest unit's moves */
/* Cost of one step without moving (ARAGON 2A17h); <0 = SOA_WERR_* */
int  soa_world_step_cost(const soa_state *s, int x, int y, int dir);
/* Move a whole army one hex (ARAGON 228Fh-27BDh): pays the cost, reveals around it, march
   attrition, joins any army already there, then runs RANDOM/SPECIAL/BATTLE as the original
   does. Returns the cost paid or SOA_WERR_*. *stopped is set when a script ended the move. */
int  soa_world_move(soa_state *s, const soa_data *d, const soa_io *io, int army, int dir, int *stopped);
/* Leave some units behind as a new army on the same hex (the "Units to Move>" pick).
   Returns the new army's index or SOA_WERR_*. */
int  soa_world_split(soa_state *s, int army, const int *types, int n);
/* Camp (ARAGON 2044h-21AAh): needs every unit to have half its full movement left;
   no moves left now; next month half moves and half attrition */
int  soa_world_camp(soa_state *s, int army);
void soa_world_reveal(soa_state *s, int x, int y);
/* .HT: the world map as BASIC BSAVE (same format as ARAGON.HTZ) */
int  soa_save_ht(const soa_state *s, const char *path);
/* .HI: the chronicle, one WRITE # string (A36Bh; read back by SWORD 227Bh) */
int  soa_save_hi(const soa_state *s, const char *path);
int  soa_load_hi(soa_state *s, const char *path, char *errbuf, size_t errlen);
int  soa_load_ht(soa_state *s, const char *path, char *errbuf, size_t errlen);

/* Helpers */
const char *soa_month_name(int month);
const char *soa_sector_name(int sector);
int  soa_city_potential(const soa_state *s, int city, int sector);
int  soa_city_dev_cost(const soa_state *s, int city, int sector);
double soa_rnd(soa_state *s);   /* 0 <= x < 1 */
int  soa_cint(double x);        /* QuickBASIC CINT: round half to even */

#ifdef __cplusplus
}
#endif
#endif

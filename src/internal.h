#ifndef SOA_INTERNAL_H
#define SOA_INTERNAL_H

#include "soa.h"

/* One QuickBASIC DATA statement recovered from an EXE */
typedef struct qb_data_line {
    int   line;     /* BASIC line number */
    char *text;     /* everything after "DATA" */
} qb_data_line;

/* Sequential DATA reader (RESTORE / READ) */
typedef struct qb_reader {
    const qb_data_line *lines;
    int   count;
    int   idx;        /* current line */
    const char *pos;  /* position inside current line, NULL = start of line */
    int   error;
} qb_reader;

/* A script file split into raw lines (CRLF removed, bytes kept as-is) */
typedef struct soa_script {
    char  name[16];
    char **lines;
    int  *lens;
    int   count;
} soa_script;

#define SOA_MAX_SCRIPTS 9

/* Equipment table, SWORD RESTORE 10029: EQ(k, item, cat), item 1-based, 0 = none.
   k: 0 allowed-class mask, 1 needs mask, 2 cost, 3 training, 4 upkeep, 5 load (+) / carry (-), 6 XP per level */
#define SOA_EQ_K    7
#define SOA_EQ_ITEM 6
#define SOA_EQ_CAT  10
#define SOA_FIXED   25

struct soa_data {
    char          dir[400];                        /* game folder, for TERRAIN\*.HTZ */
    int           eq[SOA_EQ_K][SOA_EQ_ITEM][SOA_EQ_CAT];
    int           eq_count[SOA_EQ_CAT];
    char          eq_cat[SOA_EQ_CAT][12];
    char          eq_name[SOA_EQ_ITEM][SOA_EQ_CAT][10];
    char          class_name[11][12];
    char          class_abbr[11][6];
    char          fixed_name[SOA_FIXED][17];
    int           fixed[SOA_FIXED][SOA_FIELDS];   /* raw DATA 10843-10867 */
    char          tmpl_name[35][17];               /* DATA 11272-11306: types 125-159 */
    int           tmpl[35][12];                    /* men, class, level, 8 equipment (+1 spare) */
    short         world[4][24][24];                /* ARAGON.HTZ: the world map at the start */
    char          terrain_map[32][13];             /* ARAGON DATA 727-730: battle maps by terrain */
    qb_data_line *sword_data;
    int           sword_count;
    char          tune[3][64];                     /* SWORD's PLAY strings (title fanfare) */
    soa_script    scripts[SOA_MAX_SCRIPTS];
    int           script_count;
};

/* exedata.c */
int  qb_extract_data(const unsigned char *buf, size_t len, qb_data_line **out, int *count);
void qb_restore(qb_reader *r, const qb_data_line *lines, int count, int line);
int  qb_read_int(qb_reader *r);
double qb_read_num(qb_reader *r);
void qb_read_str(qb_reader *r, char *dst, size_t dstlen);

/* text.c */
void soa_decode_text(const char *raw, int len, char *out, size_t outlen);
int  soa_is_text_line(const char *raw, int len);
int  soa_parse_ctl(const char *raw, int len, int *vals, int maxvals);

/* data.c */
const soa_script *soa_find_script(const soa_data *d, const char *name);

/* army.c */
int  soa_load_army_tables(soa_data *d);
void soa_fixed_types(soa_state *s, const soa_data *d);
int  soa_build_party(soa_state *s, const soa_data *d, int player_class, int standard_units);
void soa_character_kit(soa_state *s, const soa_data *d, int type);

/* state.c */
void soa_short_name(const soa_state *s, char out[9]);   /* ShortName$ 2A20h */
/* world.c: the FEATURE pictures of one cell (layer 0 = ground) */
int  soa_cell_pictures(int layer, int cell, soa_world_pic *out, int max);

/* util */
void soa_debugf(const soa_io *io, const char *fmt, ...);
void soa_textf(const soa_io *io, const char *fmt, ...);
int  soa_clampi(int v, int lo, int hi);

void soa_world_push(soa_state *s, int dir);   /* script op 27 (world.c) */

#endif

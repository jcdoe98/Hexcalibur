/* Shared between the front end's files (fe.c, battle_ui.c) */
#ifndef SOA_FE_INTERNAL_H
#define SOA_FE_INTERNAL_H
#include "fe.h"
#include "gfx.h"
#include "soa.h"
#include <stddef.h>

/* ---- colours ---- */
#define C_BG      0x101018u
#define C_PANEL   0x1c2030u
#define C_FRAME   0x8890b0u
#define C_TEXT    0xe8e8e0u
#define C_DIM     0x9098a8u
#define C_HI      0xffd860u
#define C_SEL     0x30406cu
#define C_BAD     0xff7060u
#define C_GOOD    0x80e080u
#define C_UNSEEN  0x0c0c12u

/* ---- layout ---- */
#define TOP_H   18
#define BAR_Y   (FE_H - 20)
#define MAP_X   6
#define MAP_Y   (TOP_H + 4)
#define MAP_VW  376
#define MAP_VH  (BAR_Y - TOP_H)
#define PANEL_X 384
#define MAP_PX_H (SOA_MAP_H * HEX_H + HEX_H / 2 + 8)

#define MSG_W   68          /* characters per dialog line */
#define MSG_MAX 600

/* The classic map window's scroll position, kept the way the WINDOW library keeps it:
   MVCURS (0CCCh) scrolls one cell when a single step nears an edge, POSWINDOW (15A8h)
   recentres when the cursor jumps out of the window. */
typedef struct fe_window { int sx, sy, lx, ly, init; } fe_window;

typedef struct app {
    void (*bg)(struct app *a);   /* screen behind dialogs, if not the world map */
    void *bg_ctx;
    const fe_platform *p;
    gfx g;
    uint32_t fb[FE_W * FE_H];
    soa_data *d;
    soa_state *s;
    soa_io io;
    int quit, in_game;
    int cx, cy, scroll, scroll_x;   /* the overview's scroll, in its own (1x) pixels */
    fe_window win;              /* the classic map's scroll position */
    char status[96];
    /* text from the core, shown in the next dialog */
    char msg[MSG_MAX][MSG_W + 1];
    int nmsg;
    /* pictures: the .BIN files, and what the scripts drew for the next dialog */
    soa_pics *pics;
    int pic_file;                       /* the file opcode 7 draws from */
    int classic;                        /* world map in the original's layout, zoomed */
    int modern;                         /* ... with the modern art pack (classic must be on) */
    struct fe_modern *mpack;            /* the pack, NULL if the game folder has none */
    int sound;                          /* SoundOn (2A08h): the command line's V turns it off */
    struct { int file, n, x, y, scheme; } scene[24];
    int nscene;
    /* move mode */
    int moving, mover_leader;
    int path[SOA_MAP_W * SOA_MAP_H], pathn, path_cost;
} app;


void fe_present(app *a);
void fe_set_status(app *a, const char *fmt, ...);
int  fe_wait(app *a);
void fe_queue_line(app *a, const char *line);
void fe_queue_f(app *a, const char *fmt, ...);
void fe_text(app *a, int x, int y, uint32_t c, const char *fmt, ...);
void fe_panel(app *a, int x, int y, int w, int h, const char *title);
void fe_draw_bg(app *a);
void fe_popup(app *a, const char *title, char lines[][MSG_W + 1], int n);
void fe_show_queue(app *a, const char *title);        /* with the original's beep */
void fe_show_queue_quiet(app *a, const char *title);  /* without */
void fe_message(app *a, const char *title, const char *fmt, ...);
int  fe_choose(app *a, const char *title, char head[][MSG_W + 1], int nh, const char *const *opt, int n, int sel);
int  fe_choose_simple(app *a, const char *title, const char *const *opt, int n, int sel);
int  fe_confirm(app *a, const char *title, const char *question);
typedef void (*fe_number_info)(app *a, int v, char *out, size_t len);
int  fe_ask_number(app *a, const char *title, const char *label, int lo, int hi, int step, int big, int v, fe_number_info info);

int  fe_enter_text(app *a, const char *title, char *buf, int len);
/* draw a picture with its top-left (after its own offsets) at x,y, k times the size;
   returns 0 if there is no such picture */
int  fe_draw_pic(app *a, int file, int n, int scheme, int x, int y, int k);
void fe_window_follow(fe_window *w, int cx, int cy, int max_x, int max_y);
int  fe_draw_pic_colours(app *a, int file, int n, int ca, int cb, int x, int y, int k);
/* the original's sounds (WINDOW CHIRP 0758h, ERRBEEP 07B2h; PLAY) */
void fe_chirp(app *a);
void fe_errbeep(app *a);
void fe_play(app *a, const char *mml);

/* modern.c: the classic map with new art from GAME/modern (tools/modern_pack.py) */
typedef struct fe_modern fe_modern;
fe_modern *fe_modern_load(const char *game_dir);
void fe_modern_free(fe_modern *m);
void fe_modern_render(app *a, const fe_modern *m, uint32_t *out, int scroll_x, int scroll_y);   /* 640 x 352 */
int  fe_modern_unit(app *a, const fe_modern *m, int word, int cell_x, int cell_y, int cell);
int  fe_modern_unit_at(app *a, const fe_modern *m, int word, int side, int cell_x, int cell_y, int cell);
void fe_modern_render_cells(app *a, const fe_modern *m, uint32_t *out, const int *map, int w, int h, int layers, int scroll_x, int scroll_y);

/* units_ui.c: the army screen and unit menu (ARAGON 2F82h) */
void fe_army_screen(app *a, int army);
void fe_show_unit(app *a, int type);   /* the original unit data screen (SHOWUNIT) */

/* battle_ui.c: play side 3 of the battle set up in s->bset */
int  fe_battle(app *a, soa_state *s, const soa_data *d, soa_battle_result *res);

#endif

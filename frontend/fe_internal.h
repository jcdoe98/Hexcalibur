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
    int cx, cy;
    fe_window win;              /* the classic map's scroll position */
    char status[96];
    /* text from the core, shown in the next dialog */
    char msg[MSG_MAX][MSG_W + 1];
    int nmsg;
    /* pictures: the .BIN files, and what the scripts drew for the next dialog */
    soa_pics *pics;
    int pic_file;                       /* the file opcode 7 draws from */
    int sound;                          /* SoundOn (2A08h): the command line's V turns it off */
    int modern;                         /* the modern map instead of the classic one */
    int anim, anim_tick;                /* the modern map's water clock (tenths of a second); a tick redraw */
    int fx_full;                        /* the modern map's effects: 0 light (default), 1 full */
    int tutorial;                       /* a tutorial game (frontend/tutorial.c): never saved; the mission, 1 or 2 */
    int tut_step, tut_done;             /* its goal step (0-2, 3 done); set when the mission ends */
    unsigned tut_seen;                  /* lessons already shown (bit per TUT_*) */
    struct { int file, n, x, y, scheme; } scene[24];
    int nscene;
    /* move mode */
    int moving, mover_leader;
    int path[SOA_MAP_W * SOA_MAP_H], pathn, path_cost;
} app;


void fe_present(app *a);
/* tutorial.c: Mission 1 (running a city) */
enum { TUT_MAP, TUT_CITY, TUT_DEVELOP, TUT_CONSCRIPT, TUT_TAX, TUT_ARMY, TUT_END, TUT_CAMP,
       TUT_BATTLE, TUT_PLACE, TUT_ORDERS, TUT_FIRE, TUT_ATTACK, TUT_BMENU, TUT_ENDTURN, TUT_LESSONS };
enum { TUT_EV_CONSCRIPT, TUT_EV_MAKE, TUT_EV_CAMP,
       TUT_EV_BMOVE, TUT_EV_FIRE, TUT_EV_MELEE, TUT_EV_ENDTURN };
int  tut_mission2(app *a);             /* Mission 2: set up and fight the goblin battle; 1 if won */
void tut_lesson(app *a, int id);       /* shows lesson id the first time (tutorial games only) */
const char *tut_goal(const app *a);    /* the goal line for the bottom bar, or NULL */
void tut_event(app *a, int ev);        /* the player did something the goal may need */
void fe_text_bar(app *a, int x, int y, uint32_t c, const char *fmt, ...);   /* the bars' font */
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

/* modern.c: the modern map, the classic window at 2x */
#define MODERN_W 640
#define MODERN_H 352
void fe_modern_render(app *a, uint32_t *out, int scroll_x, int scroll_y);
void fe_modern_render_battle(app *a, uint32_t *out, const int *cells, int w, int h, int scroll_x, int scroll_y);
int  fe_map_wait(app *a);                /* fe_wait, but on the modern map a 0.1 s tick returns FE_NONE */
int  fe_modern_unit(app *a, int word, int cell_x, int cell_y, int cell);   /* 0: no figure, draw the original */
int  fe_modern_unit_side(app *a, int word, int side, int box_x, int box_y, int box_w, int box_h, uint32_t halo);   /* side colours; halo: outline, 0 none */


/* units_ui.c: the army screen and unit menu (ARAGON 2F82h) */
void fe_army_screen(app *a, int army);
void fe_show_unit(app *a, int type);   /* the original unit data screen (SHOWUNIT) */

/* battle_ui.c: play side 3 of the battle set up in s->bset */
int  fe_battle(app *a, soa_state *s, const soa_data *d, soa_battle_result *res);

#endif

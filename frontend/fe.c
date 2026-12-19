/*
 * Sword of Aragon front end: title, new game, the world map, the City menu, armies,
 * month ends, script dialogs, saving. See fe.h.
 */
#include "fe.h"
#include "gfx.h"
#include "soa.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fe_internal.h"

static soa_state g_state;
static app g_app;

/* ---- platform ---- */
void fe_present(app *a) { a->p->present(a->p->ctx, a->fb, FE_W, FE_H); }

int fe_wait(app *a)
{
    if (a->quit) return FE_BACK;
    int k = a->p->wait_input(a->p->ctx);
    if (k == FE_QUIT) { a->quit = 1; return FE_BACK; }
    return k;
}

void fe_set_status(app *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->status, sizeof a->status, fmt, ap);
    va_end(ap);
}

/* ---- messages from the core ---- */
void fe_queue_line(app *a, const char *line)
{
    /* word-wrap to MSG_W */
    const char *s = line;
    do {
        if (a->nmsg >= MSG_MAX) return;
        size_t n = strlen(s);
        if (n > MSG_W) {
            n = MSG_W;
            while (n > 20 && s[n] != ' ') n--;
            if (s[n] != ' ') n = MSG_W;
        }
        memcpy(a->msg[a->nmsg], s, n);
        a->msg[a->nmsg][n] = 0;
        a->nmsg++;
        s += n;
        while (*s == ' ') s++;
    } while (*s);
}

void fe_queue_f(app *a, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    fe_queue_line(a, buf);
}

/* ---- drawing helpers ---- */
void fe_text(app *a, int x, int y, uint32_t c, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    gfx_text(&a->g, x, y, buf, c);
}

void fe_panel(app *a, int x, int y, int w, int h, const char *title)
{
    gfx_fill(&a->g, x + 3, y + 3, w, h, 0x000000);
    gfx_fill(&a->g, x, y, w, h, C_PANEL);
    gfx_box(&a->g, x, y, w, h, C_FRAME);
    gfx_box(&a->g, x + 2, y + 2, w - 4, h - 4, 0x404868);
    if (title && *title) {
        int tw = (int)strlen(title) * GFX_CW;
        gfx_fill(&a->g, x + (w - tw) / 2 - 6, y - 8, tw + 12, 18, C_PANEL);
        gfx_box(&a->g, x + (w - tw) / 2 - 6, y - 8, tw + 12, 18, C_FRAME);
        gfx_text(&a->g, x + (w - tw) / 2, y - 7, title, C_HI);
    }
}

static void draw_world(app *a);
static void draw_title_bg(app *a);
void fe_draw_bg(app *a)
{
    if (a->bg) a->bg(a);
    else if (a->in_game) draw_world(a);
    else draw_title_bg(a);
}

/* ---- sounds ---- */
#define RATE 22050
static soa_play_state g_play;
static void queue(app *a, const int16_t *buf, int n)
{
    if (a->sound && a->p->audio && n > 0) a->p->audio(a->p->ctx, buf, n, RATE);
}

void fe_chirp(app *a)                 /* SOUND 5000, 1: SOUND 2000, 1: SOUND 32767, 1 */
{
    static int16_t buf[RATE / 4];
    int n = soa_sound_render(5000, 1, RATE, buf, RATE / 4);
    n += soa_sound_render(2000, 1, RATE, buf + n, RATE / 4 - n);
    n += soa_sound_render(32767, 1, RATE, buf + n, RATE / 4 - n);
    queue(a, buf, n);
}

void fe_errbeep(app *a)               /* SOUND 1000, 2 */
{
    static int16_t buf[RATE / 4];
    queue(a, buf, soa_sound_render(1000, 2, RATE, buf, RATE / 4));
}

/* a rest: the original's pauses (DELAY is Speed / 5 + .05 s; Speed starts at 4) */
static void rest(app *a, double secs)
{
    static int16_t buf[RATE * 4];
    int n = (int)(secs * RATE);
    if (n > RATE * 4) n = RATE * 4;
    queue(a, buf, n);
}

void fe_play(app *a, const char *mml)
{
    static int16_t buf[RATE * 12];
    if (mml) queue(a, buf, soa_play_render(&g_play, mml, RATE, buf, RATE * 12));
}

/* ---- pictures ---- */
static int draw_pic(app *a, int file, int n, int scheme, int ca, int cb, int x, int y, int k)
{
    int x0, y0, x1, y1;
    if (!a->pics || !soa_pics_bounds(a->pics, file, n, scheme, &x0, &y0, &x1, &y1)) return 0;
    int w = x1 - x0, h = y1 - y0;
    uint32_t *buf = calloc((size_t)(w * h), sizeof *buf);
    if (!buf) return 0;
    soa_canvas c = { buf, w, h };
    if (ca >= 0) soa_pics_draw_colours(a->pics, file, n, ca, cb, &c, -x0, -y0);
    else soa_pics_draw(a->pics, file, n, scheme, &c, -x0, -y0);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (buf[j * w + i] >> 24) gfx_fill(&a->g, x + i * k, y + j * k, k, k, buf[j * w + i] & 0xffffff);
    free(buf);
    return 1;
}

int fe_draw_pic(app *a, int file, int n, int scheme, int x, int y, int k) { return draw_pic(a, file, n, scheme, -1, 0, x, y, k); }
int fe_draw_pic_colours(app *a, int file, int n, int ca, int cb, int x, int y, int k) { return draw_pic(a, file, n, 0, ca, cb, x, y, k); }

/* The scripts' pictures (opcodes 7, 8) are placed on the original 320 x 200 screen;
   the next dialog shows the part they cover, at twice the size if it fits. */
static void scene_box(const app *a, int *bx)
{
    bx[0] = bx[1] = 1 << 20; bx[2] = bx[3] = -(1 << 20);
    for (int i = 0; i < a->nscene; i++) {
        int x0, y0, x1, y1;
        if (!soa_pics_bounds(a->pics, a->scene[i].file, a->scene[i].n, a->scene[i].scheme, &x0, &y0, &x1, &y1)) continue;
        if (a->scene[i].x + x0 < bx[0]) bx[0] = a->scene[i].x + x0;
        if (a->scene[i].y + y0 < bx[1]) bx[1] = a->scene[i].y + y0;
        if (a->scene[i].x + x1 > bx[2]) bx[2] = a->scene[i].x + x1;
        if (a->scene[i].y + y1 > bx[3]) bx[3] = a->scene[i].y + y1;
    }
}

static void draw_scene(app *a, const int *bx, int x, int y, int k)
{
    for (int i = 0; i < a->nscene; i++) {
        int x0, y0, x1, y1;
        if (!soa_pics_bounds(a->pics, a->scene[i].file, a->scene[i].n, a->scene[i].scheme, &x0, &y0, &x1, &y1)) continue;
        fe_draw_pic(a, a->scene[i].file, a->scene[i].n, a->scene[i].scheme,
                    x + (a->scene[i].x + x0 - bx[0]) * k, y + (a->scene[i].y + y0 - bx[1]) * k, k);
    }
}

/* ---- dialogs ---- */

/* Scrolling text. Returns when the player presses OK or Back. */
void fe_popup(app *a, const char *title, char lines[][MSG_W + 1], int n)
{
    if (n <= 0) { a->nscene = 0; return; }
    int bx[4], band = 0, zoom = 2;
    if (a->nscene && a->pics) {
        scene_box(a, bx);
        if (bx[2] > bx[0]) {
            if ((bx[2] - bx[0]) * 2 > MSG_W * GFX_CW || (bx[3] - bx[1]) * 2 > 150) zoom = 1;
            band = (bx[3] - bx[1]) * zoom + 10;
        }
    }
    const int vis = band ? 14 - (band + GFX_CH - 1) / GFX_CH : 14;
    int top = 0;
    while (!a->quit) {
        fe_draw_bg(a);
        int rows = n < vis ? n : vis;
        int w = (MSG_W + 4) * GFX_CW, h = rows * GFX_CH + 40 + band;
        int x = (FE_W - w) / 2, y = (FE_H - h) / 2;
        fe_panel(a, x, y, w, h, title);
        if (band) draw_scene(a, bx, x + (w - (bx[2] - bx[0]) * zoom) / 2, y + 12, zoom);
        for (int i = 0; i < rows; i++) gfx_text(&a->g, x + 16, y + 14 + band + i * GFX_CH, lines[top + i], C_TEXT);
        const char *hint = top + vis < n ? "v more" : "OK";
        gfx_text(&a->g, x + w - 16 - (int)strlen(hint) * GFX_CW, y + h - 20, hint, C_DIM);
        fe_present(a);
        int k = fe_wait(a);
        if (k == FE_UP && top > 0) top--;
        else if (k == FE_DOWN && top + vis < n) top++;
        else if (k == FE_OK && top + vis < n) top = top + vis < n - vis ? top + vis : n - vis;
        else if (k == FE_OK || k == FE_BACK) break;
    }
    a->nscene = 0;
}

void fe_show_queue_quiet(app *a, const char *title)
{
    if (a->nmsg == 0) return;
    int n = a->nmsg;
    a->nmsg = 0;   /* lines stay in place until the next queue_line */
    fe_popup(a, title, a->msg, n);
}

/* A page the player reads and dismisses: the original's PRINTWAIT ("Press any Key")
   and PRINTERROR both give the ERRBEEP. Deaths and attrition came up through
   PRINTWARNING first, which chirps (ARAGON map.bas/month.bas). */
void fe_show_queue(app *a, const char *title)
{
    if (a->nmsg == 0) return;
    for (int i = 0; i < a->nmsg; i++) {
        size_t l = strlen(a->msg[i]);
        if (!strncmp(a->msg[i], "Attrition:", 10) || (l > 10 && !strcmp(a->msg[i] + l - 10, " has died."))) { fe_chirp(a); break; }
    }
    fe_errbeep(a);
    fe_show_queue_quiet(a, title);
}

void fe_message(app *a, const char *title, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    a->nmsg = 0;
    char *line = buf;
    for (char *nl; (nl = strchr(line, '\n')) != NULL; line = nl + 1) { *nl = 0; fe_queue_line(a, line); }
    fe_queue_line(a, line);
    fe_show_queue(a, title);
}

/* A list to pick from, with optional text above. Returns the index or -1 for Back. */
int fe_choose(app *a, const char *title, char head[][MSG_W + 1], int nh,
                  const char *const *opt, int n, int sel)
{
    if (n <= 0) return -1;
    const int vis_opt = 12;
    int wch = 24;
    for (int i = 0; i < n; i++) if ((int)strlen(opt[i]) + 4 > wch) wch = (int)strlen(opt[i]) + 4;
    for (int i = 0; i < nh; i++) if ((int)strlen(head[i]) + 2 > wch) wch = (int)strlen(head[i]) + 2;
    if (wch > MSG_W + 4) wch = MSG_W + 4;
    int hshow = nh > 10 ? 10 : nh, htop = 0;
    if (sel < 0 || sel >= n) sel = 0;
    while (!a->quit) {
        fe_draw_bg(a);
        int rows = n < vis_opt ? n : vis_opt;
        int w = wch * GFX_CW + 16, h = (hshow + rows) * GFX_CH + (hshow ? 8 : 0) + 28;
        int x = (FE_W - w) / 2, y = (FE_H - h) / 2;
        if (!a->in_game && !a->bg && a->pics && y + h < FE_H - 8) y = FE_H - h - 6;   /* under the title */
        fe_panel(a, x, y, w, h, title);
        int yy = y + 14;
        for (int i = 0; i < hshow; i++, yy += GFX_CH) gfx_text(&a->g, x + 12, yy, head[htop + i], C_TEXT);
        if (hshow) {
            if (htop + hshow < nh) gfx_text(&a->g, x + w - 60, yy - 4, "(more)", C_DIM);
            yy += 8;
        }
        int otop = sel - rows + 1 > 0 ? sel - rows + 1 : 0;
        for (int i = 0; i < rows; i++, yy += GFX_CH) {
            int k = otop + i;
            if (k == sel) gfx_fill(&a->g, x + 6, yy - 1, w - 12, GFX_CH + 1, C_SEL);
            gfx_text(&a->g, x + 16, yy, opt[k], k == sel ? C_HI : C_TEXT);
        }
        fe_present(a);
        int key = fe_wait(a);
        if (key == FE_UP) { if (sel > 0) sel--; else if (htop > 0) htop--; else sel = n - 1; }
        else if (key == FE_DOWN) sel = (sel + 1) % n;
        else if (key == FE_LEFT && htop > 0) htop--;
        else if (key == FE_RIGHT && htop + hshow < nh) htop++;
        else if (key == FE_OK) return sel;
        else if (key == FE_BACK) return -1;
    }
    return -1;
}

int fe_choose_simple(app *a, const char *title, const char *const *opt, int n, int sel)
{
    return fe_choose(a, title, NULL, 0, opt, n, sel);
}

int fe_confirm(app *a, const char *title, const char *question)
{
    static const char *const yn[] = { "Yes", "No" };
    a->nmsg = 0;
    fe_queue_line(a, question);
    int n = a->nmsg;
    a->nmsg = 0;
    return fe_choose(a, title, a->msg, n, yn, 2, 0) == 0;
}

/* A number picked with Left/Right (step) and Up/Down (big step). info() writes a line
   under it. Returns the value or -1 for Back. */
int fe_ask_number(app *a, const char *title, const char *label, int lo, int hi, int step,
                      int big, int v, fe_number_info info)
{
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    while (!a->quit) {
        fe_draw_bg(a);
        int w = 360, h = 96, x = (FE_W - w) / 2, y = (FE_H - h) / 2;
        fe_panel(a, x, y, w, h, title);
        fe_text(a, x + 16, y + 16, C_TEXT, "%s", label);
        fe_text(a, x + 16, y + 38, C_HI, "<  %d  >", v);
        char extra[96] = "";
        if (info) info(a, v, extra, sizeof extra);
        fe_text(a, x + 16, y + 60, C_DIM, "%s", extra);
        fe_present(a);
        int k = fe_wait(a);
        if (k == FE_LEFT) v = v - step < lo ? lo : v - step;
        else if (k == FE_RIGHT) v = v + step > hi ? hi : v + step;
        else if (k == FE_DOWN) v = v - big < lo ? lo : v - big;
        else if (k == FE_UP) v = v + big > hi ? hi : v + big;
        else if (k == FE_OK) return v;
        else if (k == FE_BACK) return -1;
    }
    return -1;
}

/* On-screen keyboard for the ruler's name */
int fe_enter_text(app *a, const char *title, char *buf, int len)
{
    if (a->p->text_input && a->p->text_input(a->p->ctx, title, buf, len)) return 1;
    static const char *const rows[5] = { "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789 .-" };
    int r = 0, c = 0, n = (int)strlen(buf);
    while (!a->quit) {
        fe_draw_bg(a);
        int w = 300, h = 190, x = (FE_W - w) / 2, y = (FE_H - h) / 2;
        fe_panel(a, x, y, w, h, title);
        gfx_fill(&a->g, x + 16, y + 14, w - 32, 18, 0x080810);
        fe_text(a, x + 20, y + 15, C_HI, "%s", buf);
        gfx_fill(&a->g, x + 20 + n * GFX_CW, y + 28, GFX_CW - 1, 2, C_HI);
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 13; j++) {
                int px = x + 20 + j * 20, py = y + 42 + i * 20;
                if (i == r && j == c) gfx_fill(&a->g, px - 4, py - 1, 16, 18, C_SEL);
                char ch[2] = { rows[i][j], 0 };
                if (ch[0] == ' ') gfx_fill(&a->g, px, py + 12, 8, 2, i == r && j == c ? C_HI : C_DIM);
                else gfx_text(&a->g, px, py, ch, i == r && j == c ? C_HI : C_TEXT);
            }
        static const char *const sp[2] = { "Delete", "Done" };
        for (int j = 0; j < 2; j++) {
            int px = x + 40 + j * 120, py = y + 146;
            if (r == 5 && c / 7 == j) gfx_fill(&a->g, px - 6, py - 1, 70, 18, C_SEL);
            gfx_text(&a->g, px, py, sp[j], r == 5 && c / 7 == j ? C_HI : C_TEXT);
        }
        fe_present(a);
        int k = fe_wait(a);
        if (k == FE_UP) r = r > 0 ? r - 1 : 5;
        else if (k == FE_DOWN) r = r < 5 ? r + 1 : 0;
        else if (k == FE_LEFT) c = c > 0 ? c - 1 : 12;
        else if (k == FE_RIGHT) c = c < 12 ? c + 1 : 0;
        else if (k == FE_BACK) { if (n > 0) buf[--n] = 0; else return 0; }
        else if (k == FE_MENU) return n > 0;
        else if (k == FE_OK) {
            if (r == 5) {
                if (c / 7 == 0) { if (n > 0) buf[--n] = 0; }
                else if (n > 0) return 1;
            } else if (n < len - 1) { buf[n++] = rows[r][c]; buf[n] = 0; }
        }
    }
    return 0;
}

/* ---- core callbacks ---- */
static void on_text(void *u, const char *line) { fe_queue_line((app *)u, line); }
static void on_chronicle(void *u, const char *line) { fe_queue_line((app *)u, line); }
static void on_picture(void *u, const char *name)    /* opcode 6: the file opcode 7 uses */
{
    app *a = u;
    int f = soa_pics_file(name);
    if (f >= 0) a->pic_file = f;
}

static void on_icon(void *u, int unit, int n, int x, int y, int scheme)
{
    app *a = u;
    if (a->nscene >= (int)(sizeof a->scene / sizeof a->scene[0])) return;
    a->scene[a->nscene].file = unit ? SOA_PIC_UNIT : a->pic_file;
    a->scene[a->nscene].n = n; a->scene[a->nscene].scheme = scheme;
    a->scene[a->nscene].x = x; a->scene[a->nscene].y = y;
    a->nscene++;
}
static void on_debug(void *u, const char *msg) { (void)u; (void)msg; }

static int on_menu(void *u, int count, const char *const *labels)
{
    app *a = u;
    int n = a->nmsg;
    a->nmsg = 0;
    int k = fe_choose(a, "", a->msg, n, labels, count, 0);
    return k < 0 ? 0 : k;
}

static void on_report(void *u, int city, const char *name, const soa_city_report *r)
{
    app *a = u;
    (void)city;
    if (!r->storage_change && !r->trade && !r->people_lost && !r->spoiled) return;
    char line[160];
    int n = snprintf(line, sizeof line, "%s:", name);
    if (r->storage_change > 0) n += snprintf(line + n, sizeof line - (size_t)n, " stored %d GP.", r->storage_change);
    if (r->storage_change < 0) n += snprintf(line + n, sizeof line - (size_t)n, " used %d GP of stores.", -r->storage_change);
    if (r->trade > 0) n += snprintf(line + n, sizeof line - (size_t)n, " exported %d GP.", r->trade);
    if (r->trade < 0) n += snprintf(line + n, sizeof line - (size_t)n, " imported %d GP.", -r->trade);
    if (r->people_lost > 0) n += snprintf(line + n, sizeof line - (size_t)n, " FOOD SHORTAGE: %d people lost.", r->people_lost);
    if (r->spoiled > 0) snprintf(line + n, sizeof line - (size_t)n, " %d GP spoiled.", r->spoiled);
    fe_queue_line(a, line);
}

/* Battles: played on the battle screen (battle_ui.c) */
static int on_battle(void *u, soa_state *s, const soa_data *d, soa_battle_result *res)
{
    return fe_battle((app *)u, s, d, res);
}

/* ---- the world map ----
   The overview is drawn at 1x into its own buffer, the whole map at once, and shown at
   WZ times the size through the window left of the panel, scrolled to keep the cursor in
   view. Hex positions below are in that buffer. */
#define WZ 2
#define WPAD 4
#define WBUF_W (WPAD * 2 + SOA_MAP_W * HEX_DX + HEX_W - HEX_DX)
#define WBUF_H (WPAD * 2 + SOA_MAP_H * HEX_H + HEX_H / 2)
#define W_PANEL_X 456                               /* the panel is narrower than the battle screen's */
#define W_VIEW_W (W_PANEL_X / WZ)                   /* the window, in buffer pixels */
#define W_VIEW_H ((BAR_Y - TOP_H) / WZ)
static uint32_t g_wbuf[WBUF_W * WBUF_H];

static void hex_origin(const app *a, int x, int y, int *ox, int *oy)
{
    (void)a;
    *ox = WPAD + x * HEX_DX;
    *oy = WPAD + y * HEX_H + ((x & 1) ? 0 : HEX_H / 2);
}

static void hex_center(const app *a, int x, int y, int *px, int *py)
{
    hex_origin(a, x, y, px, py);
    *px += HEX_W / 2;
    *py += HEX_H / 2;
}

static void side_point(const app *a, int x, int y, int dir, int *px, int *py)
{
    int nx, ny, cx, cy, dx, dy;
    soa_hex_neighbour(x, y, dir, &nx, &ny);
    hex_center(a, x, y, &cx, &cy);
    hex_center(a, nx, ny, &dx, &dy);
    *px = (cx + dx) / 2;
    *py = (cy + dy) / 2;
}

static uint32_t base_colour(int t, int detail)
{
    switch (t) {
    case 0: return 0x2850a0;
    case 1: return 0x78a850;
    case 2: return detail >= 2 ? 0x988c58 : 0x90a058;
    case 3: return 0x9c7c48;
    case 4: return 0x8c8478;
    case 5: return 0xd8d8e0;
    default: return 0x606060;
    }
}

static uint32_t city_colour(soa_hex_kind k)
{
    switch (k) {
    case SOA_HEX_PLAYER_CITY:   return 0xffd040;
    case SOA_HEX_VASSAL_CITY:   return 0x60d0e0;
    case SOA_HEX_ALLY_CITY:     return 0x70e070;
    case SOA_HEX_DEFEATED_CITY: return 0xa0a0a0;
    case SOA_HEX_SIEGE_CITY:    return 0xff9030;
    default:                    return 0xe04040;
    }
}

static int army_of_leader(const soa_state *s, int leader)
{
    for (int a = 0; a < s->f.army_count; a++)
        for (int i = 0; i < s->f.army[a].count; i++)
            if (s->f.army[a].unit[i] == leader) return a;
    return -1;
}

static void draw_hex_fill(app *a, int x, int y)
{
    soa_hex_info h;
    soa_world_hex(a->s, x, y, &h);
    int ox, oy;
    hex_origin(a, x, y, &ox, &oy);
    if (!h.explored) { gfx_hex(&a->g, ox, oy, C_UNSEEN); return; }
    gfx_hex(&a->g, ox, oy, base_colour(h.base, h.detail));
    if (h.base == 4 || h.base == 5) {                 /* mountain peak */
        gfx_line(&a->g, ox + 5, oy + 12, ox + 10, oy + 4, 0x605850);
        gfx_line(&a->g, ox + 10, oy + 4, ox + 15, oy + 12, 0x605850);
        gfx_line(&a->g, ox + 9, oy + 5, ox + 11, oy + 5, 0xf0f0f0);
    } else if (h.base == 3) {                          /* hill */
        gfx_line(&a->g, ox + 5, oy + 11, ox + 10, oy + 7, 0x705830);
        gfx_line(&a->g, ox + 10, oy + 7, ox + 15, oy + 11, 0x705830);
    }
    for (int l = 0; l < 2; l++) {
        int f = h.feature[l];
        uint32_t c = 0;
        if (f == 1) c = 0x4c8030;          /* brush */
        else if (f == 2) c = 0x205a20;     /* forest */
        else if (f == 3) c = 0x604830;     /* mud */
        else if (f == 4) c = 0xd8c880;     /* sand */
        else if (f == 5) c = 0xe8f0ff;     /* ice */
        if (c) {
            for (int j = 3; j < HEX_H - 3; j += 3)
                for (int i = 4 + (j % 2) * 2; i < HEX_W - 4; i += 4) {
                    gfx_pset(&a->g, ox + i, oy + j, c);
                    if (f == 2) { gfx_pset(&a->g, ox + i + 1, oy + j, c); gfx_pset(&a->g, ox + i, oy + j - 1, c); }
                }
        }
        if (f == 6 || f == 7) {             /* town or fort */
            gfx_fill(&a->g, ox + 7, oy + 6, 6, 5, f == 6 ? 0xc0a080 : 0x808080);
            gfx_fill(&a->g, ox + 7, oy + 5, 2, 1, 0x603020);
        }
    }
}

static void draw_hex_lines(app *a, int x, int y, int want_road)
{
    soa_hex_info h;
    soa_world_hex(a->s, x, y, &h);
    if (!h.explored) return;
    int cx, cy;
    hex_center(a, x, y, &cx, &cy);
    for (int l = 0; l < 2; l++) {
        int f = h.feature[l];
        int road = f >= 11 && f <= 13, river = f >= 20 && f <= 23;
        if (!(want_road ? road : river)) continue;
        uint32_t c = road ? (f == 13 ? 0xe0c890 : 0xb89868) : 0x4080f0;
        int sides[2] = { h.side_a[l], h.side_b[l] };
        for (int k = 0; k < 2; k++) {
            if (sides[k] < 1 || sides[k] > 6) continue;
            int px, py;
            side_point(a, x, y, sides[k], &px, &py);
            if (river && f >= 22) gfx_thick_line(&a->g, cx, cy, px, py, c);
            else gfx_line(&a->g, cx, cy, px, py, c);
        }
    }
}

static void draw_hex_icons(app *a, int x, int y)
{
    soa_hex_info h;
    soa_world_hex(a->s, x, y, &h);
    int ox, oy;
    hex_origin(a, x, y, &ox, &oy);
    int px0, py0, px1, py1;
    if (h.explored && h.city >= 0 && a->s->v10[ROW_10][h.city] == x * 100 + y && a->pics &&
        soa_pics_bounds(a->pics, SOA_PIC_FEATURE, h.city + 1, 0, &px0, &py0, &px1, &py1)) {
        /* the city's own FEATURE picture, coloured by who holds it (ARAGON 0464h):
           yours cyan, vassal light blue, ally green, enemy red */
        int st = a->s->v10[ROW_STATUS][h.city];
        int ca = st >= 300 ? 4 : st >= 200 ? 2 : st >= 100 ? 9 : 3;
        fe_draw_pic_colours(a, SOA_PIC_FEATURE, h.city + 1, ca, 0, ox + (HEX_W - (px1 - px0)) / 2, oy + HEX_H - (py1 - py0), 1);
    } else if (h.explored && h.city >= 0 && a->s->v10[ROW_10][h.city] == x * 100 + y) {
        uint32_t c = city_colour(h.kind);
        gfx_fill(&a->g, ox + 4, oy + 5, 12, 8, 0x202020);
        gfx_fill(&a->g, ox + 5, oy + 6, 10, 6, c);
        gfx_fill(&a->g, ox + 5, oy + 3, 2, 3, c);
        gfx_fill(&a->g, ox + 9, oy + 3, 2, 3, c);
        gfx_fill(&a->g, ox + 13, oy + 3, 2, 3, c);
        gfx_fill(&a->g, ox + 9, oy + 9, 2, 3, 0x202020);
    }
    if (h.army >= 0 && a->pics && a->s->f.army[h.army].count > 0 &&
        soa_pics_bounds(a->pics, SOA_PIC_UNIT, a->s->f.types[a->s->f.army[h.army].unit[0]][19], 3, &px0, &py0, &px1, &py1)) {
        /* the leader's own picture, in your colours (scheme 3) */
        fe_draw_pic(a, SOA_PIC_UNIT, a->s->f.types[a->s->f.army[h.army].unit[0]][19], 3,
                    ox + (HEX_W - (px1 - px0)) / 2, oy + HEX_H - 2 - (py1 - py0), 1);
    } else if (h.army >= 0) {
        const soa_army *ar = &a->s->f.army[h.army];
        int ruler = ar->count > 0 && ar->unit[0] == 1;
        gfx_fill(&a->g, ox + 6, oy + 2, 1, 12, 0xf0f0f0);
        gfx_fill(&a->g, ox + 7, oy + 2, 8, 6, 0x101010);
        gfx_fill(&a->g, ox + 7, oy + 3, 7, 4, ruler ? 0x3060ff : 0x5080c0);
        if (ruler) gfx_fill(&a->g, ox + 9, oy + 4, 3, 2, C_HI);
    }
}

static int leader_army(app *a) { return army_of_leader(a->s, a->mover_leader); }

/* cheapest route from (sx, sy) to every hex, by the map's step costs */
static int find_path(app *a, int sx, int sy, int tx, int ty)
{
    enum { N = SOA_MAP_W * SOA_MAP_H };
    static int dist[N], prev[N], done[N];
    for (int i = 0; i < N; i++) { dist[i] = 1 << 29; prev[i] = -1; done[i] = 0; }
    dist[sy * SOA_MAP_W + sx] = 0;
    for (;;) {
        int u = -1;
        for (int i = 0; i < N; i++) if (!done[i] && dist[i] < (1 << 29) && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        int ux = u % SOA_MAP_W, uy = u / SOA_MAP_W;
        if (ux == tx && uy == ty) break;
        for (int dir = 1; dir <= 6; dir++) {
            int nx, ny;
            if (!soa_hex_neighbour(ux, uy, dir, &nx, &ny)) continue;
            if (a->s->map[3][ny][nx] < 0 && !(nx == tx && ny == ty)) continue;   /* route through known land */
            int c = soa_world_step_cost(a->s, ux, uy, dir);
            if (c <= 0) continue;
            int v = ny * SOA_MAP_W + nx;
            if (dist[u] + c < dist[v]) { dist[v] = dist[u] + c; prev[v] = u; }
        }
    }
    int t = ty * SOA_MAP_W + tx;
    a->pathn = 0;
    a->path_cost = 0;
    if (prev[t] < 0 && !(tx == sx && ty == sy)) return 0;
    int rev[N], n = 0;
    for (int v = t; v >= 0 && n < N; v = prev[v]) rev[n++] = v;
    for (int i = n - 1; i >= 0; i--) a->path[a->pathn++] = rev[i];
    a->path_cost = dist[t];
    return 1;
}

static int dir_between(int x, int y, int nx, int ny)
{
    for (int d = 1; d <= 6; d++) {
        int ax, ay;
        if (soa_hex_neighbour(x, y, d, &ax, &ay) && ax == nx && ay == ny) return d;
    }
    return 0;
}

static void draw_panel(app *a)
{
    soa_state *s = a->s;
    int x = W_PANEL_X + 4, y = TOP_H + 6;
    gfx_fill(&a->g, W_PANEL_X, TOP_H, FE_W - W_PANEL_X, BAR_Y - TOP_H, C_PANEL);
    gfx_fill(&a->g, W_PANEL_X, TOP_H, 1, BAR_Y - TOP_H, C_FRAME);
    soa_hex_info h;
    soa_world_hex(s, a->cx, a->cy, &h);
    fe_text(a, x, y, C_HI, "%s", soa_hex_kind_name(h.kind)); y += 16;
    if (h.city >= 0 && h.explored) {
        int c = h.city;
        fe_text(a, x, y, city_colour(h.kind), "%s", s->city_name[c]); y += 16;
        if (s->v10[ROW_STATUS][c] < 200) {
            fe_text(a, x, y, C_TEXT, "Pop %.0f  Tax %d%%", s->population[c], s->v10[ROW_TAX][c]); y += 16;
            fe_text(a, x, y, C_TEXT, "Mor %d Loy %d Hlth %d", s->v10[ROW_MORALE][c], s->v10[ROW_LOYALTY][c], s->v10[ROW_HEALTH][c]); y += 16;
            fe_text(a, x, y, C_TEXT, "Recruits %d", s->v10[ROW_RECRUIT][c]); y += 16;
        }
    }
    if (h.explored) {
        char t[64];
        int n = snprintf(t, sizeof t, "%s", soa_terrain_name(0, h.base));
        for (int l = 0; l < 2; l++)
            if (h.feature[l] && *soa_terrain_name(1, h.feature[l]))
                n += snprintf(t + n, sizeof t - (size_t)n, " %s", soa_terrain_name(1, h.feature[l]));
        fe_text(a, x, y, C_DIM, "%.22s", t); y += 16;
    }
    fe_text(a, x, y, C_DIM, "Hex %d,%d", a->cx, a->cy); y += 22;
    if (h.army >= 0) {
        const soa_army *ar = &s->f.army[h.army];
        fe_text(a, x, y, C_HI, "Army: %d units", ar->count); y += 16;
        int men = 0;
        for (int i = 0; i < ar->count; i++) men += s->f.types[ar->unit[i]][0];
        fe_text(a, x, y, C_TEXT, "%d men, moves %d", men, soa_world_moves_left(s, h.army)); y += 16;
        for (int i = 0; i < ar->count && i < 6; i++, y += 16)
            fe_text(a, x + 8, y, C_TEXT, "%-14.14s %4d", s->f.name[ar->unit[i]], s->f.types[ar->unit[i]][0]);
        if (ar->count > 6) { fe_text(a, x + 8, y, C_DIM, "and %d more", ar->count - 6); y += 16; }
    }
    if (a->moving) {
        y = BAR_Y - 40;
        int ai = leader_army(a);
        int left = ai >= 0 ? soa_world_moves_left(s, ai) : 0;
        if (a->pathn > 1) fe_text(a, x, y, C_HI, "Cost %d, moves %d", a->path_cost, left);
        else fe_text(a, x, y, C_BAD, "No route");
    }
}

/* ---- the classic view: the original's map window (WINDOW HEXWINDOW 1648h), 10 x 6
   cells of 32 x 32 pixels, odd columns 16 higher, at twice the size ---- */
#define CK 2
#define CELL (32 * CK)

static int clampi(int lo, int hi, int v) { return v < lo ? lo : v > hi ? hi : v; }   /* FN 8Fh */

void fe_window_follow(fe_window *w, int cx, int cy, int max_x, int max_y)
{
    int dx = cx - w->lx, dy = cy - w->ly;
    if (w->init && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) {
        /* MVCURS: one step, split into its up/down and left/right parts; each scrolls the
           window by one cell when the cursor, before the step, is within a cell of that edge */
        if (dy < 0 && w->sy > 0 && w->sy + 2 > w->ly) w->sy--;
        if (dy > 0 && w->sy + 3 < w->ly && w->sy < max_y - 5) w->sy++;
        if (dx < 0 && w->sx > 0 && w->sx + 2 > w->lx) w->sx--;
        if (dx > 0 && w->sx + 8 <= w->lx && w->sx < max_x - 9) w->sx++;
    } else if (!w->init || cy <= w->sy || cy >= w->sy + 5 || cx <= w->sx || cx >= w->sx + 9) {
        /* POSWINDOW: put the cursor's column pair 4 from the left and its row 2 down */
        w->sx = clampi(0, max_x - 9, (cx & ~1) - 4);
        w->sy = clampi(0, max_y - 5, cy - 2);
    }
    w->lx = cx; w->ly = cy; w->init = 1;
}

static void classic_scroll(const app *a, int *sx, int *sy) { *sx = a->win.sx; *sy = a->win.sy; }

static void classic_origin(const app *a, int x, int y, int *px, int *py)
{
    int sx, sy;
    classic_scroll(a, &sx, &sy);
    *px = (x - sx) * CELL;
    *py = TOP_H + (y - sy) * CELL - (x & 1) * CELL / 2;
}

static void draw_world_classic(app *a)
{
    soa_state *s = a->s;
    gfx *g = &a->g;
    int sx, sy;
    fe_window_follow(&a->win, a->cx, a->cy, SOA_MAP_W - 1, SOA_MAP_H - 1);
    classic_scroll(a, &sx, &sy);
    gfx_clip(g, 0, TOP_H, FE_W, BAR_Y - TOP_H);
    if (a->modern && a->mpack) {                        /* the same window, new art */
        static uint32_t mw[640 * 352];
        fe_modern_render(a, a->mpack, mw, sx, sy);
        for (int j = 0; j < 352 && TOP_H + j < FE_H; j++) memcpy(a->fb + (TOP_H + j) * FE_W, mw + j * 640, 640 * sizeof *mw);
    } else {
        static uint32_t win[320 * 176];
        soa_canvas c = { win, 320, 176 };
        soa_render_world(s, a->pics, &c, sx, sy);       /* the library's own drawing */
        for (int j = 0; j < 176; j++)
            for (int i = 0; i < 320; i++) gfx_fill(g, i * CK, TOP_H + j * CK, CK, CK, win[j * 320 + i] & 0xffffff);
    }
    for (int x = sx; x < sx + 10 && x < SOA_MAP_W; x++)   /* your armies' leaders */
        for (int y = sy; y < sy + 6 && y < SOA_MAP_H; y++) {
            soa_hex_info h;
            soa_world_hex(s, x, y, &h);
            if (h.army < 0 || s->f.army[h.army].count <= 0) continue;
            int px, py, w = s->f.types[s->f.army[h.army].unit[0]][19], x0, y0, x1, y1;
            classic_origin(a, x, y, &px, &py);
            if (a->modern && a->mpack && fe_modern_unit(a, a->mpack, w, px, py, CELL)) continue;
            if (soa_pics_bounds(a->pics, SOA_PIC_UNIT, w, 3, &x0, &y0, &x1, &y1))
                fe_draw_pic(a, SOA_PIC_UNIT, w, 3, px + (CELL - (x1 - x0) * CK) / 2, py + CELL - 4 - (y1 - y0) * CK, CK);
        }
    if (a->moving && a->pathn > 1)
        for (int i = 1; i < a->pathn; i++) {
            int x0, y0, x1, y1;
            classic_origin(a, a->path[i - 1] % SOA_MAP_W, a->path[i - 1] / SOA_MAP_W, &x0, &y0);
            classic_origin(a, a->path[i] % SOA_MAP_W, a->path[i] / SOA_MAP_W, &x1, &y1);
            gfx_thick_line(g, x0 + CELL / 2, y0 + CELL / 2, x1 + CELL / 2, y1 + CELL / 2, C_HI);
        }
    int px, py;
    classic_origin(a, a->cx, a->cy, &px, &py);
    gfx_box(g, px, py, CELL, CELL, 0xffffff);
    gfx_box(g, px + 1, py + 1, CELL - 2, CELL - 2, 0xffffff);
    gfx_noclip(g);
}

static void draw_world(app *a)
{
    soa_state *s = a->s;
    gfx *g = &a->g;
    gfx_noclip(g);
    gfx_fill(g, 0, 0, FE_W, FE_H, C_BG);
    /* top bar */
    gfx_fill(g, 0, 0, FE_W, TOP_H, 0x2a3048);
    fe_text(a, 6, 1, C_HI, "%s %d", soa_month_name(s->month), s->year + SOA_YEAR_BASE);
    fe_text(a, 150, 1, C_TEXT, "Gold %.0f", s->gold);
    fe_text(a, 300, 1, C_TEXT, "%s", s->player_name);
    if (a->classic && a->pics) {
        draw_world_classic(a);
        gfx_fill(g, 0, BAR_Y, FE_W, FE_H - BAR_Y, 0x2a3048);
        if (a->status[0]) fe_text(a, 6, BAR_Y + 2, C_HI, "%s", a->status);
        else fe_text(a, 6, BAR_Y + 2, C_DIM, a->moving ? "Pick where to go.  OK: march   BACK: cancel"
                                                       : "OK: orders for this hex   MENU: game menu");
        return;
    }
    /* the map, into its buffer */
    gfx screen = a->g;
    a->g.px = g_wbuf; a->g.w = WBUF_W; a->g.h = WBUF_H;
    gfx_noclip(g);
    gfx_fill(g, 0, 0, WBUF_W, WBUF_H, C_BG);
    for (int y = 0; y < SOA_MAP_H; y++) for (int x = 0; x < SOA_MAP_W; x++) draw_hex_fill(a, x, y);
    for (int y = 0; y < SOA_MAP_H; y++) for (int x = 0; x < SOA_MAP_W; x++) draw_hex_lines(a, x, y, 0);
    for (int y = 0; y < SOA_MAP_H; y++) for (int x = 0; x < SOA_MAP_W; x++) draw_hex_lines(a, x, y, 1);
    for (int y = 0; y < SOA_MAP_H; y++) for (int x = 0; x < SOA_MAP_W; x++) draw_hex_icons(a, x, y);
    if (a->moving && a->pathn > 1) {
        int ai = leader_army(a), left = ai >= 0 ? soa_world_moves_left(s, ai) : 0, spent = 0;
        for (int i = 1; i < a->pathn; i++) {
            int px = a->path[i - 1] % SOA_MAP_W, py = a->path[i - 1] / SOA_MAP_W;
            int qx = a->path[i] % SOA_MAP_W, qy = a->path[i] / SOA_MAP_W;
            int prev_spent = spent;
            spent += soa_world_step_cost(s, px, py, dir_between(px, py, qx, qy));
            int x0, y0, x1, y1;
            hex_center(a, px, py, &x0, &y0);
            hex_center(a, qx, qy, &x1, &y1);
            uint32_t c = prev_spent < left ? C_HI : 0x806040;
            gfx_thick_line(g, x0, y0, x1, y1, c);
            gfx_fill(g, x1 - 2, y1 - 2, 4, 4, c);
        }
    }
    int ox, oy;
    hex_origin(a, a->cx, a->cy, &ox, &oy);
    gfx_hex_outline(g, ox, oy, 0xffffff);
    gfx_hex_outline(g, ox - 1, oy, 0xffffff);
    /* ... and onto the screen at WZ times the size */
    a->g = screen;
    for (int y = 0; y < W_VIEW_H * WZ; y++) {
        const uint32_t *src = g_wbuf + (size_t)(a->scroll + y / WZ) * WBUF_W + a->scroll_x;
        uint32_t *dst = a->fb + (size_t)(TOP_H + y) * FE_W;
        for (int x = 0; x < W_VIEW_W * WZ; x++) dst[x] = src[x / WZ];
    }
    gfx_noclip(g);
    draw_panel(a);
    /* bottom bar */
    gfx_fill(g, 0, BAR_Y, FE_W, FE_H - BAR_Y, 0x2a3048);
    if (a->status[0]) fe_text(a, 6, BAR_Y + 2, C_HI, "%s", a->status);
    else if (a->moving) fe_text(a, 6, BAR_Y + 2, C_DIM, "Pick where to go.  OK: march   BACK: cancel");
    else fe_text(a, 6, BAR_Y + 2, C_DIM, "OK: orders for this hex   MENU: game menu");
}

static void keep_cursor_visible(app *a)
{
    int ox, oy, m = HEX_H;                             /* keep a hex of map around it */
    hex_origin(a, a->cx, a->cy, &ox, &oy);
    if (oy - m < a->scroll) a->scroll = oy - m;
    if (oy + HEX_H + m > a->scroll + W_VIEW_H) a->scroll = oy + HEX_H + m - W_VIEW_H;
    if (ox - m < a->scroll_x) a->scroll_x = ox - m;
    if (ox + HEX_W + m > a->scroll_x + W_VIEW_W) a->scroll_x = ox + HEX_W + m - W_VIEW_W;
    if (a->scroll > WBUF_H - W_VIEW_H) a->scroll = WBUF_H - W_VIEW_H;
    if (a->scroll_x > WBUF_W - W_VIEW_W) a->scroll_x = WBUF_W - W_VIEW_W;
    if (a->scroll < 0) a->scroll = 0;
    if (a->scroll_x < 0) a->scroll_x = 0;
}

static void cursor_to(app *a, int x, int y)
{
    a->cx = x; a->cy = y;
    keep_cursor_visible(a);
}

/* ---- saving ---- */
static void save_path(app *a, char *out, size_t n, const char *ext)
{
    snprintf(out, n, "%sSAVEGAME%s", a->p->save_dir ? a->p->save_dir : "", ext);
}

static int save_game(app *a)
{
    char hs[600], hr[600], ht[600], hi[600];
    save_path(a, hs, sizeof hs, ".HS");
    save_path(a, hr, sizeof hr, ".HR");
    save_path(a, ht, sizeof ht, ".HT");
    save_path(a, hi, sizeof hi, ".HI");
    return soa_save_hs(a->s, hs) || soa_save_hr(a->s, hr) || soa_save_ht(a->s, ht)
        || soa_save_hi(a->s, hi) ? -1 : 0;
}

static int save_exists(app *a)
{
    char hs[600];
    save_path(a, hs, sizeof hs, ".HS");
    FILE *f = fopen(hs, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static int load_game(app *a, char *err, size_t errlen)
{
    char hs[600], hr[600], ht[600], hi[600];
    save_path(a, hs, sizeof hs, ".HS");
    save_path(a, hr, sizeof hr, ".HR");
    save_path(a, ht, sizeof ht, ".HT");
    save_path(a, hi, sizeof hi, ".HI");
    soa_setup setup = { "Player", 2, 2, 6, 1, a->p->seed };
    if (soa_new_game(a->s, a->d, &setup, err, errlen)) return -1;
    if (soa_load_hs(a->s, hs, err, errlen)) return -1;
    if (soa_load_hr(a->s, a->d, hr, err, errlen)) return -1;
    FILE *f = fopen(ht, "rb");
    if (f) { fclose(f); if (soa_load_ht(a->s, ht, err, errlen)) return -1; }
    f = fopen(hi, "rb");
    if (f) { fclose(f); if (soa_load_hi(a->s, hi, err, errlen)) return -1; }
    if (a->s->f.army_count > 0 && a->s->f.types[1][0] > 0)
        snprintf(a->s->player_name, sizeof a->s->player_name, "%s", a->s->f.name[1]);
    return 0;
}

/* ---- screens ---- */
static void dev_info(app *a, int v, char *out, size_t len);
static int g_city;

static void draw_city(app *a, int c)
{
    soa_state *s = a->s;
    draw_world(a);
    int x = 40, y = 34, w = 560, h = 262;
    fe_panel(a, x, y, w, h, "CITY STATUS");
    gfx_fill(&a->g, x + 8, y + h - 34, w - 16, 1, 0x404868);
    fe_text(a, x + 16, y + 14, C_HI, "%s", s->city_name[c]);
    fe_text(a, x + 16, y + 34, C_TEXT, "Population %7.0f %+d", s->population[c], s->v11[0][c]);
    fe_text(a, x + 16, y + 50, C_TEXT, "Morale  %4d %+d", s->v10[1][c], s->v11[1][c]);
    fe_text(a, x + 16, y + 66, C_TEXT, "Loyalty %4d %+d", s->v10[2][c], s->v11[2][c]);
    fe_text(a, x + 16, y + 82, C_TEXT, "Health  %4d %+d", s->v10[3][c], s->v11[3][c]);
    fe_text(a, x + 16, y + 98, C_TEXT, "Recruit %4d %+d", s->v10[7][c], s->v11[7][c]);
    fe_text(a, x + 16, y + 118, C_TEXT, "Tax  %d%%", s->v10[4][c]);
    fe_text(a, x + 16, y + 134, C_TEXT, "Store %d GP %+d", s->v10[5][c], s->v11[5][c]);
    fe_text(a, x + 16, y + 150, C_TEXT, "Trade %d GP %+d", s->v10[6][c], s->v11[6][c]);
    fe_text(a, x + 16, y + 166, C_TEXT, "Income %.0f GP", s->income[c]);
    int tx = x + 240;
    fe_text(a, tx, y + 14, C_DIM, "Sector    Prod Devel Res Cost Spend");
    for (int sec = 0; sec < SOA_SECTORS; sec++) {
        int yy = y + 34 + sec * 16;
        char prod[8] = "";
        if (sec <= 4) snprintf(prod, sizeof prod, "%d", s->t[6][sec][c]);
        int cost = soa_city_dev_cost(s, c, sec);
        fe_text(a, tx, yy, s->t[5][sec][c] > 0 ? C_GOOD : C_TEXT, "%-8s %5s %5d %3d %4d %5d", soa_sector_name(sec), prod,
             s->t[0][sec][c], s->t[2][sec][c], cost, s->t[5][sec][c]);
    }
    fe_text(a, tx, y + 146, C_DIM, "Green: being developed this month");
    /* 0FFDh / 109Ah: the two boxes under every status screen */
    fe_text(a, tx, y + 166, C_HI, "WEATHER DATA");
    fe_text(a, tx, y + 182, C_TEXT, "Movement: %+d   Attrition: %d%%", s->g16_19[0], s->g16_19[1]);
    fe_text(a, tx, y + 198, C_HI, "PLAYER DATA   TOTAL THIS MONTH");
    fe_text(a, tx, y + 214, C_TEXT, "Wealth %.0f  Income %.0f GP", s->gold, s->income_total);
    fe_text(a, x + 16, y + 214, C_TEXT, "Score %d (500)  Maint %.0f GP", s->g7a50, s->expenses);
}

static int city_choose(app *a, int c, int sel)
{
    static const char *const opt[] = { "Develop", "Conscript", "Tax", "Done" };
    while (!a->quit) {
        draw_city(a, c);
        int x = 40, y = 34 + 262 - 30;
        for (int i = 0; i < 4; i++) {
            int px = x + 20 + i * 130;
            if (i == sel) gfx_fill(&a->g, px - 6, y + 4, 110, 18, C_SEL);
            gfx_text(&a->g, px, y + 5, opt[i], i == sel ? C_HI : C_TEXT);
        }
        fe_present(a);
        int k = fe_wait(a);
        if (k == FE_LEFT || k == FE_UP) sel = (sel + 3) % 4;
        else if (k == FE_RIGHT || k == FE_DOWN) sel = (sel + 1) % 4;
        else if (k == FE_OK) return sel;
        else if (k == FE_BACK) return 3;
    }
    return 3;
}

static void conscript_info(app *a, int v, char *out, size_t len)
{
    double cost = 0;
    int r = soa_conscript_price(a->s, g_city, v, &cost);
    if (r < 0 && r != SOA_CERR_FUNDS) snprintf(out, len, "%s", soa_city_error_text(r));
    else snprintf(out, len, "Costs %.0f GP%s", cost, r == SOA_CERR_FUNDS ? "  (too much)" : "");
}

static void tax_info(app *a, int v, char *out, size_t len)
{
    (void)a;
    snprintf(out, len, "%s", v < 25 ? "Low taxes lift loyalty." : v > 40 ? "High taxes hurt morale." : "");
}

static void dev_info(app *a, int v, char *out, size_t len) { (void)a; (void)v; (void)out; (void)len; }

static void city_screen(app *a, int c)
{
    soa_state *s = a->s;
    g_city = c;
    if (s->v10[ROW_STATUS][c] >= 100) {
        int st = s->v10[ROW_STATUS][c];
        if (st < 300)
            fe_message(a, st < 200 ? "VASSAL STATUS" : "ALLY STATUS", "%s\nPopulation: %.0f\n%s %.0f GP", s->city_name[c],
                    s->population[c], st < 200 ? "Tribute:" : "Income:", s->income[c]);
        else fe_message(a, "CITY", "%s is not yours.", s->city_name[c]);
        return;
    }
    int sel = 0;
    while (!a->quit) {
        sel = city_choose(a, c, sel);
        if (sel == 3) return;
        if (sel == 0) {
            char lab[SOA_SECTORS][48];
            const char *opt[SOA_SECTORS];
            for (int sec = 0; sec < SOA_SECTORS; sec++) {
                int cost = soa_city_dev_cost(s, c, sec);
                if (s->t[5][sec][c] > 0) snprintf(lab[sec], sizeof lab[sec], "%-9s under way", soa_sector_name(sec));
                else if (cost > 0) snprintf(lab[sec], sizeof lab[sec], "%-9s %5d GP", soa_sector_name(sec), cost);
                else snprintf(lab[sec], sizeof lab[sec], "%-9s    --", soa_sector_name(sec));
                opt[sec] = lab[sec];
            }
            int sec = fe_choose_simple(a, "DEVELOP", opt, SOA_SECTORS, 0);
            if (sec < 0) continue;
            int cost = soa_city_dev_cost(s, c, sec);
            if (cost <= 0) { fe_message(a, "DEVELOP", "You cannot develop %s.", soa_sector_name(sec)); continue; }
            if (cost > s->gold) { fe_message(a, "DEVELOP", "You only have %.0f for development.", s->gold); continue; }
            if (s->t[5][sec][c] > 0) continue;
            char q[96];
            snprintf(q, sizeof q, "Spending %d to develop %s?", cost, soa_sector_name(sec));
            if (fe_confirm(a, "DEVELOP", q)) soa_develop_sector(s, c, sec);
        } else if (sel == 1) {
            soa_conscript_quote qt;
            soa_conscript_info(s, c, &qt);
            if (qt.max < 1) { fe_message(a, "CONSCRIPT", "No one to conscript."); continue; }
            char lab[96];
            snprintf(lab, sizeof lab, "Number %d (one batch), %d GP each", qt.batch, qt.each);
            int n = fe_ask_number(a, "CONSCRIPT", lab, 1, qt.max, 1, qt.batch > 1 ? qt.batch : 10, qt.batch, conscript_info);
            if (n < 1) continue;
            double cost = 0;
            int r = soa_conscript_price(s, c, n, &cost);
            if (r < 0) { fe_message(a, "CONSCRIPT", "%s", r == SOA_CERR_FUNDS ? "You cannot afford that many." : soa_city_error_text(r)); continue; }
            char q[96];
            snprintf(q, sizeof q, "Conscript %d for %.0f GP?", n, cost);
            if (fe_confirm(a, "CONSCRIPT", q)) soa_conscript(s, c, n);
        } else if (sel == 2) {
            int v = fe_ask_number(a, "TAX", "Tax rate, 0 to 80 percent", 0, 80, 1, 5, s->v10[ROW_TAX][c], tax_info);
            if (v >= 0) soa_set_tax(s, c, v);
        }
    }
    (void)dev_info;
}


static void walk(app *a)
{
    soa_state *s = a->s;
    int stopped = 0;
    for (int i = 1; i < a->pathn && !a->quit; i++) {
        int ai = leader_army(a);
        if (ai < 0) break;
        int x = s->f.army[ai].x, y = s->f.army[ai].y;
        int nx = a->path[i] % SOA_MAP_W, ny = a->path[i] / SOA_MAP_W;
        int dir = dir_between(x, y, nx, ny);
        if (!dir) break;
        int r = soa_world_move(s, a->d, &a->io, ai, dir, &stopped);
        if (r < 0) { fe_set_status(a, "%s", soa_world_error_text(r)); fe_errbeep(a); return; }
        ai = leader_army(a);
        if (ai >= 0) cursor_to(a, s->f.army[ai].x, s->f.army[ai].y);
        draw_world(a);
        fe_present(a);
        if (a->nmsg) fe_show_queue(a, "");
        if (stopped || ai < 0) break;
        if (s->f.army[ai].x != nx || s->f.army[ai].y != ny) break;   /* a script moved us */
    }
    if (leader_army(a) < 0) fe_set_status(a, "The army is lost.");
    fe_chirp(a);                                       /* MoveDone [27BD] */
}

static void move_mode(app *a, int ai)
{
    a->moving = 1;
    a->mover_leader = a->s->f.army[ai].unit[0];
    a->pathn = 0;
    while (!a->quit && a->moving) {
        int cur = leader_army(a);
        if (cur < 0) break;
        int sx = a->s->f.army[cur].x, sy = a->s->f.army[cur].y;
        if (!(a->cx == sx && a->cy == sy)) find_path(a, sx, sy, a->cx, a->cy);
        else a->pathn = 0;
        draw_world(a);
        fe_present(a);
        int k = fe_wait(a);
        a->status[0] = 0;
        if (k == FE_UP && a->cy > 0) cursor_to(a, a->cx, a->cy - 1);
        else if (k == FE_DOWN && a->cy < SOA_MAP_H - 1) cursor_to(a, a->cx, a->cy + 1);
        else if (k == FE_LEFT && a->cx > 0) cursor_to(a, a->cx - 1, a->cy);
        else if (k == FE_RIGHT && a->cx < SOA_MAP_W - 1) cursor_to(a, a->cx + 1, a->cy);
        else if (k == FE_BACK) break;
        else if (k == FE_OK) {
            if (a->pathn > 1) { a->moving = 0; walk(a); }
            else if (!(a->cx == sx && a->cy == sy)) { fe_set_status(a, "No way there."); fe_errbeep(a); }
            break;
        }
    }
    a->moving = 0;
    a->pathn = 0;
}

static void end_month(app *a)
{
    a->nmsg = 0;
    soa_end_month(a->s, a->d, &a->io);
    char t[40];
    snprintf(t, sizeof t, "%s %d", soa_month_name(a->s->month), a->s->year + SOA_YEAR_BASE);
    if (a->nmsg == 0) fe_queue_line(a, "A quiet month.");
    fe_show_queue(a, t);
    if (save_game(a)) fe_set_status(a, "Could not save the game.");
    else fe_set_status(a, "Saved.");
    if (a->s->game_over || a->s->f.types[1][TY_MEN] <= 0) fe_message(a, "THE END", "The reign of %s is over.", a->s->player_name);
}

static void hex_orders(app *a)
{
    soa_state *s = a->s;
    soa_hex_info h;
    soa_world_hex(s, a->cx, a->cy, &h);
    const char *opt[8];
    int act[8], n = 0;
    enum { A_MOVE, A_CAMP, A_ARMY, A_CITY, A_END, A_CANCEL };
    if (h.army >= 0) { opt[n] = "Move"; act[n++] = A_MOVE; opt[n] = "Camp"; act[n++] = A_CAMP; opt[n] = "Army"; act[n++] = A_ARMY; }
    if (h.city >= 0 && h.explored) { opt[n] = "City"; act[n++] = A_CITY; }
    opt[n] = "End Month"; act[n++] = A_END;
    opt[n] = "Cancel"; act[n++] = A_CANCEL;
    int k = fe_choose_simple(a, soa_hex_kind_name(h.kind), opt, n, 0);
    if (k < 0) return;
    switch (act[k]) {
    case A_MOVE:
        if (soa_world_moves_left(s, h.army) <= 0) { fe_set_status(a, "No Movement Remaining."); fe_chirp(a); }
        else move_mode(a, h.army);
        break;
    case A_CAMP:
        if (fe_confirm(a, "CAMP", "Camp here? No more moves this month; next month half moves and half losses.")) {
            int r = soa_world_camp(s, h.army);
            if (r < 0) { fe_set_status(a, "Not Enough Movement Remaining."); fe_chirp(a); }
            else fe_set_status(a, "The army makes camp.");
        }
        break;
    case A_ARMY: fe_army_screen(a, h.army); break;
    case A_CITY: city_screen(a, h.city); break;
    case A_END: { fe_errbeep(a); if (fe_confirm(a, "END MONTH", "End the month?")) end_month(a); } break;
    default: break;
    }
}

/* InformationMenu (ARAGON 11B0h): "Cities" or "Deeds" */
static void city_summary(app *a)                    /* 1300h */
{
    soa_state *s = a->s;
    a->nmsg = 0;
    fe_queue_line(a, "City     Popul Incom Tax Store Trade Rec");
    for (int c = 0; c < SOA_CITIES; c++) {
        int st = s->v10[ROW_STATUS][c];
        if (st >= 300) continue;                       /* cities you know about */
        char nm[9];
        snprintf(nm, sizeof nm, "%-8.8s", s->city_name[c]);
        if (st >= 200) fe_queue_f(a, "%s   Ally", nm);
        else if (st >= 100) fe_queue_f(a, "%s Vassal%5.0f", nm, s->income[c]);
        else fe_queue_f(a, "%s%6.0f%6.0f%4d%6d%6d%4d", nm, s->population[c], s->income[c],
                        s->v10[4][c], s->v10[5][c], s->v10[6][c], s->v10[7][c]);
    }
    fe_show_queue(a, "C I T Y   S U M M A R Y");
}

static void chronicle(app *a)                       /* 1217h: one line per | */
{
    const char *p = a->s->chronicle;
    a->nmsg = 0;
    if (!*p) { fe_message(a, "Chronicle of Deeds", "Nothing has been written yet."); return; }
    while (*p) {
        const char *bar = strchr(p, '|');
        size_t n = bar ? (size_t)(bar - p) : strlen(p);
        fe_queue_f(a, "%.*s", (int)n, p);
        p += n;
        if (*p) p++;
    }
    fe_show_queue(a, "Chronicle of Deeds");
}

static void information_menu(app *a)
{
    static const char *const opt[] = { "Cities", "Deeds" };
    int k = fe_choose_simple(a, "Select an Information Option.", opt, 2, 0);
    if (k == 0) city_summary(a);
    else if (k == 1) chronicle(a);
}

static int game_menu(app *a)
{
    soa_state *s = a->s;
    enum { G_END, G_ARMIES, G_CITIES, G_SAVE, G_QUIT, G_INFO, G_MAP, G_SOUND, G_BACK, G_CLASSIC, G_MODERN };
    const char *opt[11];
    int act[11], no = 0;
    opt[no] = "End Month"; act[no++] = G_END;
    opt[no] = "Your Armies"; act[no++] = G_ARMIES;
    opt[no] = "Cities"; act[no++] = G_CITIES;
    opt[no] = "Information"; act[no++] = G_INFO;
    if (a->pics) {
        int now = !a->classic ? G_MAP : a->modern && a->mpack ? G_MODERN : G_CLASSIC;
        if (now != G_CLASSIC) { opt[no] = "Classic Map"; act[no++] = G_CLASSIC; }
        if (now != G_MODERN && a->mpack) { opt[no] = "Modern Map"; act[no++] = G_MODERN; }
        if (now != G_MAP) { opt[no] = "Overview Map"; act[no++] = G_MAP; }
    }
    if (a->p->audio) { opt[no] = a->sound ? "Sound Off" : "Sound On"; act[no++] = G_SOUND; }
    opt[no] = "Save Game"; act[no++] = G_SAVE;
    opt[no] = "Quit to Title"; act[no++] = G_QUIT;
    opt[no] = "Back"; act[no++] = G_BACK;
    int sel = fe_choose_simple(a, "GAME", opt, no, 0);
    int k = sel < 0 ? G_BACK : act[sel];
    if (k == G_INFO) { information_menu(a); return 0; }
    if (k == G_MAP || k == G_CLASSIC || k == G_MODERN) {
        a->classic = k != G_MAP;
        a->modern = k == G_MODERN;
        a->win.init = 0;
        keep_cursor_visible(a);
        return 0;
    }
    if (k == G_SOUND) { a->sound = !a->sound; fe_chirp(a); return 0; }
    if (k == 0) { { fe_errbeep(a); if (fe_confirm(a, "END MONTH", "End the month?")) end_month(a); } }
    else if (k == 1) {
        char lab[SOA_MAX_ARMIES][48];
        const char *o[SOA_MAX_ARMIES];
        int n = 0;
        for (int i = 0; i < s->f.army_count && n < SOA_MAX_ARMIES; i++, n++) {
            const soa_army *ar = &s->f.army[i];
            snprintf(lab[n], sizeof lab[n], "%-16.16s at %d,%d  moves %d", s->f.name[ar->unit[0]], ar->x, ar->y, soa_world_moves_left(s, i));
            o[n] = lab[n];
        }
        int i = fe_choose_simple(a, "ARMIES", o, n, 0);
        if (i >= 0) { cursor_to(a, s->f.army[i].x, s->f.army[i].y); fe_army_screen(a, i); }
    } else if (k == 2) {
        char lab[SOA_CITIES][48];
        const char *o[SOA_CITIES];
        int idx[SOA_CITIES], n = 0;
        for (int c = 0; c < SOA_CITIES; c++) {
            int st = s->v10[ROW_STATUS][c], loc = s->v10[ROW_10][c];
            if (loc <= 0) continue;
            const char *what = st < 100 ? "yours" : st < 200 ? "vassal" : st < 300 ? "ally" : "";
            if (!*what) continue;
            snprintf(lab[n], sizeof lab[n], "%-10s %-7s pop %6.0f", s->city_name[c], what, s->population[c]);
            o[n] = lab[n]; idx[n++] = c;
        }
        int i = fe_choose_simple(a, "CITIES", o, n, 0);
        if (i >= 0) {
            int c = idx[i];
            cursor_to(a, s->v10[ROW_10][c] / 100, s->v10[ROW_10][c] % 100);
            city_screen(a, c);
        }
    } else if (k == 3) fe_set_status(a, save_game(a) ? "Could not save the game." : "Saved.");
    else if (k == 4) { if (fe_confirm(a, "QUIT", "Leave this game? (The last save stays.)")) return 1; }
    return 0;
}

static void play(app *a)
{
    a->in_game = 1;
    int ai = soa_ruler_army(a->s);
    if (ai >= 0) cursor_to(a, a->s->f.army[ai].x, a->s->f.army[ai].y);
    else cursor_to(a, a->s->party[2], a->s->party[3]);
    while (!a->quit) {
        draw_world(a);
        fe_present(a);
        int k = fe_wait(a);
        a->status[0] = 0;
        if (k == FE_UP && a->cy > 0) cursor_to(a, a->cx, a->cy - 1);
        else if (k == FE_DOWN && a->cy < SOA_MAP_H - 1) cursor_to(a, a->cx, a->cy + 1);
        else if (k == FE_LEFT && a->cx > 0) cursor_to(a, a->cx - 1, a->cy);
        else if (k == FE_RIGHT && a->cx < SOA_MAP_W - 1) cursor_to(a, a->cx + 1, a->cy);
        else if (k == FE_OK) hex_orders(a);
        else if (k == FE_MENU || k == FE_BACK) { if (game_menu(a)) break; }
    }
    a->in_game = 0;
}

/* ---- title and new game ---- */
static void draw_title_bg(app *a)
{
    gfx *g = &a->g;
    gfx_noclip(g);
    for (int y = 0; y < FE_H; y++) {
        uint32_t c = (uint32_t)(0x10 + y / 12) << 16 | (uint32_t)(0x10 + y / 16) << 8 | (uint32_t)(0x28 + y / 10);
        gfx_fill(g, 0, y, FE_W, 1, c);
    }
    int lay[16][3], n = a->pics ? soa_title_layout(a->d, lay, 16) : 0;
    if (n > 0) {   /* the original title, from LOGO.BIN, at twice the size */
        for (int i = 0; i < n; i++) fe_draw_pic(a, SOA_PIC_LOGO, lay[i][0], 0, lay[i][1] * 2, lay[i][2] * 2 + 2, 2);
        if (a->p->notice && *a->p->notice) gfx_text(g, 8, FE_H - 18, a->p->notice, 0xe0a040);
        return;
    }
    /* a sword */
    gfx_fill(g, 318, 60, 4, 70, 0xd0d8e0);
    gfx_fill(g, 304, 128, 32, 4, C_HI);
    gfx_fill(g, 318, 132, 4, 14, 0x805030);
    gfx_fill(g, 316, 146, 8, 4, C_HI);
    const char *t = "SWORD OF ARAGON";
    gfx_text_big(g, (FE_W - (int)strlen(t) * 24) / 2 + 2, 14 + 2, t, 0x000000, 3);
    gfx_text_big(g, (FE_W - (int)strlen(t) * 24) / 2, 14, t, C_HI, 3);
    if (a->p->notice && *a->p->notice) gfx_text(g, 8, FE_H - 18, a->p->notice, 0xe0a040);
}

static int new_game(app *a)
{
    char name[17] = "";
    if (!fe_enter_text(a, "YOUR NAME", name, sizeof name)) return 0;
    static const char *const cls[] = { "Warrior", "Knight", "Ranger", "Priest", "Mage" };
    int c = fe_choose_simple(a, "YOUR CLASS", cls, 5, 0);
    if (c < 0) return 0;
    static const char *const dif[] = { "Easy", "Average", "Expert" };
    int e = fe_choose_simple(a, "ECONOMIC DIFFICULTY", dif, 3, 1);
    if (e < 0) return 0;
    int o = fe_choose_simple(a, "OPPONENT DIFFICULTY", dif, 3, 1);
    if (o < 0) return 0;
    static const char *const yn[] = { "Yes", "No, I'll raise my own" };
    int st = fe_choose_simple(a, "THE STANDARD UNITS?", yn, 2, 0);
    if (st < 0) return 0;
    soa_setup setup = { name, e + 1, o + 1, c + 6, st == 0, a->p->seed };
    char err[256];
    if (soa_new_game(a->s, a->d, &setup, err, sizeof err)) { fe_message(a, "ERROR", "%s", err); return 0; }
    fe_message(a, "ARAGON", "%s %d. %s rules from %s, with %.0f gold in the treasury.\n\n"
            "Move with the arrows, OK for orders on a hex, MENU for the game menu.",
            soa_month_name(a->s->month), a->s->year + SOA_YEAR_BASE, a->s->player_name, a->s->city_name[0], a->s->gold);
    return 1;
}

int fe_run(const fe_platform *p)
{
    app *a = &g_app;
    memset(a, 0, sizeof *a);
    a->p = p;
    a->s = &g_state;
    a->g.px = a->fb; a->g.w = FE_W; a->g.h = FE_H;
    gfx_noclip(&a->g);
    a->io.user = a;
    a->io.text = on_text; a->io.chronicle = on_chronicle; a->io.menu = on_menu;
    a->io.picture = on_picture; a->io.debug = on_debug; a->io.report = on_report;
    a->io.battle = on_battle; a->io.icon = on_icon;

    char err[256];
    a->pics = soa_pics_load(p->game_dir);       /* optional: shapes are drawn without them */
    a->sound = 1;
    a->classic = a->pics != NULL;               /* the original's map first; the overview from the menu */
    a->mpack = a->pics ? fe_modern_load(p->game_dir) : NULL;
    a->pic_file = SOA_PIC_FEATURE;
    a->d = soa_data_load(p->game_dir, err, sizeof err);
    if (!a->d) {
        fe_message(a, "CAN'T START", "The game files weren't found in %s.\n%s\n\n"
                "Copy the folder holding SWORD.EXE from your own copy of the game.", p->game_dir, err);
        return 1;
    }
    fe_play(a, soa_title_tune(a->d, 0));        /* SWORD 57FEh: the fanfare under the title */
    fe_play(a, soa_title_tune(a->d, 1));
    rest(a, 4 * 0.85);                          /* FOR i = 1 TO 4: DELAY, while the credits show */
    fe_play(a, soa_title_tune(a->d, 2));        /* SWORD 5981h: the answering phrase */
    rest(a, 4 * 0.85);
    fe_chirp(a);                                /* TitleDone [0CFE] */
    while (!a->quit) {
        const char *opt[3];
        int act[3], n = 0;
        if (save_exists(a)) { opt[n] = "Continue"; act[n++] = 0; }
        opt[n] = "New Game"; act[n++] = 1;
        opt[n] = "Quit"; act[n++] = 2;
        int k = fe_choose_simple(a, "", opt, n, 0);
        if (k < 0) continue;
        if (act[k] == 2) break;
        if (act[k] == 0) {
            if (load_game(a, err, sizeof err)) { fe_message(a, "ERROR", "Couldn't load the save: %s", err); continue; }
            play(a);
        } else if (new_game(a)) {
            save_game(a);
            play(a);
        }
    }
    soa_data_free(a->d);
    soa_pics_free(a->pics);
    fe_modern_free(a->mpack);
    return 0;
}

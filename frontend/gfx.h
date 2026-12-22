/* Software drawing into the front end's frame */
#ifndef SOA_GFX_H
#define SOA_GFX_H
#include <stdint.h>

#define GFX_CW 8      /* font cell */
#define GFX_CH 16

typedef struct gfx {
    uint32_t *px;
    int w, h;
    int cx0, cy0, cx1, cy1;   /* clip rectangle */
} gfx;

void gfx_fill(gfx *g, int x, int y, int w, int h, uint32_t c);
void gfx_pset(gfx *g, int x, int y, uint32_t c);
void gfx_box(gfx *g, int x, int y, int w, int h, uint32_t c);
void gfx_line(gfx *g, int x0, int y0, int x1, int y1, uint32_t c);
void gfx_thick_line(gfx *g, int x0, int y0, int x1, int y1, uint32_t c);
void gfx_text(gfx *g, int x, int y, const char *s, uint32_t c);   /* the UI font on the old 8 px grid */
void gfx_text_mono(gfx *g, int x, int y, const char *s, uint32_t c);
/* the UI fonts (frontend/font_ui.h): GFX_MENU (menus, titles), GFX_BAR (top and
   bottom bars). Proportional, 16 px tall, smooth edges blended over what is there */
enum { GFX_MENU, GFX_BAR };
void gfx_text_ui(gfx *g, int x, int y, const char *s, uint32_t c, int font);
int  gfx_text_ui_width(const char *s, int font);
void gfx_clip(gfx *g, int x, int y, int w, int h);
void gfx_noclip(gfx *g);
#endif

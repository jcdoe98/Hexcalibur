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
void gfx_text(gfx *g, int x, int y, const char *s, uint32_t c);
void gfx_clip(gfx *g, int x, int y, int w, int h);
void gfx_noclip(gfx *g);
#endif

/* Software drawing into the front end's frame */
#ifndef SOA_GFX_H
#define SOA_GFX_H
#include <stdint.h>

#define GFX_CW 8      /* font cell */
#define GFX_CH 16
#define HEX_W 20      /* world map hex: width, height, column step */
#define HEX_H 16
#define HEX_DX 15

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
void gfx_text_shadow(gfx *g, int x, int y, const char *s, uint32_t c);
void gfx_hex(gfx *g, int x, int y, uint32_t c);
void gfx_hex_outline(gfx *g, int x, int y, uint32_t c);
void gfx_text_big(gfx *g, int x, int y, const char *s, uint32_t c, int k);
void gfx_clip(gfx *g, int x, int y, int w, int h);
void gfx_noclip(gfx *g);
#endif

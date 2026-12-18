/*
 * The picture files (CITY, FEATURE, LOGO, MAGIC and UNIT .BIN): loading and drawing.
 * The format and the drawing rule are in docs/IMAGES.md, read from the WINDOW library's
 * ICON routine (0666:0F6Dh). Pictures are drawn in the EGA colours.
 */
#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t ega[16] = {
    0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
    0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
};

static const char *const file_names[SOA_PIC_FILES] = { "CITY", "FEATURE", "LOGO", "MAGIC", "UNIT" };

struct soa_pics {
    unsigned char *d[SOA_PIC_FILES];
    size_t n[SOA_PIC_FILES];
};

static unsigned char *load_bsave(const char *dir, const char *name, size_t *len)
{
    char path[1024];
    const char *ext[2] = { ".BIN", ".bin" };
    FILE *f = NULL;
    for (int i = 0; i < 2 && !f; i++) {
        snprintf(path, sizeof path, "%s/%s%s", dir, name, ext[i]);
        f = fopen(path, "rb");
    }
    if (!f) return NULL;
    unsigned char h[7];
    unsigned char *d = NULL;
    if (fread(h, 1, 7, f) == 7 && h[0] == 0xFD) {
        size_t n = (size_t)(h[5] | h[6] << 8);
        d = malloc(n ? n : 1);
        if (d && fread(d, 1, n, f) != n) { free(d); d = NULL; }
        else *len = n;
    }
    fclose(f);
    return d;
}

soa_pics *soa_pics_load(const char *game_dir)
{
    soa_pics *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    int any = 0;
    for (int i = 0; i < SOA_PIC_FILES; i++)
        if ((p->d[i] = load_bsave(game_dir, file_names[i], &p->n[i])) != NULL) any = 1;
    if (!any) { free(p); return NULL; }
    return p;
}

void soa_pics_free(soa_pics *p)
{
    if (!p) return;
    for (int i = 0; i < SOA_PIC_FILES; i++) free(p->d[i]);
    free(p);
}

int soa_pics_file(const char *name)
{
    for (int i = 0; i < SOA_PIC_FILES; i++) {
        const char *a = name, *b = file_names[i];
        while (*a && *b && (*a & ~0x20) == *b) a++, b++;
        if (!*b && (!*a || *a == '.')) return i;
    }
    return -1;
}

static int word(const soa_pics *p, int f, size_t off)
{
    if (!p->d[f] || off + 2 > p->n[f]) return 0;
    return p->d[f][off] | p->d[f][off + 1] << 8;
}

static int sword(const soa_pics *p, int f, size_t off) { int w = word(p, f, off); return w >= 0x8000 ? w - 0x10000 : w; }

/* one sprite at data offset off, colours a and b (EGA nibbles), top-left at x,y */
static void blit(const soa_pics *p, int f, int off, int ca, int cb, soa_canvas *c, int x, int y, int *bx)
{
    if (!p->d[f] || off <= 0 || (size_t)off + 8 > p->n[f]) return;
    int dx = sword(p, f, (size_t)off), dy = sword(p, f, (size_t)off + 2);
    int wb = word(p, f, (size_t)off + 4), h = word(p, f, (size_t)off + 6);
    if ((size_t)off + 8 + (size_t)(wb * h * 2) > p->n[f]) return;
    const unsigned char *px = p->d[f] + off + 8;
    if (bx) {   /* only measure: x0, y0, x1, y1 */
        if (x + dx < bx[0]) bx[0] = x + dx;
        if (y + dy < bx[1]) bx[1] = y + dy;
        if (x + dx + wb * 8 > bx[2]) bx[2] = x + dx + wb * 8;
        if (y + dy + h > bx[3]) bx[3] = y + dy + h;
        return;
    }
    for (int r = 0; r < h; r++)
        for (int col = 0; col < wb; col++) {
            int a = px[(r * wb + col) * 2], b = px[(r * wb + col) * 2 + 1];
            for (int k = 0; k < 8; k++) {
                int ba = a >> (7 - k) & 1, bb = b >> (7 - k) & 1;
                if (!ba && !bb) continue;   /* transparent */
                int v = (bb ? cb & 15 : 0) ^ (ba ? ca & 15 : 0);
                int X = x + dx + col * 8 + k, Y = y + dy + r;
                if (X >= 0 && Y >= 0 && X < c->w && Y < c->h) c->px[Y * c->w + X] = ega[v] | 0xff000000u;
            }
        }
}

int soa_pics_count(const soa_pics *p, int f)
{
    if (!p || f < 0 || f >= SOA_PIC_FILES || !p->d[f]) return 0;
    return word(p, f, 0);
}

/* CITY, FEATURE, LOGO, MAGIC: picture n (1-based), its own EGA colours unless ca/cb >= 0 */
static void simple(const soa_pics *p, int f, int n, int ca, int cb, soa_canvas *c, int x, int y, int *bx)
{
    if (n < 1 || n > soa_pics_count(p, f)) return;
    size_t e = (size_t)n * 8;
    int off = word(p, f, e);
    if (ca < 0) ca = p->d[f][e + 6];
    if (cb < 0) cb = p->d[f][e + 7];
    blit(p, f, off, ca, cb, c, x, y, bx);
}

/* UNIT: the ICON word (TYPES field 19): picture = high byte, shield = bits 4-6,
   weapon = bits 0-3; scheme 0-3 picks the colours (EGA section, table + 40h). */
static void unit(const soa_pics *p, int w, int scheme, soa_canvas *c, int x, int y, int *bx)
{
    const int f = SOA_PIC_UNIT;
    int n = w >> 8 & 255, shield = w >> 4 & 7, weapon = w & 15;
    if (n < 1 || n > soa_pics_count(p, f)) return;
    size_t ctab = (size_t)word(p, f, 2) + 0x40 + (size_t)(scheme & 3) * 8;
    int col[4][2];
    for (int i = 0; i < 4; i++) {
        col[i][0] = (size_t)ctab + 2 * i + 1 < p->n[f] ? p->d[f][ctab + 2 * i] : 15;
        col[i][1] = (size_t)ctab + 2 * i + 1 < p->n[f] ? p->d[f][ctab + 2 * i + 1] : 15;
    }
    size_t e = (size_t)n * 8;
    blit(p, f, word(p, f, e), col[0][0], col[0][1], c, x, y, bx);
    blit(p, f, word(p, f, e + 2), col[1][0], col[1][1], c, x, y, bx);
    if (shield >= 1 && shield <= 3) blit(p, f, word(p, f, (size_t)word(p, f, e + 4) + 2 * (size_t)(shield - 1)), col[2][0], col[2][1], c, x, y, bx);
    if (weapon >= 1 && weapon <= 9) blit(p, f, word(p, f, (size_t)word(p, f, e + 6) + 2 * (size_t)(weapon - 1)), col[3][0], col[3][1], c, x, y, bx);
}

void soa_pics_draw(const soa_pics *p, int f, int n, int scheme, soa_canvas *c, int x, int y)
{
    if (!p || !c || f < 0 || f >= SOA_PIC_FILES) return;
    if (f == SOA_PIC_UNIT) unit(p, n, scheme, c, x, y, NULL);
    else simple(p, f, n, -1, -1, c, x, y, NULL);
}

void soa_pics_draw_colours(const soa_pics *p, int f, int n, int ca, int cb, soa_canvas *c, int x, int y)
{
    if (!p || !c || f < 0 || f >= SOA_PIC_FILES || f == SOA_PIC_UNIT) return;
    simple(p, f, n, ca, cb, c, x, y, NULL);
}

int soa_pics_bounds(const soa_pics *p, int f, int n, int scheme, int *x0, int *y0, int *x1, int *y1)
{
    int bx[4] = { 1 << 20, 1 << 20, -(1 << 20), -(1 << 20) };
    if (!p || f < 0 || f >= SOA_PIC_FILES) return 0;
    if (f == SOA_PIC_UNIT) unit(p, n, scheme, NULL, 0, 0, bx);
    else simple(p, f, n, -1, -1, NULL, 0, 0, bx);
    if (bx[2] < bx[0]) return 0;
    *x0 = bx[0]; *y0 = bx[1]; *x1 = bx[2]; *y1 = bx[3];
    return 1;
}

/* SWORD's title picture (559Ch): DATA line 23368 holds draw mode, LOGO picture, x, y
   for each piece, until a negative mode. */
int soa_title_layout(const soa_data *d, int out[][3], int max)
{
    qb_reader r;
    int n = 0;
    if (!d) return 0;
    qb_restore(&r, d->sword_data, d->sword_count, 23368);
    while (n < max) {
        int mode = qb_read_int(&r);
        if (mode < 0) break;
        out[n][0] = qb_read_int(&r);
        out[n][1] = qb_read_int(&r);
        out[n][2] = qb_read_int(&r);
        n++;
    }
    return n;
}

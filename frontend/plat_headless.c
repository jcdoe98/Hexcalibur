/*
 * Headless platform for testing the front end without a window.
 *
 *   soa_headless GAME_DIR SAVE_DIR "KEYS" [SHOT_PREFIX [SEED]]
 *
 * KEYS is a list of actions separated by spaces: U D L R O (OK) B (Back) M (Menu),
 * each optionally followed by a repeat count (R5), and "S" to write a screenshot of the
 * current frame as SHOT_PREFIX_NNN.ppm. When the keys run out the program quits.
 */
#include "fe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct hl {
    const char *keys;
    const char *shot;
    int shots, pending, repeat;
    const uint32_t *last;
} hl;

static void write_ppm(hl *h)
{
    if (!h->last || !h->shot) return;
    char name[512];
    snprintf(name, sizeof name, "%s_%03d.ppm", h->shot, h->shots++);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", FE_W, FE_H);
    for (int i = 0; i < FE_W * FE_H; i++) {
        unsigned char rgb[3] = { (unsigned char)(h->last[i] >> 16), (unsigned char)(h->last[i] >> 8), (unsigned char)h->last[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static int hl_wait(void *ctx)
{
    hl *h = ctx;
    for (;;) {
        if (h->repeat > 0) { h->repeat--; return h->pending; }
        while (*h->keys == ' ') h->keys++;
        if (!*h->keys) return FE_QUIT;
        char c = *h->keys++;
        int n = 1;
        if (*h->keys >= '0' && *h->keys <= '9') n = (int)strtol(h->keys, (char **)&h->keys, 10);
        int k = FE_NONE;
        switch (c) {
        case 'U': k = FE_UP; break;
        case 'D': k = FE_DOWN; break;
        case 'L': k = FE_LEFT; break;
        case 'R': k = FE_RIGHT; break;
        case 'O': k = FE_OK; break;
        case 'B': k = FE_BACK; break;
        case 'M': k = FE_MENU; break;
        case 'S': write_ppm(h); continue;
        default: continue;
        }
        h->pending = k;
        h->repeat = n - 1;
        return k;
    }
}

static void hl_present(void *ctx, const uint32_t *px, int w, int hgt)
{
    (void)w; (void)hgt;
    ((hl *)ctx)->last = px;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: %s GAME_DIR SAVE_DIR KEYS [SHOT_PREFIX]\n", argv[0]);
        return 2;
    }
    hl h = { argv[3], argc > 4 ? argv[4] : NULL, 0, 0, 0, NULL };
    char save[512];
    size_t n = strlen(argv[2]);
    snprintf(save, sizeof save, "%s%s", argv[2], n && argv[2][n - 1] != '/' ? "/" : "");
    unsigned long seed = argc > 5 ? strtoul(argv[5], NULL, 10) : 12345;
    if (h.shot && !h.shot[0]) h.shot = NULL;
    fe_platform p = { &h, hl_wait, hl_present, NULL, argv[1], save, seed, NULL, NULL, NULL };
    return fe_run(&p);
}

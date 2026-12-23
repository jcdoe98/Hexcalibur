/*
 * Sword of Aragon front end: screens, menus and map drawing on top of the core (soa.h).
 *
 * Everything is drawn in software into a 640 x 360 XRGB8888 frame (it scales to 1080p by
 * exactly 3, sharp pixels); text goes to a 1920 x 1080 layer shown over it, scaled smoothly. A platform layer (plat_sdl2.c for desktop and tvOS, plat_headless.c for
 * tests) shows the frame and turns keys, controller buttons or the Siri Remote into the
 * seven actions below. The front end runs its own loop and calls the platform when it needs
 * the next action, so script menus raised in the middle of the core's work just open a
 * dialog and wait.
 */
#ifndef SOA_FE_H
#define SOA_FE_H

#include <stdint.h>

#define FE_W 640
#define FE_H 360

enum {
    FE_NONE = 0,
    FE_UP, FE_DOWN, FE_LEFT, FE_RIGHT,
    FE_OK,      /* Enter / Space, controller A, Siri Remote click */
    FE_BACK,    /* Esc / Backspace, controller B, Siri Remote Menu */
    FE_MENU,    /* Tab, controller Start or Y, Siri Remote Play/Pause */
    FE_QUIT     /* window closed or the app is leaving */
};

typedef struct fe_platform {
    void *ctx;
    /* block until the player does something; return one of FE_* */
    int  (*wait_input)(void *ctx);
    /* show a finished frame */
    void (*present)(void *ctx, const uint32_t *pixels, int w, int h);
    /* typed text, if the platform has a keyboard: return 1 and fill buf, or 0 to use the
       on-screen keyboard. May be NULL. */
    int  (*text_input)(void *ctx, const char *prompt, char *buf, int len);
    const char *game_dir;   /* the folder holding SWORD.EXE and the script files */
    const char *save_dir;   /* a writable folder, ending in a path separator (or "") */
    unsigned long seed;
    /* queue 16-bit mono samples to play after whatever is queued already. May be NULL. */
    void (*audio)(void *ctx, const int16_t *samples, int n, int rate);
    /* a line the platform wants shown on the title screen (e.g. a sound error), or NULL */
    const char *notice;
    /* as wait_input, but give up after ms milliseconds and return FE_NONE (for the modern
       map's moving water). May be NULL: then nothing animates. */
    int  (*wait_timeout)(void *ctx, int ms);
    /* show a finished frame with its text layer: text is tw x th (3x the frame), ARGB with straight
       alpha, drawn over the frame scaled to the screen smoothly (the frame keeps sharp pixels).
       May be NULL: then the text is drawn into the frame and present is used. */
    void (*present_text)(void *ctx, const uint32_t *pixels, int w, int h, const uint32_t *text, int tw, int th);
} fe_platform;

/* Run the game until the player quits. Returns 0, or 1 if the game files can't be loaded
   (the message is shown on screen first). */
int fe_run(const fe_platform *p);

#endif

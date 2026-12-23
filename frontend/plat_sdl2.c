/*
 * SDL2 platform for the front end: macOS, Windows, Linux, and tvOS (Apple TV).
 *
 *   soa [GAME_DIR]
 *
 * GAME_DIR defaults to a "game" folder next to the program (on tvOS: inside the app
 * bundle, or in the app's Documents folder). Saves go to SDL's per-user folder.
 *
 * Keys: arrows; Enter/Space = OK; Esc/Backspace = Back; Tab = Menu.
 * Controllers (and the Siri Remote): d-pad; A = OK; B = Back; Start/Y = Menu.
 */
#include "fe.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct sdlp {
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    SDL_Texture *text;                  /* the text layer, 3x, smooth scaling, blended over tex */
    int has_text;
    SDL_GameController *pads[8];
    SDL_AudioDeviceID audio;
} sdlp;

static void sdl_audio(void *ctx, const int16_t *samples, int n, int rate)
{
    sdlp *p = ctx;
    (void)rate;                          /* the device is opened at the core's rate, 22050 */
    if (p->audio && n > 0) SDL_QueueAudio(p->audio, samples, (Uint32)n * 2);
}

static void open_pad(sdlp *p, int index)
{
    if (!SDL_IsGameController(index)) return;
    for (int i = 0; i < 8; i++)
        if (!p->pads[i]) { p->pads[i] = SDL_GameControllerOpen(index); return; }
}

static void redraw(sdlp *p)
{
    SDL_RenderClear(p->ren);
    SDL_RenderCopy(p->ren, p->tex, NULL, NULL);
    if (p->has_text) SDL_RenderCopy(p->ren, p->text, NULL, NULL);
    SDL_RenderPresent(p->ren);
}

static int sdl_wait_ms(void *ctx, int ms)
{
    sdlp *p = ctx;
    SDL_Event e;
    for (;;) {
        if (ms >= 0) { if (!SDL_WaitEventTimeout(&e, ms)) return FE_NONE; }   /* timed out (or an error) */
        else if (!SDL_WaitEvent(&e)) break;
        switch (e.type) {
        case SDL_QUIT:
        case SDL_APP_TERMINATING:
            return FE_QUIT;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) redraw(p);
            break;
        case SDL_CONTROLLERDEVICEADDED:
            open_pad(p, e.cdevice.which);
            break;
        case SDL_KEYDOWN:
            switch (e.key.keysym.sym) {
            case SDLK_UP: case SDLK_KP_8: return FE_UP;
            case SDLK_DOWN: case SDLK_KP_2: return FE_DOWN;
            case SDLK_LEFT: case SDLK_KP_4: return FE_LEFT;
            case SDLK_RIGHT: case SDLK_KP_6: return FE_RIGHT;
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return FE_OK;
            case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK: return FE_BACK;
            case SDLK_TAB: case SDLK_m: return FE_MENU;
            default: break;
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: return FE_UP;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return FE_DOWN;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return FE_LEFT;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return FE_RIGHT;
            case SDL_CONTROLLER_BUTTON_A: return FE_OK;
            case SDL_CONTROLLER_BUTTON_B: return FE_BACK;
            case SDL_CONTROLLER_BUTTON_START: case SDL_CONTROLLER_BUTTON_Y: case SDL_CONTROLLER_BUTTON_X: return FE_MENU;
            default: break;
            }
            break;
        default:
            break;
        }
    }
    return FE_QUIT;
}

static int sdl_wait(void *ctx) { return sdl_wait_ms(ctx, -1); }
static int sdl_wait_timeout(void *ctx, int ms) { return sdl_wait_ms(ctx, ms); }

static void sdl_present(void *ctx, const uint32_t *px, int w, int h)
{
    sdlp *p = ctx;
    SDL_UpdateTexture(p->tex, NULL, px, w * (int)sizeof(uint32_t));
    (void)h;
    p->has_text = 0;
    redraw(p);
}

static void sdl_present_text(void *ctx, const uint32_t *px, int w, int h, const uint32_t *text, int tw, int th)
{
    sdlp *p = ctx;
    SDL_UpdateTexture(p->tex, NULL, px, w * (int)sizeof(uint32_t));
    SDL_UpdateTexture(p->text, NULL, text, tw * (int)sizeof(uint32_t));
    (void)h; (void)th;
    p->has_text = 1;
    redraw(p);
}

int main(int argc, char **argv)
{
    /* the Siri Remote: Menu acts as B instead of leaving the app; the remote is a controller */
    SDL_SetHint("SDL_APPLE_TV_CONTROLLER_UI_EVENTS", "0");
    SDL_SetHint("SDL_APPLE_TV_REMOTE_ALLOW_ROTATION", "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    sdlp p;
    memset(&p, 0, sizeof p);
#if defined(__TVOS__) || defined(__IPHONEOS__)
    Uint32 flags = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_ALLOW_HIGHDPI;
#else
    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
#endif
    p.win = SDL_CreateWindow("Sword of Aragon", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             FE_W * 2, FE_H * 2, flags);
    if (!p.win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
    p.ren = SDL_CreateRenderer(p.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!p.ren) p.ren = SDL_CreateRenderer(p.win, -1, 0);
    if (!p.ren) { fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(p.ren, FE_W, FE_H);
    SDL_RenderSetIntegerScale(p.ren, SDL_TRUE);
    p.tex = SDL_CreateTexture(p.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, FE_W, FE_H);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");    /* the text layer scales smoothly */
    p.text = SDL_CreateTexture(p.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, FE_W * 3, FE_H * 3);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (p.text) SDL_SetTextureBlendMode(p.text, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < SDL_NumJoysticks(); i++) open_pad(&p, i);
    SDL_AudioSpec want, have;           /* the PC speaker: square waves, mono */
    SDL_zero(want);
    want.freq = 22050; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
    p.audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (p.audio) SDL_PauseAudioDevice(p.audio, 0);

    char game[1024], save[1024] = "";
    char *base = SDL_GetBasePath();
    if (argc > 1) snprintf(game, sizeof game, "%s", argv[1]);
    else snprintf(game, sizeof game, "%sgame", base ? base : "");
    if (base) SDL_free(base);
    char *pref = SDL_GetPrefPath("SoAPort", "SwordOfAragon");
    if (pref) { snprintf(save, sizeof save, "%s", pref); SDL_free(pref); }

    fe_platform plat = { &p, sdl_wait, sdl_present, NULL, game, save, (unsigned long)time(NULL), sdl_audio, NULL, sdl_wait_timeout,
                           NULL };
    if (p.text) plat.present_text = sdl_present_text;
    int r = fe_run(&plat);

    for (int i = 0; i < 8; i++) if (p.pads[i]) SDL_GameControllerClose(p.pads[i]);
    if (p.audio) SDL_CloseAudioDevice(p.audio);
    SDL_DestroyTexture(p.tex);
    SDL_DestroyRenderer(p.ren);
    SDL_DestroyWindow(p.win);
    SDL_Quit();
    return r;
}

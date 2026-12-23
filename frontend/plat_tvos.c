/*
 * Apple TV platform for the front end, written in C on the Objective-C runtime, so it
 * builds without Xcode or SDL (tools/build_tvos_ipa.sh; docs/APPLE_TV.md).
 *
 * The game runs on its own thread and blocks in wait_input; UIKit runs the main thread.
 *   Siri Remote: swipe or click the edges = arrows, click = OK, Menu (<) = Back,
 *   Play/Pause = the game menu. Game controllers send the same presses (A, B, d-pad).
 *   A held direction repeats (after 0.3 s, then 10 a second) until it is released.
 *   The TV button still leaves the app.
 * Frames go to a CALayer, scaled to the screen with sharp pixels; the text layer (3x) goes to a
 * sublayer over it, scaled smoothly. Sound goes through an
 * AudioQueue. The game files are the "game" folder in the app; saves go to
 * Library/Caches (tvOS may clear it when space runs short).
 */
#include "fe.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------- the system interfaces used (declared here: no SDK headers) ---------------- */

typedef void *id;
typedef void *SEL;
typedef void *Class;
typedef void (*IMP)(void);
extern id    objc_getClass(const char *name);
extern SEL   sel_registerName(const char *name);
extern Class objc_allocateClassPair(Class super, const char *name, size_t extra);
extern void  objc_registerClassPair(Class cls);
extern bool  class_addMethod(Class cls, SEL name, IMP imp, const char *types);
extern void  objc_msgSend(void);
extern int   UIApplicationMain(int argc, char **argv, id principal, id delegate);
extern id    NSHomeDirectory(void);

typedef struct { double x, y, w, h; } CGRect;
typedef void *CGColorSpaceRef, *CGDataProviderRef, *CGImageRef;
extern CGColorSpaceRef   CGColorSpaceCreateDeviceRGB(void);
extern CGDataProviderRef CGDataProviderCreateWithData(void *info, const void *data, size_t size,
                                                      void (*release)(void *info, const void *data, size_t size));
extern CGImageRef CGImageCreate(size_t w, size_t h, size_t bpc, size_t bpp, size_t stride, CGColorSpaceRef cs,
                                uint32_t info, CGDataProviderRef p, const double *decode, bool interp, int intent);
extern void CGDataProviderRelease(CGDataProviderRef);
extern void CGImageRelease(CGImageRef);
extern id kCAFilterNearest, kCAGravityResizeAspect;

typedef struct { long sig; char opaque[56]; } pthread_mutex_t;
typedef struct { long sig; char opaque[40]; } pthread_cond_t;
typedef struct { long sig; char opaque[56]; } pthread_attr_t;
typedef void *pthread_t;
extern int pthread_mutex_init(pthread_mutex_t *, const void *);
extern int pthread_mutex_lock(pthread_mutex_t *);
extern int pthread_mutex_unlock(pthread_mutex_t *);
extern int pthread_cond_init(pthread_cond_t *, const void *);
extern int pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
typedef struct { long tv_sec, tv_nsec; } tv_timespec;   /* struct timespec (time_t is long here) */
extern int pthread_cond_timedwait_relative_np(pthread_cond_t *, pthread_mutex_t *, const tv_timespec *);
extern int pthread_cond_signal(pthread_cond_t *);
extern int pthread_attr_init(pthread_attr_t *);
extern int pthread_attr_setstacksize(pthread_attr_t *, size_t);
extern int pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

struct dispatch_queue_s;
extern struct dispatch_queue_s _dispatch_main_q;
extern void dispatch_async_f(struct dispatch_queue_s *q, void *ctx, void (*fn)(void *));

typedef struct {
    double   rate;
    uint32_t format, flags, bytes_per_packet, frames_per_packet, bytes_per_frame, channels, bits, reserved;
} AudioStreamBasicDescription;
typedef struct {
    uint32_t capacity;
    void    *const data;
    uint32_t size;
    void    *user;
    uint32_t desc_capacity;
    void    *descs;
    uint32_t desc_count;
} AudioQueueBuffer;
typedef void *AudioQueueRef;
extern int AudioQueueNewOutput(const AudioStreamBasicDescription *, void (*cb)(void *, AudioQueueRef, AudioQueueBuffer *),
                               void *user, void *runloop, void *mode, uint32_t flags, AudioQueueRef *out);
extern int AudioQueueAllocateBuffer(AudioQueueRef, uint32_t bytes, AudioQueueBuffer **out);
extern int AudioQueueEnqueueBuffer(AudioQueueRef, AudioQueueBuffer *, uint32_t n, const void *descs);
extern int AudioQueueStart(AudioQueueRef, const void *time);
extern id AVAudioSessionCategoryPlayback;              /* AVFoundation (AVFAudio) */

/* messages, each cast to its exact type (arm64 passes variadic arguments differently) */
static SEL S(const char *n) { return sel_registerName(n); }
static id C(const char *n) { return objc_getClass(n); }
static id M(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, S(s)); }
static id M1(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, S(s), a); }
static id M2(id o, const char *s, id a, id b) { return ((id (*)(id, SEL, id, id))objc_msgSend)(o, S(s), a, b); }
static id MI(id o, const char *s, long a) { return ((id (*)(id, SEL, long))objc_msgSend)(o, S(s), a); }
static long ML(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, S(s)); }
static void MB(id o, const char *s, bool a) { ((void (*)(id, SEL, bool))objc_msgSend)(o, S(s), a); }
static id MS(id o, const char *s, const char *str) { return ((id (*)(id, SEL, const char *))objc_msgSend)(o, S(s), str); }
static id MR(id o, const char *s, CGRect r) { return ((id (*)(id, SEL, CGRect))objc_msgSend)(o, S(s), r); }
static CGRect MRect(id o, const char *s) { return ((CGRect (*)(id, SEL))objc_msgSend)(o, S(s)); }
static const char *MCstr(id o, const char *s) { return ((const char *(*)(id, SEL))objc_msgSend)(o, S(s)); }
static bool MBerr1(id o, const char *s, id a, id *err) { return ((bool (*)(id, SEL, id, id *))objc_msgSend)(o, S(s), a, err); }
static bool MBerr2(id o, const char *s, bool a, id *err) { return ((bool (*)(id, SEL, bool, id *))objc_msgSend)(o, S(s), a, err); }

/* ---------------- input: the main thread queues actions, the game thread waits ---------------- */

static pthread_mutex_t g_lock;
static pthread_cond_t g_cond;
static int g_queue[64], g_head, g_tail;

static void push_action(int a)
{
    pthread_mutex_lock(&g_lock);
    int next = (g_tail + 1) % 64;
    if (next != g_head) { g_queue[g_tail] = a; g_tail = next; }   /* drop when far behind */
    pthread_cond_signal(&g_cond);
    pthread_mutex_unlock(&g_lock);
}

/* Holding a direction repeats it: once on the press, again after REP_FIRST, then every REP_EVERY
   until the release. Repeats are made only while the game is waiting for input, so they never
   queue up behind a slow frame and the cursor stops when the button is let go. */
#define REP_FIRST 0.30
#define REP_EVERY 0.10
static int g_held = FE_NONE;                     /* the direction held down, guarded by g_lock */
static double g_next_rep;

extern uint64_t clock_gettime_nsec_np(int clock_id);   /* <time.h>; 6 = CLOCK_MONOTONIC */
static double mono(void) { return clock_gettime_nsec_np(6) / 1e9; }

static void timed_wait(double sec)
{
    if (sec < 0.001) sec = 0.001;
    tv_timespec ts = { (long)sec, (long)((sec - (long)sec) * 1e9) };
    pthread_cond_timedwait_relative_np(&g_cond, &g_lock, &ts);
}

/* with g_lock held: the next queued action, a due repeat, or FE_NONE */
static int take_action(void)
{
    if (g_head != g_tail) { int a = g_queue[g_head]; g_head = (g_head + 1) % 64; return a; }
    if (g_held != FE_NONE && mono() >= g_next_rep) { g_next_rep = mono() + REP_EVERY; return g_held; }
    return FE_NONE;
}

static int tv_wait(void *ctx)
{
    (void)ctx;
    pthread_mutex_lock(&g_lock);
    int a;
    while ((a = take_action()) == FE_NONE) {
        if (g_held != FE_NONE) timed_wait(g_next_rep - mono());
        else pthread_cond_wait(&g_cond, &g_lock);
    }
    pthread_mutex_unlock(&g_lock);
    return a;
}

static int tv_wait_timeout(void *ctx, int ms)
{
    (void)ctx;
    double until = mono() + ms / 1000.0;
    pthread_mutex_lock(&g_lock);
    int a;
    while ((a = take_action()) == FE_NONE) {
        double left = until - mono();
        if (left <= 0) break;
        if (g_held != FE_NONE && g_next_rep - mono() < left) left = g_next_rep - mono();
        timed_wait(left);
    }
    pthread_mutex_unlock(&g_lock);
    return a;
}

/* UIPressType: 0 up, 1 down, 2 left, 3 right, 4 select, 5 menu, 6 play/pause */
static void presses_began(id self, SEL cmd, id presses, id event)
{
    (void)self; (void)cmd; (void)event;
    static const int map[7] = { FE_UP, FE_DOWN, FE_LEFT, FE_RIGHT, FE_OK, FE_BACK, FE_MENU };
    id all = M(presses, "allObjects");
    long n = ML(all, "count");
    for (long i = 0; i < n; i++) {
        long t = ML(MI(all, "objectAtIndex:", i), "type");
        if (t >= 0 && t < 4) {                           /* a direction: held until released */
            pthread_mutex_lock(&g_lock);
            g_held = map[t];
            g_next_rep = mono() + REP_FIRST;
            pthread_mutex_unlock(&g_lock);
        }
        if (t >= 0 && t < 7) push_action(map[t]);
    }
}
/* a direction let go (or the press cancelled) stops its repeat */
static void presses_ended(id self, SEL cmd, id presses, id event)
{
    (void)self; (void)cmd; (void)event;
    static const int map[4] = { FE_UP, FE_DOWN, FE_LEFT, FE_RIGHT };
    id all = M(presses, "allObjects");
    long n = ML(all, "count");
    pthread_mutex_lock(&g_lock);
    for (long i = 0; i < n; i++) {
        long t = ML(MI(all, "objectAtIndex:", i), "type");
        if (t >= 0 && t < 4 && g_held == map[t]) g_held = FE_NONE;
    }
    pthread_mutex_unlock(&g_lock);
}
/* swallowed, so Menu never falls through to the system and closes the app */
static void presses_other(id self, SEL cmd, id presses, id event) { (void)self; (void)cmd; (void)presses; (void)event; }

/* UISwipeGestureRecognizerDirection: 1 right, 2 left, 4 up, 8 down */
static void swiped(id self, SEL cmd, id rec)
{
    (void)self; (void)cmd;
    long d = ML(rec, "direction");
    push_action(d == 1 ? FE_RIGHT : d == 2 ? FE_LEFT : d == 4 ? FE_UP : FE_DOWN);
}

/* ---------------- video ---------------- */

static id g_layer, g_tlayer;                             /* the frame (sharp pixels); the text over it (smooth) */
static CGColorSpaceRef g_rgb;

static void free_frame(void *info, const void *data, size_t size) { (void)info; (void)size; free((void *)data); }

static void show_frame(void *img)                       /* on the main thread */
{
    id tx = C("CATransaction");
    M(tx, "begin");
    MB(tx, "setDisableActions:", true);                 /* no cross-fade between frames */
    M1(g_layer, "setContents:", img);
    M(tx, "commit");
    CGImageRelease(img);
}

static void tv_present(void *ctx, const uint32_t *px, int w, int h)
{
    (void)ctx;
    size_t bytes = (size_t)w * (size_t)h * 4;
    void *copy = malloc(bytes);
    if (!copy) return;
    memcpy(copy, px, bytes);
    CGDataProviderRef p = CGDataProviderCreateWithData(NULL, copy, bytes, free_frame);
    /* XRGB8888 in memory as B, G, R, X: 32-bit little endian, alpha skipped first */
    CGImageRef img = CGImageCreate((size_t)w, (size_t)h, 8, 32, (size_t)w * 4, g_rgb, (2u << 12) | 6u, p, NULL, false, 0);
    CGDataProviderRelease(p);
    if (img) dispatch_async_f(&_dispatch_main_q, img, show_frame);
}

/* a frame and its 3x text layer, shown together */
typedef struct { CGImageRef frame, text; } frame_pair;

static void show_pair(void *v)                           /* on the main thread */
{
    frame_pair *fp = v;
    id tx = C("CATransaction");
    M(tx, "begin");
    MB(tx, "setDisableActions:", true);
    M1(g_layer, "setContents:", fp->frame);
    M1(g_tlayer, "setContents:", fp->text);
    M(tx, "commit");
    CGImageRelease(fp->frame);
    CGImageRelease(fp->text);
    free(fp);
}

static CGImageRef image_of(void *data, int w, int h, unsigned info)
{
    size_t bytes = (size_t)w * (size_t)h * 4;
    CGDataProviderRef p = CGDataProviderCreateWithData(NULL, data, bytes, free_frame);
    CGImageRef img = CGImageCreate((size_t)w, (size_t)h, 8, 32, (size_t)w * 4, g_rgb, info, p, NULL, false, 0);
    CGDataProviderRelease(p);
    return img;
}

static void tv_present_text(void *ctx, const uint32_t *px, int w, int h, const uint32_t *text, int tw, int th)
{
    (void)ctx;
    uint32_t *f = malloc((size_t)w * h * 4), *t = malloc((size_t)tw * th * 4);
    if (!f || !t) { free(f); free(t); return; }
    memcpy(f, px, (size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)tw * th; i++) {      /* straight alpha -> premultiplied, as Core Graphics wants */
        uint32_t c = text[i], a = c >> 24;
        t[i] = a ? a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255 : 0;
    }
    frame_pair *fp = malloc(sizeof *fp);
    if (!fp) { free(f); free(t); return; }
    fp->frame = image_of(f, w, h, (2u << 12) | 6u);      /* XRGB, alpha skipped first */
    fp->text = image_of(t, tw, th, (2u << 12) | 2u);     /* ARGB, premultiplied first */
    if (!fp->frame || !fp->text) {
        if (fp->frame) CGImageRelease(fp->frame);
        if (fp->text) CGImageRelease(fp->text);
        free(fp);
        return;
    }
    dispatch_async_f(&_dispatch_main_q, fp, show_pair);
}

/* ---------------- sound: 22050 Hz mono from a ring the game thread fills ---------------- */

#define RING (1 << 20)                   /* 47 seconds: the longest tune fits */
static int16_t g_ring[RING];
static unsigned g_rhead, g_rtail;                        /* guarded by g_alock */
static pthread_mutex_t g_alock;

static void tv_audio(void *ctx, const int16_t *s, int n, int rate)
{
    (void)ctx; (void)rate;
    pthread_mutex_lock(&g_alock);
    for (int i = 0; i < n && g_rtail - g_rhead < RING; i++) g_ring[g_rtail++ % RING] = s[i];
    pthread_mutex_unlock(&g_alock);
}

static void fill(void *user, AudioQueueRef q, AudioQueueBuffer *b)
{
    (void)user;
    int16_t *out = b->data;
    unsigned n = b->capacity / 2;
    pthread_mutex_lock(&g_alock);
    for (unsigned i = 0; i < n; i++) out[i] = g_rhead != g_rtail ? g_ring[g_rhead++ % RING] : 0;
    pthread_mutex_unlock(&g_alock);
    b->size = n * 2;
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static AudioQueueRef g_q;
static int g_q_running;
static char g_notice[96];

/* Error codes are often four letters ('!pla'); show them that way when they are */
static void code_text(char *out, size_t n, int st)
{
    unsigned u = (unsigned)st;
    char c[4] = { (char)(u >> 24), (char)(u >> 16), (char)(u >> 8), (char)u };
    int letters = 1;
    for (int i = 0; i < 4; i++) if (c[i] < 32 || c[i] > 126) letters = 0;
    if (letters) snprintf(out, n, "'%c%c%c%c'", c[0], c[1], c[2], c[3]);
    else snprintf(out, n, "%d", st);
}

static void audio_session(void)
{
    /* Playback: the game's sound plays whatever else the box was doing */
    id sess = M(C("AVAudioSession"), "sharedInstance");
    if (!sess) { snprintf(g_notice, sizeof g_notice, "Sound: no audio session"); return; }
    id err = NULL;
    if (!MBerr1(sess, "setCategory:error:", AVAudioSessionCategoryPlayback, &err))
        snprintf(g_notice, sizeof g_notice, "Sound: setCategory failed");
    if (!MBerr2(sess, "setActive:error:", true, &err))
        snprintf(g_notice, sizeof g_notice, "Sound: setActive failed");
}

static void start_audio(void)                           /* main thread */
{
    char t[16];
    if (!g_q) {
        AudioStreamBasicDescription f = { 22050.0, 0x6C70636Du /* 'lpcm' */, 4 | 8 /* signed, packed */, 2, 1, 2, 1, 16, 0 };
        int st = AudioQueueNewOutput(&f, fill, NULL, NULL, NULL, 0, &g_q);
        if (st != 0) {
            g_q = NULL; code_text(t, sizeof t, st);
            snprintf(g_notice, sizeof g_notice, "Sound: AudioQueueNewOutput %s", t);
            return;
        }
        for (int i = 0; i < 3; i++) {
            AudioQueueBuffer *b;
            if (AudioQueueAllocateBuffer(g_q, 2048, &b) == 0) fill(NULL, g_q, b);
        }
    }
    if (!g_q_running) {
        int st = AudioQueueStart(g_q, NULL);
        if (st == 0) { g_q_running = 1; if (!strncmp(g_notice, "Sound: AudioQueueStart", 22)) g_notice[0] = 0; }
        else { code_text(t, sizeof t, st); snprintf(g_notice, sizeof g_notice, "Sound: AudioQueueStart %s", t); }
    }
}

/* the app came to the front: (re)start the sound if it didn't start, or was stopped */
static void became_active(id self, SEL cmd, id app)
{
    (void)self; (void)cmd; (void)app;
    audio_session();
    g_q_running = 0;                                     /* AudioQueueStart on a running queue is harmless */
    start_audio();
}

/* ---------------- the game thread ---------------- */

static char g_game_dir[1024], g_save_dir[1024];

static void *game_thread(void *arg)
{
    (void)arg;
    fe_platform p;
    memset(&p, 0, sizeof p);
    p.wait_input = tv_wait;
    p.wait_timeout = tv_wait_timeout;
    p.present = tv_present;
    p.present_text = tv_present_text;
    p.text_input = NULL;                                 /* the on-screen keyboard */
    p.game_dir = g_game_dir;
    p.save_dir = g_save_dir;
    p.seed = (unsigned long)time(NULL);
    p.audio = tv_audio;
    p.notice = g_notice;
    int r = fe_run(&p);
    exit(r);
}

/* ---------------- UIKit ---------------- */

static id g_window, g_vc;

static bool did_finish(id self, SEL cmd, id app, id opts)
{
    (void)self; (void)cmd; (void)app; (void)opts;
    snprintf(g_game_dir, sizeof g_game_dir, "%s/game", MCstr(M(M(C("NSBundle"), "mainBundle"), "resourcePath"), "UTF8String"));
    snprintf(g_save_dir, sizeof g_save_dir, "%s/Library/Caches/", MCstr(NSHomeDirectory(), "UTF8String"));

    CGRect screen = MRect(M(C("UIScreen"), "mainScreen"), "bounds");
    g_window = MR(M(C("UIWindow"), "alloc"), "initWithFrame:", screen);
    g_vc = M(M(C("SOAViewController"), "alloc"), "init");
    id view = M(g_vc, "view");
    M1(view, "setBackgroundColor:", M(C("UIColor"), "blackColor"));
    g_layer = M(view, "layer");
    M1(g_layer, "setMagnificationFilter:", kCAFilterNearest);
    M1(g_layer, "setContentsGravity:", kCAGravityResizeAspect);
    g_tlayer = M(C("CALayer"), "layer");                 /* the text: same place, smooth scaling */
    MR(g_tlayer, "setFrame:", screen);
    M1(g_tlayer, "setContentsGravity:", kCAGravityResizeAspect);
    M1(g_layer, "addSublayer:", g_tlayer);
    static const long dirs[4] = { 1, 2, 4, 8 };
    for (int i = 0; i < 4; i++) {
        id rec = M2(M(C("UISwipeGestureRecognizer"), "alloc"), "initWithTarget:action:", g_vc, S("swiped:"));
        MI(rec, "setDirection:", dirs[i]);
        M1(view, "addGestureRecognizer:", rec);
    }
    M1(g_window, "setRootViewController:", g_vc);
    M(g_window, "makeKeyAndVisible");

    g_rgb = CGColorSpaceCreateDeviceRGB();
    audio_session();
    start_audio();
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 16u << 20);         /* the battle code likes its stack */
    pthread_t t;
    pthread_create(&t, &attr, game_thread, NULL);
    return true;
}

int main(int argc, char **argv)
{
    pthread_mutex_init(&g_lock, NULL);
    pthread_cond_init(&g_cond, NULL);
    pthread_mutex_init(&g_alock, NULL);

    Class vc = objc_allocateClassPair(C("UIViewController"), "SOAViewController", 0);
    class_addMethod(vc, S("pressesBegan:withEvent:"), (IMP)presses_began, "v@:@@");
    class_addMethod(vc, S("pressesEnded:withEvent:"), (IMP)presses_ended, "v@:@@");
    class_addMethod(vc, S("pressesChanged:withEvent:"), (IMP)presses_other, "v@:@@");
    class_addMethod(vc, S("pressesCancelled:withEvent:"), (IMP)presses_ended, "v@:@@");
    class_addMethod(vc, S("swiped:"), (IMP)swiped, "v@:@");
    objc_registerClassPair(vc);

    Class del = objc_allocateClassPair(C("UIResponder"), "SOAAppDelegate", 0);
    class_addMethod(del, S("application:didFinishLaunchingWithOptions:"), (IMP)did_finish, "B@:@@");
    class_addMethod(del, S("applicationDidBecomeActive:"), (IMP)became_active, "v@:@");
    objc_registerClassPair(del);

    id name = MS(C("NSString"), "stringWithUTF8String:", "SOAAppDelegate");
    return UIApplicationMain(argc, argv, NULL, name);
}

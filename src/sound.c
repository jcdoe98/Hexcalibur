/*
 * The original's sounds, rendered as PC-speaker square waves.
 *  - QuickBASIC's PLAY language (the title fanfare, SWORD 57FEh and 5981h)
 *  - SOUND frequency, duration in clock ticks (18.2 a second), as the WINDOW library's
 *    CHIRP (0000:0758h: 5000 Hz, 2000 Hz, then a rest, a tick each), ERRBEEP (07B2h:
 *    1000 Hz for 2 ticks) and the low buzz at 07E2h (100 Hz for 2 ticks) use it.
 * Sound is off when SoundOn (2A08h) is 0.
 */
#include "internal.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define AMP 6000

typedef struct { int16_t *out; int n, max, rate; double phase; } synth;

static void tone(synth *s, double freq, double secs)
{
    int count = (int)(secs * s->rate + 0.5);
    for (int i = 0; i < count && s->n < s->max; i++) {
        int16_t v = 0;
        if (freq >= 37 && freq < 20000) {
            s->phase += freq / s->rate;
            s->phase -= floor(s->phase);
            v = s->phase < 0.5 ? AMP : -AMP;
        }
        s->out[s->n++] = v;
    }
}

int soa_sound_render(int freq, double ticks, int rate, int16_t *out, int max)
{
    synth s = { out, 0, max, rate, 0 };
    tone(&s, freq >= 32767 ? 0 : freq, ticks / 18.2);
    return s.n;
}

/* PLAY: notes A-G (# or + sharp, - flat) with an optional length and dots, N note
   number, P pause, O octave, < >, L length, T tempo (quarter notes a minute), MN ML
   MS (normal 7/8, legato, staccato 3/4); MF/MB ignored. Middle C is O3 C. */
typedef struct { int octave, length, tempo; double art; } mml;

static int number(const char **p)
{
    int v = -1;
    while (isdigit((unsigned char)**p)) { v = (v < 0 ? 0 : v * 10) + (**p - '0'); (*p)++; }
    return v;
}

static void note(synth *s, const mml *m, int n, int len, int dots)
{
    double secs = 240.0 / m->tempo / (len > 0 ? len : m->length), d = secs;
    for (int i = 0; i < dots; i++) { d /= 2; secs += d; }
    if (n <= 0) { tone(s, 0, secs); return; }
    double f = 440.0 * pow(2.0, (n - 46) / 12.0);    /* O3 is middle C, so O3 A (N46) = 440 Hz */
    tone(s, f, secs * m->art);
    tone(s, 0, secs * (1 - m->art));
}

int soa_play_render(soa_play_state *st, const char *str, int rate, int16_t *out, int max)
{
    synth s = { out, 0, max, rate, 0 };
    mml m = { 4, 4, 120, 7.0 / 8 };
    if (st && st->tempo) { m.octave = st->octave; m.length = st->length; m.tempo = st->tempo; m.art = st->art; }
    static const int semis[7] = { 9, 11, 0, 2, 4, 5, 7 };   /* A B C D E F G from C */
    for (const char *p = str; p && *p; ) {
        char c = (char)toupper((unsigned char)*p++);
        if (c >= 'A' && c <= 'G') {
            int k = semis[c - 'A'];
            if (*p == '#' || *p == '+') { k++; p++; }
            else if (*p == '-') { k--; p++; }
            int len = number(&p), dots = 0;
            while (*p == '.') { dots++; p++; }
            note(&s, &m, m.octave * 12 + k + 1, len, dots);   /* N1 = O0 C */
        } else if (c == 'N') {
            int n = number(&p), dots = 0;
            while (*p == '.') { dots++; p++; }
            note(&s, &m, n, 0, dots);
        } else if (c == 'P') {
            int len = number(&p), dots = 0;
            while (*p == '.') { dots++; p++; }
            note(&s, &m, 0, len, dots);
        } else if (c == 'O') { int v = number(&p); if (v >= 0 && v <= 6) m.octave = v; }
        else if (c == '<') { if (m.octave > 0) m.octave--; }
        else if (c == '>') { if (m.octave < 6) m.octave++; }
        else if (c == 'L') { int v = number(&p); if (v >= 1 && v <= 64) m.length = v; }
        else if (c == 'T') { int v = number(&p); if (v >= 32 && v <= 255) m.tempo = v; }
        else if (c == 'M') {
            char k = (char)toupper((unsigned char)*p);
            if (k) p++;
            if (k == 'N') m.art = 7.0 / 8; else if (k == 'L') m.art = 1; else if (k == 'S') m.art = 3.0 / 4;
        }
    }
    if (st) { st->octave = m.octave; st->length = m.length; st->tempo = m.tempo; st->art = m.art; }
    return s.n;
}

const char *soa_title_tune(const soa_data *d, int i)
{
    return d && i >= 0 && i < 3 && d->tune[i][0] ? d->tune[i] : NULL;
}

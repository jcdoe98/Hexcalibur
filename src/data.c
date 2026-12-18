/*
 * data.c - load the player's original game files, plus small shared helpers.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>
#include "internal.h"

static const char *SCRIPT_NAMES[SOA_MAX_SCRIPTS] = {
    "AFTER", "BATTLE", "EVENT", "GENERIC", "INFO", "INVASION", "RANDOM", "SPECIAL", "WEATHER"
};

/* Read a whole file, trying the name as given, upper case and lower case. */
static unsigned char *read_file(const char *dir, const char *name, size_t *len)
{
    char path[1024], alt[64];
    for (int variant = 0; variant < 3; variant++) {
        size_t i;
        for (i = 0; name[i] && i + 1 < sizeof alt; i++)
            alt[i] = variant == 1 ? (char)toupper((unsigned char)name[i])
                   : variant == 2 ? (char)tolower((unsigned char)name[i]) : name[i];
        alt[i] = 0;
        snprintf(path, sizeof path, "%s/%s", dir, alt);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        unsigned char *buf = malloc(n > 0 ? (size_t)n : 1);
        if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
        fclose(f);
        if (buf) { *len = (size_t)n; return buf; }
    }
    return NULL;
}

static int split_script(soa_script *sc, const char *name, unsigned char *buf, size_t len)
{
    int cap = 64;
    snprintf(sc->name, sizeof sc->name, "%s", name);
    sc->lines = malloc(sizeof *sc->lines * cap);
    sc->lens = malloc(sizeof *sc->lens * cap);
    sc->count = 0;
    size_t start = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i < len && buf[i] != '\n') continue;
        size_t end = i;
        if (end > start && buf[end - 1] == '\r') end--;
        if (i == len && end == start) break;
        if (sc->count == cap) {
            cap *= 2;
            sc->lines = realloc(sc->lines, sizeof *sc->lines * cap);
            sc->lens = realloc(sc->lens, sizeof *sc->lens * cap);
        }
        sc->lines[sc->count] = malloc(end - start + 1);
        memcpy(sc->lines[sc->count], buf + start, end - start);
        sc->lines[sc->count][end - start] = 0;
        sc->lens[sc->count] = (int)(end - start);
        sc->count++;
        start = i + 1;
    }
    return 0;
}

soa_data *soa_data_load(const char *game_dir, char *errbuf, size_t errlen)
{
    soa_data *d = calloc(1, sizeof *d);
    if (d) snprintf(d->dir, sizeof d->dir, "%s", game_dir);
    size_t len;
    unsigned char *buf = read_file(game_dir, "SWORD.EXE", &len);
    if (!buf) {
        snprintf(errbuf, errlen, "SWORD.EXE not found in %s", game_dir);
        free(d);
        return NULL;
    }
    qb_extract_data(buf, len, &d->sword_data, &d->sword_count);
    /* The title's PLAY strings (SWORD 57FEh-5981h): string descriptors at DS:980Ch,
       981Ah and 98ACh, each (length, address) with the text right after it. The file
       offset of DS:0 is found from the first descriptor pointing just past itself. */
    {
        static const unsigned addr[3] = { 0x980c, 0x981a, 0x98ac };
        for (size_t o = 0; o + 4 <= len; o++) {
            unsigned l = buf[o] | buf[o + 1] << 8, ptr = buf[o + 2] | buf[o + 3] << 8;
            if (ptr != addr[0] + 4 || l == 0 || l > 60) continue;
            long delta = (long)o - (long)addr[0];
            for (int i = 0; i < 3; i++) {
                size_t at = (size_t)((long)addr[i] + delta);
                if (at + 4 > len) break;
                unsigned n = buf[at] | buf[at + 1] << 8, q = buf[at + 2] | buf[at + 3] << 8;
                size_t t = (size_t)((long)q + delta);
                if (n < sizeof d->tune[i] && t + n <= len) { memcpy(d->tune[i], buf + t, n); d->tune[i][n] = 0; }
            }
            break;
        }
    }
    free(buf);
    if (d->sword_count < 100) {
        snprintf(errbuf, errlen, "SWORD.EXE: found only %d DATA lines (wrong file?)", d->sword_count);
        soa_data_free(d);
        return NULL;
    }
    if (soa_load_army_tables(d)) {
        snprintf(errbuf, errlen, "SWORD.EXE: could not read the unit tables");
        soa_data_free(d);
        return NULL;
    }
    /* ARAGON.EXE: battle map names by terrain; ARAGON.HTZ: the world map */
    buf = read_file(game_dir, "ARAGON.EXE", &len);
    if (buf) {
        qb_data_line *ad = NULL; int an = 0;
        qb_extract_data(buf, len, &ad, &an);
        free(buf);
        qb_reader r;
        qb_restore(&r, ad, an, 727);
        for (int i = 0; i < 32; i++) {
            qb_read_str(&r, d->terrain_map[i], sizeof d->terrain_map[i]);
            if (r.error) snprintf(d->terrain_map[i], sizeof d->terrain_map[i], "Plain");
        }
        for (int i = 0; i < an; i++) free(ad[i].text);
        free(ad);
    }
    buf = read_file(game_dir, "ARAGON.HTZ", &len);
    if (buf && len >= 7 + 4608) {
        for (int i = 0; i < 2304; i++) {
            int v = buf[7 + 2 * i] | (buf[8 + 2 * i] << 8);
            d->world[i / 576][(i / 24) % 24][i % 24] = (short)(v > 0x7fff ? v - 0x10000 : v);
        }
    }
    free(buf);
    for (int i = 0; i < SOA_MAX_SCRIPTS; i++) {
        buf = read_file(game_dir, SCRIPT_NAMES[i], &len);
        if (!buf) {
            snprintf(errbuf, errlen, "script file %s not found in %s", SCRIPT_NAMES[i], game_dir);
            soa_data_free(d);
            return NULL;
        }
        split_script(&d->scripts[d->script_count++], SCRIPT_NAMES[i], buf, len);
        free(buf);
    }
    return d;
}

void soa_data_free(soa_data *d)
{
    if (!d) return;
    for (int i = 0; i < d->sword_count; i++) free(d->sword_data[i].text);
    free(d->sword_data);
    for (int i = 0; i < d->script_count; i++) {
        for (int j = 0; j < d->scripts[i].count; j++) free(d->scripts[i].lines[j]);
        free(d->scripts[i].lines);
        free(d->scripts[i].lens);
    }
    free(d);
}

const soa_script *soa_find_script(const soa_data *d, const char *name)
{
    for (int i = 0; i < d->script_count; i++)
        if (strcmp(d->scripts[i].name, name) == 0) return &d->scripts[i];
    return NULL;
}

/* ---- helpers ---- */

double soa_rnd(soa_state *s)
{
    /* xorshift64*: any decent generator will do; the original used QB's RND */
    unsigned long long x = s->rng ? s->rng : 0x9E3779B97F4A7C15ULL;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    s->rng = (unsigned long)x;
    if (s->rng == 0) s->rng = 1;
    return (double)((x * 0x2545F4914F6CDD1DULL) >> 11) / 9007199254740992.0;
}

int soa_cint(double x)
{
    double r = nearbyint(x);   /* default rounding mode: half to even, like CINT */
    if (r > 32767) r = 32767;
    if (r < -32768) r = -32768;
    return (int)r;
}

int soa_clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void soa_debugf(const soa_io *io, const char *fmt, ...)
{
    if (!io || !io->debug) return;
    char buf[256];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    io->debug(io->user, buf);
}

void soa_textf(const soa_io *io, const char *fmt, ...)
{
    if (!io || !io->text) return;
    char buf[256];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    io->text(io->user, buf);
}

const char *soa_month_name(int m)
{
    static const char *n[12] = { "January", "February", "March", "April", "May", "June", "July",
                                 "August", "September", "October", "November", "December" };
    return (m >= 0 && m < 12) ? n[m] : "?";
}

const char *soa_sector_name(int s)
{
    static const char *n[7] = { "Agric", "Lumber", "Mining", "Manuf", "Commerce", "Struct", "Fort" };
    return (s >= 0 && s < 7) ? n[s] : "?";
}

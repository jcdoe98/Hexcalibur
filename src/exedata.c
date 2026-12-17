/*
 * exedata.c - read QuickBASIC 3 DATA statements out of a compiled EXE.
 *
 * QB3 keeps DATA lines as text in the program image:
 *     00h, line number (16-bit little endian), " text...", 00h
 * We collect every such record, sort by line number, and offer the usual
 * RESTORE / READ semantics over them.
 */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "internal.h"

static int cmp_line(const void *a, const void *b)
{
    const qb_data_line *x = a, *y = b;
    return (x->line > y->line) - (x->line < y->line);
}

int qb_extract_data(const unsigned char *buf, size_t len, qb_data_line **out, int *count)
{
    int cap = 256, n = 0;
    qb_data_line *v = malloc(sizeof *v * cap);
    if (!v) return -1;
    for (size_t i = 0; i + 5 < len; i++) {
        if (buf[i] != 0 || buf[i + 3] != ' ') continue;
        size_t j = i + 4, k;
        for (k = j; k < len && buf[k] >= 0x20 && buf[k] < 0x7f; k++) {}
        if (k >= len || buf[k] != 0 || k - j < 1) continue;
        int line = buf[i + 1] | (buf[i + 2] << 8);
        if (line == 0) continue;
        if (n == cap) {
            cap *= 2;
            qb_data_line *nv = realloc(v, sizeof *v * cap);
            if (!nv) { free(v); return -1; }
            v = nv;
        }
        v[n].line = line;
        v[n].text = malloc(k - j + 1);
        memcpy(v[n].text, buf + j, k - j);
        v[n].text[k - j] = 0;
        n++;
        i = k - 1;
    }
    qsort(v, n, sizeof *v, cmp_line);
    *out = v;
    *count = n;
    return 0;
}

void qb_restore(qb_reader *r, const qb_data_line *lines, int count, int line)
{
    r->lines = lines; r->count = count; r->idx = 0; r->pos = NULL; r->error = 0;
    while (r->idx < count && lines[r->idx].line < line) r->idx++;
}

/* Copy the next comma-separated item into tok. Returns 0 when out of data. */
static int next_item(qb_reader *r, char *tok, size_t toklen)
{
    for (;;) {
        if (r->idx >= r->count) { r->error = 1; tok[0] = 0; return 0; }
        if (!r->pos) r->pos = r->lines[r->idx].text;
        const char *p = r->pos;
        while (*p == ' ') p++;
        if (*p == 0) { r->idx++; r->pos = NULL; continue; }
        size_t n = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"') { if (n + 1 < toklen) tok[n++] = *p; p++; }
            if (*p == '"') p++;
            while (*p && *p != ',') p++;
        } else {
            while (*p && *p != ',') { if (n + 1 < toklen) tok[n++] = *p; p++; }
            while (n > 0 && tok[n - 1] == ' ') n--;
        }
        tok[n] = 0;
        if (*p == ',') p++;
        r->pos = p;
        return 1;
    }
}

static double parse_num(const char *t)
{
    while (*t == ' ') t++;
    if (t[0] == '&' && (t[1] == 'H' || t[1] == 'h')) {
        long v = strtol(t + 2, NULL, 16);
        if (v > 0x7fff) v -= 0x10000;   /* QB hex constants are 16-bit signed */
        return (double)v;
    }
    return strtod(t, NULL);
}

int qb_read_int(qb_reader *r)
{
    char tok[64];
    next_item(r, tok, sizeof tok);
    return soa_cint(parse_num(tok));
}

double qb_read_num(qb_reader *r)
{
    char tok[64];
    next_item(r, tok, sizeof tok);
    return parse_num(tok);
}

void qb_read_str(qb_reader *r, char *dst, size_t dstlen)
{
    next_item(r, dst, dstlen);
}

#!/usr/bin/env python3
"""Decode Sword of Aragon (SSI, 1989) message files: AFTER, BATTLE, EVENT,
GENERIC, INFO, INVASION, RANDOM, SPECIAL, WEATHER.

Text lines use a substitution scheme: bytes 0x80-0xFF stand for common letter
groups (mostly pairs, a few like "and ", "of ", "ing"); bytes below 0x80 are
literal. The table was recovered by statistical analysis of the text plus hand
correction, then confirmed against the game's own routine (exact now).

Lines that contain no lowercase letters are control/script records; they are
NOT text and are printed as hex in braces for later analysis.

Placeholders seen in the text: & = player's name, $ = city name,
# = a number filled in by the game, ~: = start of a chronicle/score entry.

usage: decode_text.py FILE [FILE...]
"""
import re, sys

TABLE = {
    0x94: 'a ',
    0x95: 'aa',
    0x96: 'ad',
    0x97: 'ae',
    0x98: 'ah',
    0x99: 'ai',
    0x9A: 'al',
    0x9B: 'an',
    0x9C: 'ao',
    0x9D: 'ar',
    0x9E: 'as',
    0x9F: 'at',
    0xA0: 'c ',
    0xA1: 'ca',
    0xA2: 've',
    0xA3: 'ce',
    0xA4: 'ch',
    0xA5: 'ci',
    0xA6: 'll',
    0xA7: 'on',
    0xA8: 'co',
    0xA9: 'or',
    0xAA: 'ou',
    0xAB: 'ct',
    0xAC: 'e ',
    0xAD: 'ea',
    0xAE: 'ed',
    0xAF: 'ee',
    0xB0: 'eh',
    0xB1: 'ei',
    0xB2: 'el',
    0xB3: 'en',
    0xB4: 'eo',
    0xB5: 'er',
    0xB6: 'es',
    0xB7: 'et',
    0xB8: 'y ',
    0xB9: 'ha',
    0xBA: 'd ',
    0xBB: 'he',
    0xBC: 'ing',
    0xBD: 'hi',
    0xBE: 'ly ',
    0xBF: 'and ',
    0xC0: 'ho',
    0xC1: 'hr',
    0xC2: 'hs',
    0xC3: 'of ',
    0xC4: 'i ',
    0xC5: 'ia',
    0xC6: 'id',
    0xC7: 'ie',
    0xC8: 'ih',
    0xC9: 'ii',
    0xCA: 'il',
    0xCB: 'in',
    0xCC: 'io',
    0xCD: 'ir',
    0xCE: 'is',
    0xCF: 'it',
    0xD0: 'n ',
    0xD1: 'na',
    0xD2: 'nd',
    0xD3: 'ne',
    0xD4: 'nh',
    0xD5: 'ni',
    0xD6: 'nl',
    0xD7: 'nn',
    0xD8: 'no',
    0xD9: 'nr',
    0xDA: 'ns',
    0xDB: 'nt',
    0xDC: 'r ',
    0xDD: 'ra',
    0xDE: 'rd',
    0xDF: 're',
    0xE0: 'rh',
    0xE1: 'ri',
    0xE2: 'rl',
    0xE3: 'rn',
    0xE4: 'ro',
    0xE5: 'rr',
    0xE6: 'rs',
    0xE7: 'rt',
    0xE8: 's ',
    0xE9: 'sa',
    0xEA: 'sd',
    0xEB: 'se',
    0xEC: 'sh',
    0xED: 'si',
    0xEE: 'sl',
    0xEF: 'sn',
    0xF0: 'so',
    0xF1: 'sr',
    0xF2: 'ss',
    0xF3: 'st',
    0xF4: 't ',
    0xF5: 'ta',
    0xF6: 'td',
    0xF7: 'te',
    0xF8: 'th',
    0xF9: 'ti',
    0xFA: 'tl',
    0xFB: 'tn',
    0xFC: 'to',
    0xFD: 'tr',
    0xFE: 'ts',
    0xFF: 'tt'
}
# Exact table, as built by ARAGON.EXE (text routine at image offset 97D6h):
# byte c >= 94h -> 'acehinrst'[(c-94h)//12] + ' adehilnorst'[(c-94h)%12],
# except 11 bytes that the code overrides with fixed strings (ve ll on or ou y  d  ing ly  and  of ).
# Text placeholders handled by the same routine: $ & ~ #

def decode_line(raw: bytes) -> str:
    return ''.join(TABLE.get(c, '{%02x}' % c) if c >= 0x80 else chr(c) for c in raw)

def is_text(raw: bytes) -> bool:
    return re.search(rb'[a-z]', raw) is not None

def show_raw(raw: bytes) -> str:
    return ''.join(chr(c) if 32 <= c < 127 else '{%02x}' % c for c in raw)

def parse_ctl(raw: bytes) -> list:
    """Port of the game's own parser (ARAGON.EXE, image offset 7AC8h).
    Numbers are base 96. Each byte gives a digit: (byte - 32) AND 127.
    A byte with the high bit set ends a number. If the first digit of a
    number is 48 or more, 48 is subtracted and the number is negative."""
    vals, acc, first, neg = [], 0, True, False
    for c in raw:
        v = (c - 32) & 0x7F
        if first:
            neg = v >= 48
            if neg: v -= 48
            first, acc = False, 0
        if c & 0x80:
            n = acc * 96 + v
            vals.append(-n if neg else n)
            first = True
        else:
            acc = acc * 96 + v
    return vals

KIND = {
    20: lambda p: str(p),                      # literal
    21: lambda p: f"RND({p})",                 # random 1..p
    22: lambda p: f"MONTH{p:+d}" if p else "MONTH",
    23: lambda p: f"YEAR{p:+d}" if p else "YEAR",
    24: lambda p: f"DATE{p:+d}" if p else "DATE",   # year*12+month
    8:  lambda p: "CITY#",                     # current city number
    12: lambda p: f"EVENT_STATE[city {p}]",    # = V10 row 8 of city p
    13: lambda p: f"EVENT_STATE2[city {p}]",   # = V11 row 8 of city p
    14: lambda p: "CITY.Population",
    15: lambda p: "CITY.Income",
    30: lambda p: "GOLD",                      # treasury (likely)
}
SECTORS = ["Agric", "Lumber", "Mining", "Manuf", "Commerce", "Struct", "Fort"]
# Rows of the per-city arrays V10 (kind 10) / V11 (kind 11), from the CITY STATUS screen.
# The screen prints V10 and V11 side by side; V11 for row 0 is population change.
ROWS = {1: "Morale", 2: "Loyalty", 3: "Health", 4: "TaxRate", 5: "Store",
        6: "Trade", 7: "Recruit", 8: "EventState"}

def opnd(k, p):
    if k < 0: return None
    f = KIND.get(k)
    if f: return f(p)
    if 0 <= k <= 6: return f"CITY.{SECTORS[k]}[{p}]"
    if k == 10: return f"CITY.{ROWS.get(p, 'row%d' % p)}"
    if k == 11: return f"CITY.{ROWS.get(p, 'row%d' % p)}.b"
    return f"VAR{k}({p})"

OPS = {0: "PRINT", 1: "CHRONICLE", 2: "MENU", 3: "SWITCH", 4: "SKIP_IF", 5: "RESTART_UNLESS",
       6: "PICTURE", 7: "ICON7", 8: "ICON8", 10: "SET", 11: "ADD", 12: "ADD%", 13: "OP13",
       20: "BATTLE_BEGIN", 21: "ARMY", 22: "UNITS", 23: "HERO", 24: "DEPLOY_AT",
       25: "BATTLE_MAP", 26: "BATTLE_TERRAIN", 27: "BATTLE_START", 28: "OP28", 29: "OP29", -1: "END"}

def pretty(v):
    op = v[0] if v else None
    arg = v[1] if len(v) > 1 else 0
    a = opnd(v[2], v[3]) if len(v) > 3 else None
    b = opnd(v[4], v[5]) if len(v) > 5 else None
    name = OPS.get(op, f"OP{op}")
    if op == -1: return "END"
    if op in (0, 1): return f"{name} {arg} lines"
    if op == 2: return f"MENU {arg} choices (each: skip,label)"
    if op == 3: return f"SWITCH on {a}{' + '+b if b else ''}: {arg} entries (skip,limit); first limit >= value wins"
    if op == 4: return f"SKIP {arg} lines" + (f" IF {a} > {b}" if a is not None else "")
    if op in (7, 8):
        return f"{name} {arg} at x={v[2] if len(v)>2 else '?'} y={v[3] if len(v)>3 else '?'}" + (" " + " ".join(map(str, v[4:])) if len(v) > 4 else "")
    if op in (10, 11, 12):
        sym = {10: ":=", 11: "+=", 12: "+=%"}[op]
        return f"{b} {sym} {a}"
    return f"{name} {arg}" + (f" {a}" if a is not None else "") + (f" {b}" if b is not None else "")

def decode_file(path: str) -> str:
    out = []
    for raw in open(path, 'rb').read().split(b'\r\n'):
        if not raw:
            out.append('')
        elif is_text(raw):
            out.append(decode_line(raw))
        elif re.fullmatch(rb'-?\d+(,-?\d+)*', raw):
            out.append('  #idx ' + raw.decode())
        else:
            v = parse_ctl(raw); out.append('  #ctl %-22s ; %s' % (' '.join(map(str, v)), pretty(v)))
    return '\n'.join(out)

if __name__ == '__main__':
    for p in sys.argv[1:]:
        print(decode_file(p))

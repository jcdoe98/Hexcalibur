#!/usr/bin/env python3
"""qbname.py - make qbdec.py output readable with names, strings and routine headers.

Usage: qbname.py DEC_FILE STRINGS_FILE NAMES_FILE... > PROGRAM.BAS

  DEC_FILE      output of qbdec.py (decomp/raw/X.dec.bas)
  STRINGS_FILE  output of qbstr.py (decomp/raw/X.strings.txt)
  NAMES_FILE    decomp/names/COMMON.txt, decomp/names/X.txt (later files win)

What it does:
- variables vXXXX, arrays MXXXX and #0xXXXX addresses get their names
- string constants #0xXXXX become "the text"
- V10/V11 indexes written as row*21+city become V10(row, city)
- labels and GOSUB/GOTO targets get routine names; each named routine gets a header
- runtime calls with a known meaning get a BASIC-like name
- statements are indented under their label; the code address stays in a column on the
  left so every line can be found in the raw listing and the docs
"""
import re
import sys

# BRUN30 runtime entries whose meaning is clear from how the games use them.
# A trailing ? marks a likely reading.
RUNTIME = {
    'RT3F_61': 'LET$',          # dx$ = bx$
    'RT3F_55': 'CONCAT$',       # bx$ + ...
    'RT3F_62': 'COMPARE$',
    'RT3F_0F': 'READ',
    'RT3F_10': 'READ$',
    'RT3F_34': 'RESTORE',
    'RT3F_09': 'ON_ERROR_GOTO?',
    'RT3E_1E': 'OPEN?',
    'RT3E_21': 'CLOSE?',
    'RT3F_78': 'VAL?',
    'RT3D_10': 'STR$',
    'RT3D_06': 'INKEY$',
    'RT3D_05': 'CHR$',
    'RT3D_34': 'RND',
    'RT3D_03': 'INT',
}


# WINDOW.EXE's routine table (load segment 10F7h): each 8-byte entry holds a far pointer
# and the name of the routine in the entry before it, so the name of entry N is read from
# entry N-8. Checked against the code: 022B prints errors, 00AB reads a number, 0213 steps
# the cursor, 01F3 draws pictures, 0193 clears a rectangle.
USERLIB = {0x0073: 'CHIRP', 0x007B: 'CHKDRAW', 0x0083: 'BUFFNEXTLINE', 0x008B: 'CLRBOT', 0x0093: 'CLRSCREEN',
           0x009B: 'GETDEFAULT', 0x00A3: '$INI', 0x00AB: 'GETNUMBER', 0x00B3: 'UNITSELECT', 0x00BB: 'COPYDRAW',
           0x00C3: 'CURSOR', 0x00CB: 'SHOWMOUSE', 0x00D3: 'SETCLIP', 0x00DB: 'POSWINDOW', 0x00E3: 'RANGEDECODE',
           0x00EB: 'RESTORESCRN', 0x00F3: '$560', 0x00FB: 'SCRNNEXTLINE', 0x0103: 'FMTINT', 0x010B: 'PRINTWARNING',
           0x0113: 'PTR86', 0x011B: 'DELAY', 0x0123: 'DOMENU', 0x012B: 'DOVERIFY', 0x0133: 'DRAWHEX',
           0x013B: 'QUADRUPLE', 0x0143: 'QUADRIL', 0x014B: 'SCROLL', 0x0153: 'SCRNADDR', 0x015B: 'XORRECT',
           0x0163: 'KEYPRESS', 0x016B: 'HILITE', 0x0173: 'FMTSNG', 0x017B: 'INITMOUSE', 0x0183: 'LOSDIR',
           0x018B: 'DO_ICON', 0x0193: 'CLRRECT', 0x019B: 'DRAWUNIT', 0x01A3: 'LOAD_USERLIB', 0x01AB: 'ERRBEEP',
           0x01B3: 'ABSOLUTE', 0x01BB: 'FMTADJ', 0x01C3: 'GETSTRING', 0x01CB: 'BUFFADDR', 0x01D3: 'PRINTWAIT',
           0x01DB: 'HEXWINDOW', 0x01E3: 'COPYRECT', 0x01EB: 'ASKMOUSE', 0x01F3: 'ICON', 0x01FB: 'CLRBUFF',
           0x0203: 'SETVIDEO', 0x020B: 'INITUNITLIST', 0x0213: 'MVCURS', 0x021B: 'PRINTSTRING', 0x0223: 'HIDEMOUSE',
           0x022B: 'PRINTERROR', 0x0233: 'REORDER', 0x023B: 'WAITRELEASE', 0x0243: 'PRINTMESSAGE', 0x024B: 'DOUBLE',
           0x0253: 'PUTCURSOR', 0x025B: 'SHOWUNIT', 0x0263: 'GETSAVES', 0x026B: 'WAITANYKEY', 0x0273: 'EXITVIDEO',
           0x027B: 'VIDEOID'}


def load_names(paths):
    names, kinds, comments = {}, {}, {}
    for p in paths:
        for line in open(p, encoding='utf-8'):
            line = line.rstrip('\n')
            if not line.strip() or line.lstrip().startswith('#'):
                continue
            body, _, comment = line.partition(';')
            parts = body.split()
            if len(parts) < 3:
                continue
            addr = int(parts[0], 16)
            names[addr] = parts[2]
            kinds[addr] = parts[1]
            comments[addr] = comment.strip()
    return names, kinds, comments


def load_strings(path):
    out = {}
    for line in open(path, encoding='latin1'):
        m = re.match(r"([0-9a-f]{4}) ('.*?'|\".*?\")\s", line)
        if m:
            s = eval(m.group(2))
            out[int(m.group(1), 16)] = '"%s"' % s.replace('"', "'")
    return out


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 2
    dec, strings_path, name_paths = argv[1], argv[2], argv[3:]
    names, kinds, comments = load_names(name_paths)
    strs = load_strings(strings_path)
    labels = {a: n for a, n in names.items() if kinds[a] == 'lab'}

    def lab(a):
        return labels.get(a, 'L%04X' % a)

    def sub(text):
        # strings first: #0xXXXX that is a string descriptor
        def s_hash(m):
            a = int(m.group(1), 16)
            if a in strs:
                return strs[a]
            if a in names:
                return names[a]
            return 'v%04x' % a if a >= 0x2000 else m.group(0)
        text = re.sub(r'#0x([0-9a-f]{3,4})\b', s_hash, text)

        def s_var(m):
            a = int(m.group(1), 16)
            return names.get(a, m.group(0))

        # inside call argument lists, plain numbers 8192-49151 are variable addresses
        # (BASIC passes arguments by reference)
        def s_args(m):
            def one(mm):
                v = int(mm.group(0))
                if v in strs:
                    return strs[v]
                if 0x2000 <= v < 0xC000:
                    return names.get(v, 'v%04x' % v)
                return mm.group(0)
            return m.group(1) + re.sub(r'(?<![\w@.#\[])\d{4,5}(?![\w\]])', one, m.group(2)) + ')'
        text = re.sub(r'(\b(?:USERLIB [0-9A-F]{4}|RT3[DEF]_[0-9A-F]{2})\s*\()([^)]*)\)', s_args, text)
        # register state the decompiler could not know adds nothing
        text = re.sub(r'\s*\b(?:ax|bx|cx|dx|si|di)=(?:ax|bx|cx|dx|si|di)@[0-9A-F]+', '', text)
        text = re.sub(r'\s*\b(?:ax|bx|cx|dx|si|di)=\?', '', text)
        text = re.sub(r'\(\s*\)', '()', text)
        text = re.sub(r'\bv([0-9a-f]{4})\b', s_var, text)
        text = re.sub(r'\bM([0-9a-f]{4})\b', s_var, text)

        # element addresses: ((X)*2)*2+BASE, (X*2)*2+BASE, (X)*2+BASE, X*2+BASE, X*2+NAME
        arr_by_dec = {a: n for a, n in names.items() if kinds[a] == 'arr'}
        arr_names = set(arr_by_dec.values())

        def element(name, idx):
            if name in ('V10', 'V11'):
                mm = re.fullmatch(r'21\*(\w+)\+(.+)', idx)
                if mm:
                    return '%s(%s, %s)' % (name, mm.group(1), mm.group(2))
                mm = re.fullmatch(r'\(?(.+?)\)?\+(\d+)', idx)
                if mm and int(mm.group(2)) % 21 == 0 and int(mm.group(2)) // 21 < 11:
                    return '%s(%d, %s)' % (name, int(mm.group(2)) // 21, mm.group(1))
                return '%s(0, %s)' % (name, idx)
            if name == 'EQNAME$' and re.fullmatch(r'[\w@]+', idx):
                return 'EQNAME$(0, %s)' % idx
            return '%s(%s)' % (name, idx)

        def s_elem(m):
            idx, base = m.group(1), m.group(2)
            if base.isdigit():
                n = arr_by_dec.get(int(base))
                if not n:
                    return m.group(0)
            else:
                if base not in arr_names:
                    return m.group(0)
                n = base
            return element(n, idx)
        for pat in (r'\(\(([^()]+)\)\*2\)\*2\+(\w+)\b', r'\(([^()]+?)\*2\)\*2\+(\w+)\b',
                    r'\(([^()]+)\)\*2\+(\w+)\b', r'\b([\w@]+)\*2\+(\w+)\b'):
            text = re.sub(pat, s_elem, text)

        # string array elements: (X)*4+BASE (descriptors are 4 bytes)
        def s_str(m):
            idx, base = m.group(1), int(m.group(2))
            n = arr_by_dec.get(base)
            if not n:
                return m.group(0)
            if n == 'EQNAME$':
                mm = re.fullmatch(r'(?:1\*)?#0xa\+(.+)|(.+)\+10', idx)
                if mm:
                    return 'EQNAME$(1, %s)' % (mm.group(1) or mm.group(2))
                mm = re.fullmatch(r'(.+?)\*10\+(.+)|10\*(.+?)\+(.+)', idx)
                if mm:
                    a = mm.group(1) or mm.group(3); b = mm.group(2) or mm.group(4)
                    return 'EQNAME$(%s, %s)' % (a, b)
                return 'EQNAME$(0, %s)' % idx
            return '%s(%s)' % (n, idx)
        text = re.sub(r'\(([^()]+)\)\*4\+(\d+)\b', s_str, text)

        # DEF FN names for this program
        text = re.sub(r'\bFN([0-9A-F]{2,3})\(', lambda m: names.get(int(m.group(1), 16), 'FN' + m.group(1)) + '(' if kinds.get(int(m.group(1), 16)) == 'fn' else m.group(0), text)

        # T[20*sector+city+140*param]  ->  T(param, sector, city)
        def s_t(m):
            inner = m.group(1)
            mm = re.fullmatch(r'20\*(\w+)\+(\w+)(?:\+(\d+))?', inner)
            if mm and int(mm.group(3) or 0) % 140 == 0:
                return 'T(%d, %s, %s)' % (int(mm.group(3) or 0) // 140, mm.group(1), mm.group(2))
            return m.group(0)
        text = re.sub(r'\bT\[([^\[\]]+)\]', s_t, text)

        # V10[expr+K] with K = row*21  ->  V10(row, expr)
        def s_row(m):
            arr, inner = m.group(1), m.group(2)
            mm = re.fullmatch(r'(.*?)\+(\d+)', inner)
            if mm and int(mm.group(2)) % 21 == 0 and int(mm.group(2)) // 21 < 11:
                return '%s(%d, %s)' % (arr, int(mm.group(2)) // 21, mm.group(1))
            return '%s(0, %s)' % (arr, inner) if '+' not in inner and '-' not in inner else '%s[%s]' % (arr, inner)
        text = re.sub(r'\b(V10|V11)\[([^\[\]]+)\]', s_row, text)

        # jumps and calls
        text = re.sub(r'\b(GOTO|GOSUB) ([0-9A-F]{3,4})\b', lambda m: '%s %s' % (m.group(1), lab(int(m.group(2), 16))), text)
        text = re.sub(r'ON-GO(SUB|TO) \[([0-9A-F ]+)\]', lambda m: 'ON n GO%s %s' % (m.group(1), ', '.join(lab(int(t, 16)) for t in m.group(2).split())), text)
        # WINDOW library calls
        text = re.sub(r'\bUSERLIB ([0-9A-F]{4})\b', lambda m: 'CALL ' + USERLIB.get(int(m.group(1), 16), 'USERLIB_' + m.group(1)), text)
        # runtime calls
        text = re.sub(r'\b(RT3[DEF]_[0-9A-F]{2})\b', lambda m: RUNTIME.get(m.group(1), m.group(1)), text)
        # in calls, bare numbers 8192-49151 are variables passed by address
        if text.startswith('CALL ') or re.match(r'[A-Z$_?0-9]+\s+\(', text):
            def one(mm):
                v = int(mm.group(0))
                if v in strs:
                    return strs[v]
                return names.get(v, 'v%04x' % v) if 0x2000 <= v < 0xC000 else mm.group(0)
            text = re.sub(r'(?<![\w@.#*+\-])\d{4,5}(?![\w*])', one, text)
        return text

    out = []
    for line in open(dec, encoding='latin1'):
        line = line.rstrip('\n')
        m = re.match(r'([0-9A-F]{4})(:?)\s*(.*)$', line)
        if not m:
            continue
        a, is_label, rest = int(m.group(1), 16), m.group(2) == ':', m.group(3)
        if a in labels and (is_label or a not in getattr(main, 'seen', set())):
            out.append('')
            out.append("' " + '-' * 72)
            out.append("' %s  (%04Xh)%s" % (labels[a], a, ('  ' + comments[a]) if comments[a] else ''))
            out.append("' " + '-' * 72)
            out.append('%-6s%s:' % ('', labels[a]))
            main.seen = getattr(main, 'seen', set()) | {a}
            if is_label:
                continue
        if is_label:
            out.append('%-6s%s:' % ('', lab(a)))
            continue
        out.append('%04X      %s' % (a, sub(rest)))
    print('\n'.join(out))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))

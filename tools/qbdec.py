#!/usr/bin/env python3
"""qbdec.py - turn qbdis.py output of QuickBASIC 3 code into readable pseudo-BASIC.

Usage: qbdec.py LISTING [start end] [--hexwar]

Tracks register contents symbolically inside straight-line code and prints only
the statements that matter: variable and array writes, branches, GOSUBs, FN calls,
runtime calls. At a label reached only by jumps the register state is unknown
and shown as ax@LABEL.
"""
import os, re, sys

import os as _os
SYMS = {}   # far SUB names: QB_SYMS file of "NAME seg:off" lines
if _os.environ.get('QB_SYMS'):
    for _l in open(_os.environ['QB_SYMS']):
        _p = _l.split()
        if len(_p) >= 2 and ':' in _p[1]:
            _sg, _of = _p[1].split(':'); SYMS[(int(_sg, 16), int(_of, 16))] = _p[0]
ARRAYS = {0x2306: 'RO', 0x259e: 'TY', 0x22ec: 'MAP', 0x22fa: 'HEX', 0x25aa: 'DS',
          0x25b6: 'XP', 0x2a14: 'ARMYNAME$', 0x231e: 'NAME$', 0x7b4a: 'V10', 0x7ebc: 'T', 0x7d18: 'V11'}
NAMES = {0x2310: 'RS', 0x25a8: 'TS', 0x25b4: 'DSS', 0x22f6: 'MH', 0x22f8: 'MW', 0x2304: 'HW',
         0x22ce: 'LAYERS', 0x1a: 'FAC'}
FN = {0x3d: 'MIN', 0x6b: 'MAX', 0x99: 'CLAMP', 0xbd: 'SIDE', 0xe4: 'UTYPE', 0x108: 'TIDX',
      0x125: 'USTAT', 0x149: 'UNAME$', 0x194: 'ENEMY', 0x1b1: 'ALLY', 0x1ce: 'OPPOSITE',
      0x1ee: 'HEXDIST'}
# DEF FNs after 1EEh differ between the programs; these are HEXWAR's (--hexwar)
FN_HEXWAR = {0x2a9: 'LASTUNIT', 0x2fc: 'LASTFRIEND', 0x376: 'STACKPTS', 0x452: 'ELEV', 0x565: 'TURN$'}
FNARGS = {0x3d: (0x88c6, 0x88c8), 0x6b: (0x88ca, 0x88cc), 0x99: (0x88d2, 0x88ce, 0x88d0),
          0xbd: (0x88d4,), 0xe4: (0x88d6,), 0x108: (0x88d8,), 0x125: (0x88da, 0x88dc),
          0x149: (0x88de,), 0x194: (0x88e0, 0x88e2), 0x1b1: (0x88e4, 0x88e6), 0x1ce: (0x88e8,),
          0x1ee: (0x88ea, 0x88ec, 0x88ee, 0x88f0), 0x2a9: (0x8910, 0x8912),
          0x2fc: (0x891c, 0x891e, 0x891a), 0x376: (0x8922, 0x8924), 0x452: (0x8928, 0x892a)}
CONSTS = {}

def vname(a):
    if a in NAMES: return NAMES[a]
    return 'v%04x' % a

def mem(addr_expr):
    """value stored at an address held in a register (for [di] / [si])"""
    m = re.fullmatch(r'#(0x[0-9a-f]+)', addr_expr)
    if m:
        a = int(m.group(1), 16)
        if a in CONSTS: return CONSTS[a]
        return vname(a)
    return '[' + addr_expr + ']'

# String constants: QB_DSIMG=image:base gives the program image and the image offset of
# DS:0, so a descriptor address (length word, pointer word) can be shown as its text.
STRC = {}
def _load_strc():
    spec = os.environ.get('QB_DSIMG')
    if not spec: return
    f, b = spec.rsplit(':', 1); b = int(b, 16); d = open(f, 'rb').read()
    for a in range(0, 0x10000, 2):
        if b + a + 4 > len(d): break
        n = d[b + a] | d[b + a + 1] << 8; q = d[b + a + 2] | d[b + a + 3] << 8
        if n < 80 and q > a and b + q + n <= len(d):
            t = d[b + q:b + q + n]
            if all(32 <= c < 127 for c in t): STRC[a] = '"%s"' % t.decode()

def sval(v):
    """a string operand: a register value that is the address of a descriptor"""
    m = re.fullmatch(r'#0x([0-9a-f]+)', v or '')
    if m:
        a = int(m.group(1), 16)
        return STRC.get(a, vname(a) + '$')
    m = re.fullmatch(r'\[bp\+0x([0-9a-f]+)\]', v or '')
    if m: return 'arg%X$' % int(m.group(1), 16)
    if v and v.isdigit() and int(v) in STRC: return STRC[int(v)]
    if v and v.isdigit() and 0x1900 <= int(v) < 0x2a00: return vname(int(v)) + '$'
    return v or '?$'

def paren(e):
    if re.fullmatch(r'[\w@.$#\[\]()]+', e) and e.count('(') == e.count(')'):
        return e
    return '(' + e + ')'

def simp(e):
    # (X)*2 then /2 etc.
    for _ in range(4):
        e2 = re.sub(r'^\((.*)\)\*2$', r'\1', e) if False else e
        if e2 == e: break
        e = e2
    return e

def half(e):
    """index from a byte offset expression"""
    m = re.fullmatch(r'\((.*)\)\*2', e)
    if m and balanced(m.group(1)): return m.group(1)
    m = re.fullmatch(r'(\w+)\*2', e)
    if m: return m.group(1)
    m = re.fullmatch(r'\((.*)\)\*4', e)
    if m and balanced(m.group(1)): return m.group(1)
    m = re.fullmatch(r'(\w+)\*4', e)
    if m: return m.group(1)
    return e + '/2'

def balanced(s):
    d = 0
    for ch in s:
        if ch == '(': d += 1
        elif ch == ')':
            d -= 1
            if d < 0: return False
    return d == 0

def opnd(s, R):
    s = s.strip().replace('word ', '').replace('byte ', '')
    if s in R: return R[s]
    m = re.fullmatch(r'\[0x([0-9a-f]+)\]', s)
    if m: return vname(int(m.group(1), 16))
    m = re.fullmatch(r'\[bp-0x([0-9a-f]+)\]', s)
    if m: return 'L%s' % m.group(1)
    m = re.fullmatch(r'\[(di|si|bx)([+-]0x[0-9a-f]+)\]', s)
    if m:
        base = int(m.group(2), 16) & 0xffff
        idx = R.get(m.group(1), '?')
        arr = ARRAYS.get(base, 'M%04x' % base)
        return '%s[%s]' % (arr, half(idx))
    m = re.fullmatch(r'[+-]?0x[0-9a-f]+', s)
    if m:
        v = int(s, 16) & 0xffff
        if v >= 0x8000 and v > 0xff00: v -= 0x10000
        return str(v)
    m = re.fullmatch(r'\+?(-?\d+)', s)
    if m: return m.group(1)
    return s

INV = {'jl': '>=', 'jnl': '<', 'jg': '<=', 'jng': '>', 'jz': '<>', 'jnz': '=',
       'ja': '<=', 'jna': '>', 'jc': '>=', 'jnc': '<', 'jb': '>=', 'jnb': '<', 'jae': '<', 'jbe': '>'}
COND = {'jl': '<', 'jnl': '>=', 'jg': '>', 'jng': '<=', 'jz': '=', 'jnz': '<>',
        'ja': '>', 'jna': '<=', 'jc': '<', 'jnc': '>=', 'jb': '<', 'jnb': '>='}

BYTES = {}
STROPS = {'RT' + o for o in ('3D_10', '3D_11', '3D_0A', '3D_0B', '3D_0C', '3D_0D', '3D_0F', '3D_05', '3D_06',
          '3D_09', '3D_13', '3D_43', '3F_55', '3F_61', '3F_62', '3F_BA', '3F_BB')}
def ab_n(a):
    # the exponent byte follows the 3-byte call, after two NOP pads if present
    q = a + 3
    while BYTES.get(q) == 0x90: q += 1
    return BYTES.get(q, 0)

def main():
    _load_strc()
    args = sys.argv[1:]
    if '--hexwar' in args:
        args.remove('--hexwar')
        FN.update(FN_HEXWAR)
    else:
        for k in FN_HEXWAR:
            FNARGS.pop(k, None)
    lines = []
    for l in open(args[0]):
        try: a = int(l[:8], 16)
        except ValueError: continue
        rest = l[8:].strip()
        cm = re.search(r';\s*MBF const (\S+)', rest)
        rest = re.sub(r'\s*;.*$', '', rest)
        if rest.startswith('RT') or rest.startswith('db'):
            ins = rest
        else:
            m = re.match(r'([0-9A-F]+)\s+(.*)', rest)
            ins = m.group(2) if m else rest
        hx = re.match(r'([0-9A-F]{2,})\s', rest + ' ')
        if hx and not rest.startswith('RT'):
            for i in range(0, len(hx.group(1)), 2): BYTES[a + i // 2] = int(hx.group(1)[i:i + 2], 16)
        lines.append((a, ins, cm.group(1) if cm else None))
    lo = int(args[1], 16) if len(args) > 1 else 0
    hi = int(args[2], 16) if len(args) > 2 else 1 << 20
    # constants: remember MBF annotations by address
    for a, ins, c in lines:
        m = re.search(r'mov (?:di|si),0x([0-9a-f]+)', ins)
        if m and c:
            try:
                v = float(c)
                if abs(v) < 1e6 and (v == int(v) or abs(v * 64 - round(v * 64)) < 1e-6 or v in (0.1, 0.2, 0.3, 0.6, 0.7, 0.8, 0.9)):
                    CONSTS[int(m.group(1), 16)] = ('%g' % v)
            except ValueError: pass
    targets = set()
    for a, ins, c in lines:
        for t in re.findall(r'(?:j\w+|GOSUB|call) (?:short )?0x([0-9a-f]+)', ins): targets.add(int(t, 16))
        m = re.search(r'GOSUB ([0-9A-F]+)$', ins)
        if m: targets.add(int(m.group(1), 16))
        m = re.search(r'ON-GO(?:SUB|TO) \[(.*)\]', ins)
        if m:
            for t in m.group(1).split(): targets.add(int(t, 16))
    # targets used only by the small skip idioms are not real labels
    for k, (a, ins, c) in enumerate(lines[:-2]):
        m = re.match(r'j\w+ (?:short )?0x([0-9a-f]+)', ins)
        if m and lines[k + 1][1].split()[0] in ('dec', 'neg') and int(m.group(1), 16) == lines[k + 2][0]:
            targets.discard(lines[k + 2][0])
        if m and lines[k + 1][1].startswith('jmp') and int(m.group(1), 16) == lines[k + 2][0]:
            targets.discard(lines[k + 2][0])
    out = []
    R = {}
    FAC = 'FAC?'
    TMP = {}
    last = None          # (a, b) of last compare
    args_stack = []
    fnparam = {}
    pending = []
    prev_uncond = True
    sel = [x for x in lines if lo <= x[0] < hi]
    i = 0
    def emit(a, s): out.append('%04X  %s' % (a, s))
    while i < len(sel):
        a, ins, c = sel[i]
        if a in targets:
            pending.clear()
            if prev_uncond:
                R = {r: '%s@%X' % (r, a) for r in ('ax', 'bx', 'cx', 'dx', 'si', 'di')}
                FAC = 'FAC@%X' % a
            out.append('%04X: ' % a)
        prev_uncond = False
        p = ins.split(None, 1)
        op = p[0]
        rest = p[1] if len(p) > 1 else ''
        ops = [x.strip() for x in re.split(r',(?![^\[]*\])', rest)] if rest else []
        try:
            if op == 'mov':
                d, s = ops
                v = opnd(s, R)
                if re.fullmatch(r'0x[0-9a-f]+', s.replace('word ', '').strip()):
                    v = opnd(s, R)
                    R_val = v
                if d in ('ax', 'bx', 'cx', 'dx', 'si', 'di'):
                    sv = s.replace('word ', '').strip()
                    if re.fullmatch(r'0x[0-9a-f]+', sv) and d in ('bx', 'si', 'di') :
                        R[d] = '#' + sv          # probably an address
                        R[d + '_n'] = opnd(sv, R)
                    else:
                        R[d] = v if not v.startswith('#') else v
                else:
                    dd = opnd(d, R)
                    vv = R.get(s.strip(), v) if s.strip() in R else v
                    if vv.startswith('#'): vv = R.get(s.strip() + '_n', vv)
                    emit(a, '%s = %s' % (dd, vv))
                    m = re.fullmatch(r'\[0x([0-9a-f]+)\]', d.replace('word ', '').strip())
                    if m:
                        fnparam[int(m.group(1), 16)] = vv
                        if 0x88c6 <= int(m.group(1), 16) < 0x8a00: pending.append(vv)
            elif op == 'xchg':
                d, s = ops
                R[d], R[s] = R.get(s, s + '?'), R.get(d, d + '?')
            elif op in ('add', 'sub', 'and', 'or', 'xor'):
                d, s = ops
                if op in ('and', 'or') and d == s:
                    last = (R.get(d, d), '0')
                    i += 1; continue
                if op == 'xor' and d == s:
                    R[d] = '0'; i += 1; continue
                sym = {'add': '+', 'sub': '-', 'and': ' AND ', 'or': ' OR ', 'xor': ' XOR '}[op]
                sv = opnd(s, R)
                if sv.startswith('#'): sv = R.get(s.strip() + '_n', sv)
                if d in R or d in ('ax', 'bx', 'cx', 'dx', 'si', 'di'):
                    dv = R.get(d, d + '?')
                    if dv.startswith('#'): dv = R.get(d + '_n', dv)
                    if sv.startswith('-') and sym == '+': R[d] = '%s%s' % (dv, sv)
                    else: R[d] = '%s%s%s' % (dv, sym, paren(sv))
                    last = (R[d], '0')
                else:
                    dd = opnd(d, R)
                    emit(a, '%s = %s%s%s' % (dd, dd, sym, paren(sv)))
            elif op == 'imul':
                s = ops[0]
                if len(ops) == 1:
                    R['ax'] = '%s*%s' % (paren(R.get('ax', 'ax?')), paren(opnd(s, R)))
                    R['dx'] = 'dx?'
                else:
                    R[ops[0]] = '%s*%s' % (paren(R.get(ops[0], '?')), paren(opnd(ops[1], R)))
            elif op == 'idiv':
                q = '%s\\%s' % (paren(R.get('ax', 'ax?')), paren(opnd(ops[0], R)))
                R['dx'] = '%s MOD %s' % (paren(R.get('ax', 'ax?')), paren(opnd(ops[0], R)))
                R['ax'] = q
            elif op == 'cwd':
                pass
            elif op == 'shl':
                d = ops[0]
                R[d] = '%s*2' % paren(R.get(d, d + '?'))
                R[d] = re.sub(r'\(\((.*)\)\*2\)\*2$', r'(\1)*4', R[d])
            elif op == 'neg':
                d = ops[0]
                if d in R or d in ('ax', 'bx', 'cx', 'dx'):
                    R[d] = '-%s' % paren(R.get(d, d + '?'))
                    last = (R[d], '0')
                else:
                    dd = opnd(d, R); emit(a, '%s = -%s' % (dd, dd))
            elif op in ('inc', 'dec'):
                d = ops[0]
                sym = '+1' if op == 'inc' else '-1'
                if d in ('ax', 'bx', 'cx', 'dx', 'si', 'di'):
                    R[d] = '%s%s' % (R.get(d, d + '?'), sym)
                else:
                    dd = opnd(d, R); emit(a, '%s = %s%s' % (dd, dd, sym))
            elif op == 'not':
                d = ops[0]; R[d] = 'NOT ' + paren(R.get(d, d + '?'))
            elif op in ('cmp', 'test'):
                x, y = ops
                xv = opnd(x, R); yv = opnd(y, R)
                if xv.startswith('#'): xv = R.get(x.strip() + '_n', xv)
                last = (xv, yv)
            elif op.startswith('j') and op != 'jmp':
                tgt = int(re.search(r'0x([0-9a-f]+)', rest).group(1), 16)
                # boolean materialization: mov r,0 ; jcc next+1 ; dec r
                nxt = sel[i + 1] if i + 1 < len(sel) else None
                prv = sel[i - 1] if i > 0 else None
                # ABS: and r,r ; jnl +2 ; neg r
                if op == 'jnl' and nxt and nxt[1].startswith('neg ') and prv and re.match(r'(and|or) (\w+),\2$', prv[1]):
                    r = nxt[1].split()[1]
                    R[r] = 'ABS(%s)' % R.get(r, r + '?')
                    i += 2; continue
                if nxt and nxt[1].startswith('dec ') and tgt == nxt[0] + 1 and prv and re.match(r'mov (\w+),0x0$', prv[1]):
                    r = nxt[1].split()[1]
                    R[r] = '(%s %s %s)' % (last[0], INV[op], last[1]) if last else '(?)'
                    i += 2; continue
                # if-skip pattern: jcc +3 ; jmp FAR
                if nxt and nxt[1].startswith('jmp') and tgt == sel[i + 2][0] if i + 2 < len(sel) else False:
                    far = int(re.search(r'0x([0-9a-f]+)', nxt[1]).group(1), 16)
                    emit(a, 'IF NOT (%s %s %s) GOTO %X' % (last[0], COND[op], last[1], far) if last else 'IF ? GOTO %X' % far)
                    i += 2; continue
                emit(a, 'IF %s %s %s GOTO %X' % (last[0], COND.get(op, op), last[1], tgt) if last else '%s %X' % (op, tgt))
            elif op == 'jmp':
                tgt = re.search(r'0x([0-9a-f]+)', rest)
                emit(a, 'GOTO %s' % (tgt.group(1).upper() if tgt else rest))
                prev_uncond = True
            elif op == 'call' and ':' in rest:   # far call: a SUB (e.g. the WINDOW library)
                seg, off = [int(v, 16) for v in re.findall(r'0x([0-9a-f]+)', rest)[:2]]
                name = SYMS.get((seg, off), 'SUB_%04X_%04X' % (seg, off))
                emit(a, 'CALL %s(%s)' % (name, ', '.join(args_stack)))
                args_stack.clear()
            elif op == 'call':
                t = int(re.search(r'0x([0-9a-f]+)', rest).group(1), 16)
                if t not in FN and t not in FNARGS and not pending:
                    emit(a, 'GOSUB %X' % t)
                name = FN.get(t, 'FN%X' % t)
                if t in FNARGS:
                    argv = ', '.join(fnparam.get(p, vname(p)) for p in FNARGS[t])
                else:      # parameters are the FN's variables set just before the call
                    argv = ', '.join(pending)
                pending.clear()
                R['ax'] = '%s(%s)' % (name, argv)
                FAC = R['ax']
            elif op == 'push':
                args_stack.append(R.get(ops[0], ops[0]))
            elif op in ('nop', 'pop'):
                pass
            elif op.startswith('RT'):
                rt = op
                note = rest
                bxv = R.get('bx', 'bx?'); dxv = R.get('dx', 'dx?')
                if rt == 'RT3F_C4' or rt == 'RT3F_C5' or rt == 'RT3F_C6':
                    arr = bxv
                    m = re.fullmatch(r'#0x([0-9a-f]+)', arr)
                    an = ARRAYS.get(int(m.group(1), 16), 'A' + m.group(1)) if m else arr
                    idx = half(dxv)
                    if rt == 'RT3F_C4':
                        R['ax'] = '%s[%s]' % (an, idx); FAC = R['ax']
                    elif rt == 'RT3F_C5':
                        emit(a, '%s[%s] = %s' % (an, idx, R.get('ax', 'ax?')))
                    else:
                        R['ax'] = '@%s[%s]' % (an, idx)
                elif rt == 'RT3F_57':
                    FAC = R.get('bx', 'bx?')
                elif rt == 'RT3F_71':
                    TMP[note.split('[')[1].split(']')[0]] = FAC
                elif rt in ('RT3F_77',):
                    R['bx'] = 'CINT(%s)' % FAC
                elif rt == 'RT3F_75':
                    R['bx'] = 'CINT(%s)' % mem(R.get('si', '?'))
                elif rt in STROPS:
                    bx, dx, cx, ax = (R.get(r, r + '?') for r in ('bx', 'dx', 'cx', 'ax'))
                    o = rt[2:]
                    if o == '3D_10': R['bx'] = 'STR$(%s)' % bx
                    elif o == '3D_11': R['bx'] = 'STR$(%s)' % FAC
                    elif o == '3D_0A': R['bx'] = 'MID$(%s, %s%s)' % (sval(bx), dx, '' if cx in ('0x7fff', '32767') else ', ' + cx)
                    elif o == '3D_0B': R['bx'] = 'LEFT$(%s, %s)' % (sval(bx), dx)
                    elif o == '3D_0C': R['bx'] = 'RIGHT$(%s, %s)' % (sval(bx), dx)
                    elif o == '3D_0D': R['bx'] = 'SPACE$(%s)' % bx
                    elif o == '3D_0F': R['bx'] = 'STRING$(%s, %s)' % (bx, sval(dx))
                    elif o == '3D_05': R['bx'] = 'CHR$(%s)' % bx
                    elif o == '3D_06': R['bx'] = 'INKEY$'
                    elif o == '3D_09': R['bx'] = 'INSTR(%s, %s)' % (sval(bx), sval(dx))
                    elif o == '3D_13': FAC = 'VAL(%s)' % sval(bx)
                    elif o == '3D_43': FAC = 'TIMER'
                    elif o == '3F_55': R['bx'] = '%s + %s' % (sval(ax), sval(bx))
                    elif o == '3F_61': emit(a, '%s = %s' % (sval(dx), sval(bx)))
                    elif o == '3F_62': last = (sval(ax), sval(bx))
                    elif o == '3F_BA': R['bx'] = 'LEN(%s)' % sval(bx)
                    elif o == '3F_BB': R['bx'] = 'ASC(%s)' % sval(bx)
                elif rt == 'RT3D_34':
                    FAC = 'RND'
                elif rt == 'RT3D_03':
                    FAC = 'INT(%s)' % FAC
                elif rt in ('RT3F_7D',):
                    dst = mem(R.get('di', '?'))
                    emit(a, '%s = %s' % (dst, FAC))
                elif rt == 'RT3F_7B':
                    emit(a, '%s = %s' % (mem(R.get('di', '?')), mem(R.get('si', '?'))))
                elif rt == 'RT3F_6F':
                    FAC = mem(R.get('si', '?'))
                elif rt == 'RT3F_AB':
                    # FAC = [si] * 2^n, n = the byte after the call (BRUN30 AC63h adds it to the exponent)
                    FAC = '%s * %d' % (paren(mem(R.get('si', '?'))), 1 << ab_n(a))
                elif rt in ('RT3F_A1', 'RT3F_A5', 'RT3F_9F', 'RT3F_A7', 'RT3F_A9'):
                    if rt == 'RT3F_A1': last = (FAC, mem(R.get('di', '?')))
                    elif rt == 'RT3F_A5':
                        n = re.search(r'tmp\[(\w+)\]', note).group(1); last = (TMP.get(n, 'tmp' + n), FAC)
                    elif rt == 'RT3F_9F': last = (mem(R.get('si', '?')), mem(R.get('di', '?')))
                    elif rt == 'RT3F_A7': last = (mem(R.get('si', '?')), '0')
                    else: last = (FAC, '0')
                elif re.match(r'RT3F_(7F|81|85|87|89|8B|8D|8F|91|93|95|97|99|9B|9D|AD|AF|B1)', rt):
                    # use qbdis annotation e.g. FAC=FAC*[di]
                    expr = note.split('=', 1)[1] if '=' in note else note
                    def sub_t(m): return paren(TMP.get(m.group(1), 'tmp' + m.group(1)))
                    expr = re.sub(r'tmp\[(\w+)\]', sub_t, expr)
                    expr = expr.replace('[di]', paren(mem(R.get('di', '?')))).replace('[si]', paren(mem(R.get('si', '?'))))
                    expr = expr.replace('FAC', paren(FAC))
                    if rt == 'RT3F_AF': expr = '-' + paren(mem(R.get('si', '?')))
                    if rt == 'RT3F_B1': expr = '-' + paren(FAC)
                    FAC = expr
                elif rt == 'RT3F_58':
                    emit(a, 'GOSUB %s' % note.split()[-1])
                elif rt in ('RT3F_5E', 'RT3F_5D'):
                    emit(a, ('ON %s %s' % (R.get('bx', 'bx?'), note)))
                    if rt == 'RT3F_5D': prev_uncond = True
                elif rt == 'RT3F_60':
                    emit(a, 'RETURN'); prev_uncond = True
                elif rt == 'RT3D_00':
                    emit(a, '%s(%s)' % (note.replace('CALL ', ''), ', '.join(args_stack)))
                    args_stack = []
                elif rt in ('RT3E_83', 'RT3F_39', 'RT3F_3A'):
                    if rt == 'RT3F_39': emit(a, 'DEF FN start')
                    if rt == 'RT3F_3A': emit(a, 'END DEF -> %s' % R.get('ax', '?')); prev_uncond = True
                else:
                    emit(a, '%s %s  (bx=%s dx=%s ax=%s)' % (rt, note, R.get('bx', '?'), R.get('dx', '?'), R.get('ax', '?')))
            else:
                emit(a, '?? ' + ins)
        except Exception as e:
            emit(a, '!! %s  (%s)' % (ins, e))
        for r in list(R):
            if isinstance(R[r], str) and len(R[r]) > 400: R[r] = '<%s:long>' % r
        if len(FAC) > 400: FAC = '<FAC:long>'
        for k in list(TMP):
            if len(TMP[k]) > 400: TMP[k] = '<tmp:long>'
        i += 1
    print('\n'.join(out))

if __name__ == '__main__':
    main()

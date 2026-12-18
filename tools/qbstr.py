#!/usr/bin/env python3
"""List QuickBASIC string constants (descriptor -> text) and the code that references them."""
import sys, struct, re
path = sys.argv[1]; pats = sys.argv[2:]
d = open(path,'rb').read()
# find DS base from descriptor pattern: len(2) ptr(2) text, ptr+base == text offset
from collections import Counter
c = Counter()
for m in re.finditer(rb'[\x20-\x7e]{6,}', d[len(d)//2:]):
    fo = len(d)//2 + m.start()
    ln, ptr = struct.unpack_from('<HH', d, fo-4)
    if 0 < ln <= len(m.group()) + 2: c[fo - ptr] += 1
base = c.most_common(1)[0][0]
print('DS base (file offset of DS:0) = %#x' % base)
code_end = len(d) if base < 0x8000 else min(len(d), base + 0x8000)  # code can extend past DS start
scan = max(base, 0)  # DS:0 can lie before the file start (SWORD)
# every descriptor (len, ptr) whose text follows it directly; short ones ("" and
# one-letter strings) only when code loads them
for fo in range(scan + 4, len(d) - 1):
    ln, ptr = struct.unpack_from('<HH', d, fo - 4)
    if ptr + base != fo or ln > 200: continue
    raw = d[fo:fo+ln]
    if len(raw) != ln or any(b < 0x20 or b > 0x7e for b in raw): continue
    s = raw.decode('latin1')
    if pats and not any(re.search(p, s) for p in pats): continue
    desc = ptr - 4; w = struct.pack('<H', desc)
    refs = [i-0x200 for i in range(0x200, code_end) if d[i:i+2]==w and d[i-1] in (0xb8,0xb9,0xba,0xbb,0xbe,0xbf)]
    if ln < 2 and not refs: continue
    print('%04x %-40r %s' % (desc, s, ' '.join('%04x'%r for r in refs)))

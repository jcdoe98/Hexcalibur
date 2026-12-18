#!/usr/bin/env python3
"""Disassemble QuickBASIC 3 (BRUN30) compiled code: splits on INT 3Dh/3Eh/3Fh runtime calls."""
import sys, subprocess, struct
path, start, end = sys.argv[1], int(sys.argv[2],16), int(sys.argv[3],16)
import os
HDR = int(os.environ.get("QB_HDR", "200"), 16)  # load module offset (32 paragraphs; WINDOW.EXE 600)
d = open(path,'rb').read()
DSB = int(sys.argv[4],16) if len(sys.argv) > 4 else None  # file offset of DS:0 (for MBF constants)
def nd(chunk, org):
    if not chunk: return []
    out = subprocess.run(['ndisasm','-b16','-o',str(org),'-'],input=chunk,capture_output=True).stdout.decode()
    return out.splitlines()
p = start
while p < end:
    q = p
    while q < end and not (d[q+HDR]==0xCD and d[q+HDR+1] in (0x3D,0x3E,0x3F)): q += 1
    for l in nd(d[p+HDR:q+HDR], p):
        m = __import__('re').search(r'mov (?:di|si),0x([0-9a-f]{4})$', l)
        if m and DSB is not None:
            a = int(m.group(1),16); b = d[DSB+a:DSB+a+4]
            if len(b) == 4 and 0x70 < b[3] < 0x98:
                man = ((b[2] | 0x80) << 16) | (b[1] << 8) | b[0]
                v = man / float(1 << 24) * 2.0 ** (b[3] - 128) * (-1 if b[2] & 0x80 else 1)
                l += '    ; MBF const %g' % v
        print(l)
    if q >= end: break
    kind = d[q+HDR+1]; fn = d[q+HDR+2]; p = q+3
    extra = ''
    if kind == 0x3F and fn == 0x58:
        extra = ' GOSUB %04X' % struct.unpack_from('<H',d,p+HDR)[0]; p += 2
    elif kind == 0x3F and fn in (0x5D, 0x5E):
        n = d[p+HDR]; tg = struct.unpack_from('<%dH'%n,d,p+1+HDR)
        extra = (' ON-GOTO [' if fn == 0x5D else ' ON-GOSUB [') + ' '.join('%04X'%t for t in tg) + ']'; p += 1+2*n
    FLOAT = {0x57:'FAC=CSNG(bx)',0x71:'tmp[%02X]=FAC',0x75:'bx=CINT([si])',0x77:'bx=CINT(FAC)',
             0x7B:'[di]=[si]',0x7D:'[di]=FAC',0x7F:'FAC=[di]+[si]',0x81:'FAC=[di]+FAC',0x85:'FAC=tmp[%02X]+FAC',
             0x8B:'FAC=[si]/FAC',0x8D:'FAC=tmp[%02X]/FAC',0x8F:'FAC=[di]*[si]',0x91:'FAC=FAC*[di]',0x95:'FAC=tmp[%02X]*FAC',
             0x97:'FAC=[si]-[di]',0x87:'FAC=[si]/[di]',0x89:'FAC=FAC/[di]',0x9B:'FAC=[si]-FAC',0xA5:'cmp tmp[%02X],FAC',0xA7:'test sign [si]',0xAD:'FAC=FAC*2^%d',0x99:'FAC=FAC-[di]',0x9D:'FAC=tmp[%02X]-FAC',0x9F:'cmp [si],[di]',0xA1:'cmp FAC,[di]'}
    if kind == 0x3F and fn in (0x29,0x2A,0x71,0x72,0x85,0x86,0x8D,0x8E,0x95,0x96,0x9D,0x9E,0xA5,0xA6,0xAD):
        t = d[p+HDR]; p += 1
        extra = ' ' + (FLOAT.get(fn, 'tmp%02X') % t if '%' in FLOAT.get(fn,'%02X') else FLOAT[fn])
    elif kind == 0x3F and fn in FLOAT:
        extra = ' ' + FLOAT[fn]
    if kind == 0x3D and fn == 0x00:
        extra = ' CALL USERLIB %04X' % struct.unpack_from('<H',d,p+HDR)[0]; p += 2
        if d[p+HDR:p+HDR+3] == b'\x1e\x07\xfc': p += 3
    print('%08X  RT%02X_%02X%s' % (q, kind, fn, extra))


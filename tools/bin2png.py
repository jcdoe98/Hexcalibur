#!/usr/bin/env python3
"""
Turn Sword of Aragon's picture files (CITY.BIN, FEATURE.BIN, LOGO.BIN, MAGIC.BIN, UNIT.BIN)
into PNG files. Reads your own copy of the game; needs only Python 3 (no extra packages).

    python3 bin2png.py GAME_DIR OUT_DIR [--cga] [--scale N]

Writes one PNG per picture (transparent background), a contact sheet per file, and for
UNIT.BIN every unit picture in each of the four colour schemes. The format is described in
docs/IMAGES.md.
"""
import os
import struct
import sys
import zlib

EGA = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0), (170, 0, 170),
       (170, 85, 0), (170, 170, 170), (85, 85, 85), (85, 85, 255), (85, 255, 85),
       (85, 255, 255), (255, 85, 85), (255, 85, 255), (255, 255, 85), (255, 255, 255)]
CGA = [(0, 0, 0), (85, 255, 255), (255, 85, 255), (255, 255, 255)]   # mode 4, palette 1


def bsave_data(path):
    b = open(path, 'rb').read()
    if b[0] != 0xFD:
        raise ValueError(path + ' is not a BSAVE file')
    return b[7:7 + struct.unpack_from('<H', b, 5)[0]]


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [None] * (w * h)          # None = transparent

    def put(self, x, y, rgb):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = rgb

    def paste(self, other, ox, oy):
        for y in range(other.h):
            for x in range(other.w):
                p = other.px[y * other.w + x]
                if p is not None:
                    self.put(ox + x, oy + y, p)

    def save(self, path, scale=1, bg=None):
        rows = []
        for y in range(self.h * scale):
            row = bytearray(b'\0')
            for x in range(self.w * scale):
                p = self.px[(y // scale) * self.w + x // scale]
                if p is None:
                    row += bytes(bg + (255,)) if bg else b'\0\0\0\0'
                else:
                    row += bytes(p + (255,))
            rows.append(bytes(row))

        def chunk(t, data):
            c = struct.pack('>I', len(data)) + t + data
            return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
        png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', self.w * scale, self.h * scale, 8, 6, 0, 0, 0))
        png += chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
        open(path, 'wb').write(png)


def picture(d, off):
    """(x offset, y offset, width in bytes, height, pixel data) of the picture at off"""
    x, y, wb, h = struct.unpack_from('<hhhh', d, off)
    return x, y, wb, h, d[off + 8: off + 8 + wb * h * 2]


def draw(canvas, d, off, ox, oy, col_a, col_b, cga):
    """Blit one picture: byte 0 of each pair selects colour A, byte 1 colour B, both A XOR B,
       neither = transparent (the WINDOW library's sprite routine, 0666:0D8Eh)."""
    x, y, wb, h, data = picture(d, off)
    for r in range(h):
        for c in range(wb):
            a, b = data[(r * wb + c) * 2], data[(r * wb + c) * 2 + 1]
            for k in range(8):
                ba, bb = (a >> (7 - k)) & 1, (b >> (7 - k)) & 1
                if not (ba or bb):
                    continue
                if cga:   # colours are 2-bit patterns, 4 pixels to a byte
                    sh = 6 - 2 * ((x + c * 8 + k) % 4)
                    v = (((col_b >> sh) & 3) if bb else 0) ^ (((col_a >> sh) & 3) if ba else 0)
                    rgb = CGA[v]
                else:     # EGA: the low nibble is the colour
                    v = ((col_b & 15) if bb else 0) ^ ((col_a & 15) if ba else 0)
                    rgb = EGA[v]
                canvas.put(ox + x + c * 8 + k, oy + y + r, rgb)


def simple_file(d, cga):
    """CITY, FEATURE, LOGO, MAGIC: word count, then 8-byte entries from offset 8:
       picture offset, Hercules colours (2 bytes), CGA colours, EGA/Tandy colours."""
    n = struct.unpack_from('<H', d, 0)[0]
    out = []
    for i in range(1, n + 1):
        off = struct.unpack_from('<H', d, 8 * i)[0]
        cols = d[8 * i + 2: 8 * i + 8]
        a, b = (cols[2], cols[3]) if cga else (cols[4], cols[5])
        x, y, wb, h, _ = picture(d, off)
        cv = Canvas(max(1, wb * 8 + max(0, x)), max(1, h + max(0, y)))
        draw(cv, d, off, -min(0, x), -min(0, y), a, b, cga)
        out.append(cv)
    return out


def unit_pictures(d, scheme, cga):
    """UNIT.BIN: word count, word colour-table offset; 8-byte entries from offset 8:
       body, second layer, shield table, weapon table. Each picture is drawn with its
       shield and weapon choice 1 so every part shows; see IMAGES.md for the flag bits."""
    n, ctab = struct.unpack_from('<HH', d, 0)
    base = ctab + (0x20 if cga else 0x40) + scheme * 8
    cols = [(d[base + 2 * i], d[base + 2 * i + 1]) for i in range(4)]
    out = []
    for p in range(1, n + 1):
        w0, w1, w2, w3 = struct.unpack_from('<HHHH', d, p * 8)
        cv = Canvas(34, 34)
        draw(cv, d, w0, 0, 0, *cols[0], cga)
        draw(cv, d, w1, 0, 0, *cols[1], cga)
        draw(cv, d, struct.unpack_from('<H', d, w2)[0], 0, 0, *cols[2], cga)
        draw(cv, d, struct.unpack_from('<H', d, w3)[0], 0, 0, *cols[3], cga)
        out.append(cv)
    return out


def sheet(pics, per_row=14, pad=2):
    w = max(p.w for p in pics) + pad
    h = max(p.h for p in pics) + pad
    rows = (len(pics) + per_row - 1) // per_row
    sh = Canvas(min(len(pics), per_row) * w, rows * h)
    for i, p in enumerate(pics):
        sh.paste(p, (i % per_row) * w + 1, (i // per_row) * h + 1)
    return sh


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    game, out = argv[1], argv[2]
    cga = '--cga' in argv
    scale = int(argv[argv.index('--scale') + 1]) if '--scale' in argv else 3
    os.makedirs(out, exist_ok=True)
    tag = 'cga' if cga else 'ega'
    bg = (48, 48, 72)
    for name in ('CITY', 'FEATURE', 'LOGO', 'MAGIC'):
        path = next((os.path.join(game, f) for f in (name + '.BIN', name + '.bin') if os.path.exists(os.path.join(game, f))), None)
        if not path:
            print('missing', name + '.BIN')
            continue
        pics = simple_file(bsave_data(path), cga)
        for i, p in enumerate(pics, 1):
            p.save(os.path.join(out, '%s_%02d_%s.png' % (name.lower(), i, tag)), scale)
        sheet(pics, 14 if name != 'LOGO' else 3).save(os.path.join(out, '%s_sheet_%s.png' % (name.lower(), tag)), scale, bg)
        print(name, len(pics), 'pictures')
    path = next((os.path.join(game, f) for f in ('UNIT.BIN', 'UNIT.bin') if os.path.exists(os.path.join(game, f))), None)
    if path:
        d = bsave_data(path)
        allp = []
        for s in range(4):
            pics = unit_pictures(d, s, cga)
            for i, p in enumerate(pics, 1):
                p.save(os.path.join(out, 'unit_%02d_scheme%d_%s.png' % (i, s, tag)), scale)
            allp += pics
        sheet(allp, 14).save(os.path.join(out, 'unit_sheet_%s.png' % tag), scale, bg)
        print('UNIT', len(allp) // 4, 'pictures x 4 colour schemes')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))

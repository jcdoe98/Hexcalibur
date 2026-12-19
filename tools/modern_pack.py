#!/usr/bin/env python3
"""
Make the modern map's art pack: PNGs in, the game's PAM files out.

    python3 modern_pack.py PICKS_DIR GAME_DIR/modern

PICKS_DIR holds the chosen art as feature_NN.png (a FEATURE.BIN picture's replacement,
RGBA, at twice the original's size; city pictures without their name plate) and
tex_NAME.png (64 x 64 tiling ground: grass, water, highland, road, trail, sand) and
unit_NN.png (a UNIT.BIN picture's replacement by class, e.g. 11-15 the rulers). Only
the files present are used; the game draws the original for anything missing.
Needs Pillow. The art is made from your own copy of the game, so keep it with your
game files, not in this repository.
"""
import os
import sys
from PIL import Image


def write_pam(im, path):
    im = im.convert('RGBA')
    with open(path, 'wb') as f:
        f.write(b'P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' % im.size)
        f.write(im.tobytes())


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    n = 0
    for name in sorted(os.listdir(src)):
        stem, ext = os.path.splitext(name)
        if ext.lower() != '.png' or not stem.startswith(('feature_', 'tex_', 'unit_')):
            continue
        write_pam(Image.open(os.path.join(src, name)), os.path.join(out, stem + '.pam'))
        n += 1
    print('%d files into %s' % (n, out))


if __name__ == '__main__':
    main()

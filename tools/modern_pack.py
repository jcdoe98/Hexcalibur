#!/usr/bin/env python3
"""
The modern map's art: PNGs in, the game's PAM files out.

    python3 tools/modern_pack.py PICKS_DIR GAME_DIR/modern

PICKS_DIR holds feature_NN.png (RGBA, the original FEATURE picture's box at 2x) and
unit_NN.png (a UNIT picture's replacement by class, e.g. 11-15 the rulers) and
tex_sand.png (a tiling texture that fills the sand patches).
Needs Pillow. The art is made from your own copy of the game: keep it with your game
files, not in this repository.
"""
import os
import sys
from PIL import Image

if len(sys.argv) != 3:
    sys.exit(__doc__)
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
n = 0
for name in sorted(os.listdir(src)):
    stem, ext = os.path.splitext(name)
    if ext.lower() != '.png' or not stem.startswith(('feature_', 'unit_', 'tex_')):
        continue
    im = Image.open(os.path.join(src, name)).convert('RGBA')
    with open(os.path.join(out, stem + '.pam'), 'wb') as f:
        f.write(b'P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' % im.size)
        f.write(im.tobytes())
    n += 1
print('%d files into %s' % (n, out))

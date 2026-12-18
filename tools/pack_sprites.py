# Packs tools/sprites_full.h into src/sigmon_sprites.h.
# Each 32x32 frame is a run of pixels in reading order, each pixel 0 outside, 1 body, 2 line.
# Frames 2 and 3 store only how they differ from frame 1. One byte per run:
# top 2 bits are the value, low 6 bits are the run length minus 1.
# Run: python3 tools/pack_sprites.py tools/sprites_full.h src/sigmon_sprites.h
import re, sys
src = open(sys.argv[1]).read()
def arr(name):
    i = src.index('static const uint32_t %s[' % name); j = src.index('};', i)
    return [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', src[i:j])]
names = re.findall(r'/\* (\S+) \*/ \{\{0x', src[:src.index('static const uint32_t sm_shape')])
sp, sh = arr('sm_sprite'), arr('sm_shape')
n = len(names); assert len(sp) == n * 96 and len(sh) == n * 96
def img(k):
    out = []
    for r in range(32):
        for c in range(32):
            b = 1 << (31 - c)
            e = (sp[k*32+r] & b) != 0; s = (sh[k*32+r] & b) != 0
            assert s or not e
            out.append(2 if e else (1 if s else 0))
    return out
def rle(seq):
    out = []; i = 0
    while i < len(seq):
        v = seq[i]; j = i
        while j < len(seq) and seq[j] == v and j - i < 64: j += 1
        out.append((v << 6) | (j - i - 1)); i = j
    return out
data, offs = [], []
for t in range(n):
    base = img(t*3); row = []
    for f in range(3):
        im = img(t*3+f)
        seq = im if f == 0 else [(a - b) % 3 for a, b in zip(im, base)]
        row.append(len(data)); data += rle(seq)
    offs.append(row)
assert len(data) < 65536
out = ['/* Made by tools/pack_sprites.py from tools/sprites_full.h. Original art. */',
       '#ifndef SIGMON_SPRITES_H', '#define SIGMON_SPRITES_H', '#include <stdint.h>',
       f'#define SM_SPRITE_TYPES ({n})',
       '/* packed frames: see tools/pack_sprites.py. One byte per run of pixels in reading order:',
       '   top 2 bits 0 outside, 1 body, 2 line; low 6 bits the run length minus 1.',
       '   Frames 2 and 3 hold (frame - frame 1) mod 3. */',
       f'static const uint8_t sm_spr_data[{len(data)}] = {{']
for i in range(0, len(data), 24):
    out.append('    ' + ','.join(f'0x{b:02X}' for b in data[i:i+24]) + ',')
out.append('};')
out.append(f'static const uint16_t sm_spr_off[{n}][3] = {{')
for nm, r in zip(names, offs):
    out.append(f'    /* {nm} */ {{{r[0]}U, {r[1]}U, {r[2]}U}},')
out.append('};')
out.append('#endif')
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
print(n, 'beasts,', len(data), 'bytes packed, was', n*3*32*4*2)

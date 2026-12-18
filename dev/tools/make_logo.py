# makes new/p5a_logo.c: the BEACON BUDDIES title letters, one bit a pixel.
# 0.9.4: chunky rounded letters. The O of BEACON isn't a letter at all, it's a big eyeball, and each D
# of BUDDIES has room for a small one. The eyes are drawn by the game; only the letters are here.
# Original lettering drawn for this game.
# Run: python3 tools/make_logo.py   (writes new/p5a_logo.c)
import os
TOP_H, BOT_H = 17, 15

def rr(w, h, r, corners):
    """a box with round corners: top left, top right, bottom right, bottom left"""
    out = set()
    for y in range(h):
        for x in range(w):
            ok = True
            for k, (cx, cy, dx, dy) in enumerate([(r, r, -1, -1), (w-1-r, r, 1, -1), (w-1-r, h-1-r, 1, 1), (r, h-1-r, -1, 1)]):
                ax, ay = (x-cx)*dx, (y-cy)*dy
                if corners[k] == '1' and ax > 0 and ay > 0 and ax*ax + ay*ay > r*r + .4*r: ok = False
            if ok: out.add((x, y))
    return out
def off(c, dx, dy): return {(x+dx, y+dy) for x, y in c}
def box(x, y, w, h): return {(i, j) for i in range(x, x+w) for j in range(y, y+h)}
def glyph(ch, w, h, sw, bh, r):
    hole = lambda x, y, a, b, c: off(rr(a, b, min(1, (min(a, b)-1)//2), c), x, y)
    top = (h-3*bh)//2; bot = h-3*bh-top; my = bh+top; n = w-2*sw
    if ch == 'B':
        o = rr(w, h, r, '0110') - {(w-1, my+bh//2), (w-1, my+bh//2-1+(bh % 2)), (0, 0)}
        return o - hole(sw, bh, n, top, '0110') - hole(sw, my+bh, n, bot, '0110')
    if ch == 'E': return rr(w, h, r, '1001') - box(sw, bh, w, top) - box(sw, my+bh, w, bot) - box(w-2, my, 2, bh)
    if ch == 'A':
        t = int(h*.36)
        return rr(w, h, r, '1100') - hole(sw, bh, n, t-bh+3, '1100') - box(sw, t+3+max(2, bh-1), n, h)
    if ch == 'C':
        g = max(3, h-2*(bh+3))
        return rr(w, h, r, '1111') - hole(sw, bh, n, h-2*bh, '1111') - box(sw+1, (h-g)//2, w, g)
    if ch == 'N':
        q = sw-1 if n < 5 else sw
        o = box(0, 0, q, h) | box(w-q, 0, q, h); n = w-2*q
        return o | {(q+x, y) for y in range(h) for x in range(n) if abs(x - (-1.0+(n+1.0)*y/(h-1))) <= 1.55}
    if ch == 'U': return rr(w, h, r, '0011') - hole(sw, -3, n, h-bh+3, '1111')
    if ch == 'I': return box(0, 0, w, h)
    if ch == 'S':
        o = rr(w, h, r, '1111') - box(sw, bh, w, top) - box(0, my+bh, w-sw, bot)
        return o | box(w-sw, bh, sw, 1) | box(0, my+bh+bot-1, sw, 1) if top >= 4 else o
    if ch == 'D': return rr(w, h, 7, '0110') - off(rr(w-7, h-4, 5, '0110'), 4, 2)   # wide open, for its eye

GAP = 2; O_W = 21
top = [(c, O_W if c == 'O' else 16) for c in "BEACON"]
bot = [(c, {'D': 18, 'I': 5}.get(c, 15)) for c in "BUDDIES"]
def place(word):
    w = sum(a for _, a in word) + GAP*(len(word)-1); x = (128-w)//2; out = []
    for _, a in word: out.append(x); x += a + GAP
    return out
tx, bx = place(top), place(bot)
rows = []
for (c, w), h in [(p, TOP_H) for p in top] + [(p, BOT_H) for p in bot]:
    g = set() if c == 'O' else glyph(c, w, h, 6 if h == TOP_H else 5, 4 if h == TOP_H else 3, 4 if h == TOP_H else 5)
    rows.append((c, [sum(1 << x for x in range(w) if (x, y) in g) for y in range(h)] + [0]*(TOP_H-h)))
fmt = lambda v: ', '.join(str(a) for a in v)
out = ['/* ------------------------------------------------------------------ */',
       '/* the title letters                                                   */',
       '/* ------------------------------------------------------------------ */', '',
       '/* made by tools/make_logo.py. Original lettering, one bit a pixel: bit 0 is the left of a letter.',
       "   BEACON's O is left empty, because it's an eye. */",
       '#define LOGO_PARTS (13U)   /* B E A C O N, then B U D D I E S */', '#define LOGO_TOP_PARTS (6U)',
       '#define LOGO_O (4U)        /* the letter that is an eye */',
       '#define LOGO_D1 (8U)       /* and the two with small ones in them */', '#define LOGO_D2 (9U)',
       '#define LOGO_H (%d)' % TOP_H,
       'static const uint8_t s_logo_x[LOGO_PARTS] = {%s};' % fmt(tx+bx),
       'static const uint8_t s_logo_w[LOGO_PARTS] = {%s};' % fmt([w for _, w in top+bot]),
       'static const uint32_t s_logo[LOGO_PARTS][LOGO_H] = {']
for c, r in rows: out.append('    {' + ', '.join('0x%05XU' % v for v in r) + '},   /* %s */' % c)
out += ['};', '']
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'new', 'p5a_logo.c'), 'w').write('\n'.join(out))
print(tx, bx)

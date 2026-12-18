# makes new/p5b_learn_data.c from tools/learn_data.py
import re, sys, os
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
from learn_data import L
root = os.path.dirname(here)
src = open(os.path.join(root, 'new/p1_top.c')).read()
names = re.findall(r'\{"([A-Z]+)", "[^"]*", [A-Z_]+, [A-Z_]+, -?\d+\}', src)
assert set(names) == set(L), set(names) ^ set(L)
def c(s): return '"' + s.upper().replace('\\', '\\\\').replace('"', '\\"') + '"'
out = ['/* ------------------------------------------------------------------ */',
       '/* learn: what each signal really is                                   */',
       '/* ------------------------------------------------------------------ */', '',
       '/* made by tools/make_learn.py from tools/learn_data.py: what it is, and how the POOM knew */',
       'static const char *const s_learn[SM_TYPES][2] = {']
for n in names:
    a, b = L[n]
    out.append('    {%s,\n     %s},' % (c(a), c(b)))
out.append('};')
open(os.path.join(root, 'new/p5b_learn_data.c'), 'w').write('\n'.join(out) + '\n')

"""films_cmp.py BASE B [TAG ...]: compares the whole-film traces films4.py kept (rec<tag>_<name>_<1|2>_trace.txt) of build B
with those of build BASE, without playing anything: each of B's runs with BASE's run 1 and run 2, plus BASE with itself
and B with itself (the runs' own noise). TAGs default to all five recordings. Prints per pair each field's first
differing tick (and on how many ticks), as films4.py does."""
import os, sys, collections
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
sys.path.insert(0, H + r'\scripts'); import determinism as d
a, b = sys.argv[1:3]
tags = sys.argv[3:] or ['01b', '08a', '06b', '03b', '04b']

def fields(t, u):
    first, count = {}, collections.Counter()
    for k in sorted(set(t) & set(u)):
        x, y = t[k], u[k]
        for f in ['state'] + sorted(set(x['pools']) | set(y['pools'])):
            if (x[f] != y[f]) if f == 'state' else (x['pools'].get(f) != y['pools'].get(f)):
                first.setdefault(f, k); count[f] += 1
    return sorted(((f, first[f], count[f]) for f in first), key=lambda e: e[1])

for tag in tags:
    tr = {}
    for n in (a, b):
        for j in (1, 2):
            p = S + r'\rec%s_%s_%d_trace.txt' % (tag, n, j)
            if os.path.exists(p): tr[n, j] = d.load_trace(p)
    print('== %s' % tag, flush=True)
    for x, y in (((a, 1), (a, 2)), ((b, 1), (b, 2)), ((a, 1), (b, 1)), ((a, 2), (b, 1)), ((a, 1), (b, 2)), ((a, 2), (b, 2))):
        if x not in tr or y not in tr: continue
        f = fields(tr[x], tr[y])
        print('  %-40s %6d/%-6d ticks  %s' % ('%s %d with %s %d' % (y[0], y[1], x[0], x[1]), len(tr[x]), len(tr[y]),
                                           'identical on the state and every pool' if not f else ''), flush=True)
        for name, t, c in f[:10]: print('      %-28s from tick %6d on %6d ticks' % (name, t, c), flush=True)

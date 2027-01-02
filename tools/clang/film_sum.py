"""film_sum.py BASE B [TAG ...]: from the traces films4.py kept (rec<tag>_<name>_1_trace.txt), the state's first differing tick
and how many ticks differ, then every pool that differs (first tick, ticks), B's run 1 against BASE's run 1. TAGs default
to all five recordings. (films4.py and films_cmp.py print only the first ten fields; the state can be past them.)"""
import os, sys
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
sys.path.insert(0, r'G:\RecompProjects\Halo-2-Classic\scripts'); import determinism as d
base, b = sys.argv[1:3]
for tag in sys.argv[3:] or ['01b', '08a', '06b', '03b', '04b']:
    pa, pb = S + r'\rec%s_%s_1_trace.txt' % (tag, base), S + r'\rec%s_%s_1_trace.txt' % (tag, b)
    if not (os.path.exists(pa) and os.path.exists(pb)): print(tag, 'no traces'); continue
    x, y = d.load_trace(pa), d.load_trace(pb); ks = sorted(set(x) & set(y))
    st = [k for k in ks if x[k]['state'] != y[k]['state']]
    pools = {}
    for k in ks:
        for f in set(x[k]['pools']) | set(y[k]['pools']):
            if x[k]['pools'].get(f) != y[k]['pools'].get(f): pools.setdefault(f, [k, 0])[1] += 1
    print('%s: %d/%d ticks; state %s' % (tag, len(y), len(x), ('from %d on %d ticks' % (st[0], len(st))) if st else 'identical'))
    for f, (t, c) in sorted(pools.items(), key=lambda e: e[1][0]): print('    %-32s from %6d on %6d ticks' % (f, t, c))
    sys.stdout.flush()

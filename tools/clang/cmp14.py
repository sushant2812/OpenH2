import sys, collections
sys.path.insert(0, r'G:\RecompProjects\Halo-2-Classic\scripts'); import determinism as d
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
a = d.load_trace(sys.argv[1]); r = d.load_trace(sys.argv[2] if len(sys.argv) > 2 else S + r'\bisect13_reference_trace.txt')
cnt = collections.Counter(); first = {}
ticks = sorted(set(a) & set(r))
for t in ticks:
    x, y = a[t], r[t]
    if x['state'] != y['state']:
        cnt['state'] += 1; first.setdefault('state', t)
    for k in set(x['pools']) | set(y['pools']):
        if x['pools'].get(k) != y['pools'].get(k):
            cnt[k] += 1; first.setdefault(k, t)
print('ticks compared', len(ticks), ticks[0], ticks[-1])
for k, n in cnt.most_common(): print('%-30s %5d ticks, first %d' % (k, n, first[k]))

"""films4.py A B [REC ...]: the whole film of each recording (default all five) four at once - H2C_A_test.exe, B, A, B side by
side - and each pair of runs compared on the state and every pool: A with A and B with B (the runs' own noise: what
differs there differs whatever is built), then B with A. Traces kept as rec<tag>_<A|B>_<1|2>_trace.txt. Env FILM_STOP:
a stop tick instead of the whole film. Prints per pair each field's first differing tick (and on how many ticks)."""
import os, sys, subprocess, shutil, collections
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
sys.path.insert(0, H + r'\scripts'); import determinism as d
a, b = sys.argv[1:3]
recs = sys.argv[3:] or ['01b_spacestation_easy', '08a_deltacliffs_easy', '06b_floodzone_easy', '03b_newmombasa_easy', '04b_floodlab_heroic']
stop = os.environ.get('FILM_STOP')

def fields(t, u):
    first, count = {}, collections.Counter()
    for k in sorted(set(t) & set(u)):
        x, y = t[k], u[k]
        for f in ['state'] + sorted(set(x['pools']) | set(y['pools'])):
            if (x[f] != y[f]) if f == 'state' else (x['pools'].get(f) != y['pools'].get(f)):
                first.setdefault(f, k); count[f] += 1
    return sorted(((f, first[f], count[f]) for f in first), key=lambda e: e[1])

for rec in recs:
    out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    if any(l.startswith(('h2c', 'halo', 'h2classic', 'h2content', 'h2mobile')) for l in out.splitlines()): sys.exit('a game is running')
    if os.path.exists(S + r'\bisect17.stop'): sys.exit('bisect17.stop found')
    tag = rec.split('_')[0]
    args = [sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py', rec,
            '--exes', ','.join('H2C_%s_test.exe' % n for n in (a, b, a, b)), '--conditions', 'fast,fast,fast,fast', '--parallel']
    if stop: args += ['--stop', stop]
    r = subprocess.run(args, cwd=H, capture_output=True, text=True)
    print('== %s' % rec, flush=True)
    print('\n'.join('  ' + l.strip() for l in r.stdout.splitlines() if ' ticks ' in l or 'alongside' in l or 'FAILED' in l), flush=True)
    tr = {}
    for i, (n, j) in enumerate(((a, 1), (b, 1), (a, 2), (b, 2)), 1):
        src = H + r'\launcher\autotest\determinism\%s\%d_fast' % (rec, i)
        if not os.path.exists(src + r'\trace.txt'): print('  run %d left no trace' % i); continue
        shutil.copy(src + r'\trace.txt', S + r'\rec%s_%s_%d_trace.txt' % (tag, n, j))
        shutil.copy(src + r'\log.txt', S + r'\rec%s_%s_%d_log.txt' % (tag, n, j))
        tr[i] = d.load_trace(src + r'\trace.txt')
    for x, y, what in ((1, 3, '%s with %s' % (a, a)), (2, 4, '%s with %s' % (b, b)), (1, 2, '%s with %s' % (b, a)), (3, 4, '%s with %s (2nd runs)' % (b, a))):
        if x not in tr or y not in tr: continue
        f = fields(tr[x], tr[y])
        print('  %-34s %6d/%-6d ticks  %s' % (what, len(tr[x]), len(tr[y]), 'identical on the state and every pool' if not f else ''), flush=True)
        for name, t, c in f[:10]: print('      %-28s from tick %6d on %6d ticks' % (name, t, c), flush=True)

"""film2.py REC NAME [AGAINST]: the whole film REC (a recording name such as 03b_newmombasa_easy) twice side by side (H2C_NAME_test.exe), trace kept as newrec_NAME_trace.txt
and the game log as NAME_log.txt; then each trace field compared with newrec_AGAINST_trace.txt."""
import subprocess, sys, shutil, collections
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
rec = sys.argv[1]; name = sys.argv[2]; against = sys.argv[3] if len(sys.argv) > 3 else None
tag = rec.split('_')[0]
out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
if any(l.startswith(('h2c', 'halo', 'h2classic', 'h2content')) for l in out.splitlines()): sys.exit('a game is running')
sys.path.insert(0, H + r'\scripts'); import determinism as d
r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                    rec, '--exe', 'H2C_%s_test.exe' % name, '--conditions', 'fast,fast', '--parallel'],
                   cwd=H, capture_output=True, text=True)
print('\n'.join(l for l in r.stdout.splitlines() if 'ticks' in l or 'against' in l or 'DETERMIN' in l or 'OUT OF STEP' in l), flush=True)
run1 = H + r'\launcher\autotest\determinism\%s\1_fast' % rec
shutil.copy(run1 + r'\trace.txt', S + r'\rec%s_%s_trace.txt' % (tag, name))
shutil.copy(run1 + r'\log.txt', S + r'\rec%s_%s_log.txt' % (tag, name))
if against:
    a = d.load_trace(S + r'\rec%s_%s_trace.txt' % (tag, against)); b = d.load_trace(S + r'\rec%s_%s_trace.txt' % (tag, name))
    common = sorted(set(a) & set(b)); first = {}; count = collections.Counter()
    for t in common:
        flat = lambda e: dict([(k, e.get(k)) for k in ('state', 'sclock')] + [('pool ' + n, h) for n, h in e.get('pools', {}).items()])
        x, y = flat(a[t]), flat(b[t])
        for k in set(x) | set(y):
            if x.get(k) != y.get(k): count[k] += 1; first.setdefault(k, t)
    print('ticks compared', len(common), '(%s %d, %s %d)' % (against, len(a), name, len(b)))
    for k in sorted(first, key=lambda k: first[k]): print('  %-28s differs from tick %6d on %6d ticks' % (k, first[k], count[k]))
    if not first: print('  identical on every tick (the look line, which holds a code address, left out)')

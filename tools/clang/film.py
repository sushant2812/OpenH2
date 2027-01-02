"""film.py NAME [AGAINST]: the whole 01b film twice side by side (H2C_NAME_test.exe), trace kept as newrec_NAME_trace.txt
and the game log as NAME_log.txt (env FILM_STOP: only up to that tick); then each trace field compared with newrec_AGAINST_trace.txt."""
import subprocess, sys, shutil, collections, os
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
name = sys.argv[1]; against = sys.argv[2] if len(sys.argv) > 2 else None
out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
if any(l.startswith(('h2c', 'halo', 'h2classic', 'h2content')) for l in out.splitlines()): sys.exit('a game is running')
sys.path.insert(0, H + r'\scripts'); import determinism as d
r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                    '01b_spacestation_easy', '--exe', 'H2C_%s_test.exe' % name, '--conditions', 'fast,fast', '--parallel'] + (['--stop', os.environ['FILM_STOP']] if os.environ.get('FILM_STOP') else []),
                   cwd=H, capture_output=True, text=True)
print('\n'.join(l for l in r.stdout.splitlines() if 'ticks' in l or 'against' in l or 'DETERMIN' in l or 'OUT OF STEP' in l), flush=True)
run1 = H + r'\launcher\autotest\determinism\01b_spacestation_easy\1_fast'
shutil.copy(run1 + r'\trace.txt', S + r'\newrec_%s_trace.txt' % name)
shutil.copy(run1 + r'\log.txt', S + r'\%s_log.txt' % name)
if against:
    a = d.load_trace(S + r'\newrec_%s_trace.txt' % against); b = d.load_trace(S + r'\newrec_%s_trace.txt' % name)
    common = sorted(set(a) & set(b)); first = {}; count = collections.Counter()
    for t in common:
        flat = lambda e: dict([(k, e.get(k)) for k in ('state', 'sclock')] + [('pool ' + n, h) for n, h in e.get('pools', {}).items()])
        x, y = flat(a[t]), flat(b[t])
        for k in set(x) | set(y):
            if x.get(k) != y.get(k): count[k] += 1; first.setdefault(k, t)
    print('ticks compared', len(common), '(%s %d, %s %d)' % (against, len(a), name, len(b)))
    for k in sorted(first, key=lambda k: first[k]): print('  %-28s differs from tick %6d on %6d ticks' % (k, first[k], count[k]))
    if not first: print('  identical on every tick (the look line, which holds a code address, left out)')

"""one8.py: clang26 + each of the 8 actor-only files alone (mix14_link), replayed to tick STOP side by side;
each trace compared with clang26m's. Log: one8.log"""
import subprocess, sys, os, time, collections, shutil
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
SW = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
H = r'G:\RecompProjects\Halo-2-Classic'
STOP = 5100
sys.path.insert(0, H + r'\scripts'); import determinism as d
ref = d.load_trace(S + r'\newrec_clang26m_trace.txt', upto=STOP)
FILES = ['collision_queries.obj', 'actor_lifecycle.obj', 'actor_path_planning.obj', 'firing_position_ownership.obj',
         'path.obj', 'weapons.obj', 'vehicles.obj', 'units.obj']
l26 = [l.strip() for l in open(S + r'\lists\list26.txt') if l.strip()]
def log(*a):
    line = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a); print(line, flush=True)
    open(S + r'\one8.log', 'a').write(line + '\n')
for f in FILES:
    out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    if any(l.startswith(('h2c', 'halo', 'h2classic', 'h2content')) for l in out.splitlines()): log('a game is running: stopping'); sys.exit(2)
    open(S + r'\one8_list.txt', 'w', newline='\n').write('\n'.join(sorted(set(l26) | {f})) + '\n')
    r = subprocess.run(['wsl', 'sh', SW + '/mix14_link.sh', SW + '/one8_list.txt', 'clangone'], capture_output=True, text=True)
    if 'linked' not in r.stdout: log('LINK FAILED', f, r.stdout[-400:]); sys.exit(1)
    r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                        '01b_spacestation_easy', '--exe', 'H2C_clangone_test.exe', '--conditions', 'fast,fast', '--stop', str(STOP), '--parallel'],
                       cwd=H, capture_output=True, text=True)
    t1 = H + r'\launcher\autotest\determinism\01b_spacestation_easy\1_fast\trace.txt'
    if not os.path.exists(t1): log('NO RUN', f); continue
    shutil.copy(t1, S + r'\one8_%s_trace.txt' % f[:-4])
    a = d.load_trace(t1, upto=STOP)
    same = 'identical' in r.stdout
    first = {}; cnt = collections.Counter()
    for t in sorted(set(a) & set(ref)):
        x, y = a[t], ref[t]
        if x['state'] != y['state']: cnt['state'] += 1; first.setdefault('state', t)
        for k in set(x['pools']) | set(y['pools']):
            if x['pools'].get(k) != y['pools'].get(k): cnt[k] += 1; first.setdefault(k, t)
    what = ', '.join('%s from %d (%d)' % (k, first[k], cnt[k]) for k in sorted(first, key=lambda k: first[k]))
    log('%-32s ticks %d%s  %s' % (f, max(a) if a else 0, '' if same else ' RUNS DIFFER', what or 'CLEAN'))

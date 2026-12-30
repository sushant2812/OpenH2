"""pooldig.py A B POOLS FROM TO [REC]: runs H2C_A_test.exe and H2C_B_test.exe on a recording (default 01b) to tick TO+2,
with POOLS (comma list, spaces as _) dumped word for word on ticks FROM..TO, and prints the words that differ."""
import os, sys, subprocess, shutil
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
a, b, pools, frm, to = sys.argv[1:6]; rec = sys.argv[6] if len(sys.argv) > 6 else '01b_spacestation_easy'
sys.path.insert(0, H + r'\scripts'); import determinism as d
env = dict(os.environ, H2N_REPLAY_POOLDUMP=pools, H2N_REPLAY_POOLDUMP_FROM=frm, H2N_REPLAY_POOLDUMP_TO=to)
tr = {}
for n in (a, b):
    r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py', rec,
                        '--exe', 'H2C_%s_test.exe' % n, '--conditions', 'fast,fast', '--parallel', '--stop', str(int(to) + 2)], cwd=H, env=env, capture_output=True, text=True)
    p = S + r'\pd_%s_trace.txt' % n
    shutil.copy(H + r'\launcher\autotest\determinism\%s\1_fast\trace.txt' % rec, p)
    tr[n] = d.load_trace(p)
for t in range(int(frm), int(to) + 1):
    x, y = tr[a].get(t), tr[b].get(t)
    if not x or not y: continue
    for p in x['dumps']:
        if p in y['dumps'] and x['dumps'][p] != y['dumps'][p]:
            print('tick %d:' % t); d.word_diff(p, x['dumps'][p], y['dumps'][p], print, rows=10)

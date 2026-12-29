"""pdrun.py NAME N TICKPREFIX POOL FROM TO [parallel]: relink the bisect15 test whose set has N new files and whose
result began with TICKPREFIX ('clean' for a clean one), then replay it twice to TO+2 with POOL dumped FROM..TO.
Trace copied to pd_NAME.txt; the determinism summary printed."""
import json, os, re, subprocess, sys, shutil
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
SW = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
H = r'G:\RecompProjects\Halo-2-Classic'
name, n, pre, pool, fr, to = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6]
par = len(sys.argv) > 7
res = json.load(open(S + r'\bisect15_2500.json'))
hits = [k for k, v in res.items() if v['n'] == n and ((pre == 'clean' and v['clean']) or (v['diff'] or '').startswith(pre))]
print('matching sets:', len(hits))
objs = hits[0].split(',') if hits[0] else []
L6 = [l.strip() for l in open(S + r'\list25b.txt') if l.strip()]
BASE = set(l.strip() for l in open(S + r'\lists\list24.txt') if l.strip()) & set(L6)
open(S + r'\pd_list.txt', 'w', newline='\n').write('\n'.join(sorted(set(objs) | BASE)) + '\n')
json.dump(objs, open(S + r'\pd_%s_objs.json' % name, 'w'))
r = subprocess.run(['wsl', 'sh', SW + '/mix13_link.sh', SW + '/pd_list.txt', 'clangpd'], capture_output=True, text=True)
if 'linked' not in r.stdout: sys.exit('LINK FAILED ' + r.stdout[-500:])
c = 'fast:H2N_REPLAY_POOLDUMP=%s;H2N_REPLAY_POOLDUMP_FROM=%s;H2N_REPLAY_POOLDUMP_TO=%s' % (pool, fr, to)
cmd = [sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py', '01b_spacestation_easy',
       '--exe', 'H2C_clangpd_test.exe', '--conditions', c + ',' + c, '--stop', str(int(to) + 2)] + (['--parallel'] if par else [])
r = subprocess.run(cmd, cwd=H, capture_output=True, text=True)
print('\n'.join(l for l in r.stdout.splitlines() if re.search(r'ticks|against|summary|DETERMINISTIC|deterministic|PART', l)))
shutil.copy(H + r'\launcher\autotest\determinism\01b_spacestation_easy\1_fast\trace.txt', S + r'\pd_%s.txt' % name)

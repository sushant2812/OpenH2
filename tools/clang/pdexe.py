"""pdexe.py EXE TAG POOL TICK: replay H2C_EXE_test.exe twice side by side to TICK+2 with POOL dumped at TICK;
trace copied to pd_TAG.txt"""
import subprocess, sys, shutil, re
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
H = r'G:\RecompProjects\Halo-2-Classic'
exe, tag, pool, tick = sys.argv[1:5]
c = 'fast:H2N_REPLAY_POOLDUMP=%s;H2N_REPLAY_POOLDUMP_FROM=%s;H2N_REPLAY_POOLDUMP_TO=%s' % (pool, tick, tick)
r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py', '01b_spacestation_easy',
                    '--exe', 'H2C_%s_test.exe' % exe, '--conditions', c + ',' + c, '--stop', str(int(tick) + 2), '--parallel'],
                   cwd=H, capture_output=True, text=True)
print('\n'.join(l for l in r.stdout.splitlines() if re.search(r'ticks|against|DETERMIN', l)))
shutil.copy(H + r'\launcher\autotest\determinism\01b_spacestation_easy\1_fast\trace.txt', S + r'\pd_%s.txt' % tag)

"""gb_compile.py FILE.cpp...: compile game files with upstream's GAME_BUILD branches of THAT FILE switched on, and only
those: the headers keep GAME_BUILD off (some change shared layouts: globals.h, slot_handler.h, real_math_types.h ...).
The decomp tree is not touched: each file is copied to /home/claude/gbsrc/src with its own GAME_BUILD tests renamed to
H2C_LOCAL_GAME_BUILD (defined 1 at its top), next to a copy of its generated _tu.cpp, and compiled with
clangcl_test4.py's flags. Objects go to /home/claude/clangtest_gb/obj; each one's defined and undefined names are
compared with the plain clang object in /home/claude/clangtest4/obj (GB_CMP). GB_DRIVER=clangcl_port2.py: the same on
upstream's port headers (no SDK).
GAME_BUILD's branches are upstream's: they make a compiler other than the console's give retail's results (the float
unit's unrounded values, whole bytes where retail keeps a byte in a bool, zeroed bytes retail leaves alone)."""
import os, re, sys, subprocess
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
DRIVER = os.environ.get('GB_DRIVER', 'clangcl_test4.py')   # (clangcl_port2.py: upstream's port headers, no SDK)
_argv = sys.argv; sys.argv = [DRIVER]
ns = {}; exec(open(S + '/' + DRIVER).read().split("work = []")[0].replace("os.makedirs(out + '/obj', exist_ok=True)", ''), ns)
sys.argv = _argv
root, base, level, cfg, build, FU = ns['root'], ns['base'], ns['level'], ns['cfg'], ns['build'], ns['FU']
G = '/home/claude/gbsrc'; O = os.environ.get('GB_OUT', '/home/claude/clangtest_gb') + '/obj'   # (GB_OUT: another output folder)
for d in (G + '/src', G + '/build/gen', O): os.makedirs(d, exist_ok=True)

def names(p, undef):
    r = subprocess.run(['llvm-nm', '--undefined-only' if undef else '--defined-only', p], capture_output=True, text=True).stdout
    return {l.split()[-1] for l in r.splitlines() if l.strip() and (undef or l.split()[-2] in 'TDBR')}

for cpp in sys.argv[1:]:
    n = cpp[:-4]; src = open(os.path.join(root, 'src', cpp), encoding='utf-8').read()
    if 'GAME_BUILD' not in src: print(cpp, 'has no GAME_BUILD'); continue
    k = len(re.findall(r'\bGAME_BUILD\b', src))
    local = '#define H2C_LOCAL_GAME_BUILD 1 /* tools/clang/gb_compile.py: this file\'s GAME_BUILD branches on */\n' + \
            re.sub(r'\bGAME_BUILD\b', 'H2C_LOCAL_GAME_BUILD', src)
    open(os.path.join(G, 'src', cpp), 'w', encoding='utf-8').write(local)
    tu = os.path.join(root, 'build', 'gen', n + '_tu.cpp')
    p = os.path.join(G, 'src', cpp)
    if os.path.exists(tu):
        open(os.path.join(G, 'build', 'gen', n + '_tu.cpp'), 'w').write(open(tu).read())   # (#include "../../src/X.cpp": the copy)
        p = os.path.join(G, 'build', 'gen', n + '_tu.cpp')
    fl = build.file_flags(src, cpp, cfg); whole = '--sse' if '/arch:SSE' in fl else '--whole'
    o = os.path.join(O, n + '.obj')
    r = subprocess.run(['python3', FU, whole] + base + ['-fmacro-prefix-map=' + G + '=' + root, level(fl), '-c', '-o', o, p], cwd=root, capture_output=True, text=True, timeout=1800)
    if r.returncode: print(cpp, 'FAILED', (r.stdout + r.stderr)[-600:]); continue
    a = os.path.join(os.environ.get('GB_CMP', '/home/claude/clangtest4/obj'), n + '.obj')   # (GB_CMP: the plain objects to compare names with)
    da, db = names(o, False), names(a, False); ua, ub = names(o, True), names(a, True)
    print('%s: %d GAME_BUILD tests on; defines +%s -%s; needs +%s -%s' % (cpp, k, sorted(da - db)[:4], sorted(db - da)[:4], sorted(ua - ub)[:4], sorted(ub - ua)[:4]))

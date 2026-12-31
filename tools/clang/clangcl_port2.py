"""(clangcl_port: upstream's port/compat and port/platform headers in place of the XDK's; objects in /home/claude/clangport; clangcl_port2: H2C's clangcompat (x87 math, the XDK's __m128 struct, the instruction rsqrt) and port_overrides.h in front, objects in /home/claude/clangport2)
Compile the decomp with clang (GNU driver, Microsoft layout) through upstream's float_unit.py, with upstream's flags.
Writes only under OUT. Usage: clangcl_test4.py [jobs] [file.cpp ...]   (no files: every game file)"""
import sys, os, json, subprocess, time, re
from concurrent.futures import ThreadPoolExecutor
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'; out = os.environ.get('CL_OUT', '/home/claude/clangport2')
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
FU = os.environ.get('CL_FU', '/home/claude/upfloat/port/compat/float_unit.py')
jobs = int(sys.argv[1]) if len(sys.argv) > 1 else 6
only = sys.argv[2:]
os.makedirs(out + '/obj', exist_ok=True)
sys.path.insert(0, os.path.join(root, 'tools')); import build
cfg = json.load(open(os.path.join(root, 'config', 'files.json')))
xinc = '/home/claude/sdk/xbox/include'
base = ['clang++', '--target=i686-pc-windows-msvc', '-fms-compatibility-version=13.10', '-msse', '-msse2', '-std=gnu++14',
        '-fms-extensions', '-fms-compatibility', '-fasm-blocks', '-Xclang', '-fno-wchar',
        '-fno-exceptions', '-fno-rtti', '-fcheck-new', '-fms-omit-default-lib', '-fno-stack-protector',
        '-fno-strict-aliasing', '-fwrapv', '-fno-delete-null-pointer-checks', '-fno-strict-return', '-fno-finite-loops',
        '-fmax-type-align=4', '-fno-builtin-exp2', '-fno-builtin-wcslen', '-ffp-contract=fast',
        '-mllvm', '-enable-load-in-loop-pre=false',
        '-Wno-error=address-of-temporary', '-Wno-c++11-narrowing', '-w', '-ferror-limit=30',
        '-Xclang', '-fdefault-calling-conv=fastcall', '-include', os.path.join(root, 'port/compat/msvc.h'), '-include', S + '/port_overrides.h'] + (['-include', os.environ['CL_PRE_INCLUDE']] if os.environ.get('CL_PRE_INCLUDE') else []) + [   # (CL_PRE_INCLUDE: as clangcl_test4.py, see choice_compile.sh)
        '-I' + S + '/portinc', '-I' + S + '/clangcompat', '-I' + os.path.join(root, 'port/compat'), '-I' + os.path.join(root, 'port/platform'), '-I' + os.path.join(root, 'include'), '-I' + os.path.join(root, 'src')]

def level(fl):
    u = [f.upper() for f in fl]
    # /Od files too: upstream builds every game file optimised, through the float step (it skips -O0 compiles)
    if '/O1' in u: return '-Os'
    return '-O2'

SUB = os.environ.get('CL_SRC', 'src')   # src/stubs: the stub files, as upstream builds them (objects stubs_<name>.obj)
STUBS = SUB != 'src'; STUB_FLAGS = ['/Og', '/Oi', '/Ot', '/Oy', '/Ob2', '/Gs', '/GF', '/Gr']
work = []; src = os.path.join(root, SUB)
for n in sorted(os.listdir(src)):
    if not n.endswith('.cpp') or (only and n not in only): continue
    p = os.path.join(src, n); fl = STUB_FLAGS if STUBS else build.file_flags(open(p, encoding='utf-8').read(), n, cfg)
    tu = os.path.join(root, 'build', 'gen', n[:-4] + '_tu.cpp') if not STUBS else ''
    whole = '--sse' if '/arch:SSE' in fl else '--whole'      # the console's compiler had leave to use SSE, or not
    work.append((n, tu if os.path.exists(tu) else p, level(fl), whole))

def one(w):
    n, p, lv, whole = w; o = os.path.join(out, 'obj', ('stubs_' if STUBS else '') + n[:-4] + '.obj')
    cmd = ['python3', FU, whole] + base + [lv, '-c', '-o', o, p]
    t = time.time()
    try:
        r = subprocess.run(cmd, cwd=root, capture_output=True, text=True, timeout=1800)
        return n, r.returncode, r.stdout + r.stderr, time.time() - t
    except subprocess.TimeoutExpired:
        return n, -9, 'timeout', time.time() - t

res = []; t0 = time.time()
with ThreadPoolExecutor(jobs) as ex:
    for i, x in enumerate(ex.map(one, work)):
        res.append(x)
        if i % 200 == 0: print(i, len(work), 'failed', sum(1 for r in res if r[1]), round(time.time() - t0), flush=True)
old = {}
if os.path.exists(out + '/results.json') and only:
    old = {r['name']: r for r in json.load(open(out + '/results.json'))}
for n, rc, txt, s in res: old[n] = {'name': n, 'rc': rc, 'log': txt[-6000:], 'sec': round(s, 1)}
json.dump(list(old.values()), open(out + '/results.json', 'w'))
bad = [r for r in res if r[1]]
print('done', len(res), 'failed', len(bad), round(time.time() - t0), flush=True)
c = {}
for n, rc, txt, s in bad:
    m = re.search(r'error: (.*)', txt); k = re.sub(r"'[^']*'", "'X'", m.group(1))[:110] if m else txt.strip()[:110]
    c[k] = c.get(k, 0) + 1
for k, v in sorted(c.items(), key=lambda x: -x[1])[:20]: print(v, k)
if only and len(res) <= 3:
    for n, rc, txt, s in res: print(n, rc, txt[-3000:])

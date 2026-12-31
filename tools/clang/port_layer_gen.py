"""port_layer_gen.py NAME_FILE: writes port_layer_consts.h, the API constants the layer's C++ files use that upstream's port
headers leave out (they declare only what the game itself uses). Run once when the list changes, in WSL, where the XDK
headers are: each value is read by compiling the name with clangcl_test4.py's flags (XDK headers) to LLVM text. The
written header holds only names and values; building with it needs no SDK. A constant the XDK gives as an enumerator of
a type the port headers also have (D3DRENDERSTATETYPE, D3DTEXTURESTAGESTATETYPE) is cast to it, so C++ accepts it where
that type is wanted; every other one is a plain number. NAME_FILE: one name a line (from the layer's port-build errors)."""
import sys, os, re, glob, subprocess
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
X = '/home/claude/sdk/xbox/include'
W = '/home/claude/port_layout'; os.makedirs(W, exist_ok=True)
sys.argv, args = ['port_layout.py'], sys.argv[1:]
src = open(S + '/port_layout.py', encoding='utf-8').read(); src = src[:src.index('names = set()')]
g = {'__name__': 'port_layer_gen'}; exec(compile(src, 'port_layout.py', 'exec'), g)
xflags = g['driver_flags']('clangcl_test4.py')
want = sorted(set(l.strip() for l in open(args[0]) if l.strip()))
HDR = ['#include <xtl.h>', '#include <xonline.h>', '#include <xhv.h>', '#include <d3d8.h>']
# the enum types upstream's headers declare (a constant of one of them is cast to it)
PORT_ENUMS = {'D3DRENDERSTATETYPE', 'D3DTEXTURESTAGESTATETYPE'}

keep = list(want)
for _ in range(12):
    lines = list(HDR); first = len(lines) + 1
    lines += ['extern "C" const long long V_%s = (long long)(%s);' % (n, n) for n in keep]
    cpp, ll = W + '/gen_consts.cpp', W + '/gen_consts.ll'
    open(cpp, 'w').write('\n'.join(lines) + '\n')
    r = subprocess.run(['clang++'] + xflags + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', ll, cpp], cwd=root, capture_output=True, text=True)
    if r.returncode == 0: break
    bad = {int(m.group(1)) - first for m in re.finditer(re.escape(cpp) + r':(\d+):\d+: error', r.stderr)}
    if not bad: print(r.stderr[:1500]); sys.exit(1)
    keep = [n for i, n in enumerate(keep) if i not in bad]
vals = {m.group(1): int(m.group(2)) for m in re.finditer(r'@V_(\w+) = [^=]*?constant i64 (-?\d+)', open(ll).read())}

member_of, macro = {}, set()
for p in glob.glob(X + '/*.[hH]'):
    s = open(p, errors='replace').read()
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S); s = re.sub(r'//[^\n]*', ' ', s)
    for m in re.finditer(r'\benum\s*(\w*)\s*\{([^}]*)\}\s*(\w*)', s):
        for e in re.findall(r'(\w+)\s*(?:=[^,]*)?,?', m.group(2)): member_of.setdefault(e, m.group(3) or m.group(1))
    macro.update(re.findall(r'^\s*#\s*define\s+(\w+)', s, flags=re.M))

out = ['/* port_layer_consts.h: written by port_layer_gen.py - do not edit. API constants the layer uses that the port',
       '   headers do not declare: names and values only. */', '#ifndef PORT_LAYER_CONSTS_H', '#define PORT_LAYER_CONSTS_H 1', '']
done = 0
for n in want:
    if n not in vals: continue
    v = vals[n]; t = member_of.get(n) if n not in macro else None
    num = ('%d' % v) if -0x100 < v < 0x100 else '0x%x' % (v & 0xffffffff)
    if v <= -0x100: num = '((long)0x%x)' % (v & 0xffffffff)
    elif v > 0x7fffffff: num += 'u'
    body = '((%s)%s)' % (t, num) if t in PORT_ENUMS else num
    out.append('#ifndef %s\n#define %s %s\n#endif' % (n, n, body)); done += 1
out += ['', '#endif', '']
open(S + '/port_layer_consts.h', 'w', newline='\n').write('\n'.join(out))
print('port_layer_consts.h: %d constants (of %d names; the rest are not constants)' % (done, len(want)))

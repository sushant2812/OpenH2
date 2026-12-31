"""port_layer_gen.py NAME_FILE: writes port_layer_consts.h, the API constants the layer's C++ files use that upstream's port
headers leave out (they declare only what the game itself uses). Run once when the list changes, in WSL, where the XDK
headers are: each value is read by compiling the name with clangcl_test4.py's flags (XDK headers) to LLVM text. The
written header holds only names and values; building with it needs no SDK. A constant the XDK gives as an enumerator of
a type the port headers also have (D3DRENDERSTATETYPE, D3DTEXTURESTAGESTATETYPE) is cast to it, so C++ accepts it where
that type is wanted; every other one is a plain number. The XDK's three state tables the layer's state calls read
(TABLES) are written as static arrays. NAME_FILE (default port_layer_names.txt): one name a line - the names the
layer's port build lacked (its errors), and those its written-out state calls use."""
import sys, os, re, glob, subprocess
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
X = '/home/claude/sdk/xbox/include'
W = '/home/claude/port_layout'; os.makedirs(W, exist_ok=True)
sys.argv, args = ['port_layout.py'], sys.argv[1:]
src = open(S + '/port_layout.py', encoding='utf-8').read(); src = src[:src.index('names = set()')]
g = {'__name__': 'port_layer_gen'}; exec(compile(src, 'port_layout.py', 'exec'), g)
xflags = g['driver_flags']('clangcl_test4.py')
want = sorted(set(l.strip() for l in open(args[0] if args else S + '/port_layer_names.txt') if l.strip()))
TABLES = ['D3DSIMPLERENDERSTATEENCODE', 'D3DDIRTYFROMRENDERSTATE', 'D3DDIRTYFROMTEXTURESTATE']
HDR = ['#include <xtl.h>', '#include <xonline.h>', '#include <xhv.h>', '#include <d3d8.h>']
# the enum types upstream's headers declare (a constant of one of them is cast to it)
PORT_ENUMS = {'D3DRENDERSTATETYPE', 'D3DTEXTURESTAGESTATETYPE'}
LAYER_FILES = ['/mnt/g/RecompProjects/Halo-2-Classic/layer3/%s.cpp' % f for f in ('xd3d', 'xdsound', 'xsave', 'selftest', 'xpad')]

member_of, macro = {}, set()
for p in glob.glob(X + '/*.[hH]'):
    s = open(p, errors='replace').read()
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S); s = re.sub(r'//[^\n]*', ' ', s)
    for m in re.finditer(r'\benum\s*(\w*)\s*\{([^}]*)\}\s*(\w*)', s):
        for e in re.findall(r'(\w+)\s*(?:=[^,]*)?,?', m.group(2)): member_of.setdefault(e, m.group(3) or m.group(1))
    macro.update(re.findall(r'^\s*#\s*define\s+(\w+)', s, flags=re.M))


def probe(names, flags, tag):
    """the values of names (those that are integer constants) compiled with flags: {name: value}"""
    names = list(names)
    for _ in range(12):
        if not names: return {}
        lines = list(HDR); first = len(lines) + 1
        lines += ['extern "C" const long long %s_%s = (long long)(%s);' % (tag, n, n) for n in names]
        cpp, ll = W + '/gen_%s.cpp' % tag, W + '/gen_%s.ll' % tag
        open(cpp, 'w').write('\n'.join(lines) + '\n')
        r = subprocess.run(['clang++'] + flags + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', ll, cpp], cwd=root, capture_output=True, text=True)
        if r.returncode == 0: break
        bad = {int(m.group(1)) - first for m in re.finditer(re.escape(cpp) + r':(\d+):\d+: error', r.stderr)}
        if not bad: print(r.stderr[:1500]); sys.exit(1)
        names = [n for i, n in enumerate(names) if i not in bad]
    return {m.group(1): int(m.group(2)) for m in re.finditer(r'@%s_(\w+) = [^=]*?constant i64 (-?\d+)' % tag, open(ll).read())}

keep = list(want)
for _ in range(12):
    lines = list(HDR); first = len(lines) + 1
    lines += ['extern "C" const long long V_%s = (long long)(%s);' % (n, n) for n in keep]
    lines += ['extern "C" const void *const R_%s = %s; extern "C" const long long N_%s = sizeof(%s) / sizeof(%s[0]);' % (t, t, t, t, t) for t in TABLES]
    cpp, ll = W + '/gen_consts.cpp', W + '/gen_consts.ll'
    open(cpp, 'w').write('\n'.join(lines) + '\n')
    r = subprocess.run(['clang++'] + xflags + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', ll, cpp], cwd=root, capture_output=True, text=True)
    if r.returncode == 0: break
    bad = {int(m.group(1)) - first for m in re.finditer(re.escape(cpp) + r':(\d+):\d+: error', r.stderr)}
    if not bad: print(r.stderr[:1500]); sys.exit(1)
    keep = [n for i, n in enumerate(keep) if i not in bad]
vals = {m.group(1): int(m.group(2)) for m in re.finditer(r'@V_(\w+) = [^=]*?constant i64 (-?\d+)', open(ll).read())}
tables = {}
for t in TABLES:
    text = open(ll).read()
    m = re.search(r'^@' + t + r' = [^\n]*?constant (.*)$', text, flags=re.M)
    n = re.search(r'@N_' + t + r' = [^=]*?constant i64 (\d+)', text)
    if not m or not n: print('table not found:', t); sys.exit(1)
    v = []   # (the values in order; a part all zeros is written [K x i32] zeroinitializer)
    for z in re.finditer(r'\[(\d+) x i32\] zeroinitializer|i32 (-?\d+)', m.group(1)):
        v += [0] * int(z.group(1)) if z.group(1) else [int(z.group(2)) & 0xffffffff]
    if len(v) != int(n.group(1)): print('table %s: read %d of %s values' % (t, len(v), n.group(1))); sys.exit(1)
    tables[t] = v

# names the port headers already declare are left to them; their values must be the XDK's (checked here)
pflags = g['driver_flags']('clangcl_port2.py')
pk = list(vals)
for _ in range(12):
    lines = list(HDR); first = len(lines) + 1
    lines += ['extern "C" const long long P_%s = (long long)(%s);' % (n, n) for n in pk]
    pcpp, pll = W + '/gen_port.cpp', W + '/gen_port.ll'
    open(pcpp, 'w').write('\n'.join(lines) + '\n')
    r = subprocess.run(['clang++'] + pflags + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', pll, pcpp], cwd=root, capture_output=True, text=True)
    if r.returncode == 0: break
    bad = {int(m.group(1)) - first for m in re.finditer(re.escape(pcpp) + r':(\d+):\d+: error', r.stderr)}
    if not bad: print(r.stderr[:1500]); sys.exit(1)
    pk = [n for i, n in enumerate(pk) if i not in bad]
pvals = {m.group(1): int(m.group(2)) for m in re.finditer(r'@P_(\w+) = [^=]*?constant i64 (-?\d+)', open(pll).read())} if pk else {}
wrong = [n for n in pk if pvals.get(n) != vals[n]]
if wrong: print('the port headers give other values:', ', '.join('%s %s/%s' % (n, pvals.get(n), vals[n]) for n in wrong)); sys.exit(1)
print('already in the port headers (same values, left out):', len(pk))
# the tables the port headers declare (extern, for the platform to give: the game's code may read them)
open(W + '/gen_ptab.cpp', 'w').write('\n'.join(HDR + ['extern "C" const void *const Q_%s = %s;' % (t, t) for t in TABLES]) + '\n')
r = subprocess.run(['clang++'] + pflags + ['-ferror-limit=0', '-fsyntax-only', W + '/gen_ptab.cpp'], cwd=root, capture_output=True, text=True)
port_tables = {t for i, t in enumerate(TABLES) if not re.search(re.escape(W + '/gen_ptab.cpp') + r':%d:' % (len(HDR) + 1 + i), r.stderr)}
for n in pk: del vals[n]

# the port's own numbering: upstream's headers give some constants other values than the XDK's, where the retail code
# folds the value away (D3DRTYPE_TEXTURE 1 for 3, D3DSDCP_SET_VERTEXPROGRAM_PLANES 2 for 1). On the port headers the
# game and the layer agree on those; what must not happen is a constant written here (its XDK value) equal to one the
# port moved onto that value in the same family (D3DRTYPE_SURFACE 1 = the port's D3DRTYPE_TEXTURE): the layer would take
# one for the other. Such a constant is given a value no member of its family has on either side. Every constant the
# layer's files use that the port numbers differently is listed, to check by eye: one the layer passes to or reads from
# Windows or D3D9 (not the game) would have to be the real value.
fam = lambda n: n.split('_')[0] + '_'
fams = {fam(n) for n in vals if '_' in n}
toks = set()
for f in LAYER_FILES: toks |= set(re.findall(r'\b[A-Z][A-Z0-9_]+\b', open(f, errors='replace').read()))
fams |= {fam(t) for t in toks if '_' in t and (t in member_of or t in macro)}   # (and every family the layer's files touch)
members = sorted({n for n in set(member_of) | macro if '_' in n and fam(n) in fams})
xv = probe(members, xflags, 'X'); pv = probe([n for n in members if n in xv], pflags, 'Y')
renum = sorted(n for n in pv if (pv[n] - xv[n]) & 0xffffffff)   # (the same 32 bits, signed or not, is the same)
print('the port numbers %d of %d constants of the layer\'s families its own way (port/XDK; * = named in the layer): %s' % (len(renum), len(pv),
      ', '.join('%s%s %d/%d' % ('*' if n in toks else '', n, pv[n], xv[n]) for n in renum) or 'none'))
# and every constant the port headers declare that the XDK also has, whatever its family: what the port-built game
# passes to the layer (or to the XBE's own code) is in the port's numbers
pnames = set()
for p in glob.glob(root + '/port/platform/*.h'):
    t = open(p, errors='replace').read()
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S); t = re.sub(r'//[^\n]*', ' ', t)
    pnames.update(re.findall(r'^\s*#\s*define\s+([A-Z][A-Z0-9_]+)\s+\S', t, flags=re.M))
    for m in re.finditer(r'\benum\s*\w*\s*\{([^}]*)\}', t): pnames.update(re.findall(r'([A-Z][A-Z0-9_]+)\s*(?:=[^,]*)?,?', m.group(1)))
rest = sorted(n for n in pnames if (n in member_of or n in macro) and n not in pv)
xv2 = probe(rest, xflags, 'X2'); pv2 = probe([n for n in rest if n in xv2], pflags, 'Y2')
renum2 = sorted(n for n in pv2 if (pv2[n] - xv2[n]) & 0xffffffff)
print('of the port headers\' other %d constants the XDK has, %d have other values: %s' % (len(pv2), len(renum2),
      ', '.join('%s%s %d/%d' % ('*' if n in toks else '', n, pv2[n], xv2[n]) for n in renum2) or 'none'))
moved = {}
for n in sorted(vals):
    hit = [m for m in renum if fam(m) == fam(n) and pv[m] == vals[n]]
    if not hit: continue
    taken = {v for d in (pv, xv, vals) for m, v in d.items() if fam(m) == fam(n)}
    v = 1
    while v in taken: v += 1
    moved[n] = (vals[n], hit); vals[n] = v
    print('  %s: XDK value %d is the port\'s %s; given %d' % (n, moved[n][0], '/'.join(hit), v))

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
    if n in moved: out.append('/* (the XDK\'s %d is the port\'s %s) */' % (moved[n][0], ', '.join(moved[n][1])))
    out.append('#ifndef %s\n#define %s %s\n#endif' % (n, n, body)); done += 1
out.append('')
for t in TABLES:
    v = tables[t]
    if t in port_tables:   # (declared by the port headers with their own bound: given here, once for the whole link)
        out.append('extern "C" { __declspec(selectany) extern const DWORD %s[] =\n{' % t)
    else:
        out.append('static const DWORD %s[%d] =\n{' % (t, len(v)))
    out += ['\t' + ', '.join('0x%08x' % x for x in v[i:i + 8]) + ',' for i in range(0, len(v), 8)]
    out.append('}; }' if t in port_tables else '};')
out += ['', '#endif', '']
open(S + '/port_layer_consts.h', 'w', newline='\n').write('\n'.join(out))
print('port_layer_consts.h: %d constants (of %d names; the rest are not constants), tables %s' % (done, len(want), ', '.join('%s[%d]' % (t, len(tables[t])) for t in TABLES)))

"""port_layout.py [-v]: are the types of upstream's port/platform headers laid out as the XDK's? Every type name those headers
declare (typedef names, struct tags, scalar typedefs) is put in one file as  const unsigned L_<name>[2] = {sizeof, alignof},
compiled twice with each driver's own flags - clangcl_test4.py's (XDK headers) and clangcl_port2.py's (port headers) -
to LLVM text, and the two read back. A name one side lacks is dropped from that side's file (from its errors) and listed.
A type the game hands to the layer (built on the XDK headers) must have the XDK's size: XINPUT_CAPABILITIES (one byte in
the port headers, more in the XDK's) has the layer's XInputGetCapabilities write past the game's local. Run in WSL.
Writes only under /home/claude/port_layout."""
import sys, os, re, glob, subprocess
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
W = '/home/claude/port_layout'; os.makedirs(W, exist_ok=True)
verbose = '-v' in sys.argv

def driver_flags(name):
    src = open(S + '/' + name, encoding='utf-8').read()
    src = src[:src.index("SUB = os.environ.get('CL_SRC'")]   # the setup only: base flags, nothing compiled
    g = {'__name__': 'port_layout'}; argv = sys.argv; sys.argv = [name]
    try: exec(compile(src, name, 'exec'), g)
    finally: sys.argv = argv
    return g['base'][1:]                                         # (without 'clang++')

names = set()
for p in sorted(glob.glob(root + '/port/platform/*.h')):
    s = open(p, encoding='utf-8', errors='replace').read()
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S); s = re.sub(r'//[^\n]*', ' ', s)
    for m in re.finditer(r'\}\s*([A-Za-z_]\w*)((?:\s*,\s*\**\s*[A-Za-z_]\w*)*)\s*;', s):   # } NAME, *PNAME;
        names.add(m.group(1))
        names.update(x.strip() for x in m.group(2).split(',') if x.strip() and '*' not in x)
    for m in re.finditer(r'\b(?:struct|union)\s+([A-Za-z_]\w*)\s*\{', s): names.add('struct ' + m.group(1))
    for m in re.finditer(r'\btypedef\s+([^;{}()]+?)\b([A-Za-z_]\w*)\s*;', s):       # typedef T NAME;
        names.add(m.group(2))
names = sorted(n for n in names if not n.startswith('struct port_'))   # (port_ tags are renamed to XDK names; their typedefs are here)

def ident(n): return 'L_' + n.replace('struct ', 's_')

def probe(flags, tag):
    keep = list(names); lost = []
    for attempt in range(12):
        lines = ['#include <xtl.h>', '#include <xonline.h>', '#include <xhv.h>', '#include <d3d8.h>']
        first = len(lines) + 1
        lines += ['extern "C" const unsigned %s[2] = { sizeof(%s), __alignof(%s) };' % (ident(n), n, n) for n in keep]
        cpp = '%s/probe_%s.cpp' % (W, tag); ll = '%s/probe_%s.ll' % (W, tag)
        open(cpp, 'w').write('\n'.join(lines) + '\n')
        r = subprocess.run(['clang++'] + flags + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', ll, cpp], cwd=root,
                           capture_output=True, text=True)
        if r.returncode == 0: break
        bad = set()
        for m in re.finditer(re.escape(cpp) + r':(\d+):\d+: error', r.stderr):
            i = int(m.group(1)) - first
            if 0 <= i < len(keep): bad.add(i)
        if not bad: print(tag, 'errors outside the probe lines:', r.stderr[:2000]); sys.exit(1)
        lost += [keep[i] for i in sorted(bad)]; keep = [n for i, n in enumerate(keep) if i not in bad]
    else: print(tag, 'still failing'); sys.exit(1)
    out = {}
    for m in re.finditer(r'@(L_\w+) = [^\[]*\[2 x i32\] \[i32 (\d+), i32 (\d+)\]', open(ll).read()): out[m.group(1)] = (int(m.group(2)), int(m.group(3)))
    return {n: out.get(ident(n)) for n in keep}, lost

xdk, xdk_lost = probe(driver_flags('clangcl_test4.py'), 'xdk')
port, port_lost = probe(driver_flags('clangcl_port2.py'), 'port')
diff = [n for n in names if n in xdk and n in port and xdk[n] != port[n]]
print('%d names; both %d, same %d, DIFFERENT %d; only the port headers %d, only the XDK %d, neither %d' % (
    len(names), sum(1 for n in names if n in xdk and n in port), sum(1 for n in names if n in xdk and n in port) - len(diff),
    len(diff), sum(1 for n in port if n not in xdk), sum(1 for n in xdk if n not in port),
    sum(1 for n in names if n not in xdk and n not in port)))
for n in diff: print('  %-40s XDK size %#x align %d   port size %#x align %d' % ((n,) + xdk[n] + port[n]))
if verbose:
    print('only the port headers:', ' '.join(n for n in names if n in port and n not in xdk))
    print('only the XDK:', ' '.join(n for n in names if n in xdk and n not in port))

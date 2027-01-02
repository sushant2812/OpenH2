"""layer_fncmp.py [RSP XDK_DIR PORT_DIR]: which functions of the port-built layer do objects built on the XDK's headers call,
and does each one compile the same on both header sets? Run in WSL.

  RSP       the no-SDK link's object list (default /home/claude/portmix/objects.rsp, written by build_port.sh); every
            object under /home/claude/native/ (or portmix/xdkref/) in it is one of vc71's, built on the XDK's headers
  XDK_DIR   the layer's C++ objects built on the XDK's headers (default h2c-build/layerbuild_clangmix, or
            layer_port.sh xdk OUT)
  PORT_DIR  the same files built on the port headers (default h2c-build/layerbuild_port, or layer_port.sh port OUT)

Prints, per layer function vc71's objects call, 'same' or 'DIFF' (machine code compared with relocations, branch
targets and section names normalised) and the vc71 objects that call it. A DIFF needs a look: a record laid out
otherwise or a number the port headers give otherwise (2026-12-31: the three LockRects, LockBox, SetDepthClipPlanes and
GetDesc, now served by the _xdk twins in xd3d.cpp; FindSurfaceWithinTexture differs only in a local static's name).
Retail's own code (the routes) is built on the XDK too and reaches the layer through tables (vtable slots, function
pointers) that no symbol shows: this check cannot see those (the sound faces in xdsound.cpp were found by a crash)."""
import collections, os, re, subprocess, sys

G = '/mnt/g/RecompProjects/h2c-build'
args = [a for a in sys.argv[1:] if a != '-v']                  # (-v: list the functions that are the same too)
rsp = args[0] if len(args) > 0 else '/home/claude/portmix/objects.rsp'
xdk = args[1] if len(args) > 1 else G + '/layerbuild_clangmix'
port = args[2] if len(args) > 2 else G + '/layerbuild_port'
FILES = ['xd3d', 'xdsound', 'xsave', 'selftest', 'xpad']


def nm(args):
    return subprocess.run(['llvm-nm'] + args, capture_output=True, text=True).stdout.splitlines()


def funcs(path):
    out = subprocess.run(['llvm-objdump', '-d', '-r', '--no-show-raw-insn', '--no-leading-addr', path],
                         capture_output=True, text=True).stdout
    fs, cur = {}, None
    for l in out.splitlines():
        m = re.match(r'^(?:[0-9a-f]+ )?<(.+)>:$', l.strip())
        if m: cur = m.group(1); fs[cur] = []; continue
        if cur and l.strip():
            t = re.sub(r'0x[0-9a-f]+ <[^>]*\+0x[0-9a-f]+>', 'L', l.strip())          # branch targets inside the file
            t = re.sub(r'\b[0-9a-f]+:\s+(IMAGE_REL_I386_\w+)', r'\1', t)             # relocation offsets
            t = re.sub(r'\.(text|rdata|data|bss)\$?\S*', '.sec', t)
            fs[cur].append(t)
    return fs


vc71 = [l.strip() for l in open(rsp) if l.strip().endswith('.obj') and
        (l.startswith('/home/claude/native/') or '/xdkref/' in l)]
defined = {}
for f in FILES:
    for l in nm([os.path.join(port, f + '.obj')]):
        p = l.split()
        if len(p) == 3 and p[1] == 'T': defined[p[2]] = f
callers = collections.defaultdict(set)
for o in vc71:
    for l in nm(['-u', o]):
        s = l.split()[-1]
        if s in defined: callers[s].add(os.path.basename(o))
A, B = {}, {}
for f in sorted({defined[s] for s in callers}):
    A.update(funcs(os.path.join(xdk, f + '.obj'))); B.update(funcs(os.path.join(port, f + '.obj')))
count = collections.Counter()
for s in sorted(callers, key=lambda s: (defined[s], s)):
    twin = s.replace('_xdk@', '@')                              # an XDK twin (xd3d.cpp): the port build's only
    if s != twin and s in B and twin in A:
        v = 'twin'                                               # (its original differs on the port headers)
    else:
        v = 'MISSING' if s not in A or s not in B else 'same' if A[s] == B[s] else 'DIFF'
    count[v] += 1
    if v != 'same' or '-v' in sys.argv:
        print('%-7s %-8s %s  (%s)' % (v, defined[s], s, ' '.join(sorted(callers[s]))))
print('%d layer functions called by %d vc71 objects: %s' % (len(callers), len(vc71), dict(count)))

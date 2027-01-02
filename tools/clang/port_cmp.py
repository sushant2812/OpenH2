"""port_cmp.py A_DIR B_DIR [OBJ ...]: compares clang objects built with the XDK's headers (A) with the same files built on
upstream's port headers (B), by content: each section's bytes and relocations, with every relocation's target named
(port_aliases.txt maps B's names to A's) and the section known by the outside names defined in it. Left out: debug and
address-significance sections, and the XDK's five selectany D3D tables (D3D8.h defines them in every object that
includes it; upstream's headers declare none and nothing reads them). Prints per object SAME or what differs:
  sections only in A / only in B (by their names: a function or a datum whose code or bytes differ shows in both),
  outside names referred to only by A / only by B.
Then a count. -v: the differing names in full. Usage on WSL (python3, the objects' folders)."""
import os, sys, hashlib, collections
sys.path.insert(0, '/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
T = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
args = [a for a in sys.argv[1:] if a != '-v']; verbose = '-v' in sys.argv
A, B, only = args[0], args[1], args[2:]
alias = {}
for l in open(T + '/port_aliases.txt'):
    if l.strip() and not l.startswith('#'):
        p, x = l.split(); alias[p] = x
TABLES = {'_D3DTEXTUREDIRECTENCODE', '_D3DPRIMITIVETOVERTEXCOUNT', '_D3DDIRTYFROMTEXTURESTATE', '_D3DDIRTYFROMRENDERSTATE',
          '_D3DSIMPLERENDERSTATEENCODE'}
SKIP = ('.debug', '.llvm_addrsig', '.llvm.call-graph-profile')

def content(path, mapnames):
    c = Coff(path); nm = (lambda n: alias.get(n, n)) if mapnames else (lambda n: n)
    secs = collections.Counter(); undef = set()
    for y in c.symbols:
        if y.section == 0 and y.storage == 2: undef.add(nm(y.name))
    for s in c.sections:
        if s.name.startswith(SKIP) or (s.flags & 0x800): continue          # (0x800: LNK_REMOVE)
        ext = sorted(nm(y.name) for y in s.symbols if y.storage == 2)
        if TABLES & set(ext): continue
        rel = []
        for va, si, typ in s.relocs:
            y = c.by_index[si]
            rel.append((va, nm(y.name) if y.storage == 2 else ('sec:' + y.name if y.name == c.sections[y.section - 1].name
                                                               and y.value == 0 else 'static:' + y.name), typ))
        key = ' '.join(ext) or s.name
        h = hashlib.md5(repr((s.name.split('$')[0], s.flags, s.data if s.data is not None else s.rawsize, rel)).encode()).hexdigest()
        secs[(key, h)] += 1
    return secs, undef - TABLES

names = only or sorted(f for f in os.listdir(B) if f.endswith('.obj'))
count = collections.Counter(); out = []
for n in names:
    a, b = os.path.join(A, n), os.path.join(B, n)
    if not os.path.exists(a) or not os.path.exists(b): count['missing'] += 1; continue
    sa, ua = content(a, False); sb, ub = content(b, True)
    da, db = sa - sb, sb - sa
    if not da and not db and ua == ub: count['same'] += 1; continue
    ka = sorted({k for k, h in da}); kb = sorted({k for k, h in db})
    kind = 'code or data' if (ka or kb) else 'outside names only'
    count[kind] += 1
    print('%s: %s; sections only A %d, only B %d; names only A %s, only B %s' % (n, kind, len(da), len(db),
          sorted(ua - ub)[:6] if verbose else len(ua - ub), sorted(ub - ua)[:6] if verbose else len(ub - ua)))
    if verbose:
        for k in ka: print('    A  ' + k[:160])
        for k in kb: print('    B  ' + k[:160])
print('objects:', dict(count))

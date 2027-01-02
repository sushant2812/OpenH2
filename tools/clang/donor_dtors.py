"""donor_dtors.py OUTDIR NAME...: for each ??_G NAME that no object of the mixed link defines any more (every copy was a
clang trap, see trap_dtors.py), copy vc71's own copy (a COMDAT function in some obj2_latest object) into a small
object of its own: OUTDIR/donor_<n>.obj. Every symbol the copied code refers to becomes an outside reference.
Writes OUTDIR/aliases.txt (the fallback names). Refuses a copy that refers to a file-private symbol (prints it)."""
import os, sys, struct, subprocess
sys.path.insert(0, '/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
VC = '/mnt/g/RecompProjects/h2c-build/obj2_latest'
out, names = sys.argv[1], sys.argv[2:]
os.makedirs(out, exist_ok=True)
for f in os.listdir(out):
    if f.startswith('donor_'): os.remove(os.path.join(out, f))

def find(name):
    for f in sorted(os.listdir(VC)):
        if not f.endswith('.obj'): continue
        p = os.path.join(VC, f)
        if name.encode('latin1') not in open(p, 'rb').read(): continue
        c = Coff(p)
        for y in c.symbols:
            if y.name == name and y.section > 0 and y.storage == 2: return c, y, f
    return None, None, None

def write(path, name, code, relocs):
    """one .text section (code), symbols: the function, then each outside name; relocs (offset, name, type)"""
    ext = []
    for _, n, _ in relocs:
        if n != name and n not in ext: ext.append(n)
    allsyms = [name] + ext
    strtab = bytearray(4)
    def symname(n):
        b = n.encode('latin1')
        if len(b) <= 8: return b.ljust(8, b'\0')
        o = len(strtab); strtab.extend(b + b'\0'); return struct.pack('<II', 0, o)
    nsec_hdr = 40; text_off = 20 + nsec_hdr; rel_off = text_off + len(code); sym_off = rel_off + 10 * len(relocs)
    idx = {n: i for i, n in enumerate(allsyms)}
    d = bytearray(struct.pack('<HHIIIHH', 0x14c, 1, 0, sym_off, len(allsyms), 0, 0))
    d += b'.text\0\0\0' + struct.pack('<IIIIIIHHI', 0, 0, len(code), text_off, rel_off, 0, len(relocs), 0, 0x60500020)
    d += code
    for va, n, typ in relocs: d += struct.pack('<IIH', va, idx[n], typ)
    for i, n in enumerate(allsyms):
        d += symname(n) + struct.pack('<IhHBB', 0, 1 if i == 0 else 0, 0x20, 2, 0)
    struct.pack_into('<I', strtab, 0, len(strtab))
    d += strtab
    open(path, 'wb').write(d)

alias = []
for k, name in enumerate(names):
    c, y, f = find(name)
    if not c: print('NOT FOUND in vc71 objects:', name); continue
    s = c.sections[y.section - 1]
    if y.value != 0: print('not at its section start, skipped:', name, f); continue
    bad = []; relocs = []
    for va, symi, typ in s.relocs:
        t = c.by_index[symi]
        tn = t.name
        if t.storage != 2 and tn.startswith('??_E'): tn = '??_G' + tn[4:]   # (vc71's private ??_E: the link's ??_E=??_G alias)
        elif t.storage != 2 and tn != name: bad.append(tn)
        relocs.append((va, tn, typ))
    if bad: print('refers to file-private names, skipped:', name, f, bad[:4]); continue
    # the copy is named __donor_<name>; aliases.txt gets /alternatename:<name>=__donor_<name>, so the link takes it only
    # when no other object defines <name> (a vc71 copy wins)
    dn = '__donor_' + name
    relocs = [(va, dn if n == name else n, typ) for va, n, typ in relocs]
    write(os.path.join(out, 'donor_%d.obj' % k), dn, bytes(s.data), relocs)
    alias.append('/alternatename:%s=%s' % (name, dn))
    print('donor', name, 'from', f, len(s.data), 'bytes', len(relocs), 'relocations')
open(os.path.join(out, 'aliases.txt'), 'w').write('\n'.join(alias) + '\n')

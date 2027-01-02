"""rp_check.py: for the files the picker refuses as 'plan: re-aimed reference', each re-aimed field's function: the
dir32 references to the data symbol (by offset) in the clang object and in the vc71 object. Safe when the clang
function reaches the symbol only at offsets the plan re-aims or vc71 reaches too (no base address kept in a register)."""
import os, sys, json, struct, collections
src = open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/mix_pick14.py').read()
exec(src.split("def plan_fits(n):")[0])
def offsets(c, fname, dname):
    fs = [y for y in c.symbols if y.name == fname and y.section > 0 and (c.sections[y.section - 1].flags & 0x20)]
    if not fs: return None
    fy = fs[0]; sec = c.sections[fy.section - 1]
    later = [z.value for z in sec.symbols if z.value > fy.value and (z.type == 0x20 or z.storage == 2)]
    end = min(later) if later else sec.rawsize
    k = collections.Counter()
    for va, symi, typ in sec.relocs:
        if typ == 6 and fy.value <= va < end and c.by_index[symi].name == dname:
            k[struct.unpack_from('<i', c.d, sec.rawptr + va)[0]] += 1
    return k
files = sys.argv[1:]; RISKY = set()
for n in files:
    c = Coff(os.path.join(A, n)); v = Coff(os.path.join(B, n))
    keys = sorted(rp.get(n, ()))
    byf = collections.defaultdict(set)
    for f, dn, off in keys: byf[(f, dn)].add(off)
    print('==', n, len(keys), 're-aimed fields')
    for (f, dn), offs in sorted(byf.items()):
        a = offsets(c, f, dn); b = offsets(v, f, dn)
        if a is None: print('   ', f[:50], dn[:40], 'FUNCTION NOT IN CLANG OBJECT'); continue
        aimed = {o: (a.get(o, 0), b.get(o, 0)) for o in sorted(offs)}
        other = {o: (a[o], b.get(o, 0)) for o in sorted(a) if o not in offs}
        # risk: clang reaches a re-aimed field less often than vc71 (it gets there another way: a base address in a
        # register, a wider load), or touches the symbol at an offset that a wide load could stretch over a re-aimed field
        fewer = [o for o, (x, y) in aimed.items() if x < y]
        overlap = [o for o in a if o not in offs and o not in b and any(0 < r - o < 16 for r in offs)]
        flag = 'RISK' if fewer or overlap else 'ok'
        if flag == 'RISK': RISKY.add((n, f))
        print('   %-4s %s %s re-aimed %s other %s' % (flag, f[:45], dn[:35], {hex(o): t for o, t in aimed.items()}, {hex(o): t for o, t in other.items()}))
print('risky functions', len(RISKY)); [print('  ', n, f) for n, f in sorted(RISKY)]
json.dump(sorted(RISKY), open('/home/claude/clangtest4/rp_risky.json', 'w'))

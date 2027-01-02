"""fn_donor_check.py: for each risky function (rp_risky.json from rp_check.py), can vc71's rewritten copy
(/home/claude/native/obj_r) replace clang's? Needs: the function alone in its section (or a clean byte range),
every reference external or absolute (rewrite's retail addresses), and no other function in the clang object
reaching the re-aimed fields (clang inlined it there)."""
import os, sys, json, struct, collections
src = open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/mix_pick14.py').read()
exec(src.split("def plan_fits(n):")[0])
VR = '/home/claude/native/obj_r'
risky = json.load(open('/home/claude/clangtest4/rp_risky.json'))
def func_range(c, fname):
    fs = [y for y in c.symbols if y.name == fname and y.section > 0 and (c.sections[y.section - 1].flags & 0x20)]
    if not fs: return None
    fy = fs[0]; sec = c.sections[fy.section - 1]
    later = [z.value for z in sec.symbols if z.value > fy.value and (z.type == 0x20 or z.storage == 2)]
    return fy, sec, fy.value, (min(later) if later else sec.rawsize)
ok = []
for n, f in risky:
    v = Coff(os.path.join(VR, n)); r = func_range(v, f)
    if not r: print('NO vc71 rewritten copy', n, f); continue
    fy, sec, a, b = r
    whole = a == 0 and b == sec.rawsize
    priv = sorted({v.by_index[s].name for va, s, t in sec.relocs if a <= va < b and v.by_index[s].storage != 2 and v.by_index[s].section != -1})
    # clang: references to this function's re-aimed fields from other functions of the object
    c = Coff(os.path.join(A, n)); keys = [(dn, off) for ff, dn, off in rp.get(n, ()) if ff == f]
    vv = Coff(os.path.join(B, n))
    def elsewhere_in(cc):
        rr = func_range(cc, f); fa, fb, fsec = (rr[2], rr[3], rr[1]) if rr else (0, 0, None); k = 0
        for s in cc.sections:
            if not (s.flags & 0x20) or s.data is None: continue
            for va, si, tt in s.relocs:
                if tt != 6 or (s is fsec and fa <= va < fb): continue
                nm = cc.by_index[si].name
                if any(nm == dn and struct.unpack_from('<I', cc.d, s.rawptr + va)[0] == off for dn, off in keys): k += 1
        return k
    ec, ev = elsewhere_in(c), elsewhere_in(vv)
    elsewhere = max(0, ec - ev)   # more in clang than in vc71: clang inlined the function somewhere
    good = not priv and not elsewhere
    print('%-4s %s %s  whole section %s  private refs %s  elsewhere clang %d vc71 %d' % ('ok' if good else 'NO', n, f[:60], whole, priv[:4], ec, ev))
    if good: ok.append((n, f))
json.dump(ok, open('/home/claude/clangtest4/fn_donors_ok.json', 'w'))
print('usable', len(ok), 'of', len(risky))

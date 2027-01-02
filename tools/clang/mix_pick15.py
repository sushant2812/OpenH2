"""(pick15, 2026-12-31: the re-aimed references checked are only those rewrite.py re-aims - one address for the field in that
function, not the symbol's own place - not every field the oracle saw; pick14 held back 11 files for fields rewrite.py leaves alone.)
(pick14, 2026-12-29: names lists/donor_names.txt provides through donor_dtors.py count as defined.)
Pick game objects to swap for their clang-cl build (clangtest4: with the xmmintrin replacement).
Writes /home/claude/clangtest4/candidates15.json: [[text_bytes, obj, ndefs], ...] and a reasons summary."""
import os, json, subprocess, re, glob, collections, sys
NAT = '/home/claude/native'; A = '/home/claude/clangtest4/obj'; B = '/mnt/g/RecompProjects/h2c-build/obj2_latest'
# C library calls clang makes where vc71 builds the code inline; the link has them (zig compiler_rt, UCRT)
CRT = {'??3@YAXPAXI@Z', '??_U@YAPAXI@Z', '??_V@YAXPAX@Z', '??_V@YAXPAXI@Z', '_memset', '_memcmp', '_memcpy', '_memmove', '_strlen', '_strcmp', '_strcpy', '_sqrt', '_atan2', '_fmod', '_exp',
       '_tan', '_acos', '_asin', '_atan', '_log', '_log10', '_sin', '_cos', '_pow', '_floor', '_ceil', '_fabs'}

def syms(p):
    d = set(); u = set(); text = 0
    for l in subprocess.run(['llvm-nm', '-S', p], capture_output=True, text=True).stdout.splitlines():
        f = l.split()
        if len(f) == 4 and f[2] in 'TDBRC':
            d.add(f[3])
            if f[2] == 'T': text += int(f[1], 16)
        elif len(f) == 3 and f[1] in 'TDBRC': d.add(f[2])
        elif len(f) == 2 and f[0] == 'U': u.add(f[1])
    return d, u, text

lit = lambda s: s.startswith(('??_C@', '__real@', '$', '__xmm@', '_port_x87_', '_D3DDIRTYFROM', '_D3DPRIMITIVE', '_D3DSIMPLE', '_D3DTEXTUREDIRECT'))

# the plan names things by symbol: a clang object fits it if it keeps those names (checked per file below)
sys.path.insert(0, '/home/claude/scripts'); import struct
from coff import Coff
fixups = collections.defaultdict(set)   # object -> {(symbol, static)}
for d in json.load(open(NAT + '/fixups2.json'))['fix']: fixups[d['object'].split(':')[-1]].add((d['symbol'], d['static']))
fix_names = {s for v in fixups.values() for s, st in v if not st}
vt = collections.defaultdict(set); sd = collections.defaultdict(set)
for f, dst in (('vtables_plan.json', vt), ('statics_plan.json', sd)):
    if os.path.exists(NAT + '/' + f):
        for k in json.load(open(NAT + '/' + f)): o, s = k.split('|', 1); dst[o].add(s)
fm = json.load(open(NAT + '/funcmap.json')); o2 = json.load(open(NAT + '/oracle2.json'))
plan = json.load(open(NAT + '/plan.json'))['plan']
rp = collections.defaultdict(set)       # object -> {(function, data symbol, offset)} that rewrite.py re-aims (its own rule)
_groups = collections.defaultdict(collections.Counter)
for fva, name, off, theirs, at in o2.get('data_fields', []): _groups[(fva, name, off)][theirs] += 1
for (fva, name, off), seen in _groups.items():
    if name not in plan or len(seen) > 1 or next(iter(seen)) == plan[name]['retail'] + off: continue   # (left alone by rewrite.py)
    f = fm.get('%08x' % int(fva, 16))
    if f: rp[f['object'].split(':')[-1]].add((f['name'], name, off))
def refs_in(c, fname, dname, off):
    """dir32 references to dname+off inside function fname, as rewrite.py counts them"""
    fs = [y for y in c.symbols if y.name == fname and y.section > 0 and (c.sections[y.section - 1].flags & 0x20)]
    if not fs: return None
    fy = fs[0]; sec = c.sections[fy.section - 1]
    later = [z.value for z in sec.symbols if z.value > fy.value and (z.type == 0x20 or z.storage == 2)]
    end = min(later) if later else sec.rawsize
    return sum(1 for va, symi, typ in sec.relocs if typ == 6 and fy.value <= va < end and c.by_index[symi].name == dname
               and struct.unpack_from('<I', c.d, sec.rawptr + va)[0] == off)
HELP = {n: set(v.get('provides', [])) | set(v.get('also', [])) for n, v in json.load(open('/home/claude/clanghelp/helpers.json')).items() if 'error' not in v}   # (pick13)
DONOR = set(open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/lists/donor_names.txt').read().split())
def plan_fits(n):
    """'' if the clang object keeps every name the plan uses for this file, else why not"""
    if not (fixups.get(n) or vt.get(n) or sd.get(n) or rp.get(n)): return ''
    c = Coff(os.path.join(A, n)); v = Coff(os.path.join(B, n))
    have = {}
    for y in c.symbols:
        if y.section > 0 and y.storage in (2, 3): have.setdefault(y.name, (y.storage, bool(c.sections[y.section - 1].flags & 0x20)))
    for s_ in HELP.get(n, ()): have.setdefault(s_, (2, True))
    for s_ in DONOR: have.setdefault(s_, (2, True))
    for s, st in fixups.get(n, ()):
        h = have.get(s)
        if not h and s.startswith('??_E') and not st: h = have.get('??_G' + s[4:])
        if not h or h[0] != (3 if st else 2) or not h[1]: return 'plan: function retail data points to'
    for s in vt.get(n, ()):
        if s not in have: return 'plan: vtable'
    for s in sd.get(n, ()):
        if s not in have or have[s][0] != 3: return 'plan: static data'
    for k in rp.get(n, ()):
        a, b = refs_in(c, *k), refs_in(v, *k)
        if a != b: return 'plan: re-aimed reference'
    return ''
ci = json.load(open(NAT + '/code_immediates.json')) if os.path.exists(NAT + '/code_immediates.json') else []
ci_names = {e.get('name') for e in (ci if isinstance(ci, list) else ci.values()) if isinstance(e, dict)}
L = '/mnt/g/RecompProjects/Halo-2-Classic/layer3'; refs = set(); layertext = ''
for f in glob.glob(L + '/*.c') + glob.glob(L + '/*.cpp') + glob.glob(L + '/*.h'):
    if os.path.basename(f) == 'crt.c': continue   # (pick14) its labels name runtime functions it defines (??_I, ??_U, xdk_Interlocked*), not game code
    t = open(f, errors='replace').read(); layertext += t; refs |= set(re.findall(r'__asm__\("([^"]+)"\)', t))

# names the layer only calls (an ordinary call by mangled name, checked to be defined the same way by clang)
LAYER_CALLS = {'?visibility_query_run@@YIPAUs_bit_vector_pool@@JJPBEJ0MPAX_NMJ@Z',
               '?visibility_cluster_sort_compare@@YG_NJJPBX@Z'}   # (a code immediate: re-aimed by name)
refs -= LAYER_CALLS; ci_names -= LAYER_CALLS
CALL_ONLY_FILES = {'visibility_query.obj'}      # named in the layer only as part of that function's name
ok_compile = {r['name'].replace('/', '_')[:-4] + '.obj' for r in json.load(open('/home/claude/clangtest4/results.json')) if r['rc'] == 0}
ok_compile |= {'stubs_' + r['name'][:-4] + '.obj' for r in json.load(open('/home/claude/clangtest4/results_stubs.json')) if r['rc'] == 0}   # (pick12) src/stubs too

V = {}  # vc71 objects
for n in os.listdir(B):
    if n.endswith('.obj'): V[n] = syms(os.path.join(B, n))
known = set()
for d, u, t in V.values(): known |= d | u
_cc = {}
def comdat_of(p):
    if p not in _cc:
        c = Coff(p); _cc[p] = {y.name: bool(c.sections[y.section - 1].flags & 0x1000) for y in c.symbols if y.section > 0 and y.storage == 2}
    return _cc[p]
OWNER = collections.defaultdict(list)
for _n, (_d, _u, _t) in V.items():
    for _s in _d: OWNER[_s].append(_n)
why_allowed = {}; asm_allowed = {}
why = collections.Counter(); cand = {}; stats_ci = {}
for n in sorted(ok_compile):
    if n not in V: why['not a plain game object'] += 1; continue
    da, ua, ta = syms(os.path.join(A, n)); db, ub, tb = V[n]
    da = da | (HELP.get(n, set()) & db); ua = ua - da
    extra = [s for s in da if not lit(s) and s not in db]
    if extra:   # (pick11) allowed: a COMDAT whose other definitions are COMDATs too (the link keeps one), or a name nobody else defines
        cc = comdat_of(os.path.join(A, n)); bad = False
        for s in extra:
            if any(s in names for names in vt.values()): bad = True; break
            for o in OWNER.get(s, ()):
                if not (cc.get(s) and comdat_of(os.path.join(B, o)).get(s)): bad = True; break
            if bad: break
        if bad: why['clang defines more'] += 1; continue
        why_allowed[n] = len(extra)
    new = {s for s in ua if s not in known and s not in CRT}
    if new:
        k = 'needs ' + ('exceptions' if any('CxxFrameHandler' in s or 'terminate' in s for s in new) else
                        'MMX' if any(s.startswith('@_m_') for s in new) else
                        'SSE call not in the header' if any(s.startswith('@_mm_') for s in new) else
                        'array new/delete' if any(s.startswith(('??_U', '??_V')) for s in new) else 'other: ' + sorted(new)[0])
        why[k] += 1; continue
    p = plan_fits(n)
    if p: why[p] += 1; continue
    lab = (da | db) & refs
    if lab:
        c = Coff(os.path.join(A, n)); cext = {y.name for y in c.symbols if y.section > 0 and y.storage == 2 and (c.sections[y.section - 1].flags & 0x20)} | HELP.get(n, set())
        if not all(s in plan or s in cext for s in lab): why['layer asm labels refer to it'] += 1; continue
        asm_allowed[n] = sorted(lab)
    ci_here = (da | db) & ci_names
    if ci_here:
        c = Coff(os.path.join(A, n)); ext = {y.name for y in c.symbols if y.section > 0 and y.storage == 2 and (c.sections[y.section - 1].flags & 0x20)}
        ext |= HELP.get(n, set())
        if not ci_here <= ext: why['code immediate not external code in clang'] += 1; continue
        stats_ci[n] = sorted(ci_here)
    pass  # (pick10) the 'named in the layer' text rule is dropped: reviewed 2026-12-28, all 29 hits were words or other files' labels
    cand[n] = (da, ua, tb, db)

# vc71 may define helpers clang inlined away: keep a file only if, with the whole set swapped, every name
# something still refers to is still defined somewhere. Iterate until stable.
while True:
    S = set(cand)
    defined = set(); referenced = set(refs) | ci_names | fix_names
    for n, (d, u, t) in V.items():
        if n in S: d2, u2 = cand[n][0] | {'??_E' + s[4:] for s in cand[n][0] if s.startswith('??_G')}, cand[n][1]
        else: d2, u2 = d, u
        defined |= d2; referenced |= u2
    defined |= DONOR
    drop = []
    for n, (da, ua, tb, db) in cand.items():
        lost = {s for s in db - da if not lit(s) and not (s.startswith('??_E') and '??_G' + s[4:] in da)}
        if any(s in referenced and s not in defined for s in lost): drop.append(n)
    if not drop: break
    for n in drop: del cand[n]; why['inlines a helper others still call'] += 1
print(dict(why)); print('candidates', len(cand), 'vc71 code bytes', sum(v[2] for v in cand.values()))
out = sorted(((v[2], n, len(v[3])) for n, v in cand.items()), reverse=True)
for t, n, k in out[:25]: print(t, n, k)
json.dump(out, open('/home/claude/clangtest4/candidates15.json', 'w'))

print('files with code immediates now allowed', len([n for n in stats_ci if n in cand]))
print('asm-label files allowed and kept:', len([n for n in asm_allowed if n in cand])); json.dump({n: v for n, v in asm_allowed.items() if n in cand}, open('/home/claude/clangtest4/asm_allowed13.json', 'w'), indent=0)
print('extra-definition files allowed and kept:', sorted(n for n in why_allowed if n in cand)); json.dump({n: v for n, v in stats_ci.items() if n in cand}, open('/home/claude/clangtest4/ci_allowed13.json', 'w'), indent=0)

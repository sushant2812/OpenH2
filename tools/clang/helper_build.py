"""Helper objects: for each game file whose clang object no longer defines a function something else still needs
(clang inlined an `inline`/`__forceinline` helper away; vc71 emitted it), compile the same source again with clang,
inlining off, and keep from that object only the needed functions (and what they need that nothing else defines).
Every other code symbol of the helper object becomes file-private (dead weight, never called from outside); every
other data symbol becomes a reference to the main object's. Writes /home/claude/clanghelp/obj/<file>.obj and
/home/claude/clanghelp/helpers.json {file: {provides: [...], missing: [...], rejected: [...]}}.
Usage: helper_build.py [jobs]   (env HELP_DRIVER: the compile driver, default clangcl_test4.py; HELP_OUT: the output folder)"""
import os, sys, json, struct, subprocess, collections
from concurrent.futures import ThreadPoolExecutor
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
src = open(S + '/mix_pick12.py').read()
exec(src.split("_cc = {}")[0])            # V, syms, lit, ok_compile, refs, ci_names, fix_names, A, B, Coff
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
OUT = os.environ.get('HELP_OUT', '/home/claude/clanghelp'); os.makedirs(OUT + '/obj', exist_ok=True); os.makedirs(OUT + '/raw', exist_ok=True)
t4 = open(S + '/' + os.environ.get('HELP_DRIVER', 'clangcl_test4.py')).read()   # (HELP_DRIVER=clangcl_port2.py, HELP_OUT: the same helpers on upstream's port headers, no SDK)
ns = {}; exec(t4.split("work = []")[0].replace("os.makedirs(out + '/obj', exist_ok=True)", ''), ns)
base, level, cfg, build = ns['base'], ns['level'], ns['cfg'], ns['build']
FU = ns['FU']
EXTRA = ['-fno-inline', '-D__forceinline=inline', '-ffunction-sections', '-fdata-sections']

def code_defs(p):
    c = Coff(p)
    return {y.name for y in c.symbols if y.section > 0 and y.storage == 2 and c.sections[y.section - 1].flags & 0x20}

# who refers to what: every vc71 and clang object, the layer's labels, code immediates, the plan's fixups
referenced = set(refs) | ci_names | fix_names
for n, (d, u, t) in V.items(): referenced |= u
for n in os.listdir(A):
    if n.endswith('.obj'): referenced |= syms(os.path.join(A, n))[1]

work = []
for n in sorted(ok_compile):
    if n.startswith('stubs_') or n not in V: continue
    da = syms(os.path.join(A, n))[0]; db = V[n][0]
    lost = {s for s in db - da if not lit(s) and s in referenced and not s.startswith('??_E')}
    lost &= code_defs(os.path.join(B, n))
    if lost: work.append((n, lost))
print('files needing a helper object', len(work), 'names', sum(len(l) for n, l in work), flush=True)

def compile_one(n):
    cpp = n[:-4] + '.cpp'; p = os.path.join(root, 'src', cpp)
    fl = build.file_flags(open(p, encoding='utf-8').read(), cpp, cfg)
    tu = os.path.join(root, 'build', 'gen', n[:-4] + '_tu.cpp')
    whole = '--sse' if '/arch:SSE' in fl else '--whole'
    o = os.path.join(OUT, 'raw', n)
    r = subprocess.run(['python3', FU, whole] + base + EXTRA + [level(fl), '-c', '-o', o, tu if os.path.exists(tu) else p],
                       cwd=root, capture_output=True, text=True, timeout=1800)
    return r.returncode, (r.stdout + r.stderr)[-2000:]

def writable_data(c, sec):
    return not (sec.flags & 0x20) and (sec.flags & 0x80000000)

def make_helper(n, lost):
    raw = os.path.join(OUT, 'raw', n); c = Coff(raw); d = bytearray(c.d)
    machine, nsec, ts, symptr, nsym, optsz, chars = struct.unpack_from('<HHIIIHH', d, 0)
    main_defs = syms(os.path.join(A, n))[0]
    ext = {y.name: y for y in c.symbols if y.section > 0 and y.storage == 2}
    missing = sorted(s for s in lost if s not in ext)
    want = {s for s in lost if s in ext}
    rejected = set()
    # closure: the sections the wanted functions reach; a function that touches file-private writable data is refused
    # (its copy here would have its own copy of that data)
    keep_ext = set(); seen = set()
    def visit(sym, root_name):
        stack = [sym.section]
        while stack:
            si = stack.pop()
            if si in seen: continue
            seen.add(si); sec = c.sections[si - 1]
            for va, symi, typ in sec.relocs:
                t = c.by_index[symi]
                if t.section <= 0: continue
                ts_ = c.sections[t.section - 1]
                if t.storage == 2:
                    if ts_.flags & 0x20:
                        if t.name not in main_defs and t.name not in keep_ext:
                            keep_ext.add(t.name); stack.append(t.section)   # needed and defined nowhere else
                    elif t.name not in main_defs:
                        keep_ext.add(t.name)                                # data only this object defines (a COMDAT)
                else:
                    if writable_data(c, ts_) and not lit(t.name): rejected.add(root_name)
                    elif ts_.flags & 0x20: stack.append(t.section)          # a private function: its private copy
    for s in sorted(want):
        keep_ext.add(s); visit(ext[s], s)
    want -= rejected
    if rejected:   # recompute without the refused roots
        keep_ext = set(); seen.clear(); r2 = set(rejected); rejected = set()
        for s in sorted(want): keep_ext.add(s); visit(ext[s], s)
        rejected |= r2; want -= rejected
    for y in c.symbols:
        if y.section <= 0 or y.storage != 2: continue
        symoff = symptr + y.index * 18; sec = c.sections[y.section - 1]
        if y.name in keep_ext and (y.name in want or y.name not in main_defs): continue
        if sec.flags & 0x20:
            d[symoff + 16] = 3                                   # file-private: dead weight
            if sec.flags & 0x1000:
                hdr = 20 + optsz + (sec.index - 1) * 40
                struct.pack_into('<I', d, hdr + 36, sec.flags & ~0x1000); sec.flags &= ~0x1000
        elif y.name in main_defs:
            struct.pack_into('<Ih', d, symoff + 8, 0, 0)         # the main object's
            if sec.flags & 0x1000:
                hdr = 20 + optsz + (sec.index - 1) * 40
                struct.pack_into('<I', d, hdr + 36, sec.flags & ~0x1000); sec.flags &= ~0x1000
    open(os.path.join(OUT, 'obj', n), 'wb').write(d)
    return {'provides': sorted(want), 'also': sorted(keep_ext - want), 'missing': missing, 'rejected': sorted(rejected)}

jobs = int(sys.argv[1]) if len(sys.argv) > 1 else 6
res = {}
with ThreadPoolExecutor(jobs) as ex:
    for (n, lost), (rc, log) in zip(work, ex.map(lambda w: compile_one(w[0]), work)):
        if rc: res[n] = {'error': log[-400:]}; continue
        res[n] = make_helper(n, lost)
json.dump(res, open(OUT + '/helpers.json', 'w'), indent=1)
k = collections.Counter()
for n, r in res.items():
    if 'error' in r: k['compile error'] += 1
    else:
        k['names provided'] += len(r['provides']); k['names missing'] += len(r['missing']); k['names refused'] += len(r['rejected'])
        k['files fully provided'] += not r['missing'] and not r['rejected']
print(dict(k))
for n, r in list(res.items()):
    if 'error' in r or r['missing'] or r['rejected']: print(' ', n, r.get('error', '')[:150], r.get('missing', [])[:2], r.get('rejected', [])[:2])

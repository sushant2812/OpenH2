"""Find clang objects whose packed-SSE instructions touch a global (absolute address) that does not
land 16-byte aligned in the linked exe. clang aligns its own globals to 16 and uses movaps/mulps on
them; rewrite.py moves those globals to retail addresses that may not be. Usage: mix_align.py MAP OBJDIR"""
import sys, os, re, subprocess, json, collections
mapf, objdir = sys.argv[1], sys.argv[2]
va = {}
for l in open(mapf, errors='replace'):
    f = l.split()
    if len(f) >= 3 and re.match(r'^000[0-9a-f]:', f[0]):
        try: va[f[1]] = int(f[2], 16)
        except ValueError: pass
# packed SSE forms whose memory operand need not be aligned
UNALIGNED = {'movups', 'movupd', 'movdqu', 'movlps', 'movhps', 'movlpd', 'movhpd', 'movss', 'movsd', 'movq', 'movd',
             'cvtps2pd', 'cvtdq2pd', 'cvtpi2ps', 'cvtps2pi', 'cvttps2pi', 'lddqu', 'movntss', 'movntsd', 'prefetcht0',
             'prefetchnta', 'prefetcht1', 'prefetcht2', 'pinsrw', 'pextrw', 'movmskps'}
def packed(m, ops):
    if m in UNALIGNED or '%xmm' not in ops: return False
    if m.endswith(('ss', 'sd')) and m not in ('movaps',): return False
    return m.endswith(('ps', 'pd')) or m.startswith(('movdqa', 'movntdq', 'movntps', 'movntpd')) or m.startswith('p')
bad = collections.defaultdict(set); unknown = collections.defaultdict(set); checked = 0
for n in sorted(os.listdir(objdir)):
    if not n.endswith('.obj'): continue
    out = subprocess.run(['llvm-objdump', '-d', '-r', '--no-show-raw-insn', os.path.join(objdir, n)], capture_output=True, text=True).stdout.splitlines()
    for i, l in enumerate(out):
        m = re.match(r'\s+[0-9a-f]+:\s+(\S+)\s+(.*)', l)
        if not m or not packed(m.group(1), m.group(2)): continue
        if i + 1 >= len(out) or 'IMAGE_REL_I386_DIR32' not in out[i + 1]: continue
        sym = out[i + 1].split()[-1]; ops = m.group(2)
        # the displacement: the absolute operand, a bare 0x.. or 0x..(index)
        d = re.search(r'(?:^|,\s*)(-?0x[0-9a-f]+)(?:\(|$|,)', ops)
        disp = int(d.group(1), 16) if d else 0
        checked += 1
        if sym not in va: unknown[n].add(sym); continue
        if (va[sym] + disp) % 16: bad[n].add('%s+%#x=%#x %s' % (sym, disp, va[sym] + disp, m.group(1)))
print('packed accesses to globals checked', checked)
print('objects with a misaligned one', len(bad))
for n, s in sorted(bad.items()): print(' ', n, sorted(s)[:3])
print('symbols not in the map', sum(len(s) for s in unknown.values()), dict(list(unknown.items())[:5]))
json.dump(sorted(bad), open(os.path.join(os.path.dirname(objdir.rstrip('/')), 'misaligned.json'), 'w'))

# 2: an instruction takes the address of a global that lands misaligned (lea / mov $ / push $), in an object
# that also uses aligned packed instructions through a register other than the stack: clang may know the
# global as 16-aligned and reach it through that register
risky = {}
for n in sorted(os.listdir(objdir)):
    if not n.endswith('.obj'): continue
    out = subprocess.run(['llvm-objdump', '-d', '-r', '--no-show-raw-insn', os.path.join(objdir, n)], capture_output=True, text=True).stdout.splitlines()
    taken = set(); regpacked = 0
    for i, l in enumerate(out):
        m = re.match(r'\s+[0-9a-f]+:\s+(\S+)\s+(.*)', l)
        if not m: continue
        mn, ops = m.groups()
        if packed(mn, ops) and re.search(r'\(%e(?!sp|bp)', ops): regpacked += 1
        if i + 1 < len(out) and 'IMAGE_REL_I386_DIR32' in out[i + 1] and (mn.startswith('lea') or ops.startswith('$') or mn == 'pushl'):
            sym = out[i + 1].split()[-1]
            if sym in va and va[sym] % 16 and not sym.startswith(('??_C@', '__real@', '__xmm@')): taken.add('%s@%#x' % (sym, va[sym]))
    if taken and regpacked: risky[n] = (regpacked, sorted(taken)[:4], len(taken))
print('objects taking a misaligned global address and using packed ops through a register', len(risky))
for n, v in sorted(risky.items()): print(' ', n, v)
json.dump(sorted(set(bad) | set(risky)), open(os.path.join(os.path.dirname(objdir.rstrip('/')), 'misaligned.json'), 'w'))

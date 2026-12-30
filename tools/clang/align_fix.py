"""align_fix.py MAP OBJ...: clang reads and writes some globals with aligned packed SSE instructions (movaps/movapd/
movdqa) because their type is 16-aligned, but rewrite puts them at retail addresses that are only 4- or 8-aligned
(render_queue's water globals at 0x4c1b08/0x4c1b38: a fault on 03b, 2026-12-29). This rewrites each such aligned move
to its unaligned twin of the same length, in place (movaps 0f 28/29 -> movups 0f 10/11, movapd 66 0f 28/29 ->
66 0f 10/11, movdqa 66 0f 6f/7f -> f3 0f 6f/7f). Any other packed instruction with a misaligned global operand
cannot be patched: it is listed, and the object should stay vc71. MAP: a link map of the same layout (the retail
addresses do not move). Prints what it did."""
import sys, re, subprocess, struct
sys.path.insert(0, '/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
# packed SSE forms whose memory operand need not be aligned
UNALIGNED = {'movups', 'movupd', 'movdqu', 'movlps', 'movhps', 'movlpd', 'movhpd', 'movss', 'movsd', 'movq', 'movd',
             'cvtps2pd', 'cvtdq2pd', 'cvtpi2ps', 'cvtps2pi', 'cvttps2pi', 'lddqu', 'movntss', 'movntsd', 'prefetcht0',
             'prefetchnta', 'prefetcht1', 'prefetcht2', 'pinsrw', 'pextrw', 'movmskps'}
def packed(m, ops):
    if m in UNALIGNED or '%xmm' not in ops: return False
    if m.endswith(('ss', 'sd')) and m not in ('movaps',): return False
    return m.endswith(('ps', 'pd')) or m.startswith(('movdqa', 'movntdq', 'movntps', 'movntpd')) or m.startswith('p')
va = {}
for l in open(sys.argv[1], errors='replace'):
    f = l.split()
    if len(f) >= 3 and re.match(r'^000[0-9a-f]:', f[0]):
        try: va[f[1]] = int(f[2], 16)
        except ValueError: pass
total_fixed = 0; refused = []
for p in sys.argv[2:]:
    c = Coff(p); d = bytearray(c.d); fixed = 0
    out = subprocess.run(['llvm-objdump', '-d', '-r', p], capture_output=True, text=True).stdout.splitlines()
    code = [x for x in c.sections if x.flags & 0x20 and x.data is not None]   # llvm-objdump shows them in this order
    k = -1; sec = None
    for i, l in enumerate(out):
        h = re.match(r'Disassembly of section (\S+):', l)
        if h: k += 1; sec = code[k] if k < len(code) and code[k].name == h.group(1) else None; continue
        m = re.match(r'\s+([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(\S+)\s+(.*)', l)
        if not m or not packed(m.group(3), m.group(4)): continue
        if i + 1 >= len(out) or 'IMAGE_REL_I386_DIR32' not in out[i + 1]: continue
        sym = out[i + 1].split()[-1]
        if sym not in va: continue
        dd = re.search(r'(?:^|,\s*)(-?0x[0-9a-f]+)(?:\(|$|,)', m.group(4)); disp = int(dd.group(1), 16) if dd else 0
        if (va[sym] + disp) % 16 == 0: continue
        mn = m.group(3); raw = bytes(int(x, 16) for x in m.group(2).split())
        # the section's file offset: llvm-objdump addresses are section offsets for COFF objects
        if sec is None: refused.append((p, mn, sym, 'section not matched')); continue
        o = sec.rawptr + int(m.group(1), 16)
        assert bytes(d[o:o + len(raw)]) == raw, (p, l)
        if mn == 'movaps' and raw[0] == 0x0f and raw[1] in (0x28, 0x29): d[o + 1] = raw[1] - 0x18
        elif mn == 'movapd' and raw[:2] == b'\x66\x0f' and raw[2] in (0x28, 0x29): d[o + 2] = raw[2] - 0x18
        elif mn == 'movdqa' and raw[:2] == b'\x66\x0f' and raw[2] in (0x6f, 0x7f): d[o] = 0xf3
        else: refused.append((p.split('/')[-1], mn, '%s+%#x=%#x' % (sym, disp, va[sym] + disp))); continue
        fixed += 1; print('  %s %s %s -> unaligned  %s+%#x=%#x' % (p.split('/')[-1], m.group(1), mn, sym, disp, va[sym] + disp))
    if fixed: open(p, 'wb').write(d); total_fixed += fixed
print('aligned moves made unaligned:', total_fixed)
print('cannot patch (keep these objects vc71):', len(refused))
for r in refused: print('  ', r)

"""port_sources.py MIXDIR OUT.txt: which compile each clang object of a mixed build (MIXDIR/obj_r/list.rsp, built on the
XDK's headers) was made from, found by its code sections' bytes (rewrite leaves code alone; align_fix may patch a few
instructions, so the compile matching the most sections wins). One line per object: NAME KIND, KIND one of
  old       clangcl_test4.py, upstream's float step of a7b39d1 (/home/claude/upfloat)      -> port: /home/claude/clangport4
  new       the same with upstream's newer float step (/home/claude/upfloat2)              -> port: /home/claude/clangport5
  oldgb     gb_compile.py (the file's own GAME_BUILD branches), old step                   -> port: /home/claude/clangport_gb
  newgb     gb_compile.py, new step                                                        -> port: /home/claude/clangport5gb
  oldchoice choice_compile.sh (t_slot_choice_argument as upstream's GAME_BUILD long), old -> port: /home/claude/clangport4c
  newchoice choice_compile.sh, new step                                                    -> port: /home/claude/clangport5c
build_port.sh takes each object from the port-header compile of the same kind. Where two compiles give the same code
the more particular one wins (choice, then GAME_BUILD, then plain; old step before new): clangtest4/obj itself holds
the GAME_BUILD objects of the files gb_compile.py built, so for those the GAME_BUILD compile is the one that was used.
Run in WSL."""
import os, sys, hashlib, collections
sys.path.insert(0, '/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
H = '/home/claude/'
KINDS = [('oldchoice', 'clangtest4c/obj'), ('newchoice', 'clangtest5c/obj'), ('oldgb', 'clangtest_gb/obj'),
         ('newgb', 'clangtest5gb/obj'), ('old', 'clangtest4/obj'), ('new', 'clangtest5/obj')]   # (ties: the first wins)

def sig(p):
    out = collections.Counter()
    for s in Coff(p).sections:
        if s.flags & 0x20 and s.rawsize: out[hashlib.md5(bytes(s.data)).hexdigest()] += 1
    return out

mix, outp = sys.argv[1], sys.argv[2]
lines, tally, partial = [], collections.Counter(), []
for l in open(mix + '/obj_r/list.rsp'):
    p = l.strip()
    if not p: continue
    b = os.path.basename(p); a = sig(p)
    score = {}
    for k, d in KINDS:
        q = H + d + '/' + b
        if os.path.exists(q): score[k] = sum((a & sig(q)).values())
    if not score: sys.exit('no compile found for ' + b)
    best = max(score.values()); kind = next(k for k, d in KINDS if score.get(k) == best)
    if best < sum(a.values()): partial.append('%s %d of %d code sections (%s)' % (b, best, sum(a.values()), kind))
    lines.append('%s %s' % (b, kind)); tally[kind] += 1
open(outp, 'w').write('\n'.join(sorted(lines)) + '\n')
print(dict(tally))
for x in partial: print('  partial match:', x)

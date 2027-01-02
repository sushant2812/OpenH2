#!/bin/bash
# mix_add.sh DIR OBJ...: puts clang objects into an existing mixed-build folder /home/claude/DIR (made by build_set.sh
# or by hand from clangmix12): rewrite (mix_rewrite.py) into DIR/obj_r, trap destructors made private, misaligned
# aligned moves made unaligned (as build_set.sh), then DIR/obj_r/list.rsp points each object's name at the new copy
# (added if the list had none). Prints the ??_E -> ??_G aliases the objects need that clangmix6/aliases.txt lacks.
# Link with DIR/link.sh LIST NAME (made here from clangmix12/link.sh if missing).
set -e
T=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
R=/home/claude/$1; shift
[ -f $R/obj_r/list.rsp ] || { echo "no $R/obj_r/list.rsp"; exit 1; }
W=$R/add_$$; rm -rf $W; mkdir -p $W/obj_r
printf '%s\n' "$@" > $W/in.rsp
cd /home/claude/native
python3 $T/mix_rewrite.py $W/in.rsp $W/obj_r > $W/rw_clang.txt; grep -v "  field:" $W/rw_clang.txt | tail -2
python3 $T/trap_dtors.py $W/obj_r | tail -1
MAP=$T/align_ref.map   # global addresses for align_fix (a copy of clang36.map; retail addresses do not move)
python3 $T/align_fix.py $MAP $W/obj_r/*.obj | tail -2
for o in $W/obj_r/*.obj; do mv -f $o $R/obj_r/; done
python3 - $R $W/in.rsp <<'PY'
import os, sys, subprocess
R, inr = sys.argv[1], sys.argv[2]
new = {os.path.basename(l.strip()): R + '/obj_r/' + os.path.basename(l.strip()) for l in open(inr) if l.strip()}
out, seen = [], set()
for l in open(R + '/obj_r/list.rsp'):
    l = l.strip()
    if l: b = os.path.basename(l); out.append(new.get(b, l)); seen.add(b)
out += [p for b, p in sorted(new.items()) if b not in seen]
open(R + '/obj_r/list.rsp', 'w').write('\n'.join(out) + '\n')
print('list.rsp: %d of %d objects from %s/obj_r' % (sum(1 for l in out if l.startswith(R + '/')), len(out), R))
def defs(p):
    return {l.split()[-1] for l in subprocess.run(['llvm-nm', p], capture_output=True, text=True).stdout.splitlines()
            if len(l.split()) >= 2 and l.split()[-2] in ('T', 't', 'R', 'w')}
have = {l.strip() for l in open('/home/claude/clangmix6/aliases.txt') if l.strip()}
miss = []
for b, p in new.items():
    a = defs(p); v = defs('/mnt/g/RecompProjects/h2c-build/obj2_latest/' + b)
    miss += ['/alternatename:%s=??_G%s' % (s, s[4:]) for s in sorted(v) if s.startswith('??_E') and s not in a and '??_G' + s[4:] in a]
print('aliases missing:', [m for m in miss if m not in have])
PY
rm -rf $W
[ -f $R/link.sh ] || sed "s#/home/claude/clangmix12/obj_r/list.rsp#$R/obj_r/list.rsp#" /home/claude/clangmix12/link.sh > $R/link.sh

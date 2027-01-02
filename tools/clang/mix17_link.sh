# link with the clangmix6 objects named in $1 swapped in; exe to launcher/H2C_$2_test.exe
set -e
python3 - "$1" <<'PY'
import os,sys
want={l.strip() for l in open(sys.argv[1]) if l.strip()}
mine={os.path.basename(l.strip()):l.strip() for l in open('/home/claude/clangmix10/obj_r/list.rsp') if l.strip()}
out=[];n=0
for l in open('/home/claude/native/objects_r.rsp'):
    l=l.strip()
    if not l: continue
    b=os.path.basename(l)
    if b in want and b in mine: out.append(mine[b]); n+=1
    else: out.append(l)
out+=[l.strip() for l in open('/home/claude/clangmix6/aliases.txt') if l.strip()]
import glob; dn=sorted(glob.glob('/home/claude/clangmix9/donor/donor_*.obj')); out+=dn; out+=[l.strip() for l in open('/home/claude/clangmix9/donor/aliases.txt') if l.strip()]; print('donor objects',len(dn))
H='/home/claude/clanghelp/obj_r'; hs=[os.path.join(H,b) for b in sorted(want) if os.path.exists(os.path.join(H,b))]; out+=hs; print('helper objects',len(hs))
open('/home/claude/clangmix4/objects_r_mix.rsp','w').write('\n'.join(out)+'\n'); print('swapped',n,'of',len(want))
PY
cd /mnt/g/RecompProjects/h2c-build && sh build_clangmix4.sh > build_$2.log 2>&1 || { grep -iE "undefined|error" build_$2.log | head -30; exit 1; }
cp out_clangmix4/halo2_native.exe /mnt/g/RecompProjects/Halo-2-Classic/launcher/H2C_$2_test.exe
cp out_clangmix4/halo2_native.map /mnt/g/RecompProjects/Halo-2-Classic/tools/clang/$2.map
echo linked $2

"""rewrite.py for a few clang objects: same code, its own input list and output folder (obj_r and objects_r.rsp untouched)."""
import sys,os
src=open('/mnt/g/RecompProjects/Halo-2-Classic/scripts/rewrite.py').read()
src=src.replace("objs=[l.strip() for l in open(NAT+'/objects2.rsp') if l.strip()]","objs=[l.strip() for l in open(sys.argv[1]) if l.strip()]")
src=src.replace("out_dir=NAT+'/obj_r'","out_dir=sys.argv[2]")
src=src.replace("open(NAT+'/objects_r.rsp','w')","open(sys.argv[2]+'/list.rsp','w')")
src=src.replace("open(NAT+'/renamed_statics.json','w')","open(sys.argv[2]+'/renamed_statics.json','w')")
assert src.count('sys.argv[')==4
exec(compile(src,'rewrite_mix','exec'))

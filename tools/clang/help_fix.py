"""helper objects: names the plan places at retail addresses become references (as rewrite.py does for every object)"""
import json,os,sys,struct
sys.path.insert(0,'/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
plan=json.load(open('/home/claude/native/plan.json'))['plan']
D=sys.argv[1] if len(sys.argv)>1 else '/home/claude/clanghelp'   # (help_fix.py [DIR]: DIR/obj -> DIR/obj_r)
H=D+'/obj'; O=D+'/obj_r'; os.makedirs(O,exist_ok=True); tot=0
for n in sorted(os.listdir(H)):
    c=Coff(os.path.join(H,n)); d=bytearray(c.d)
    machine,nsec,ts,symptr,nsym,optsz,chars=struct.unpack_from('<HHIIIHH',d,0)
    for y in c.symbols:
        if y.section>0 and y.storage==2 and y.name in plan:
            s=c.sections[y.section-1]
            if s.flags&0x20: continue
            struct.pack_into('<Ih',d,symptr+y.index*18+8,0,0); tot+=1
            if s.flags&0x1000:
                struct.pack_into('<I',d,20+optsz+(s.index-1)*40+36,s.flags&~0x1000); s.flags&=~0x1000
    open(os.path.join(O,n),'wb').write(d)
print('plan names made references',tot)

import json,os,sys
sys.path.insert(0,'/mnt/g/RecompProjects/Halo-2-Classic/scripts'); from coff import Coff
NAT='/home/claude/native'; plan=json.load(open(NAT+'/plan.json'))['plan']
L={l.strip() for l in open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/lists/list25.txt') if l.strip()}
H='/home/claude/clanghelp/obj'; n_in=0; hits=[]
for n in sorted(L):
    p=os.path.join(H,n)
    if not os.path.exists(p): continue
    n_in+=1; c=Coff(p)
    for y in c.symbols:
        if y.section>0 and y.storage==2 and y.name in plan: hits.append((n,y.name))
print('helpers in list25',n_in,'plan names defined in them',len(hits),hits[:10])

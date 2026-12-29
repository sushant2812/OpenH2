import json,os,collections,subprocess
src=open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/mix_pick12.py').read()
head=src.split("why = collections.Counter(); cand = {}; stats_ci = {}")[0]
exec(head)
def info(p):
    c=Coff(p); r={}
    for y in c.symbols:
        if y.section>0 and y.storage in (2,3):
            sec=c.sections[y.section-1]
            r.setdefault(y.name,(y.storage,'code' if sec.flags&0x20 else 'data', bool(sec.flags&0x1000)))
    return r
def sizes(p):
    r={}
    for l in subprocess.run(['llvm-nm','-S',p],capture_output=True,text=True).stdout.splitlines():
        f=l.split()
        if len(f)==4: r[f[3]]=int(f[1],16)
    return r
blocked={}; kinds=collections.Counter(); perfile={}
for n in sorted(ok_compile):
    if n not in V: continue
    da, ua, ta = syms(os.path.join(A, n)); db, ub, tb = V[n]
    extra=[s for s in da if not lit(s) and s not in db]
    if extra:
        cc=comdat_of(os.path.join(A,n)); bad=False
        for s in extra:
            if any(s in names for names in vt.values()): bad=True;break
            for o in OWNER.get(s,()):
                if not (cc.get(s) and comdat_of(os.path.join(B,o)).get(s)): bad=True;break
            if bad: break
        if bad: continue
    if {s for s in ua if s not in known and s not in CRT}: continue
    if plan_fits(n): continue
    L=(da|db)&refs
    if not L: continue
    ia=info(os.path.join(A,n)); ib=info(os.path.join(B,n)); sa=sizes(os.path.join(A,n)); sb=sizes(os.path.join(B,n))
    res=[]
    for s in sorted(L):
        a=ia.get(s); b=ib.get(s)
        if s in plan: k='plan data (retail address either way)'
        elif not a: k='clang lacks it (vc71 %s)'%(b[1] if b else '?')
        elif a[0]!=2: k='clang has it file-private'
        elif b and a[1]!=b[1]: k='kind differs'
        elif a[1]=='code': k='code, external in clang'
        elif sa.get(s)!=sb.get(s): k='data, size differs %s vs %s'%(sa.get(s),sb.get(s))
        else: k='data, same size'
        res.append((s,k)); kinds[k.split(' (')[0] if k.startswith('clang lacks') else k]+=1
    perfile[n]=res
ok=[n for n,r in perfile.items() if all(k in ('plan data (retail address either way)','code, external in clang','data, same size') for s,k in r)]
print('files',len(perfile),'all labels fine',len(ok))
print(kinds.most_common())
for n,r in perfile.items():
    if n not in ok: print(n,[x for x in r if x[1] not in ('plan data (retail address either way)','code, external in clang','data, same size')][:3])
json.dump(perfile,open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/asm_an.json','w'),indent=1)

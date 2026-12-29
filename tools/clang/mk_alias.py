"""/alternatename lines: a ??_E (vector deleting destructor) a clang object no longer defines goes to its ??_G"""
import sys,subprocess
S='/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
def defs(p):
    return {l.split()[-1] for l in subprocess.run(['llvm-nm',p],capture_output=True,text=True).stdout.splitlines() if len(l.split())>=2 and l.split()[-2] in ('T','t','R','w')}
out=[]
for n in open(sys.argv[1]).read().split():
    a=defs('/home/claude/clangtest4/obj/'+n); b=defs('/mnt/g/RecompProjects/h2c-build/obj2_latest/'+n)
    for s in sorted(b):
        if s.startswith('??_E') and s not in a and '??_G'+s[4:] in a: out.append('/alternatename:%s=??_G%s'%(s,s[4:]))
open(sys.argv[2],'w').write('\n'.join(out)+'\n'); print('aliases',len(out))

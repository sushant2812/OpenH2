import json,re,glob,collections
pf=json.load(open(r'G:\RecompProjects\Halo-2-Classic\tools\clang\asm_an.json'))
L=r'G:\RecompProjects\Halo-2-Classic\layer3'
text={f:open(f,errors='replace').read() for f in glob.glob(L+r'\*.c')+glob.glob(L+r'\*.cpp')+glob.glob(L+r'\*.h')}
decl={}
for f,t in text.items():
    for m in re.finditer(r'([^;{}\n]*?)\b(\w+)\s*(\([^;]*?\)|\[\s*\])?\s*__asm__\("([^"]+)"\)',t):
        decl.setdefault(m.group(4),[]).append((f.split('\\')[-1],m.group(2),'array' if m.group(3) and m.group(3).startswith('[') else ('func' if m.group(3) else 'var'),m.group(1).strip()[-60:]))
cnt=collections.Counter(); show=[]
for n,r in pf.items():
    for s,k in r:
        if k!='code, external in clang': continue
        for f,cname,kind,pre in decl.get(s,[('?','?','?','')]):
            # how is the C name used?
            uses=[]
            for t in text.values():
                for m in re.finditer(r'.{0,50}\b'+re.escape(cname)+r'\b.{0,50}',t): uses.append(m.group(0))
            patched=[u for u in uses if re.search(r'memcmp|memcpy|\*\(\s*(DWORD|BYTE|WORD|unsigned)|\(BYTE \*\)|\(DWORD\)|VirtualProtect|\[0\]\s*=|0xe9|0xe8|h2n_patch|hook',u) and '__asm__' not in u]
            k2=kind+(' PATCHED?' if patched else '')
            cnt[k2]+=1
            if patched or kind!='func': show.append((n,s[:60],cname,kind,patched[:2]))
print(cnt)
for x in show: print(x)

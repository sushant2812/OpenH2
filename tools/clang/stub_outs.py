"""stub_outs.py: which arguments of the console's API functions are outputs, read once from the XDK's headers (their
OUT marks), for the stand-ins a build with no SDK writes (mkstubs_port.py). Writes tools/clang/stub_outs.json:
{name: [the number of arguments, their bytes, [[the index of each output argument, its offset on the stack, the size
of its record], ...]]} for every function upstream's port headers
declare and every name the game objects leave unresolved (unresolved3.json), where the XDK declares it. Only the facts
are kept - no prototype, no type: the sizes a stand-in clears come from the port headers' own declarations when the
stand-ins are written. The rule is mkstubs3.py's: an argument marked OUT and not IN, of a pointer type that is not
void *. Run in WSL, where the XDK headers are."""
import json, os, re, sys, glob
S = '/mnt/g/RecompProjects/Halo-2-Classic'
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
include = '/home/claude/sdk/xbox/include'
unresolved = '/home/claude/native/unresolved3.json'

# mkstubs3.py's reading of the XDK's declarations (its functions declaration, split_params and void_like, as they are)
src = open(S + '/scripts/mkstubs3.py').read()
ns = {'re': re}
exec(src[src.index('def declaration'):src.index('typed, plain = [], []')], ns)
text = ''
for path in sorted(glob.glob(os.path.join(include, '*.h')) + glob.glob(os.path.join(include, '*.H'))):
    t = open(path, errors='replace').read()
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S); t = re.sub(r'//[^\n]*', ' ', t)
    text += '\n' + t
ns['text'] = text

names = set()
for p in glob.glob(root + '/port/platform/*.h'):
    t = open(p, errors='replace').read()
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
    names.update(re.findall(r'\b(?:WINAPI|__stdcall|CALLBACK)\s+\**\s*([A-Za-z_]\w*)\s*\(', t))
if os.path.exists(unresolved):
    names.update(re.sub(r'@\d+$', '', n.lstrip('_@')) for n in json.load(open(unresolved)) if not n.startswith('?'))

out, none = {}, 0
for name in sorted(names):
    d = ns['declaration'](name)
    if not d: none += 1; continue
    ps = ns['split_params'](d[1])
    if len(ps) == 1 and ps[0] in ('void', 'VOID', ''): ps = []
    zero = []
    for i, p in enumerate(ps):
        words = p.split()
        m = re.match(r'^(.*?)(\b[A-Za-z_]\w*)\s*(\[[^\]]*\])?$', re.sub(r'\b(IN|OUT|OPTIONAL)\b', '', p).strip())
        if not m: zero = None; break
        kind = m.group(1).strip()
        if 'OUT' in words and 'IN' not in words and not ns['void_like'].match(kind) and \
           (kind.endswith('*') or re.match(r'^(const\s+)?(P|LP)[A-Z]', kind)):
            zero.append(i)
    if zero is None: continue
    out[name] = [len(ps), zero]

# each output's place on the stack and the size of the record it points to, by the XDK's own declarations (the probe
# mkstubs_port.py runs on the port headers, here on the XDK's): [arguments, argument bytes, [[index, offset, size], ...]]
sys.path.insert(0, S + '/tools/clang'); import mkstubs_port as mp
facts = mp.probe_facts({n: out[n] for n in out}, mp.flags('clangcl_test4.py'), '/home/claude/stub_outs_probe', {})
for n in list(out):
    f = facts.get(n)
    if not f: del out[n]; continue
    out[n] = [f[0], f[1], [[i, f[2][i][0], f[2][i][1]] for i in out[n][1]]]
open(S + '/tools/clang/stub_outs.json', 'w', newline='\n').write('{\n' + ',\n'.join('"%s": %s' % (n, json.dumps(out[n])) for n in sorted(out)) + '\n}\n')
print('stub_outs.json: %d functions (%d with outputs, %d outputs); %d names the XDK does not declare as a function' % (
    len(out), sum(1 for v in out.values() if v[2]), sum(len(v[2]) for v in out.values()), none))

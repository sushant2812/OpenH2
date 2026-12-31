"""mkstubs_port.py <unresolved.json> <defined.txt> <out.S> <returns.json>: mkstubs3.py's stand-ins for a build with no
SDK - every Xbox library symbol the game objects need and the layer does not define, the same set, the same index, log
line and return value - written in assembly only. Where stub_outs.json (read once from the XDK by stub_outs.py) says
which arguments are outputs, the stand-in clears each one as mkstubs3.py's C++ stand-in does (if the pointer is not
null, the whole record it points to). The record's size and the argument's place on the stack are those of upstream's
port headers' declaration of the function - the records the port-built game passes (some are smaller than the XDK's:
an XDK-sized clear would run past them); a member function there (the voice engine's, port_aliases.txt names it) has
the object first, as its stdcall call pushes it. Where the port headers do not declare the function (the game declares
it itself) or declare that argument as void * (always passed null), stub_outs.json's XDK place and size are used, as
mkstubs3.py's stand-in clears. The places and sizes are read by compiling a probe of the declarations with
clangcl_port2.py's flags (no SDK). The tables (h2n_stub_names, _returns, _cleared, _count) are mkstubs3.py's. Writes
OUT.S and OUT.S.cleared.json (what each stand-in clears); prints what it did and each function whose port declaration
has another argument count or size than the XDK's (cleared as the XDK's then: none differ so far). Run in WSL.
Env STUB_DRIVER=clangcl_test4.py: probe the XDK's declarations instead (a compare)."""
import json, os, re, sys, subprocess
T = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
root = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'

PROBE = r'''#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
template <unsigned I, class... A> struct stub_nth;
template <class H, class... R> struct stub_nth<0, H, R...> { typedef H t; };
template <unsigned I, class H, class... R> struct stub_nth<I, H, R...> { typedef typename stub_nth<I - 1, R...>::t t; };
template <unsigned I, class... A> struct stub_off { enum { v = 0 }; };
template <unsigned I, class H, class... R> struct stub_off<I, H, R...> { enum { v = I ? ((sizeof(H) + 3) & ~3u) + stub_off<(I ? I - 1 : 0), R...>::v : 0 }; };
template <class F> struct stub_fn;
template <class Ret, class... A> struct stub_fn<Ret __stdcall(A...)>
{
	enum { n = sizeof...(A), bytes = stub_off<sizeof...(A), A..., int>::v };
	template <unsigned I> struct at { typedef typename stub_nth<I, A...>::t t; enum { off = stub_off<I, A...>::v }; };
};
template <class Ret, class... A> struct stub_fn<Ret (__stdcall *)(A...)> : stub_fn<Ret __stdcall(A...)> { };
template <class Ret, class C, class... A> struct stub_fn<Ret (__stdcall C::*)(A...)> : stub_fn<Ret __stdcall(C *, A...)> { };
'''

def flags(driver):
    """a compile driver's clang flags (port_layout.py's reading of them)"""
    pl = open(T + '/port_layout.py', encoding='utf-8').read(); pl = pl[:pl.index('names = set()')]
    g = {'__name__': 'mkstubs_port'}; argv = sys.argv; sys.argv = ['port_layout.py']
    try: exec(compile(pl, 'port_layout.py', 'exec'), g)
    finally: sys.argv = argv
    return g['driver_flags'](driver)

def probe_facts(funcs, fl, work, members):
    """funcs {name: [.., indices]} (the last item: the output indices, or [index, ...] lists) -> {name: (arguments,
    argument bytes, {index: (offset, size)})} for each name the headers declare as a function (members {name: 'C::M'}:
    a member function's, the object first); an output whose record has no size (void *) is left out"""
    os.makedirs(work, exist_ok=True)
    lines = []   # (key, text)
    for n, f in sorted(funcs.items()):
        e = 'decltype(&%s)' % members[n] if n in members else 'decltype(%s)' % n
        lines.append(((n, None), 'extern "C" const long long N_%s = stub_fn<%s>::n, B_%s = stub_fn<%s>::bytes;' % (n, e, n, e)))
        for i in [x[0] if isinstance(x, list) else x for x in f[-1]]:
            lines.append(((n, i), 'extern "C" const long long O_%s_%d = stub_fn<%s>::at<%d>::off;' % (n, i, e, i)))
            lines.append(((n, i), 'extern "C" const long long Z_%s_%d = sizeof(*(stub_fn<%s>::at<%d>::t)0);' % (n, i, e, i)))
    dropped = set()
    for _ in range(16):
        head = PROBE.split('\n'); first = len(head) + 1
        keep = [l for l in lines if l[0] not in dropped and (l[0][0], None) not in dropped]
        cpp, ll = work + '/probe.cpp', work + '/probe.ll'
        open(cpp, 'w').write('\n'.join(head + [t for _, t in keep]) + '\n')
        r = subprocess.run(['clang++'] + fl + ['-ferror-limit=0', '-S', '-emit-llvm', '-o', ll, cpp], cwd=root, capture_output=True, text=True)
        if r.returncode == 0: break
        bad = {int(m.group(1)) - first for m in re.finditer(re.escape(cpp) + r':(\d+):\d+: error', r.stderr)}
        bad = {keep[i][0] for i in bad if 0 <= i < len(keep)}
        if not bad: print(r.stderr[:2000]); sys.exit(1)
        dropped |= bad
    else: sys.exit('the probe does not compile')
    v = {m.group(1): int(m.group(2)) for m in re.finditer(r'@(\w+) = [^=]*?constant i64 (-?\d+)', open(ll).read())}
    out = {}
    for n, f in funcs.items():
        if 'N_' + n not in v: continue
        outs = {}
        for i in [x[0] if isinstance(x, list) else x for x in f[-1]]:
            if 'Z_%s_%d' % (n, i) in v: outs[i] = (v['O_%s_%d' % (n, i)], v['Z_%s_%d' % (n, i)])
        out[n] = (v['N_' + n], v['B_' + n], outs)
    return out

if __name__ == '__main__':
    W = os.environ.get('STUB_WORK', '/home/claude/stubs_port')
    unresolved = json.load(open(sys.argv[1]))
    have = set(open(sys.argv[2]).read().split())
    out_asm = sys.argv[3]
    returns = json.load(open(sys.argv[4])) if os.path.exists(sys.argv[4]) else {}
    outs = json.load(open(T + '/stub_outs.json'))

    # which symbols need a stand-in: mkstubs3.py's own rule, as it is
    src = open('/mnt/g/RecompProjects/Halo-2-Classic/scripts/mkstubs3.py').read()
    ns = {'re': re, 'unresolved': unresolved, 'have': have}
    exec(src[src.index('xbox = re.compile'):src.index("# ---- the SDK's declarations")], ns)
    wanted = ns['wanted']

    # the member functions the port headers declare for an XDK function (port_aliases.txt: ?Method@Class@@... _Class_Method@N)
    members = {}
    for l in open(T + '/port_aliases.txt'):
        m = re.match(r'^\?(\w+)@(\w+)@@\S*\s+_(\w+)@\d+\s*$', l)
        if m and m.group(3) == m.group(2) + '_' + m.group(1): members[m.group(3)] = '%s::%s' % (m.group(2), m.group(1))
    bases = {re.sub(r'@\d+$', '', s.lstrip('_@')) for s, _ in wanted if not s.startswith(('?', '@'))}
    funcs = {b: outs[b] for b in bases if b in outs}
    facts = probe_facts(funcs, flags(os.environ.get('STUB_DRIVER', 'clangcl_port2.py')), W, members)

    stubs, cleared, notes, from_xdk = [], {}, [], []
    for k, (sym, pop) in enumerate(wanted):
        base = re.sub(r'@\d+$', '', sym.lstrip('_@'))
        zero = []
        if not sym.startswith(('?', '@')) and base in outs:
            n, nbytes, xo = outs[base]
            f = facts.get(base)
            if f and (f[0] != n or f[1] != nbytes):
                notes.append('%s: %d arguments (%d bytes) on the port, %d (%d) on the XDK: cleared as the XDK\'s' % (base, f[0], f[1], n, nbytes)); f = None
            for i, xoff, xsize in xo:
                if f and i in f[2]: zero.append(tuple(f[2][i]))
                else: zero.append((xoff, xsize)); from_xdk.append('%s %d' % (base, i))
            cleared[k] = len(zero)
        stubs.append((k, sym, pop, int(returns.get(sym, 0)) & 0xffffffff, zero))

    a = ['/* generated by mkstubs_port.py: the stand-ins for a build with no SDK (outputs cleared to the port headers\' record',
         '   sizes), and the tables for all stand-ins */', '.text']
    for k, sym, pop, value, zero in stubs:
        a += ['.globl "%s"' % sym, '"%s":' % sym, '  pushl %ecx', '  pushl %edx', '  pushl $%d' % k, '  call _h2n_stub_hit',
              '  addl $4,%esp', '  popl %edx', '  popl %ecx']
        for j, (off, size) in enumerate(zero):   # (the argument at off from the first: 16 + off above esp, past edi ecx eax)
            a += ['  pushl %edi', '  pushl %ecx', '  pushl %eax', '  movl %d(%%esp),%%edi' % (16 + off), '  testl %edi,%edi',
                  '  jz LZ%d_%d' % (k, j), '  xorl %eax,%eax', '  movl $%d,%%ecx' % size, '  cld', '  rep stosb',
                  'LZ%d_%d:' % (k, j), '  popl %eax', '  popl %ecx', '  popl %edi']
        a += [('  movl $0x%x,%%eax' % value) if value else '  xorl %eax,%eax', ('  ret $%d' % pop) if pop else '  ret']
    names = [sym for sym, _ in wanted]
    a += ['.section .rdata,"dr"', '.globl _h2n_stub_names', '_h2n_stub_names:'] + ['  .long LN%d' % k for k in range(len(names))]
    a += ['LN%d: .asciz "%s"' % (k, n) for k, n in enumerate(names)]
    a += ['.globl _h2n_stub_returns', '_h2n_stub_returns:'] + ['  .long 0x%x' % s[3] for s in stubs]
    a += ['.globl _h2n_stub_cleared', '_h2n_stub_cleared:'] + ['  .long %d' % cleared.get(k, -1) for k in range(len(names))]
    a += ['.globl _h2n_stub_count', '_h2n_stub_count: .long %d' % len(names), '.globl __except_list', '__except_list = 0']
    open(out_asm, 'w').write('\n'.join(a) + '\n')
    json.dump({s[1]: s[4] for s in stubs if s[4]}, open(out_asm + '.cleared.json', 'w'), indent=0)
    print('stand-ins: %d (%d with a known prototype, clearing %d outputs - %d by the XDK\'s place and size; %d plain; %d return a failure code)' % (
        len(names), len(cleared), sum(len(s[4]) for s in stubs), len(from_xdk), len(names) - len(cleared), sum(1 for s in stubs if s[3])))
    if from_xdk: print('  by the XDK\'s:', ', '.join(from_xdk))
    for n in notes: print('  ' + n)

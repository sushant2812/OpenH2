import sys
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
def get(n):
    for l in open(S + '\\pd_%s.txt' % n):
        if 'pool actor each' in l:
            p = l.split(':', 1)[1].split()
            return int(l.split('each')[1].split(':')[0]), p
a_each, a = get(sys.argv[1]); _, b = get(sys.argv[2])
print('each', hex(a_each), 'words', len(a), len(b))
per = a_each // 4
for i, (x, y) in enumerate(zip(a, b)):
    if x != y:
        print('actor %3d +%04x  clang24 %s  search %s' % (i // per, (i % per) * 4, x, y))

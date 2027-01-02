"""pd_diff3.py A B POOL: the words of POOL's dump that differ between pd_A.txt and pd_B.txt"""
import sys
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
pool = sys.argv[3]
def get(n):
    for l in open(S + '\\pd_%s.txt' % n):
        if l.startswith('  pool %s each' % pool):
            return int(l.split('each')[1].split(':')[0]), l.split(':', 1)[1].split()
each, a = get(sys.argv[1]); _, b = get(sys.argv[2])
print(pool, 'each', hex(each), 'words', len(a), len(b))
per = each // 4; k = 0
for i, (x, y) in enumerate(zip(a, b)):
    if x != y:
        k += 1
        if k <= 40: print('  %4d +%04x  %s  %s' % (i // per, (i % per) * 4, x, y))
print('differing words', k)

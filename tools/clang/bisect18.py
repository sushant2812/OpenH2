"""bisect18 (2026-12-30): bisect17's search, K tests at a time. The same groups, the same halving (find2: the second half
tested with the first half's clean files in the link, so a pair split by the halving is still found), the same check of
each group's accepted set - but the search is written as a function of the results known so far: a dry run of it names
the next test it needs, and dry runs with that test's outcome assumed (parts, clean) name the tests after it. The K most
likely of those (breadth first: the next test, then both of its outcomes' next tests, ...) are linked one after another
(clangbsA, clangbsB, ...) and played side by side, one run each, every run's trace compared with the reference. The
reference is the base set's own run (two runs of one build, which must agree), as in bisect17.
Env as bisect17: B17_REC, B17_BASE (a list in lists/ always linked, or none), B17_LIST, B17_LINK, BS_STOP, BS_SKIP;
BS_PAR = K (default 4); BS_IGNORE = pool name prefixes left out of the compare (a recording whose runs part there). Log bisect18.log and stdout; results (resumable) bisect18_<tag>_<base>_<stop>_<list>.json,
reference bisect18_<tag>_<base>_<stop>_reference_trace.txt. Exit 3: bisect17.stop found (between tests); 2: a game
is running; 4: a group's accepted set parts (the halving missed a pair); 1: a link or a run failed."""
import json, os, re, subprocess, sys, time, shutil
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
SW = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
H = r'G:\RecompProjects\Halo-2-Classic'
STOP = int(os.environ.get('BS_STOP', '4000'))
REC = os.environ.get('B17_REC', '03b_newmombasa_easy')
BASEL = os.environ.get('B17_BASE', 'none')
LISTN = os.environ.get('B17_LIST', 'list30')
LINK = os.environ.get('B17_LINK', SW + '/mix17_link.sh')
K = max(1, int(os.environ.get('BS_PAR', '4')))
IGNORE = tuple(x for x in os.environ.get('BS_IGNORE', '').split(',') if x)   # (pools whose names start so are left out of the
# compare: those that part two runs of one build on this recording - 04b's particles, effects, decals and lights from ~6065)
NAMES = ['clangbs' + chr(ord('A') + i) for i in range(K)]
sys.path.insert(0, H + r'\scripts'); import determinism as d
TAG = REC.split('_')[0]
REFP = S + r'\bisect18_%s_%s_%d_reference_trace.txt' % (TAG, BASEL, STOP)
ref = d.load_trace(REFP, upto=STOP) if os.path.exists(REFP) else None
if ref and max(ref) < STOP - 5: ref = None
RES = S + r'\bisect18_%s_%s_%d_%s.json' % (TAG, BASEL, STOP, LISTN)
SIM = [set(g.split(',')) for g in os.environ.get('BS_SIM', '').split(';') if g]   # (a check of the search alone, no games:
# sets of files that part when all of one set are linked; nothing written)
results = json.load(open(RES)) if os.path.exists(RES) and not SIM else {}
ROUNDS = [0]

def log(*a):
    line = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a)
    print(line, flush=True)
    if not SIM: open(S + r'\bisect18.log', 'a').write(line + '\n')

def key(objs): return ','.join(sorted(set(objs)))

def user_game():
    out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    return [l.split()[0] for l in out.splitlines() if l.startswith(('h2c', 'halo', 'h2classic', 'h2content', 'h2mobile'))]

def compare(path):
    a = d.load_trace(path, upto=STOP)
    if not a: return 'no trace'
    if max(a) < min(STOP, max(ref)) - 5: return 'stopped at tick %d (crash or hang)' % max(a)
    for t in sorted(set(a) & set(ref)):
        x, y = a[t], ref[t]
        what = ['pool ' + k for k in sorted(set(x['pools']) | set(y['pools'])) if x['pools'].get(k) != y['pools'].get(k) and not k.startswith(IGNORE)]
        if x['state'] != y['state']: what.insert(0, 'state')
        if what: return 'tick %d: %s' % (t, ', '.join(what[:6]))
    return None

def between_tests():
    if os.path.exists(S + r'\bisect17.stop'):
        log('bisect17.stop found: stopping between tests'); sys.exit(3)
    if user_game():
        log('a game is running (%s): stopping the search' % user_game()); sys.exit(2)

def link(objs, name, label):
    open(S + r'\bs18_list.txt', 'w', newline='\n').write('\n'.join(sorted(set(objs) | BASE)) + '\n')
    r = subprocess.run(['wsl', 'sh', LINK, SW + '/bs18_list.txt', name], capture_output=True, text=True)
    if 'linked' not in r.stdout:
        log('LINK FAILED', label, r.stdout[-800:], r.stderr[-400:]); sys.exit(1)

def play(exes, runs):
    return subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                           REC, '--exes', ','.join(exes), '--conditions', ','.join(['fast'] * runs), '--stop', str(STOP), '--parallel'],
                          cwd=H, capture_output=True, text=True)

def run_dir(i): return H + r'\launcher\autotest\determinism\%s\%d_fast' % (REC, i)

def base_test(objs, label):
    """the base set, two runs of one build: the reference (made here if there is none yet) and the check that it repeats"""
    global ref
    k = key(objs)
    if SIM: results[k] = {'clean': True, 'diff': None}; return results[k]
    if k in results and ref is not None: return results[k]
    between_tests(); link(objs, NAMES[0], label)
    r = play(['H2C_%s_test.exe' % NAMES[0]], 2)
    if not re.search(r'1_fast\s+\d+ ticks', r.stdout) or not os.path.exists(run_dir(1) + r'\trace.txt'):
        log('NO RUN', label, r.stdout[-1500:]); sys.exit(1)
    same = re.search(r'2_fast against 1_fast: identical', r.stdout) is not None
    if ref is None:
        ref = d.load_trace(run_dir(1) + r'\trace.txt', upto=STOP); shutil.copy(run_dir(1) + r'\trace.txt', REFP)
    diff = compare(run_dir(1) + r'\trace.txt')
    results[k] = {'clean': diff is None, 'diff': diff, 'n': len(objs), 'self_same': same}
    json.dump(results, open(RES, 'w'))
    log('%-28s n=%-4d %s%s' % (label, len(objs), 'CLEAN' if diff is None else 'PARTS ' + diff, '' if same else '  (runs differ!)'))
    return results[k]

def run_many(sets, prefix=''):
    """SETS [(objs, label)], none known yet: each linked as clangbsA, B, ... and played side by side, one run each
    (results under PREFIX + the set's key: 'again:' for the culprits' second runs)"""
    ROUNDS[0] += 1
    if SIM:
        for objs, label in sets:
            bad = any(g <= set(objs) for g in SIM)
            results[prefix + key(objs)] = {'clean': not bad, 'diff': 'sim' if bad else None}
        return
    between_tests()
    for (objs, label), n in zip(sets, NAMES): link(objs, n, label)
    r = play(['H2C_%s_test.exe' % n for n in NAMES[:len(sets)]], max(2, len(sets)))   # (determinism.py wants two runs or
    # more: a lone set plays twice, its second run the same build again)
    for i, (objs, label) in enumerate(sets, 1):
        if not re.search(r'%d_fast\s+\d+ ticks' % i, r.stdout) or not os.path.exists(run_dir(i) + r'\trace.txt'):
            log('NO RUN', label, r.stdout[-1500:]); sys.exit(1)
        diff = compare(run_dir(i) + r'\trace.txt')
        results[prefix + key(objs)] = {'clean': diff is None, 'diff': diff, 'n': len(objs), 'self_same': None}
        log('%-28s n=%-4d %s  (%d at once)' % (label, len(objs), 'CLEAN' if diff is None else 'PARTS ' + diff, len(sets)))
    json.dump(results, open(RES, 'w'))

L = [l.strip() for l in open(S + r'\lists\%s.txt' % LISTN) if l.strip()]
BASE = set() if BASEL == 'none' else set(l.strip() for l in open(S + r'\lists\%s.txt' % BASEL) if l.strip()) & set(L)
SKIP = set(os.environ.get('BS_SKIP', '').split(',')) - {''}
all_objs = [o for o in L if o not in BASE and o not in SKIP]
GROUPS = [('particle', ('particle',)), ('effect', ('effect', 'contrail', 'decal', 'light', 'lens', 'weather', 'liquid')),
          ('havok', ('havok', 'physics', 'lane_', 'collision', 'contact', 'body_', 'constraint')),
          ('ai', ('ai_', 'actor', 'squad', 'clump', 'path', 'cs_', 'command_', 'vocalization', 'prop', 'firing', 'swarm', 'flock')),
          ('object', ('object', 'unit', 'biped', 'vehicle', 'weapon', 'projectile', 'device', 'item', 'equipment', 'damage')),
          ('anim', ('animation', 'anim')), ('hs', ('hs_', 'script', 'scenario')),
          ('render', ('render', 'visib', 'visible', 'structure', 'cluster', 'bsp', 'bitmap', 'shader', 'camera', 'director', 'view')),
          ('sound', ('sound', 'music', 'dialog', 'voice')), ('ui', ('ui_', 'widget', 'window', 'hud', 'screen', 'menu', 'user_interface'))]
left = list(all_objs); groups = []
for name, keys in GROUPS:
    g = [o for o in left if any(k in o for k in keys)]; left = [o for o in left if o not in g]; groups.append((name, g))
groups.append(('other', left))
live = [(n, g) for n, g in groups if g]

class Need(Exception):
    def __init__(self, objs, label): self.objs, self.label = list(objs), label
class Missed(Exception): pass

def search(known, say=None):
    """the search over LIVE with the results KNOWN (key -> clean): (culprits, accepted, all accepted clean), or Need at the
    first test it lacks, or Missed when a group's accepted set parts. SAY (when given) hears each culprit."""
    def t(objs, label):
        k = key(objs)
        if k not in known: raise Need(objs, label)
        return known[k]
    acc = []
    def find2(objs, label, ctx=()):
        if t(acc + list(ctx) + objs, label): return []
        if len(objs) == 1:
            if say: say(objs[0], results.get(key(acc + list(ctx) + objs), {}).get('diff'), acc + list(ctx) + objs)
            return list(objs)
        h = len(objs) // 2
        left, right = objs[:h], objs[h:]
        a = find2(left, label + 'a', ctx)
        return a + find2(list(right), label + 'b', list(ctx) + [o for o in left if o not in a])
    culprits = []
    for name, g in live:
        bad = find2(g, name)
        culprits += bad
        acc += [o for o in g if o not in bad]
        if bad and not t(list(acc), name + ' accepted'): raise Missed(name)
    return culprits, acc, t(acc, 'all accepted')

Q = float(os.environ.get('BS_Q', '0.003'))    # (the guess at a file's chance of parting on its own, for a set with no parting set around it)
SPEC = os.environ.get('BS_SPEC', 'bfs')        # (bfs: breadth first, each outcome even - the better one in BS_SIM checks with 1-6 culprits:
#  14/15/18/27 rounds against 14/20/21/32; likely: the tests most likely needed, better only when nothing parts)
def p_parts(objs, kn):
    """a guess at the chance that OBJS parts, from the results KN: its files not yet in a clean set, against those of the
    smallest parting set holding it (one culprit among them), or Q a file when no parting set holds it"""
    sets = [(set(k.split(',')) if k else set(), v) for k, v in kn.items()]
    clean = set().union(*[x for x, v in sets if v]) if sets else set()
    o = set(objs); u = len(o - clean)
    if not u: return 0.0
    if any(not v and x <= o for x, v in sets): return 1.0
    holders = [len(x - clean) for x, v in sets if not v and o <= x]
    return min(1.0, u / min(holders)) if holders else 1 - (1 - Q) ** u
def next_tests(known):
    """the K tests most likely needed next: the search's next test, then the next test after each outcome assumed
    (parts, clean) of those picked, the likeliest first (BS_SPEC=bfs: breadth first)"""
    import heapq
    picked, seen, frontier, n = [], set(), [(-1.0, 0, dict(known))], 0
    while frontier and len(picked) < K:
        p, _, kn = heapq.heappop(frontier) if SPEC != 'bfs' else frontier.pop(0)
        try: search(kn); continue
        except Missed: continue
        except Need as e: objs, label = e.objs, e.label
        k = key(objs)
        if k not in seen: seen.add(k); picked.append((objs, label))
        q = p_parts(objs, kn) if SPEC != 'bfs' else 0.5
        for outcome, w in ((False, q), (True, 1 - q)):
            m = dict(kn); m[k] = outcome; n += 1
            if SPEC != 'bfs': heapq.heappush(frontier, (p * w, n, m))
            else: frontier.append((p, n, m))
    return picked

log('start %s to %d, %s (base %s, %d at once%s): %d objects; groups %s' % (REC, STOP, LISTN, BASEL, K,
    ', pools left out: ' + ','.join(IGNORE) if IGNORE else '', len(all_objs), [(n, len(g)) for n, g in live]))
base_test([], 'none (base %s only)' % BASEL)
told = {}
def tell(obj, diff, objs):
    if obj not in told: told[obj] = objs; log('  CULPRIT', obj, diff)
while True:
    known = {k: v['clean'] for k, v in results.items() if not k.startswith('again:')}
    try:
        culprits, acc, final = search(known, tell); break
    except Need: pass
    except Missed as m:
        log('  accepted set parts after', m, '- the halving missed a pair'); sys.exit(4)
    run_many(next_tests(known))
log('culprits found:', len(culprits), culprits, '(%d rounds of up to %d, %d tests)' % (ROUNDS[0], K, len(results) - 1))
# (each culprit's parting set once more: a culprit parts again at the same tick in the same way; one that does not was
# likely the runs' own noise - it stays out either way, and is named for a later look)
again = [(told[c], c + ' again') for c in culprits if 'again:' + key(told[c]) not in results]
for i in range(0, len(again), K): run_many(again[i:i + K], 'again:')
for c in culprits:
    first, second = results[key(told[c])]['diff'], results['again:' + key(told[c])]['diff']
    log('  %-40s %s' % (c, 'parts again the same way' if first == second else 'NOT THE SAME the second time: %s, then %s' % (first, second)))
log('all accepted:', 'CLEAN' if final else 'still parts: ' + str(results[key(acc)]['diff']))
if not SIM: json.dump({'culprits': culprits, 'accepted': acc, 'rest_clean': final},
          open(S + r'\bisect18_result_%s_%s_%d_%s.json' % (TAG, BASEL, STOP, LISTN), 'w'))

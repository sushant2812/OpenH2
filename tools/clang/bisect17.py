"""bisect17 (2026-12-29): the culprits of list30 on another recording. Env: B17_LIST (lists/<name>.txt searched, default list30),
B17_LINK (link script for that set's objects), B17_REC (recording, default
03b_newmombasa_easy), B17_BASE (a list in lists/ always linked, or none), BS_STOP (tick, default 4000), BS_SKIP.
Old notes from bisect15: the clang objects of list6 that are new since clang08 (the plan files rewrite.py now takes) and part the
01b film from the run with only clang08's files. The 941 known-good files are always in the link.
Each test: link with a subset of the 966 clang objects (bs_link.sh), replay 01b to tick STOP twice (determinism.py),
compare state and pools with bar07's kept trace. Group test first, then halve the groups that part.
Log: bisect.log; results (resumable): bisect.json."""
import json, os, re, subprocess, sys, time, collections
S = r'G:\RecompProjects\Halo-2-Classic\tools\clang'
SW = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
H = r'G:\RecompProjects\Halo-2-Classic'
KEPT = H + r'\launcher\autotest\determinism\kept'
REF = KEPT + r'\01b_spacestation_easy_20261226-051803_1_fast\trace.txt'     # bar07
STOP = int(os.environ.get('BS_STOP', '4000'))
REC = os.environ.get('B17_REC', '03b_newmombasa_easy')
BASEL = os.environ.get('B17_BASE', 'none')
LISTN = os.environ.get('B17_LIST', 'list30')   # the clang files searched
LINK = os.environ.get('B17_LINK', SW + '/mix17_link.sh')   # a link script whose object folder holds them (build_set.sh writes /home/claude/DIR/link.sh)
sys.path.insert(0, H + r'\scripts'); import determinism as d
REFP = S + r'\bisect17_%s_%s_%d_reference_trace.txt' % (REC.split('_')[0], BASEL, STOP)   # (keyed by the stop tick: a shorter search's reference compares nothing past its own stop)
ref = d.load_trace(REFP, upto=STOP) if os.path.exists(REFP) else None   # (a resumed search: the base run's kept trace)
if ref and max(ref) < STOP - 5: ref = None   # (one that ends early is no reference: the base run again)
RES = S + r'\bisect17_%s_%s_%d%s.json' % (REC.split('_')[0], BASEL, STOP, '' if LISTN == 'list30' else '_' + LISTN)
results = json.load(open(RES)) if os.path.exists(RES) else {}

def log(*a):
    line = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a)
    print(line, flush=True)
    open(S + r'\bisect17.log', 'a').write(line + '\n')

def user_game():
    out = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    return [l.split()[0] for l in out.splitlines() if l.startswith(('h2c', 'halo', 'h2classic'))]

def compare(path):
    a = d.load_trace(path, upto=STOP)
    if not a: return 'no trace'
    if max(a) < min(STOP, max(ref)) - 5: return 'stopped at tick %d (crash or hang)' % max(a)   # a run that ends early is not clean
    for t in sorted(set(a) & set(ref)):
        x, y = a[t], ref[t]
        what = ['pool ' + k for k in sorted(set(x['pools']) | set(y['pools'])) if x['pools'].get(k) != y['pools'].get(k)]
        if x['state'] != y['state']: what.insert(0, 'state')
        if what: return 'tick %d: %s' % (t, ', '.join(what[:6]))
    return None

PAR = os.environ.get('BS_PAR') == '1'   # (two different sets side by side, one run each: twice the tests in the same time)
def run_pair(sets):
    """(BS_PAR) two uncached sets [(objs, label), (objs, label)] linked as clangbsA and clangbsB and played side by side, one
    run each; each run's trace compared with the reference. The base run (the reference) stays two runs of one build."""
    for e in sets:
        key = ','.join(sorted(e[0]))
        if key in results: return
    if os.path.exists(S + r'\bisect17.stop'):
        log('bisect17.stop found: stopping between tests'); sys.exit(3)
    if user_game():
        log('a game is running (%s): stopping the search' % user_game()); sys.exit(2)
    for (objs, label), n in zip(sets, ('clangbsA', 'clangbsB')):
        open(S + r'\bs6_list.txt', 'w', newline='\n').write('\n'.join(sorted(set(objs) | BASE)) + '\n')
        r = subprocess.run(['wsl', 'sh', LINK, SW + '/bs6_list.txt', n], capture_output=True, text=True)
        if 'linked' not in r.stdout:
            log('LINK FAILED', label, r.stdout[-800:], r.stderr[-400:]); sys.exit(1)
    r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                        REC, '--exes', 'H2C_clangbsA_test.exe,H2C_clangbsB_test.exe', '--conditions', 'fast,fast', '--stop', str(STOP), '--parallel'],
                       cwd=H, capture_output=True, text=True)
    for (objs, label), k in zip(sets, (1, 2)):
        run = H + r'\launcher\autotest\determinism\%s\%d_fast' % (REC, k)
        if not re.search(r'%d_fast\s+\d+ ticks' % k, r.stdout) or not os.path.exists(run + r'\trace.txt'):
            log('NO RUN', label, r.stdout[-1500:]); sys.exit(1)
        diff = compare(run + r'\trace.txt')
        results[','.join(sorted(objs))] = {'clean': diff is None, 'diff': diff, 'n': len(objs), 'self_same': None}
        log('%-28s n=%-4d %s  (paired)' % (label, len(objs), 'CLEAN' if diff is None else 'PARTS ' + diff))
    json.dump(results, open(RES, 'w'))

def prefetch(sets):
    """(BS_PAR) the test needed now and a likely next one, side by side, when neither is known yet"""
    if not PAR or ref is None: return
    sets = [(list(o), l) for o, l in sets if ','.join(sorted(o)) not in results]
    if len(sets) == 2 and ','.join(sorted(sets[0][0])) != ','.join(sorted(sets[1][0])): run_pair(sets)

def test(objs, label):
    key = ','.join(sorted(objs))
    if key in results: return results[key]
    if os.path.exists(S + r'\bisect17.stop'):
        log('bisect17.stop found: stopping between tests'); sys.exit(3)
    while user_game():
        log('a game is running (%s): stopping the search' % user_game()); sys.exit(2)
    open(S + r'\bs6_list.txt', 'w', newline='\n').write('\n'.join(sorted(set(objs) | BASE)) + '\n')
    r = subprocess.run(['wsl', 'sh', LINK, SW + '/bs6_list.txt', 'clangbs6'], capture_output=True, text=True)
    if 'linked' not in r.stdout:
        log('LINK FAILED', label, r.stdout[-800:], r.stderr[-400:]); sys.exit(1)
    r = subprocess.run([sys.executable, r'G:\RecompProjects\h2c-build\gamelock.py', sys.executable, 'scripts/determinism.py',
                        REC, '--exe', 'H2C_clangbs6_test.exe', '--conditions', 'fast,fast', '--stop', str(STOP), '--parallel'],
                       cwd=H, capture_output=True, text=True)
    run1 = H + r'\launcher\autotest\determinism\%s\1_fast' % REC
    if not re.search(r'1_fast\s+\d+ ticks', r.stdout) or not os.path.exists(run1 + r'\trace.txt'):
        log('NO RUN', label, r.stdout[-1500:]); sys.exit(1)
    same = re.search(r'2_fast against 1_fast: identical', r.stdout) is not None
    global ref
    if ref is None:
        ref = d.load_trace(run1 + r'\trace.txt', upto=STOP)
        import shutil; shutil.copy(run1 + r'\trace.txt', REFP)
    diff = compare(run1 + r'\trace.txt')
    res = {'clean': diff is None, 'diff': diff, 'n': len(objs), 'self_same': same}
    results[key] = res; json.dump(results, open(RES, 'w'))
    log('%-28s n=%-4d %s%s' % (label, len(objs), 'CLEAN' if diff is None else 'PARTS ' + diff, '' if same else '  (runs differ!)'))
    return res

def find(objs, label):
    """the objects of OBJS that part the state on their own (or in pairs that halving keeps together)"""
    r = test(objs, label)
    if r['clean']: return []
    if len(objs) == 1:
        log('  CULPRIT', objs[0], r['diff']); return list(objs)
    h = len(objs) // 2
    return find(objs[:h], label + 'a') + find(objs[h:], label + 'b')

L6 = [l.strip() for l in open(S + r'\lists\%s.txt' % LISTN) if l.strip()]
BASE = set() if BASEL == 'none' else set(l.strip() for l in open(S + r'\lists\%s.txt' % BASEL) if l.strip()) & set(L6)
all_objs = [o for o in L6 if o not in BASE]
SKIP = set(os.environ.get('BS_SKIP', '').split(',')) - {''}     # culprits already found: stay vc71
all_objs = [o for o in all_objs if o not in SKIP]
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
log('start: %d objects; groups %s' % (len(all_objs), [(n, len(g)) for n, g in groups]))
C13 = []   # (all 117 again: the actor +0x144 mask is new)
base = test([], 'none (base %s only)' % BASEL)
all_objs = [o for o in all_objs if o not in C13]
groups = [(n, [o for o in g if o not in C13]) for n, g in groups]
log('round 3 (actor +0x144 masked): %d objects, %d left out' % (len(all_objs), len(C13)))
acc = []          # files that passed together so far: always in the link from here on
culprits = []
def find2(objs, label, ctx=()):
    """the objects of OBJS that part the state when linked with ACC and CTX. The second half is tested with the first
    half's clean files in the link too, so a pair split by the halving still parts there (its second file is the culprit)"""
    if len(objs) > 1:   # (this set's test, and its first half's, needed next if it parts)
        prefetch([(acc + list(ctx) + objs, label), (acc + list(ctx) + objs[:len(objs) // 2], label + 'a')])
    r = test(acc + list(ctx) + objs, label)
    if r['clean']: return []
    if len(objs) == 1:
        log('  CULPRIT', objs[0], r['diff']); return list(objs)
    h = len(objs) // 2
    left, right = objs[:h], objs[h:]
    if len(right) > 1:    # (the left half's test, and the first test of the right half if the left is clean)
        prefetch([(acc + list(ctx) + left, label + 'a'), (acc + list(ctx) + left + right[:len(right) // 2], label + 'ba')])
    elif len(left) > 1:   # (or the left half's own first half)
        prefetch([(acc + list(ctx) + left, label + 'a'), (acc + list(ctx) + left[:len(left) // 2], label + 'aa')])
    a = find2(left, label + 'a', ctx)
    return a + find2(list(right), label + 'b', list(ctx) + [o for o in left if o not in a])
live = [(n, g) for n, g in groups if g]
for i, (name, g) in enumerate(live):
    if i + 1 < len(live):   # (this group's test and the next one's, if this one is clean)
        prefetch([(acc + g, name), (acc + g + live[i + 1][1], live[i + 1][0])])
    bad = find2(g, name)
    culprits += bad
    acc += [o for o in g if o not in bad]
    if bad:
        if i + 1 < len(live): prefetch([(list(acc), name + ' accepted'), (acc + live[i + 1][1], live[i + 1][0])])
        r = test(list(acc), name + ' accepted')
        if not r['clean']: log('  accepted set parts after', name, '- the halving missed a pair'); sys.exit(4)
log('culprits found:', len(culprits), culprits)
final = test(acc, 'all accepted')
log('all accepted:', 'CLEAN' if final['clean'] else 'still parts: ' + final['diff'])
json.dump({'culprits': culprits, 'accepted': acc, 'rest_clean': final['clean']}, open(S + r'\bisect17_result_%s_%s_%d%s.json' % (REC.split('_')[0], BASEL, STOP, '' if LISTN == 'list30' else '_' + LISTN), 'w'))

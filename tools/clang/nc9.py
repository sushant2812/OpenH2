import json
r = json.load(open('/home/claude/clangtest4/results.json'))
bad = [x for x in r if x.get('rc')]
print('failed', len(bad))
for x in bad:
    print('==', x['name']); print('\n'.join(l for l in x['log'].splitlines() if 'error' in l)[:700])

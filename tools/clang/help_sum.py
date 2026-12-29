import json,collections
r=json.load(open('/home/claude/clanghelp/helpers.json'))
print('files',len(r),'compile errors',sum(1 for v in r.values() if 'error' in v))
print(collections.Counter((bool(v.get('missing')),bool(v.get('rejected'))) for v in r.values() if 'error' not in v))
print('provided',sum(len(v.get('provides',[])) for v in r.values()),'also',sum(len(v.get('also',[])) for v in r.values()))
print('rejected',[(n,v['rejected'][:2]) for n,v in r.items() if v.get('rejected')][:15])
print('errors',[(n,v['error'][-300:]) for n,v in r.items() if 'error' in v][:3])
nonG=[(n,[m for m in v['missing'] if not m.startswith(('??_G','??1'))]) for n,v in r.items() if v.get('missing')]
print('missing non-destructor',[x for x in nonG if x[1]][:20])

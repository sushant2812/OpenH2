import json,os
exec(open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/mk_list13.py').read().split("keep=")[0])
c15=set(json.load(open(S+'/bisect15_result_2500.json'))['culprits']); hook={'xbox_texture_cache_update.obj','geometry_cache_blocks.obj','render_frame_views.obj'}
l26={l.strip() for l in open(S+'/lists/list26.txt') if l.strip()}
allr=json.load(open('/home/claude/clangtest4/results.json')) if os.path.exists('/home/claude/clangtest4/results.json') else None
print('results.json', type(allr).__name__, len(allr) if allr else None)
newset=set(new)
rest=newset-l26
print('picker candidates',len(newset),'in clang26',len(l26&newset),'(stubs etc. outside candidates:',len(l26-newset),')')
print('  candidates left: crash',len(rest&ex),'culprits old',len(rest&cul-ex),'culprits new',len(rest&c15),'hook misses',len(rest&hook),'GAME_BUILD',len(rest&gb-ex-cul),'other',len(rest-ex-cul-gb-c15-hook))

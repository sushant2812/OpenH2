import json,os
D='/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest'
S='/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
ex=set(json.load(open('/home/claude/clangtest3/exclude.json')))
old=[n for t,n,k in json.load(open('/home/claude/clangtest4/candidates.json.keep'))]
bs={l.strip() for l in open(S+'/bs_list_clang08.txt') if l.strip()}
cul=(set(old)-ex-bs)|set(json.load(open(S+'/bisect6_result_3000.json'))['culprits'])|{'actor_behavior_combat.obj','actor_behavior_cover_triggers.obj','collision_cluster_trace.obj','particle_shader_inputs.obj','firing_position_scoring.obj','path.obj','weapons.obj','vehicles.obj','units.obj'}|set(json.load(open(S+'/bisect15_result_2500.json'))['culprits'])|{'xbox_texture_cache_update.obj','geometry_cache_blocks.obj','render_frame_views.obj'}
gb=set()
for root,ds,fs in os.walk(D):
    if '.git' in root or '/port' in root: continue
    for f in fs:
        if f.endswith(('.c','.cpp')) and 'GAME_BUILD' in open(os.path.join(root,f),errors='replace').read(): gb.add(f.rsplit('.',1)[0]+'.obj')
new=[n for t,n,k in json.load(open('/home/claude/clangtest4/candidates13.json'))]
keep=sorted(n for n in new if n not in ex and n not in cul and n not in gb)
l14={l.strip() for l in open(S+'/lists/list24.txt') if l.strip()}
print('culprits',len(cul),'candidates13',len(new),'list26x',len(keep),'new vs list14',len(set(keep)-l14),'dropped from list14',sorted(l14-set(keep)))
open(S+'/list26x.txt','w').write('\n'.join(keep)+'\n')

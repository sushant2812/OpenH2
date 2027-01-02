import json, os
S = '/mnt/g/RecompProjects/Halo-2-Classic/tools/clang'
nine = ['havok_contact_threshold_listener_setup', 'havok_contact_threshold_test', 'havok_shape_list_construction', 'havok_shape_list_destruction',
        'havok_shape_list_export', 'havok_shape_list_factory', 'havok_shape_list_transfer', 'havok_world_listener_registration', 'physics_model_shapes']
c = {n for t, n, k in json.load(open('/home/claude/clangtest4/candidates13.json'))}
old = {n for t, n, k in json.load(open('/home/claude/clangtest4/candidates13_before9.json'))}
print('candidates', len(c), 'before', len(old), 'new', sorted(c - old), 'lost', sorted(old - c))
ex = set(json.load(open('/home/claude/clangtest3/exclude.json')))
D = '/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest/src'
for n in nine:
    o = n + '.obj'
    gb = 'GAME_BUILD' in open(os.path.join(D, n + '.cpp'), errors='replace').read()
    print('%-42s candidate %-5s excluded %-5s GAME_BUILD %s' % (n, o in c, o in ex, gb))

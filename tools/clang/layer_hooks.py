"""layer_hooks.py EXE MAP [EXE2 MAP2]: do the layer's searches of the game's compiled code still find what they look for?

Several layer features hook the game by searching a game function's code for a call (E8) to another function, or for
a few instruction bytes, and patch what they find: PC Options (the settings list's constructor), Texture Streaming,
Cinematic Bars, Subtitle Size, Cutscene Zoom, the texture cache's size and log, Unlock Performance's frame pacing, the
recorder's hooks (input.c, interp.c, timing.c). Moving a game file from vc71 to clang can change that code: clang
loads a number another way, or ends a function with a jump (E9) where vc71 called. The layer then finds less, and
the feature quietly does less or nothing (2026-12-31: PC Options gone and Texture Streaming 6 of 8 in every build
with settings_and_options_screens and object_surface_lighting on clang; pcopts.c now takes both forms).

Prints each search: the calls it finds, and any tail jump to the same function (which only the texture fetch search
takes). With a second build (e.g. clangnone, all vc71), prints only the searches whose results differ. Run on Windows
or WSL with any Python 3; EXE as launcher/H2C_<name>_test.exe, MAP as tools/clang/<name>.map."""
import bisect, re, struct, sys


class Build:
    def __init__(self, exe, mapf):
        d = self.d = open(exe, 'rb').read()
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        nsec, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
        self.base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
        self.secs = [struct.unpack_from('<8sIIII', d, pe + 24 + opt + 40 * i)[1:] for i in range(nsec)]
        self.pub, self.static, part = {}, {}, None
        part = self.pub
        for line in open(mapf, errors='replace'):
            if 'Static symbols' in line: part = self.static
            m = re.match(r'\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s', line)
            if m and not m.group(1).startswith('.refptr'): part.setdefault(m.group(1), int(m.group(2), 16))

    def read(self, va, n):
        rva = va - self.base
        for vsize, sva, rsize, raw in self.secs:
            if sva <= rva < sva + max(vsize, rsize): return self.d[raw + rva - sva:raw + rva - sva + n]
        raise ValueError(hex(va))

    def sym(self, s): return self.pub.get(S.get(s, s))


S = {
    'overlay': '?cutscene_draw_overlay@@YIXXZ', 'subtitle': '?cutscene_draw_subtitle@@YIXXZ',
    'letterbox': '?cutscene_letterbox_get_rectangles@@YIXPAUshort_rectangle2d@@00@Z',
    'view_init': '?render_view_initialize@@YIXJJJPAUs_render_view_setup@@JJPBUs_render_camera_source@@@Z',
    'view_cam': '?view_camera_from_placement@@YIXPAUs_view_camera_fields@@PBUs_camera_placement@@PBUs_view_grid_size@@2@Z',
    'measure': '?text_measure_string@@YIXPBGPBUshort_rectangle2d@@PAU1@2M@Z',
    'draw': '?text_draw_string@@YIXPBUshort_rectangle2d@@PBGPBX2JMJ2@Z',
    'cache_frame': '?texture_cache_update_frame@@YIXXZ', 'cache_scale': '?texture_cache_update_scale@@YIXXZ',
    'cache_map': '?texture_cache_initialize_for_new_map@@YIXXZ', 'pages': '?set_page_count@s_physical_object@@QAEXJ@Z',
    'fetch': '?texture_cache_bitmap_fetch_texture@@YIPAUD3DTexture@@PAUs_bitmap_data@@KM@Z',
    'wander': '?unit_begin_wandering@@YIXJ@Z', 'actor_vec': '?actor_get_movement_direction@@YI_NJPAX@Z',
    'geo_freed': '?geometry_cache_block_on_freed@@YGXJ@Z', 'async': '?async_count_pending_tasks@@YIJXZ',
    'loop_frame': '?main_loop_run_frame@@YIXXZ', 'advance': '?main_time_advance_frame@@YIMXZ',
    'loop_tick': '?game_loop_tick@@YIXXZ', 'fx_tick': '?effects_advance_tick@@YIXXZ',
    'snd_fx': '?sound_play_with_effect@@YIJPAUs_sound_play_state@@J@Z', 'loop_snd': '?looping_sounds_update@@YIX_N@Z',
    'snd_start': '?sound_playback_start@@YIJJPAUs_looping_detail_request@@PAJ@Z',
    'map_begin': '?game_map_begin@@YGXPBUs_game_options@@@Z', 'opt_apply': '?game_options_apply@@YIXPBUs_game_options@@@Z',
    'present': '?render_draw_and_present_frame@@YIXXZ', 'views': '?render_draw_game_views@@YIXXZ',
    'change_map': '?main_change_map@@YG_NPBUs_session_options@@@Z',
    'camp_start': '?campaign_on_map_started@@YGXPBUs_campaign_start_options_view@@@Z',
    'pending': '?main_perform_pending_map_change@@YIXXZ', 'revert': '?main_perform_revert@@YIXXZ',
    'restart': '?main_perform_level_restart@@YIXXZ', 'block': '?simulation_apply_tick_update@@YGXPAE@Z',
    'world_view': '?render_world_view@@YIXPBUs_render_camera_viewport@@JJPBE_NJ2PBTvector3f@@JJJEJ12J1JPBUs_speed_result@@@Z',
    'visibility': '?render_view_build_visibility@@YIXJ@Z',
    'eyes': '?unit_eyes_look_at_target@@YIXJPBKJPAUtransform4x3f@@@Z',
    'pstate': '?camera_observer_player_get_view_state@@YIPAUs_player_state@@J@Z',
    'scratch': '?ai_scratch_buffer_get@@YIPAEXZ', 'ctor': '??0c_profile_variant_menu@@QAE@G@Z',
    'map_loaded': '?main_start_loaded_map@@YI_NPBUs_map_start_options_view@@@Z',
    'session_start': '?network_session_start_game@@YI_NPAVc_network_game_session@@_N@Z',
    'connections': '?players_update_connections@@YIXXZ', 'ready': '?simulation_machine_is_ready@@YI_NPBUs_machine_address@@@Z',
    'set_machines': '?players_set_machines@@YIXKPBUs_machine_address@@@Z',
    'leave': '?simulation_player_leave_if_present@@YI_NPBUs_simulation_player_identity@@@Z',
    'remove': '?simulation_player_remove_if_left@@YI_NPBUs_simulation_player_identity@@@Z',
    'players_update': '?players_update_spawns_and_actions@@YGXPBE@Z',
}
FETCHERS = ['?fetch_bitmap_texture@@YIPAUD3DTexture@@PAUs_bitmap_view@@KM@Z', '?bitmap_get_texture_wait@@YIPAUD3DTexture@@PAUs_bitmap_view@@M@Z',
            '?bitmap_request_texture@@YIPAUD3DTexture@@PAUs_bitmap_view@@M@Z', '?bitmap_get_full_texture@@YIPAUD3DTexture@@PAUs_bitmap_view@@@Z',
            '?surface_bitmap_texture@@YIPAUD3DTexture@@PAUs_bitmap_data@@KM@Z', '?bitmap_get_texture_at_bias@@YIPAUD3DTexture@@PAUs_bitmap_data@@M@Z',
            '?bitmap_request_full_texture@@YIPAUD3DTexture@@PAUs_bitmap_data@@@Z', '?bitmap_find_full_texture@@YIPAUD3DTexture@@PAUs_bitmap_data@@@Z']
SITES = [  # (feature, the function searched, how far, the callees looked for) - as the layer's own loops
    ('Cinematic Bars (pcopts)', 'overlay', 0x180, ['letterbox']), ('Cinematic Bars (pcopts)', 'subtitle', 0x180, ['letterbox']),
    ('Cutscene Zoom (pcopts)', 'view_init', 0x300, ['view_cam']), ('Subtitle Size (pcopts)', 'subtitle', 0x260, ['measure', 'draw']),
    ('Texture cache log (pcopts)', 'cache_frame', 0x100, ['cache_scale']), ('Texture Memory (pcopts)', 'cache_map', 0x120, ['pages']),
] + [('Texture Streaming (pcopts)', f, 0xa0, ['fetch']) for f in FETCHERS] + [
    ('decomp_fixes (main)', 'wander', 0x100, ['actor_vec']), ('geometry wait (timing)', 'geo_freed', 0x200, ['async']),
    ('theatre (timing)', 'loop_frame', 0x400, ['advance']), ('fxseed (input)', 'loop_tick', 0x300, ['fx_tick']),
    ('sndseed (input)', 'snd_fx', 0x120, ['snd_start']), ('sndseed (input)', 'loop_snd', 0x760, ['snd_start']),
    ('options (input)', 'map_begin', 0x80, ['opt_apply']), ('seek (input)', 'present', 0x100, ['views']),
    ('film (input)', 'change_map', 0x200, ['camp_start']), ('film (input)', 'loop_frame', 0x100, ['pending', 'revert', 'restart']),
    ('block (input)', 'loop_tick', 0x100, ['block']),
    ('frame cache (interp)', 'views', 0x600, ['view_init']), ('frame cache (interp)', 'world_view', 0x600, ['visibility']),
    ('head-track test (interp)', 'eyes', 0x100, ['pstate']),
    ('MP film map (input)', 'change_map', 0x200, ['map_loaded']),
    ('bots join (bots)', 'session_start', 0x400, ['change_map']), ('bots ready (bots)', 'connections', 0x200, ['ready']),
    ('bots kept (bots)', 'block', 0x300, ['set_machines', 'leave', 'remove']),
    ('bots actions (bots_control)', 'loop_tick', 0x300, ['players_update']),
]


def short(s): return S.get(s, s).split('@')[0].lstrip('?')


def report(b):
    out = []
    for what, f, span, callees in SITES:
        a, t = b.sym(f), {b.sym(c): c for c in callees}
        if a is None or None in t: out.append((what, short(f), 'MISSING a symbol')); continue
        code, calls, jumps = b.read(a, span + 5), [], []
        for i in range(span):
            if code[i] in (0xe8, 0xe9):
                to = (a + i + 5 + struct.unpack_from('<i', code, i + 1)[0]) & 0xffffffff
                if to in t: (calls if code[i] == 0xe8 else jumps).append(short(t[to]))
        out.append((what, short(f), 'calls %s%s' % (' '.join(calls) or 'NONE', ' | tail jumps ' + ' '.join(jumps) if jumps else '')))
    c = b.read(b.sym('ctor'), 0x87)    # PC Options: the settings list's record count (vc71 push 2 ... pop edx; clang mov edx, 2)
    vc = [i for i in range(0x80) if c[i:i + 7] == bytes([0x6a, 4, 0x6a, 2, 0x33, 0xdb, 0x5a])]
    cl = [i for i in range(0x80) if c[i:i + 7] == bytes([0xba, 2, 0, 0, 0, 0x6a, 4])]
    out.append(('PC Options (pcopts)', 'settings list constructor', 'count found as vc71 %d, clang %d (wants 1 in all)' % (len(vc), len(cl))))
    p = b.read(b.sym('advance'), 0x200)  # Unlock Performance (main.c h2n_pacing_patch): each pattern once
    n = [sum(1 for i in range(0x180) if p[i:i + 9] == bytes([0x8a, 0x91, 0x20, 0x11, 0, 0, 0x84, 0xd2, 0x74]) and p[i + 10:i + 14] == bytes([0x83, 0x79, 8, 3])),
         sum(1 for i in range(0x1b4) if p[i:i + 10] == bytes([0x66, 0x3d, 2, 0, 0x7f, 4, 0x66, 0xb8, 2, 0])),
         sum(1 for i in range(0x1b4) if p[i:i + 7] == bytes([0x0f, 0xbf, 0x15, 0xc0, 0x5a, 0x48, 0]))]
    out.append(('Unlock Performance (main)', 'main_time_advance_frame', 'clamp %d, 30 Hz hold %d, refresh read %d (each wants 1)' % tuple(n)))
    # interp.c ai_scratch_clear: every call from the game's code (a stand-in's never runs)
    g, lo, hi = b.sym('scratch'), 0x596000, b.pub['_h2n_scrub_stack']
    names = sorted((a, s) for s, a in list(b.pub.items()) + list(b.static.items())); at = [a for a, s in names]
    code, who = b.read(lo, hi - lo), []
    for i in range(len(code) - 5):
        if code[i] in (0xe8, 0xe9) and (lo + i + 5 + struct.unpack_from('<i', code, i + 1)[0]) & 0xffffffff == g:
            who.append(('' if code[i] == 0xe8 else 'JMP ') + short(names[bisect.bisect_right(at, lo + i) - 1][1]))
    real = [w for w in who if 'standin_' not in w]
    out.append(('AI scratch (interp)', 'all game code', '%d calls (the stand-ins\' left out)%s' % (len(real),
               ' | tail jumps: ' + ' '.join(w for w in real if w.startswith('JMP')) if any(w.startswith('JMP') for w in real) else '')))
    return out


if __name__ == '__main__':
    if len(sys.argv) not in (3, 5): sys.exit(__doc__)
    one = report(Build(sys.argv[1], sys.argv[2]))
    if len(sys.argv) == 3:
        for r in one: print('%-28s %-30s %s' % r)
    else:
        two, differ = report(Build(sys.argv[3], sys.argv[4])), 0
        for a, b in zip(one, two):
            if a[2] != b[2]: differ += 1; print('%-28s %-30s\n    %s\n    %s' % (a[0], a[1], a[2], b[2]))
        print('%d of %d searches differ' % (differ, len(one)))

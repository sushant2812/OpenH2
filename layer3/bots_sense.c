/* bots_sense.c - what the bots perceive (bots, phase 3): whom each bot sees, hears and has on its motion tracker, and
 * where that turns its eyes. Phase 4 (the fight) works from what is here; nothing here reads what a player could not.
 *
 * Seeing: an enemy is seen when a line from the bot's eye (biped_eye_point) reaches its chest, head or legs (points of its
 * collision capsule, biped_get_collision_capsule, as the game's own grab check biped_can_see_melee_target, retail 0xde9d0,
 * looks up a target) through the game's own line test (collision_trace_line, retail 0x1697c0) with what stops an
 * explosion's damage (the structure, its instanced geometry, vehicles, scenery, machines and crates: damage.cpp's flags),
 * inside the bot's view and its sight's reach. The view and reach are h2r's (perceive.rs): 40 degrees off where it looks,
 * the corner of Halo 2's 70 degree 4:3 view, out to 25/35/45/55 world units by skill in the middle 15 degrees, falling to
 * 0.4 of that at the edge; 0.75 of it for a crouched player; a player in active camouflage only close (1.5-3, twice that
 * moving) unless it fires or its shield is down. Anyone within 3 is noticed wherever the bot looks. It reacts - turns to
 * the enemy - after its skill's reaction time (OpenCE bots_combat's: 0.75/0.45/0.30/0.18 s, times 0.85-1.35, never the
 * same twice), half that for one it saw a moment ago, heard or had on its tracker there.
 * Hearing: an enemy's shot within 30 turns its eyes that way for a moment, after its reaction time.
 * The motion tracker (when the game variant has it): the enemies within its range moving faster than its threshold (not
 * crouched) or firing, as the HUD's (h2r guest/radar.rs: hudg +0x290, matg's walk speed times 0x45e1f0) - a dot, half
 * a unit rough, no height and no name: a glance its way, read once each reaction time.
 * Hurt: its shield or body falling turns it to who shot it - the enemy that fired last with a line to it - as a player
 * turns to the HUD's damage arrow.
 * Each bot keeps, for each player, its sighting: since when, when last seen, when noticed, where.
 *
 * Also (phase 2's leftovers, a test switch): bots_nav_game_check runs the long drops and crouch jumps past the game's
 * collision once a map, leaving out those with scenery, a crate, a machine or instanced geometry in the way. Measured
 * (the links test, 6 maps, 2026-12-31): of the 20 it left out that a run without it tried, 13 had landed and 7 failed -
 * crates get pushed aside and machines move - and 83% of links landed with it and without it; so it is off unless
 * H2N_BOTS_NAV_GAMECHECK=1. Foundation's long drops that fail have nothing of the game's in the way at all.
 *
 * Switches: H2N_BOTS_SKILL easy|normal|heroic|legendary (0-3, default normal); H2N_BOTS_SENSE=0 no senses (the bots look
 * along their routes, as in phase 2); H2N_BOTS_SENSE_LOG=1 each sighting noticed and lost in the log (with the eye and the
 * point seen, for scripts/bots_sense_check.py); H2N_BOTS_SENSE_TEST=1 that and a test of the line test against h2r's
 * walls at each map's start, 2 that and the bots fire at whom they notice (hurt and hearing get tried - a test shooter,
 * not phase 4); H2N_BOTS_NAV_GAMECHECK=1 the links checked against the game's collision (above); H2N_BOTS_PROBE the
 * game's floor along lines, logged (probe). */
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "h2n.h"
#include "bots_nav.h"
#include "bots_sense.h"
#include "bots_goal.h"

int h2n_env_int(const char *name, int otherwise);
int h2n_bots_is_bot_player(const unsigned char *player);

extern unsigned char __attribute__((stdcall)) game_trace_line(long flags, const float *point, const float *vector, long ignore, long ignore2, void *result)
	__asm__("?collision_trace_line@@YG_NJPBTpoint3f@@PBTvector3f@@JJPAUs_collision_test_result@@@Z");
/* biped_get_aim_origin (0xdef60): the game's biped_eye_point, which is __forceinline (clang's code has no copy of its own) */
extern void __attribute__((stdcall)) game_eye_point(float *out, long biped, short a, const float *b, const float *c, const float *d)
	__asm__("?biped_get_aim_origin@@YGXPATpoint3f@@JFPBT1@PBTvector3f@@PBM@Z");
extern void __attribute__((stdcall)) game_capsule(long biped, float *center, float *height, float *radius)
	__asm__("?biped_get_collision_capsule@@YGXJPATpoint3f@@PAM1@Z");

#define PI_F 3.14159265f
/* collision_trace_line's flags: bit 0 the structure, 2 its instanced geometry, 3 objects of the types in bits 4-16 (by the
   object type: 1 vehicle, 6 scenery, 7 machine, 11 crate; none: all), 23/24 front/back faces, 28 the first hit will do */
#define FLAGS_SIGHT 0x14a08c2dL                                  /* what stops an explosion's damage (damage.cpp, retail 0xd6f90) */
#define FLAGS_STRUCTURE (0x1L | 0x1800000L)                      /* the structure alone, either face (the test against h2r's walls) */
#define FLAGS_NAV (0x4L | 0x8L | (1L << 10) | (1L << 11) | (1L << 15) | 0x800000L | 0x10000000L)   /* instanced geometry, scenery, machines, crates */
#define FIRE_BITS ((1u << 6) | (1u << 16))
#define GAP 15                  /* ticks out of sight that still keep a sighting going (a pillar passed) */
#define NEAR_BY 3.0f               /* noticed wherever it looks (h2r mind::NOTICE_NEAR) */
#define CONE (40.0f * PI_F / 180)
#define CENTRE (15.0f * PI_F / 180)
#define HEAR 30.0f
#define HEAR_FAR 60.0f          /* (phase 4) gunfire heard further off: a fight across the map, its place rough */
#define SHOWN_FIRING 6          /* ticks a shot shows on the tracker and through camouflage (h2r sound::HEARD_TICKS) */
#define LOST_LOOK 45            /* ticks it keeps looking where an enemy went out of sight */
#define HURT_LOOK 12            /* ticks it turns to who shot it */
#define DOT_KEEP 45             /* ticks a tracker dot is remembered (h2r mind::tracker KEEP_TICKS) */

static const char *const k_skill_names[4] = { "easy", "normal", "heroic", "legendary" };
static const float k_sight[4] = { 25.0f, 35.0f, 45.0f, 55.0f };
static const float k_camo[4] = { 1.5f, 2.0f, 2.5f, 3.0f };
static const float k_reaction[4] = { 0.75f, 0.45f, 0.30f, 0.18f };
static const float k_turn[4] = { 8.0f, 13.0f, 20.0f, 30.0f };    /* degrees a tick (OpenCE turn_degrees_per_tick) */
static const char *const k_attend_names[ATTEND_KINDS] = { "its way", "an enemy", "where an enemy went", "who shot it", "a shot", "a tracker dot" };

/* every player this tick */
typedef struct
{
	long unit;                  /* its living biped (-1 none, or dead) */
	int team, bot, camo, crouched, moving;
	long vehicle;               /* the object it rides (-1 none) */
	float at[3], legs[3], chest[3], head[3];
	float shield, body;
	long fired;                 /* the last tick it pulled its trigger */
} sense_player;

/* a bot's sighting of a player */
typedef struct
{
	long since;                 /* the tick it came into sight (0: not in sight) */
	long last;                  /* the tick it was last seen */
	long noticed;               /* the tick the bot reacted to it in this sighting (0 not yet) */
	long reaction;              /* this sighting's reaction time (ticks) */
	long lost;                  /* the tick a noticed one went out of sight */
	long heard;                 /* the last shot of it heard */
	float at[3], point[3];      /* where it was, and the part of it seen */
	int part;                   /* 0 chest, 1 head, 2 legs */
	int seen;                   /* seen at the last look */
} sense_contact;

typedef struct
{
	long unit;                  /* the unit its memory is for (each spawn starts again) */
	float eye[3], aim[3];
	sense_contact c[16];
	float shield, body;         /* last tick's */
	long hurt, hurt_react; int hurt_by;
	int glance_kind; long glance_from, glance_until; float glance_at[3];
	long dots_read; float dot[4][2]; long dot_tick[4];
	int attend;                 /* what it attended to last (for the counts) */
	/* (phase 4) the freshest thing it knows of an enemy's whereabouts: where, when, how (LEAD_), whose */
	float lead[3]; long lead_tick; int lead_kind, lead_player;
} bot_sense;

static sense_player g_pl[16];
static bot_sense g_bs[16];
/* the weapons lying about this tick (no one holds them) */
#define GROUND_MAX 64
static struct { long object, definition; float at[3]; } g_ground[GROUND_MAX];
static int g_nground;
static int g_on = 1, g_skill = 1, g_test, g_log, g_gamecheck;
static int g_teams, g_tracker, g_sensor_read;
static float g_range = 25.0f, g_threshold = 1.0f, g_vertical = 1.0f;
static long g_last_tick = -1, g_minute;
static char g_tested_map[64];
/* the minute's counts */
static long g_rays, g_rays_blocked, g_sightings, g_noticed, g_lost, g_hurt, g_hurt_turned, g_heard, g_dots;
static LONGLONG g_ray_time;      /* (QueryPerformanceCounter) spent in the line tests */
static double g_reaction_sum;
static long g_attend_ticks[ATTEND_KINDS];

static unsigned char *object_get(long index)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data;
	if (index == -1 || !pool || !(data = *(unsigned char **)(pool + 0x44))) return NULL;
	return *(unsigned char **)(data + (index & 0xffff) * 12 + 8);
}
static int object_type(long index)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data;
	if (index == -1 || !pool || !(data = *(unsigned char **)(pool + 0x44))) return -1;
	return data[(index & 0xffff) * 12 + 3];
}
static int readable(const void *p, size_t n)
{
	MEMORY_BASIC_INFORMATION m;
	if (!p || !VirtualQuery(p, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return 0;
	return (const char *)p + n <= (const char *)m.BaseAddress + m.RegionSize;
}
static float dist3(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float hash01(int a, long b, int c)
{
	unsigned h = (unsigned)a * 0x9e3779b1u ^ (unsigned)b * 0x85ebca77u ^ (unsigned)c * 0xc2b2ae3du;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return (h & 0xffffff) / (float)0x1000000;
}
static void set_lead(bot_sense *b, const float *at, long tick, int kind, int player)
{
	memcpy(b->lead, at, sizeof(b->lead)); b->lead_tick = tick; b->lead_kind = kind; b->lead_player = player;
}

/* the game's line test from p to q: 1 clear; else what it hit in *type (1 the structure, 2 water, 3 instanced geometry, 4
   an object: *object) */
/* (vehicles) what an object is mounted on at the bottom (itself when on nothing; -1 none) */
static long root_object(long object)
{
	int n;
	unsigned char *o;
	for (n = 0; n < 4 && object != -1 && (o = object_get(object)) && *(long *)(o + 0x14) != -1; n++) object = *(long *)(o + 0x14);
	return object;
}
/* nothing between p and q the flags stop at but the ignored objects - and (vehicles) the rest of what they are part of: a
   Warthog's gunner sees past the Warthog under its gun (a hit on it: the line goes on from there, three times at most) */
static int line_clear(const float *p, const float *q, long flags, long ignore, long ignore2, int *type, long *object)
{
	union { unsigned char bytes[0x80]; long words[0x20]; float f[0x20]; } r;
	float v[3], from[3];
	long root = ignore != -1 ? root_object(ignore) : -1, root2 = ignore2 != -1 ? root_object(ignore2) : -1;
	int pass;
	memcpy(from, p, sizeof(from));
	g_rays++;
	for (pass = 0; ; pass++)
	{
		LARGE_INTEGER t0, t1;
		unsigned char hit;
		v[0] = q[0] - from[0]; v[1] = q[1] - from[1]; v[2] = q[2] - from[2];
		memset(&r, 0, sizeof(r));
		*(short *)(r.bytes + 0x24) = -1;
		QueryPerformanceCounter(&t0);
		hit = game_trace_line(flags, from, v, ignore, ignore2, r.bytes);
		QueryPerformanceCounter(&t1);
		g_ray_time += t1.QuadPart - t0.QuadPart;
		if (!hit) { if (type) *type = 0; return 1; }
		if (pass < 3 && r.words[0] == 4 && (root != -1 || root2 != -1))
		{
			long hit_root = root_object(r.words[0x40 / 4]);
			float d = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), left;
			if (hit_root != -1 && (hit_root == root || hit_root == root2) && d > 1e-3f)
			{
				from[0] = r.f[2] + v[0] / d * 0.05f; from[1] = r.f[3] + v[1] / d * 0.05f; from[2] = r.f[4] + v[2] / d * 0.05f;
				left = (q[0] - from[0]) * v[0] + (q[1] - from[1]) * v[1] + (q[2] - from[2]) * v[2];
				if (left <= 0) { if (type) *type = 0; return 1; }
				continue;
			}
		}
		break;
	}
	g_rays_blocked++;
	if (type) *type = (int)r.words[0];
	if (object) *object = r.words[0x40 / 4];
	return 0;
}
static const char *const k_object_types[13] = { "a biped", "a vehicle", "a weapon", "equipment", "garbage", "a projectile", "scenery", "a machine",
	"a control", "a light fixture", "sound scenery", "a crate", "a creature" };
static void describe(int type, long object, char *out, int size)
{
	int t;
	switch (type)
	{
	case 1: snprintf(out, size, "the structure"); break;
	case 2: snprintf(out, size, "water"); break;
	case 3: snprintf(out, size, "instanced geometry"); break;
	case 4: t = object_type(object); snprintf(out, size, "%s (object %#lx)", t >= 0 && t < 13 ? k_object_types[t] : "an object", object); break;
	default: snprintf(out, size, "something (hit type %d)", type); break;
	}
}
/* (a test switch) H2N_BOTS_PROBE="x0 y0 x1 y1 top bottom step[; another line...]": at the map's start, rays straight down from top to bottom
   every step along the line, through the game's collision (the structure, its instanced geometry, scenery, machines,
   crates; either face): what each hits first, where, and the surface's normal - the floor as the game has it */
static char g_probe[512];
static int g_probed;
static void probe_line(const char *line)
{
	float a[7] = { 0 }, n, k;
	if (sscanf(line, "%f %f %f %f %f %f %f", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) != 7 || a[6] <= 0.001f) { h2n_log("bots: probe: H2N_BOTS_PROBE wants \"x0 y0 x1 y1 top bottom step\"\n"); return; }
	n = sqrtf((a[2] - a[0]) * (a[2] - a[0]) + (a[3] - a[1]) * (a[3] - a[1]));
	for (k = 0; k <= n + 0.0001f; k += a[6])
	{
		union { unsigned char bytes[0x80]; long words[0x20]; float f[0x20]; } r;
		float p[3], v[3], t = n > 0 ? k / n : 0;
		char what[64];
		p[0] = a[0] + (a[2] - a[0]) * t; p[1] = a[1] + (a[3] - a[1]) * t; p[2] = a[4];
		v[0] = 0; v[1] = 0; v[2] = a[5] - a[4];
		memset(&r, 0, sizeof(r)); *(short *)(r.bytes + 0x24) = -1;
		if (!game_trace_line(FLAGS_NAV | FLAGS_STRUCTURE, p, v, -1, -1, r.bytes)) { h2n_log("bots: probe: %.2f %.2f: nothing from %.2f down to %.2f\n", p[0], p[1], a[4], a[5]); continue; }
		describe((int)r.words[0], r.words[0x40 / 4], what, sizeof(what));
		h2n_log("bots: probe: %.2f %.2f: %s at %.3f (point %.3f %.3f %.3f; after it %.3f %.3f %.3f %.3f; mesh area %d)\n", p[0], p[1], what, r.f[4], r.f[2], r.f[3], r.f[4],
			r.f[5], r.f[6], r.f[7], r.f[8], bots_nav_area(p));
	}
}
static void probe(void)
{
	const char *c = g_probe;
	float g[7];
	if (!strncmp(c, "grid ", 5) && sscanf(c + 5, "%f %f %f %f %f %f %f", &g[0], &g[1], &g[2], &g[3], &g[4], &g[5], &g[6]) == 7 && g[6] > 0.01f)
	{	/* (grid x0 y0 x1 y1 top bottom step: a line of rays along x for each y) */
		float y;
		char line[128];
		for (y = g[1]; y <= g[3] + 0.0001f; y += g[6]) { snprintf(line, sizeof(line), "%f %f %f %f %f %f %f", g[0], y, g[2], y, g[4], g[5], g[6]); probe_line(line); }
		return;
	}
	while (c && *c) { probe_line(c); c = strchr(c, ';'); if (c) c++; }
}
/* (bots_nav_game_check) something of the game's between p and q that h2r's file lacks */
static int nav_blocked(const float p[3], const float q[3], char *what, int size)
{
	int type;
	long object = -1;
	if (line_clear(p, q, FLAGS_NAV, -1, -1, &type, &object)) return 0;
	describe(type, object, what, size);
	return 1;
}

static int enemy(int i, int k)
{	/* (the teams; in Juggernaut the game's own rule - bots_goal_foes: the juggernaut's foes are the rest, who are allies) */
	int o = k == i ? 0 : bots_goal_foes(i, k);
	if (k == i) return 0;
	if (o >= 0) return o;
	return !g_teams || g_pl[k].team != g_pl[i].team;
}

/* the motion tracker's range and threshold, as the HUD reads them (h2r guest/radar.rs) */
static void sensor_read(void)
{
	unsigned char *hud = *(unsigned char **)0x510c94u, *matg = *(unsigned char **)0x4e034cu, *control;
	float range = 0, walk = 0, factor = 0, vertical = 0;
	g_sensor_read = 1;
	if (readable(hud, 0x294)) range = *(float *)(hud + 0x290);
	if (readable(matg, 0x138) && (control = *(unsigned char **)(matg + 0x134)) && readable(control, 0x40)) walk = *(float *)(control + 0x3c);
	if (readable((void *)0x45e1f0u, 8)) { factor = *(float *)0x45e1f0u; vertical = *(float *)0x45e1f4u; }
	if (range > 1.0f && range < 200.0f) g_range = range;
	if (walk > 0.1f && walk < 20.0f && factor > 0.01f && factor < 2.0f) g_threshold = walk * factor;
	if (vertical >= 0.0f && vertical < 4.0f && readable((void *)0x45e1f4u, 4)) g_vertical = vertical;
	h2n_log("bots: sense: motion tracker %s: range %.2f wu, shows players moving at %.2f wu/s or more (walk speed %.3f x %.3f; vertical x %.2f)%s\n",
		g_tracker ? "on" : "off (the game variant)", g_range, g_threshold, walk, factor, g_vertical,
		range > 1.0f && range < 200.0f && walk > 0.1f && factor > 0.01f ? "" : " - some of it not readable: defaults");
}

/* (H2N_BOTS_SENSE_TEST) the line test against h2r's walls: lines between points over the mesh, the structure alone */
static void self_test(void)
{
	int n = 0, both_clear = 0, both_blocked = 0, game_only = 0, walls_only = 0, extra = 0, tries, shown_game = 0, shown_walls = 0, shown_extra = 0;
	unsigned h = 12345;
	char what[96];
	for (tries = 0; tries < 4000 && n < 400; tries++)
	{
		float a[3], b[3];
		int g, w, type;
		long object = -1;
		h = h * 1664525u + 1013904223u;
		if (bots_nav_random_point(h >> 4, a) < 0) return;
		h = h * 1664525u + 1013904223u;
		if (bots_nav_random_point(h >> 4, b) < 0) return;
		if (dist3(a, b) < 2.0f || dist3(a, b) > 40.0f) continue;
		a[2] += 0.6f; b[2] += 0.6f;
		n++;
		g = line_clear(a, b, FLAGS_STRUCTURE, -1, -1, &type, &object);
		w = bots_nav_seg_clear(a, b);
		if (g && w) both_clear++;
		else if (!g && !w) both_blocked++;
		else if (!g) { game_only++; if (shown_game++ < 4) h2n_log("bots: sense: test: %.2f %.2f %.2f to %.2f %.2f %.2f: the game's structure blocks it, h2r's walls do not\n", a[0], a[1], a[2], b[0], b[1], b[2]); }
		else { walls_only++; if (shown_walls++ < 4) h2n_log("bots: sense: test: %.2f %.2f %.2f to %.2f %.2f %.2f: h2r's walls block it, the game's structure does not\n", a[0], a[1], a[2], b[0], b[1], b[2]); }
		if (g && !line_clear(a, b, FLAGS_SIGHT, -1, -1, &type, &object))
		{
			extra++;
			describe(type, object, what, sizeof(what));
			if (shown_extra++ < 6) h2n_log("bots: sense: test: %.2f %.2f %.2f to %.2f %.2f %.2f: clear of the structure, blocked for sight by %s\n", a[0], a[1], a[2], b[0], b[1], b[2], what);
		}
	}
	h2n_log("bots: sense: test: %s: %d lines over the mesh: %d clear and %d blocked both by the game's structure and h2r's walls (%.1f%% agree), %d blocked by the game's only, %d by h2r's only; %d more blocked for sight (instanced geometry, scenery, vehicles, machines, crates)\n",
		bots_nav_map_name(), n, both_clear, both_blocked, n ? 100.0f * (both_clear + both_blocked) / n : 0.0f, game_only, walls_only, extra);
}

/* ---- each tick: every player ---- */
void bots_sense_tick(long tick, const unsigned char *update)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data, *view = *(unsigned char **)0x4e6948u;
	DWORD *bitmap;
	long high, size, k;
	if (!g_on) return;
	if (tick < g_last_tick)
	{	/* a new game */
		memset(g_bs, 0, sizeof(g_bs)); memset(g_pl, 0, sizeof(g_pl));
		g_sensor_read = 0; g_minute = 0; g_tested_map[0] = 0;
	}
	g_last_tick = tick;
	if (view) { unsigned flags = *(unsigned *)(view + 8 + 0x134 + 0x48); g_teams = flags & 1; g_tracker = (flags >> 1) & 1; }
	if (!g_sensor_read) sensor_read();
	if (bots_nav_map())
	{
		if (g_gamecheck) bots_nav_game_check(nav_blocked);
		if (g_probe[0] && !g_probed) { g_probed = 1; probe(); }
		if (g_test && strcmp(g_tested_map, bots_nav_map_name())) { snprintf(g_tested_map, sizeof(g_tested_map), "%s", bots_nav_map_name()); self_test(); }
	}
	if (!pool || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48))) return;
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	for (k = 0; k < 16; k++)
	{
		sense_player *s = &g_pl[k];
		unsigned char *player = data + size * k, *obj, *root;
		long unit, parent;
		float c[3], h = 0, r = 0;
		int hop;
		if (k >= high || !(bitmap[k >> 5] & (1u << (k & 31))) || (unit = *(long *)(player + 0x2c)) == -1 || !(obj = object_get(unit))
			|| object_type(unit) != 0 || (*(unsigned short *)(obj + 0x10a) & 4)) { s->unit = -1; continue; }
		if (s->unit != unit) s->fired = 0;
		s->unit = unit;
		s->team = (signed char)player[0xc0];
		s->bot = h2n_bots_is_bot_player(player);
		s->camo = *(short *)(player + 0x198) > 0;
		s->vehicle = parent = *(long *)(obj + 0x14);
		if (parent != -1) memcpy(s->at, obj + 0x30, sizeof(s->at));   /* (riding: its own position is its seat's; the bounds' centre is the world's) */
		else memcpy(s->at, obj + 0x64, sizeof(s->at));
		s->crouched = (*(unsigned *)(obj + 0x134) >> 23) & 1;
		for (root = obj, hop = 0; hop < 4 && parent != -1 && object_type(parent) == 1 && (root = object_get(parent)); hop++) parent = *(long *)(root + 0x14);
		if (!root) root = obj;
		{
			const float *v = (const float *)(root + 0x88);
			float speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * g_vertical * v[2] * g_vertical);
			s->moving = !s->crouched && !(obj[0xc1] & 1) && speed >= g_threshold;
		}
		s->shield = *(float *)(obj + 0xf0); s->body = *(float *)(obj + 0xec);
		game_capsule(unit, c, &h, &r);
		if (dist3(c, s->at) < 2.0f && h >= 0 && h < 2.0f)
		{	/* (the capsule: its lower sphere's centre and the height to the upper's) */
			memcpy(s->legs, c, sizeof(c));
			memcpy(s->chest, c, sizeof(c)); s->chest[2] += h * 0.65f;
			memcpy(s->head, c, sizeof(c)); s->head[2] += h + r * 0.4f;
		}
		else
		{
			memcpy(s->legs, s->at, sizeof(c)); s->legs[2] += 0.2f;
			memcpy(s->chest, s->at, sizeof(c)); s->chest[2] += s->crouched ? 0.35f : 0.45f;
			memcpy(s->head, s->at, sizeof(c)); s->head[2] += s->crouched ? 0.45f : 0.62f;
		}
		if (update && !s->bot && (*(const DWORD *)(update + 8) & (1u << k)) && (*(const unsigned *)(update + 0xc + k * 0x5c) & FIRE_BITS)) s->fired = tick;
	}
	{	/* the weapons lying about: weapon objects attached to nothing (the object array: 12-byte entries, a salt, the type
		   at +3, the object at +8) */
		unsigned char *objects = *(unsigned char **)0x4e0300u, *od;
		long oh, j;
		g_nground = 0;
		if (objects && (od = *(unsigned char **)(objects + 0x44)))
			for (oh = *(long *)(objects + 0x38), j = 0; j < oh && g_nground < GROUND_MAX; j++)
			{
				unsigned char *e = od + j * 12, *w = *(unsigned char **)(e + 8);
				if (!*(unsigned short *)e || e[3] != 2 || !w || *(long *)(w + 0x14) != -1) continue;
				g_ground[g_nground].object = (long)(((unsigned long)*(unsigned short *)e << 16) | (unsigned long)j);
				g_ground[g_nground].definition = *(long *)w;
				memcpy(g_ground[g_nground].at, w + 0x64, sizeof(g_ground[0].at));
				g_nground++;
			}
	}
	if (tick / 1800 > g_minute)
	{
		g_minute = tick / 1800;
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		h2n_log("bots: sense: tick %ld: the last minute: %ld line tests (%ld blocked, %.1f a tick, %.3f ms a tick), %ld sightings, %ld noticed (reaction %.2f s on average), %ld lost from sight, "
			"%ld hurt (%ld turned to who shot), %ld shots heard, %ld tracker dots; looking at: an enemy %ld ticks, where one went %ld, who shot %ld, a shot %ld, a dot %ld, its way %ld\n",
			tick, g_rays, g_rays_blocked, g_rays / 1800.0f, f.QuadPart ? g_ray_time * 1000.0 / f.QuadPart / 1800.0 : 0.0, g_sightings, g_noticed, g_noticed ? g_reaction_sum / g_noticed / 30.0 : 0.0, g_lost, g_hurt, g_hurt_turned, g_heard, g_dots,
			g_attend_ticks[ATTEND_ENEMY], g_attend_ticks[ATTEND_LOST], g_attend_ticks[ATTEND_HURT], g_attend_ticks[ATTEND_SOUND], g_attend_ticks[ATTEND_TRACKER], g_attend_ticks[ATTEND_NONE]);
		g_rays = g_rays_blocked = g_sightings = g_noticed = g_lost = g_hurt = g_hurt_turned = g_heard = g_dots = 0;
		g_ray_time = 0;
		g_reaction_sum = 0;
		memset(g_attend_ticks, 0, sizeof(g_attend_ticks));
	}
}
void bots_sense_fired(int i, long tick) { if (i >= 0 && i < 16) g_pl[i].fired = tick; }

static const char *player_name(int k, char *out)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	int n;
	out[0] = 0;
	if (!pool || !(data = *(unsigned char **)(pool + 0x44))) return out;
	for (n = 0; n < 16 && ((const wchar_t *)(data + *(long *)(pool + 0x24) * k + 0x44))[n]; n++) out[n] = (char)((const wchar_t *)(data + *(long *)(pool + 0x24) * k + 0x44))[n];
	out[n] = 0;
	return out;
}
static long reaction_ticks(int i, int k, long tick, int alert)
{
	float r = k_reaction[g_skill] * 30.0f * (0.85f + 0.5f * hash01(i, tick, k));
	if (alert) r *= 0.5f;
	return (long)(r + 0.5f);
}
/* whether bot i sees player k now; its sighting kept */
static void look_for(int i, int k, long tick, const char *name)
{
	bot_sense *b = &g_bs[i];
	sense_player *me = &g_pl[i], *o = &g_pl[k];
	sense_contact *c = &b->c[k];
	const float *pts[3] = { o->chest, o->head, o->legs };
	float d = dist3(b->eye, o->chest), range = k_sight[g_skill], dir[3], cosang, ang;
	int part = -1, p, watching = c->since && tick - c->last <= GAP;
	if (watching) range *= 1.25f;                               /* (the one it watches: a little further, OpenCE's) */
	if (o->crouched) range *= 0.75f;
	if (o->camo && tick - o->fired > SHOWN_FIRING && o->shield > 0) range = k_camo[g_skill] * (o->moving ? 2.0f : 1.0f);
	if (d > 1e-3f)
	{
		dir[0] = (o->chest[0] - b->eye[0]) / d; dir[1] = (o->chest[1] - b->eye[1]) / d; dir[2] = (o->chest[2] - b->eye[2]) / d;
		cosang = dir[0] * b->aim[0] + dir[1] * b->aim[1] + dir[2] * b->aim[2];
		ang = acosf(cosang > 1 ? 1 : cosang < -1 ? -1 : cosang);
	}
	else ang = 0;
	if (d <= NEAR_BY || (ang <= CONE && d <= range * (ang <= CENTRE ? 1.0f : 1.0f - 0.6f * (ang - CENTRE) / (CONE - CENTRE))))
		for (p = 0; p < 3 && part < 0; p++) if (line_clear(b->eye, pts[p], FLAGS_SIGHT, me->vehicle, o->vehicle, NULL, NULL)) part = p;
	if (part >= 0)
	{
		if (!watching)
		{	/* (came into sight: alert if it saw it a moment ago, heard it, or had it on its tracker there) */
			int alert = (c->last && tick - c->last < 90) || (c->heard && tick - c->heard < 60), j;
			for (j = 0; j < 4 && !alert; j++) alert = b->dot_tick[j] && tick - b->dot_tick[j] <= DOT_KEEP && hypotf(b->dot[j][0] - o->at[0], b->dot[j][1] - o->at[1]) < 3.0f;
			c->since = tick; c->noticed = 0; c->reaction = reaction_ticks(i, k, tick, alert);
			g_sightings++;
		}
		c->last = tick; c->seen = 1; c->part = part;
		memcpy(c->at, o->at, sizeof(c->at)); memcpy(c->point, pts[part], sizeof(c->point));
		if (!c->noticed && tick - c->since >= c->reaction)
		{
			c->noticed = tick; c->lost = 0;
			g_noticed++; g_reaction_sum += tick - c->since;
			if (g_log)
			{
				char other[17];
				h2n_log("bots: sense: %s noticed %s: %.1f wu, %.0f degrees off its aim, its %s, after %.2f s%s (eye %.2f %.2f %.2f, seen %.2f %.2f %.2f)\n", name, player_name(k, other),
					d, ang * 180 / PI_F, part == 0 ? "chest" : part == 1 ? "head" : "legs", (tick - c->since) / 30.0f, d <= NEAR_BY && ang > CONE ? " (close by, out of view)" : "",
					b->eye[0], b->eye[1], b->eye[2], c->point[0], c->point[1], c->point[2]);
			}
		}
	}
	else
	{
		c->seen = 0;
		if (c->since && tick - c->last > GAP)
		{
			if (c->noticed)
			{
				c->lost = tick; g_lost++;
				if (g_log) { char other[17]; h2n_log("bots: sense: %s lost sight of %s after %.1f s (last seen %.2f %.2f %.2f)\n", name, player_name(k, other), (c->last - c->since) / 30.0f, c->point[0], c->point[1], c->point[2]); }
			}
			c->since = 0; c->noticed = 0;
		}
	}
}
/* who shot bot i: the enemy that fired last (within a second) with a line to it, else the nearest with a line to it */
static int attacker(int i, long tick)
{
	sense_player *me = &g_pl[i];
	int pass, k, best = -1;
	float bd = 1e30f;
	for (pass = 0; pass < 2 && best < 0; pass++)
		for (k = 0; k < 16; k++)
		{
			sense_player *o = &g_pl[k];
			float d;
			if (o->unit == -1 || !enemy(i, k) || (pass == 0 && (!o->fired || tick - o->fired > 30))) continue;
			d = dist3(o->head, me->chest);
			if (d < bd && line_clear(o->head, me->chest, FLAGS_SIGHT, o->vehicle, me->vehicle, NULL, NULL)) { bd = d; best = k; }
		}
	return best;
}
static void glance(bot_sense *b, int kind, const float *at, long from, long ticks)
{
	b->glance_kind = kind; b->glance_from = from; b->glance_until = from + ticks;
	memcpy(b->glance_at, at, sizeof(b->glance_at));
}
static int engaged(const bot_sense *b, long tick)
{
	int k;
	for (k = 0; k < 16; k++) if (b->c[k].noticed && tick - b->c[k].last <= GAP) return 1;
	return 0;
}
void bots_sense_bot(int i, long tick, long unit, float yaw, float pitch, const char *name)
{
	bot_sense *b = &g_bs[i];
	sense_player *me = &g_pl[i];
	int k;
	if (!g_on || i < 0 || i >= 16) return;
	if (b->unit != unit) { memset(b, 0, sizeof(*b)); b->unit = unit; b->shield = me->shield; b->body = me->body; b->hurt_by = -1; }
	if (me->unit != unit) return;
	game_eye_point(b->eye, unit, 0, NULL, NULL, NULL);
	if (dist3(b->eye, me->at) > 2.0f) { memcpy(b->eye, me->at, sizeof(b->eye)); b->eye[2] += me->crouched ? 0.45f : 0.62f; }
	b->aim[0] = cosf(pitch) * cosf(yaw); b->aim[1] = cosf(pitch) * sinf(yaw); b->aim[2] = sinf(pitch);
	/* hurt: turned to who shot, after its reaction */
	if (me->shield < b->shield - 0.001f || me->body < b->body - 0.001f)
	{
		g_hurt++;
		if (!engaged(b, tick) && (b->hurt_by = attacker(i, tick)) >= 0)
		{
			set_lead(b, g_pl[b->hurt_by].at, tick, LEAD_HURT, b->hurt_by);
			g_hurt_turned++;
			b->hurt = tick; b->hurt_react = tick + reaction_ticks(i, 99, tick, 1);
			if (g_log) { char other[17]; h2n_log("bots: sense: %s was hurt (shield %.2f, body %.2f): turns to %s, %.1f wu away\n", name, me->shield, me->body, player_name(b->hurt_by, other), dist3(me->at, g_pl[b->hurt_by].at)); }
		}
	}
	b->shield = me->shield; b->body = me->body;
	/* seeing: each player every other tick */
	for (k = 0; k < 16; k++)
	{
		sense_contact *c = &b->c[k];
		if (k == i) continue;
		if (g_pl[k].unit == -1)
		{	/* (dead or gone: out of sight) */
			if (c->since && c->noticed) { c->lost = tick; g_lost++; }
			c->since = 0; c->noticed = 0; c->seen = 0;
			continue;
		}
		if (!enemy(i, k)) continue;
		if (((tick + i + k) & 1) == 0) look_for(i, k, tick, name);
		if (c->last == tick && c->seen) set_lead(b, c->at, tick, LEAD_SEEN, k);
	}
	/* hearing: an enemy's shot within 30, not one it is looking at */
	for (k = 0; k < 16; k++)
	{
		sense_player *o = &g_pl[k];
		sense_contact *c = &b->c[k];
		long before = c->heard;
		if (o->unit == -1 || !enemy(i, k) || !o->fired || o->fired <= c->heard || tick - o->fired > 1) continue;
		c->heard = o->fired;
		{	/* (phase 4) where the shot came from, the further the rougher (a tenth of the way, either way) */
			float d = dist3(o->at, me->at), q[3];
			if (d <= HEAR_FAR && !(c->noticed && tick - c->last <= GAP))
			{
				float r = d > HEAR ? d * 0.1f : d * 0.05f;
				q[0] = o->at[0] + (hash01(i, o->fired, 7) * 2 - 1) * r; q[1] = o->at[1] + (hash01(i, o->fired, 8) * 2 - 1) * r; q[2] = o->at[2];
				set_lead(b, q, tick, d > HEAR ? LEAD_FAR : LEAD_HEARD, k);
			}
		}
		if (dist3(o->at, me->at) > HEAR || (c->noticed && tick - c->last <= GAP)) continue;
		if (o->fired - before > 10) g_heard++;   /* (counted by the burst) */
		if (!engaged(b, tick) && (tick >= b->glance_until || b->glance_kind != ATTEND_SOUND))
			glance(b, ATTEND_SOUND, o->chest, tick + reaction_ticks(i, k + 32, tick, 0), 15 + (long)(hash01(i, tick, 5) * 6));
	}
	/* the motion tracker, read once each reaction time: a new dot - no one it is looking at - gets a glance */
	if (g_tracker && tick - b->dots_read >= (long)(k_reaction[g_skill] * 30.0f))
	{
		b->dots_read = tick;
		for (k = 0; k < 16; k++)
		{
			sense_player *o = &g_pl[k];
			float dx, dy, x, y;
			int j, oldest = 0, known = 0;
			if (o->unit == -1 || !enemy(i, k) || (!o->moving && (!o->fired || tick - o->fired > SHOWN_FIRING))) continue;
			dx = o->at[0] - me->at[0]; dy = o->at[1] - me->at[1];
			if (hypotf(dx, dy) > g_range) continue;
			x = me->at[0] + roundf(dx * 2.0f) * 0.5f; y = me->at[1] + roundf(dy * 2.0f) * 0.5f;
			for (j = 0; j < 4; j++)
			{
				if (b->dot_tick[j] && tick - b->dot_tick[j] <= DOT_KEEP && hypotf(b->dot[j][0] - x, b->dot[j][1] - y) < 1.5f) { known = 1; break; }
				if (b->dot_tick[j] < b->dot_tick[oldest]) oldest = j;
			}
			if (!known) j = oldest;
			b->dot[j][0] = x; b->dot[j][1] = y; b->dot_tick[j] = tick;
			if (known || (b->c[k].noticed && tick - b->c[k].last <= GAP)) continue;
			{ float q[3]; q[0] = x; q[1] = y; q[2] = me->at[2]; set_lead(b, q, tick, LEAD_DOT, k); }
			g_dots++;
			if (!engaged(b, tick) && tick >= b->glance_until)
			{
				float at[3];
				at[0] = x; at[1] = y; at[2] = b->eye[2];
				glance(b, ATTEND_TRACKER, at, tick, 12 + (long)(hash01(i, tick, 6) * 9));
			}
		}
	}
}
const float *bots_sense_eye(int i) { return g_bs[i].eye; }

int bots_sense_attend(int i, long tick, float at[3], float *turn)
{
	bot_sense *b = &g_bs[i];
	int k, best = -1, kind = ATTEND_NONE;
	float bd = 1e30f;
	*turn = k_turn[g_skill] * PI_F / 180;
	if (!g_on || i < 0 || i >= 16) return ATTEND_NONE;
	for (k = 0; k < 16; k++)
	{	/* an enemy noticed and in sight: the nearest */
		const sense_contact *c = &b->c[k];
		float d;
		if (!c->noticed || tick - c->last > GAP || g_pl[k].unit == -1) continue;
		d = dist3(b->eye, c->point);
		if (d < bd) { bd = d; best = k; }
	}
	if (best >= 0) { memcpy(at, b->c[best].point, 3 * sizeof(float)); kind = ATTEND_ENEMY; }
	if (!kind)
		for (k = 0; k < 16; k++)
		{	/* one that went out of sight a moment ago: where it went */
			const sense_contact *c = &b->c[k];
			if (c->lost && tick - c->lost < LOST_LOOK && (best < 0 || c->lost > b->c[best].lost)) best = k;
		}
	if (!kind && best >= 0) { memcpy(at, b->c[best].point, 3 * sizeof(float)); kind = ATTEND_LOST; }
	if (!kind && b->hurt_by >= 0 && g_pl[b->hurt_by].unit != -1 && tick >= b->hurt_react && tick < b->hurt_react + HURT_LOOK)
	{ memcpy(at, g_pl[b->hurt_by].chest, 3 * sizeof(float)); kind = ATTEND_HURT; }
	if (!kind && b->glance_kind && tick >= b->glance_from && tick < b->glance_until) { memcpy(at, b->glance_at, 3 * sizeof(float)); kind = b->glance_kind; }
	g_attend_ticks[kind]++;
	b->attend = kind;
	return kind;
}
int bots_sense_target(int i, long tick, float at[3])
{
	bot_sense *b = &g_bs[i];
	int k, best = -1;
	float bd = 1e30f;
	if (!g_on || i < 0 || i >= 16) return -1;
	for (k = 0; k < 16; k++)
	{
		const sense_contact *c = &b->c[k];
		float d;
		if (!c->noticed || !c->seen || tick - c->last > 2 || g_pl[k].unit == -1) continue;
		d = dist3(b->eye, c->point);
		if (d < bd) { bd = d; best = k; }
	}
	if (best >= 0) memcpy(at, b->c[best].point, 3 * sizeof(float));
	return best;
}
/* (phase 4) where an enemy was last known to be, from any sense */
int bots_sense_lead(int i, long tick, long within, float at[3], int *player)
{
	bot_sense *b;
	if (!g_on || i < 0 || i >= 16) return LEAD_NONE;
	b = &g_bs[i];
	if (!b->lead_kind || tick - b->lead_tick > within || tick < b->lead_tick) return LEAD_NONE;
	memcpy(at, b->lead, 3 * sizeof(float));
	if (player) *player = b->lead_player;
	return b->lead_kind;
}
/* (phase 4) the fight's view of a contact */
int bots_sense_get(int i, int k, long tick, sense_target *t)
{
	const sense_contact *c;
	const sense_player *o;
	unsigned char *obj;
	if (!g_on || i < 0 || i >= 16 || k < 0 || k >= 16 || k == i) return 0;
	c = &g_bs[i].c[k]; o = &g_pl[k];
	if (!c->noticed || !c->since || tick - c->last > GAP || o->unit == -1 || !enemy(i, k)) return 0;
	memset(t, 0, sizeof(*t));
	t->player = k; t->unit = o->unit; t->vehicle = o->vehicle;
	t->seen = c->seen && tick - c->last <= 3;
	t->since = c->since; t->noticed = c->noticed; t->last = c->last;
	memcpy(t->point, c->point, sizeof(t->point)); t->part = c->part;
	memcpy(t->at, o->at, sizeof(t->at)); memcpy(t->chest, o->chest, sizeof(t->chest));
	memcpy(t->head, o->head, sizeof(t->head)); memcpy(t->legs, o->legs, sizeof(t->legs));
	obj = object_get(o->vehicle != -1 ? o->vehicle : o->unit);
	if (obj) memcpy(t->velocity, obj + 0x88, sizeof(t->velocity));
	obj = object_get(o->unit);
	if (obj) memcpy(t->facing, obj + 0x168, sizeof(t->facing));
	t->shield = o->shield; t->body = o->body; t->crouched = o->crouched;
	return 1;
}
int bots_sense_lost_spot(int i, long tick, long within, float at[3], long *lost)
{
	int k, best = -1;
	if (!g_on || i < 0 || i >= 16) return -1;
	for (k = 0; k < 16; k++)
	{
		const sense_contact *c = &g_bs[i].c[k];
		if (c->lost && tick - c->lost <= within && g_pl[k].unit != -1 && enemy(i, k) && (best < 0 || c->lost > g_bs[i].c[best].lost)) best = k;
	}
	if (best >= 0) { memcpy(at, g_bs[i].c[best].at, 3 * sizeof(float)); *lost = g_bs[i].c[best].lost; }
	return best;
}
int bots_sense_friend_in_line(int i, const float *a, const float *b)
{
	float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	int k;
	long ride;
	if (!g_teams || l < 1e-3f || i < 0 || i >= 16) return 0;
	ride = g_pl[i].vehicle != -1 ? root_object(g_pl[i].vehicle) : -1;
	for (k = 0; k < 16; k++)
	{
		const float *q = g_pl[k].chest;
		float s, x, y, z;
		if (k == i || g_pl[k].unit == -1 || g_pl[k].team != g_pl[i].team) continue;
		if (ride != -1 && g_pl[k].vehicle != -1 && root_object(g_pl[k].vehicle) == ride) continue;   /* (one riding the same vehicle: its gun's rounds pass it) */
		s = ((q[0] - a[0]) * d[0] + (q[1] - a[1]) * d[1] + (q[2] - a[2]) * d[2]) / l;
		if (s < 0.1f || s > l - 0.3f) continue;
		x = a[0] + d[0] / l * s - q[0]; y = a[1] + d[1] / l * s - q[1]; z = a[2] + d[2] / l * s - q[2];
		if (sqrtf(x * x + y * y + z * z * 0.25f) < 0.55f) return 1;   /* (about a player's width; taller than wide) */
	}
	return 0;
}
int bots_sense_clear(const float *a, const float *b) { return line_clear(a, b, FLAGS_SIGHT, -1, -1, NULL, NULL); }
int bots_sense_skill(void) { return g_skill; }
/* (pcopts.c, the Bots page) a new skill, from now on */
void bots_sense_set_skill(int s)
{
	if (s < 0 || s > 3 || s == g_skill) return;
	g_skill = s;
	h2n_log("bots: sense: skill %s (the Bots page)\n", k_skill_names[s]);
}
float bots_sense_turn_rate(void) { return k_turn[g_skill] * PI_F / 180; }
void bots_sense_vitality(int i, float *shield, float *body) { *shield = g_pl[i].shield; *body = g_pl[i].body; }
/* the nearest weapon lying in bot i's sight within 12 (or 3 anywhere about it) of a kind it does not hold */
long bots_sense_weapon(int i, long tick, long unit, float at[3])
{
	bot_sense *b = &g_bs[i];
	unsigned char *u = object_get(unit);
	long best = -1, held[4];
	float bd = 1e30f;
	int k, s;
	if (!g_on || i < 0 || i >= 16 || !u || g_pl[i].unit != unit) return -1;
	for (s = 0; s < 4; s++)
	{
		unsigned char *w = object_get(*(long *)(u + 0x218 + s * 4));
		held[s] = w ? *(long *)w : -1;
	}
	for (k = 0; k < g_nground; k++)
	{
		const float *q = g_ground[k].at;
		float d = dist3(b->eye, q), dir[3], cosang;
		if (d > 12.0f || d >= bd) continue;
		for (s = 0; s < 4 && held[s] != g_ground[k].definition; s++) ;
		if (s < 4) continue;
		if (d > NEAR_BY)
		{
			dir[0] = (q[0] - b->eye[0]) / d; dir[1] = (q[1] - b->eye[1]) / d; dir[2] = (q[2] - b->eye[2]) / d;
			cosang = dir[0] * b->aim[0] + dir[1] * b->aim[1] + dir[2] * b->aim[2];
			if (cosang < cosf(CONE)) continue;
		}
		{	/* (a little over where it lies: the floor under it must not block the line) */
			float top[3];
			top[0] = q[0]; top[1] = q[1]; top[2] = q[2] + 0.1f;
			if (!line_clear(b->eye, top, FLAGS_SIGHT, g_pl[i].vehicle, -1, NULL, NULL)) continue;
		}
		bd = d; best = g_ground[k].object;
		memcpy(at, q, 3 * sizeof(float));
	}
	(void)tick;
	return best;
}
/* (phase 4) the weapons lying about that bot i sees now - within 30 in its view and in the clear, or within 3 anywhere about it -
   nearest first: their objects, tags and places; their count */
int bots_sense_weapons_seen(int i, long tick, long unit, sense_weapon *out, int max)
{
	bot_sense *b = &g_bs[i];
	int k, n = 0, j;
	(void)tick;
	if (!g_on || i < 0 || i >= 16 || !object_get(unit) || g_pl[i].unit != unit) return 0;
	for (k = 0; k < g_nground; k++)
	{
		const float *q = g_ground[k].at;
		float d = dist3(b->eye, q), dir[3], top[3];
		if (d > 30.0f) continue;
		if (d > NEAR_BY)
		{
			dir[0] = (q[0] - b->eye[0]) / d; dir[1] = (q[1] - b->eye[1]) / d; dir[2] = (q[2] - b->eye[2]) / d;
			if (dir[0] * b->aim[0] + dir[1] * b->aim[1] + dir[2] * b->aim[2] < cosf(CONE)) continue;
		}
		top[0] = q[0]; top[1] = q[1]; top[2] = q[2] + 0.1f;   /* (a little over where it lies: the floor under it must not block the line) */
		if (d > 1.0f && !line_clear(b->eye, top, FLAGS_SIGHT, g_pl[i].vehicle, -1, NULL, NULL)) continue;
		if (max <= 0 || (n == max && d >= out[max - 1].distance)) continue;
		for (j = n < max ? n++ : max - 1; j > 0 && out[j - 1].distance > d; j--) out[j] = out[j - 1];
		out[j].object = g_ground[k].object; out[j].definition = g_ground[k].definition; memcpy(out[j].at, q, sizeof(out[j].at)); out[j].distance = d;
	}
	return n;
}
/* (phase 4) a weapon lying at q would be in bot i's sight now (as bots_sense_weapons_seen finds it): a remembered one not seen
   there is gone */
int bots_sense_in_sight(int i, const float *q)
{
	bot_sense *b = &g_bs[i];
	float d, dir[3], top[3];
	if (!g_on || i < 0 || i >= 16) return 0;
	d = dist3(b->eye, q);
	if (d > 30.0f) return 0;
	if (d > NEAR_BY)
	{
		dir[0] = (q[0] - b->eye[0]) / d; dir[1] = (q[1] - b->eye[1]) / d; dir[2] = (q[2] - b->eye[2]) / d;
		if (dir[0] * b->aim[0] + dir[1] * b->aim[1] + dir[2] * b->aim[2] < cosf(CONE)) return 0;
	}
	top[0] = q[0]; top[1] = q[1]; top[2] = q[2] + 0.1f;
	return d <= 1.0f || line_clear(b->eye, top, FLAGS_SIGHT, g_pl[i].vehicle, -1, NULL, NULL);
}
int bots_sense_weapon_lying(long object)
{
	int k;
	for (k = 0; k < g_nground; k++) if (g_ground[k].object == object) return 1;
	return 0;
}
int bots_sense_test(void) { return g_on ? g_test : 0; }
const char *bots_sense_attend_name(int kind) { return kind >= 0 && kind < ATTEND_KINDS ? k_attend_names[kind] : "?"; }

void bots_sense_install(void)
{
	const char *skill = getenv("H2N_BOTS_SKILL");
	int k;
	g_on = h2n_env_int("H2N_BOTS_SENSE", 1);
	g_test = h2n_env_int("H2N_BOTS_SENSE_TEST", 0);
	g_log = h2n_env_int("H2N_BOTS_SENSE_LOG", 0) || g_test;
	g_gamecheck = h2n_env_int("H2N_BOTS_NAV_GAMECHECK", 0);
	{ const char *v = getenv("H2N_BOTS_PROBE"); if (v) snprintf(g_probe, sizeof(g_probe), "%s", v); }
	if (skill && *skill)
	{
		if (*skill >= '0' && *skill <= '3') g_skill = *skill - '0';
		else for (k = 0; k < 4; k++) if (!_stricmp(skill, k_skill_names[k])) g_skill = k;
	}
	if (!g_on) { h2n_log("bots: sense: off (H2N_BOTS_SENSE=0): the bots look along their routes\n"); return; }
	h2n_log("bots: sense: skill %s (H2N_BOTS_SKILL): sees 40 degrees off its aim, out to %.0f wu; reacts after %.2f s; turns up to %.0f degrees a tick; hears shots within %.0f%s%s\n",
		k_skill_names[g_skill], k_sight[g_skill], k_reaction[g_skill], k_turn[g_skill], HEAR, g_log ? "; each sighting logged" : "",
		g_test == 2 ? "; TEST: the bots fire at whom they notice" : g_test ? "; TEST: the line test checked at each map's start" : "");
}

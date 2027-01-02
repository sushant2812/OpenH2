/* bots_goal.c - the bots' objectives (bots, phase 4): in Capture the Flag, Oddball, King of the Hill, Territories, Assault and
 * Juggernaut, what the game asks of a bot - take the enemy flag home, return its own, guard its base; keep the ball, rush it,
 * hunt its carrier; get into the hill and hold it; spread over the territories; carry the bomb to the enemy plate; hunt the
 * juggernaut - as a goal the drive goes to (bots_control.c, goal_k -7) and a few words to the fight (bots_fight.c: the player
 * to fight first, a zone its footwork keeps in, no gun while it carries the item, its feet left to the route while it presses
 * on to the objective).
 *
 * The game's state (h2r's trace: docs/live/bots/bots-weapons-objectives.md section 3.7, crates/engine/engine/src/objectives.rs):
 *   the game engine globals E = [0x4e9ae8]: +0xc14 the engine (1 CTF, 3 Oddball, 4 King of the Hill, 7 Juggernaut,
 *   8 Territories, 9 Assault), +0xc18 the objective items registered (at most 8) and +0xc1c their records, 0x10 each: the
 *   object, its team (8 neutral; in Oddball the ball's number), the unit carrying it and that unit's player (-1 none); +8 the
 *   team designators in use (a mask) and +0x10 each designator's game team (9 shorts); +0xc the teams in play (Assault)
 *   the scenario [0x4e0350]: +0x118 the netgame flags, 0x20 each: the position, +0x10 the type (0 flag spawn, 1 flag return,
 *   2 bomb spawn, 3 bomb plate, 4 ball spawn, 10 territory, 11 + n hill n's corners), +0x12 the team designator
 *   CTF and Assault's globals A = [0x51ec80]: +0x14 / +0x26 each designator's plates (flag indices), +0x170 + team the bomb's
 *   state (2 planted, 8 armed), +0x1a0 + 2 team its arming timer (under 0: none), +0x1f4 the team that defends (one bomb: the
 *   game globals [0x4e6948] +0x240 = 1)
 *   Oddball's [0x51ecc4]: +0xc + 4 ball the ball's spawn (a flag index)
 *   King of the Hill's K = [0x51ecc8]: +0 the hill's corners (flag indices), +0x60 their count, +0x1a0 the hill in play,
 *   +0x1a8 the players in it (a mask)
 *   Territories' T = [0x51eccc]: +0x114 the count, +0x60 + 2 i each one's flag, +0x70 + 4 i its owner (a player), +0x95 + 8 p
 *   the one player p stands in
 *   Juggernaut's [0x510c9c]: +0 the juggernauts (a mask of players)
 *
 * What a bot knows is what the game shows every player: the items and their carriers (the HUD's markers on the flags, the
 * ball, the bombs and the juggernaut), the hill, the territories and who holds them, where its teammates are; of the enemies,
 * what its own senses tell (bots_sense.c). The plans are h2r's (crates/live/bots/src/objective.rs, objective/zones.rs):
 *   roles (CTF, Assault) by rank: the team's players by index, the highest third (of two, one) defend, the rest attack
 *   CTF: carrying, home to our flag's return point (or its spawn); an enemy with our flag, hunt it (defenders; attackers when
 *   it is nearer than their own target); our flag lying away, touch it home (defenders; attackers within 25); a teammate with
 *   theirs, escort it (a defender guards home); attackers take their flag; defenders guard our flag's spawn within 4
 *   Oddball: carrying, keep it away from the enemy; a ball lying, the nearest two of a team take it, the rest cover it within
 *   6; an enemy carrier hunted; a teammate's screened, 3.5 out toward the threat; between balls, the nearest ball spawn
 *   King of the Hill: out of the hill, into it; in it, hold it (within 0.4 - 0.65 of its size), fighting from it
 *   Territories: the team's players each take a site (a friendly one with an enemy in it, or one not ours, first; nearer
 *   first; two to one with an enemy in it); in it, hold it within 1.5
 *   Assault: carrying, to the enemy plate (standing there while it arms); the defending team guards its plate and hunts the
 *   carrier; a teammate carrying, escorted; a bomb lying, taken; a planted bomb's blast kept clear of (6)
 *   Juggernaut: the juggernaut hunted (its marker shows it) and fought first; the juggernaut plays as in Slayer
 *
 * Switches: H2N_BOTS_OBJECTIVES=0 none (the bots play each game as Slayer); H2N_BOTS_GOAL_LOG=1 each bot's goal logged as it
 * changes (also with H2N_BOTS_FIGHT_LOG). Each minute the state and what the bots did about it ("bots: goal:" lines). */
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

#define ITEMS 8
#define SPOTS 64
#define HOME 2.0f               /* our flag is home within this of its spawn */
#define RETURN_RANGE 25.0f      /* an attacker turns back for our flag lying within this */
#define GUARD 4.0f              /* a defender keeps within this of its base */
#define RUSHERS 2               /* the nearest of a team that run for a ball lying... */
#define BALL_COVER 6.0f         /* ...the rest fight within this of it */
#define SCREEN 3.5f             /* an escort stands this far out from the carrier, toward the threat */
#define SCREEN_REACH 25.0f      /* the enemies within this of our carrier are its threat */
#define HILL_KEEP 0.4f          /* in the hill: within this part of its size (more for the cautious) */
#define HILL_KEEP_CAUTION 0.25f
#define HILL_HEIGHT 2.0f        /* above or below the hill's middle that still counts as in it */
#define TERRITORY_KEEP 1.5f
#define BLAST_CLEAR 6.0f        /* nobody stands within this of a planted bomb */
#define CLEAR_HOLD 1.5f

enum { FLAG_CTF_SPAWN = 0, FLAG_CTF_RETURN = 1, FLAG_BOMB_SPAWN = 2, FLAG_BOMB_PLATE = 3, FLAG_BALL_SPAWN = 4, FLAG_TERRITORY = 10, FLAG_HILL = 11 };

typedef struct { long object; int team; long unit; int carrier; float at[3]; } goal_item;
typedef struct { int type, team; float at[3]; } goal_spot;
typedef struct { float at[3]; int owner, owner_team; unsigned short occupants; } goal_site;
typedef struct { int present, alive, team, bot; long unit; float at[3]; } goal_player;
/* a bot's goal as it last was (for the log), its keep-away spot (carrying the ball) */
typedef struct { int kind; const char *why; long since; float keep[3]; long keep_until; int has_keep; int carried; long in_tick; } goal_memo;

static int g_on, g_log;
static int g_game, g_teams;
static goal_item g_item[ITEMS];
static int g_nitems, g_last_carrier[ITEMS];
static long g_last_object[ITEMS];
static goal_spot g_spot[SPOTS];
static int g_nspots;
static goal_site g_site[8];
static int g_nsites;
static goal_player g_pl[16];
static float g_corner[16][3], g_hill_c[3], g_hill_r, g_hill_way[3];
static int g_ncorners, g_hill_id = -1, g_way_hill = -1, g_hill_noway;
static long g_way_tick = -1;
static unsigned short g_hill_in, g_juggernauts, g_jugg_teams, g_planted, g_armed, g_arming;
static int g_defending = -1;
static long g_last_tick = -1, g_minute = -1;
static int g_described, g_last_hill = -1;
static goal_memo g_memo[16];
/* the minute's counts */
static long g_kind_ticks[GOAL_KINDS], g_carry_ticks, g_taken, g_lost, g_take_holds, g_route_fails, g_hold_spots, g_hill_bot_ticks, g_hill_held_ticks, g_hill_moves;

static const char *const k_games[GAMES] = { "none", "Capture the Flag", "Oddball", "King of the Hill", "Juggernaut", "Territories", "Assault" };
static const char *const k_kinds[GOAL_KINDS] = { "none", "go", "hold", "carry", "hunt" };
const char *bots_goal_game_name(int game) { return game >= 0 && game < GAMES ? k_games[game] : "?"; }
const char *bots_goal_kind_name(int kind) { return kind >= 0 && kind < GOAL_KINDS ? k_kinds[kind] : "?"; }
int bots_goal_game(void) { return g_on ? g_game : GAME_NONE; }
void bots_goal_note(int what) { if (what == 0) g_take_holds++; else if (what == 1) g_route_fails++; else if (what == 2) g_hold_spots++; }

static int readable(const void *p, size_t n)
{
	MEMORY_BASIC_INFORMATION m;
	if (!p || !VirtualQuery(p, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return 0;
	return (const char *)p + n <= (const char *)m.BaseAddress + m.RegionSize;
}
static unsigned char *object_get(long index)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data;
	if (index == -1 || !pool || !(data = *(unsigned char **)(pool + 0x44))) return NULL;
	return *(unsigned char **)(data + (index & 0xffff) * 12 + 8);
}
static float dist3(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float dist_xy(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
static unsigned hash(int i, long tick, unsigned salt)
{
	unsigned h = (unsigned)i * 0x9e3779b1u ^ (unsigned)tick * 0x85ebca77u ^ salt * 0xc2b2ae3du;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return h;
}
static int member(unsigned short mask, int k) { return k >= 0 && k < 16 && (mask & (1u << k)); }

/* ---- the game's state ---- */
/* the scenario's netgame flag n: where, its type and designator; 0 none */
static int netgame_flag(int n, float at[3], int *type, int *designator)
{
	unsigned char *scenario = *(unsigned char **)0x4e0350u, *flags, *f;
	long count;
	if (!readable(scenario, 0x120)) return 0;
	count = *(long *)(scenario + 0x118); flags = *(unsigned char **)(scenario + 0x11c);
	if (n < 0 || n >= count || count > 512 || !readable(flags + n * 0x20, 0x20)) return 0;
	f = flags + n * 0x20;
	if (at) memcpy(at, f, 3 * sizeof(float));
	if (type) *type = *(unsigned short *)(f + 0x10);
	if (designator) *designator = *(short *)(f + 0x12);
	return 1;
}
static int netgame_flag_count(void)
{
	unsigned char *scenario = *(unsigned char **)0x4e0350u;
	long count;
	if (!readable(scenario, 0x120)) return 0;
	count = *(long *)(scenario + 0x118);
	return count < 0 ? 0 : count > 512 ? 512 : (int)count;
}
static void spot_add(int type, int team, const float *at)
{
	if (g_nspots >= SPOTS) return;
	g_spot[g_nspots].type = type; g_spot[g_nspots].team = team; memcpy(g_spot[g_nspots].at, at, sizeof(g_spot[0].at));
	g_nspots++;
}
/* the nearest spot of a type to p: of team `team` (ours 1) or not (ours 0), or of any (ours -1); 0 none */
static int spot_near(int type, int team, int ours, const float *p, float out[3])
{
	int k, best = -1;
	float bd = 1e30f;
	for (k = 0; k < g_nspots; k++)
	{
		float d;
		if (g_spot[k].type != type) continue;
		if (ours == 1 && g_spot[k].team != team) continue;
		if (ours == 0 && (g_spot[k].team < 0 || g_spot[k].team == team)) continue;
		if ((d = dist3(p, g_spot[k].at)) < bd) { bd = d; best = k; }
	}
	if (best < 0) return 0;
	memcpy(out, g_spot[best].at, 3 * sizeof(float));
	return 1;
}
/* (King of the Hill) where to go into the hill: its middle (the corners' mean), else of the points half a unit apart
   inside its corners, the one nearest the middle - on the floor, and one a route reaches from where some bot stands
   first (Zanzibar's and Headlong's middles are not on the mesh; one bot's place may reach little - a street below one-way
   drops - so each bot's is tried; Headlong's second hill was cut off until bots_nav.c gave one-way walks their way back) */
#define HILL_WAYS 512
static int hill_contains(const float *p);
static void hill_way(int was)
{
	static float q[HILL_WAYS][3];
	static unsigned char r[HILL_WAYS];
	int k, n = 0, c, best = -1, from = 0, any = 0;
	float bd = 1e30f, old[3], lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, x, y;
	memcpy(old, g_hill_way, sizeof(old));
	memcpy(g_hill_way, g_hill_c, sizeof(g_hill_way));
	for (k = 0; k < g_ncorners; k++)
	{
		if (g_corner[k][0] < lo[0]) lo[0] = g_corner[k][0]; if (g_corner[k][0] > hi[0]) hi[0] = g_corner[k][0];
		if (g_corner[k][1] < lo[1]) lo[1] = g_corner[k][1]; if (g_corner[k][1] > hi[1]) hi[1] = g_corner[k][1];
	}
	if (bots_nav_area(g_hill_c) >= 0 && bots_nav_floor_level(g_hill_c)) { memcpy(q[n], g_hill_c, sizeof(q[0])); n++; }
	for (x = lo[0] + 0.25f; x < hi[0]; x += 0.5f)
		for (y = lo[1] + 0.25f; y < hi[1] && n < HILL_WAYS; y += 0.5f)
		{
			float t[3];
			t[0] = x; t[1] = y; t[2] = g_hill_c[2];
			if (!hill_contains(t) || bots_nav_area(t) < 0 || !bots_nav_floor_level(t)) continue;
			memcpy(q[n], t, sizeof(t)); n++;
		}
	memset(r, 0, sizeof(r));
	for (k = 0; k < 16 && n; k++)
		if (g_pl[k].present && g_pl[k].alive && g_pl[k].bot && bots_nav_reach_from(g_pl[k].at) > 0)
		{
			from++;
			for (c = 0; c < n; c++) if (!r[c] && bots_nav_reached(q[c])) { r[c] = 1; any = 1; }
		}
	for (c = 0; c < n; c++)
	{
		float d = dist_xy(q[c], g_hill_c);
		if (best < 0 || r[c] > r[best] || (r[c] == r[best] && d < bd)) { best = c; bd = d; }
	}
	if (best >= 0) memcpy(g_hill_way, q[best], sizeof(g_hill_way));
	g_hill_noway = from > 0 && !any;   /* (no bot has a route into it: out of it, they play as in Slayer) */
	if (best == 0 && dist_xy(q[0], g_hill_c) < 0.01f && (any || !from)) return;   /* (its middle: nothing to tell) */
	if (was == g_hill_id && dist_xy(old, g_hill_way) < 0.05f) return;   /* (told once a hill, and when it changes) */
	if (best >= 0) h2n_log("bots: goal: hill %d (middle %.2f %.2f %.2f): the way in is %.2f %.2f %.2f, %.1f wu from the middle (%d of its floor points, %s from %d bot(s))\n", g_hill_id, g_hill_c[0], g_hill_c[1], g_hill_c[2], g_hill_way[0], g_hill_way[1], g_hill_way[2], bd, n, r[best] ? "a route reaches it" : "none a route reaches", from);
	else h2n_log("bots: goal: hill %d (middle %.2f %.2f %.2f): no floor inside its corners\n", g_hill_id, g_hill_c[0], g_hill_c[1], g_hill_c[2]);
}
/* the hill's corners about its middle by angle, even-odd: p stands in it */
static int hill_contains(const float *p)
{
	float ring[16][3], key[16];
	int n = g_ncorners, a, b, inside = 0;
	if (n < 3 || fabsf(p[2] - g_hill_c[2]) > HILL_HEIGHT) return 0;
	for (a = 0; a < n; a++) { memcpy(ring[a], g_corner[a], sizeof(ring[a])); key[a] = atan2f(ring[a][1] - g_hill_c[1], ring[a][0] - g_hill_c[0]); }
	for (a = 1; a < n; a++)
		for (b = a; b > 0 && key[b] < key[b - 1]; b--)
		{
			float t = key[b], q[3];
			key[b] = key[b - 1]; key[b - 1] = t;
			memcpy(q, ring[b], sizeof(q)); memcpy(ring[b], ring[b - 1], sizeof(q)); memcpy(ring[b - 1], q, sizeof(q));
		}
	for (a = 0, b = n - 1; a < n; b = a++)
		if ((ring[a][1] > p[1]) != (ring[b][1] > p[1]) && p[0] < (ring[b][0] - ring[a][0]) * (p[1] - ring[a][1]) / (ring[b][1] - ring[a][1]) + ring[a][0]) inside = !inside;
	return inside;
}
static void read_players(void)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	DWORD *bitmap;
	long high, size, k;
	memset(g_pl, 0, sizeof(g_pl));
	if (!pool || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48))) return;
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	for (k = 0; k < high && k < 16; k++)
	{
		unsigned char *player = data + size * k, *unit;
		goal_player *s = &g_pl[k];
		if (!(bitmap[k >> 5] & (1u << (k & 31)))) continue;
		s->present = 1; s->team = (signed char)player[0xc0]; s->bot = h2n_bots_is_bot_player(player);
		s->unit = *(long *)(player + 0x2c);
		if (s->unit != -1 && (unit = object_get(s->unit)) && !(*(unsigned short *)(unit + 0x10a) & 4))
		{
			s->alive = 1;
			memcpy(s->at, unit + (*(long *)(unit + 0x14) != -1 ? 0x30 : 0x64), sizeof(s->at));
		}
	}
}
static void read_state(void)
{
	unsigned char *e = *(unsigned char **)0x4e9ae8u, *view = *(unsigned char **)0x4e6948u;
	int engine, k, n, type, d;
	short dteam[9];
	float at[3];
	g_game = GAME_NONE; g_nitems = 0; g_nspots = 0; g_nsites = 0; g_ncorners = 0; g_hill_id = -1; g_hill_in = 0; g_juggernauts = 0; g_jugg_teams = 0;
	g_planted = g_armed = g_arming = 0; g_defending = -1;
	if (view && readable(view + 8 + 0x134, 0x50)) g_teams = *(unsigned *)(view + 8 + 0x134 + 0x48) & 1;
	read_players();
	if (!readable(e, 0xc1c + 0x10 * ITEMS)) return;
	engine = *(int *)(e + 0xc14);
	g_game = engine == 1 ? GAME_CTF : engine == 3 ? GAME_ODDBALL : engine == 4 ? GAME_KOTH : engine == 7 ? GAME_JUGGERNAUT : engine == 8 ? GAME_TERRITORIES : engine == 9 ? GAME_ASSAULT : GAME_NONE;
	if (g_game == GAME_NONE) return;
	{	/* each team designator's game team (-1 not in use) */
		unsigned short mask = *(unsigned short *)(e + 8);
		for (d = 0; d < 9; d++) { short t = *(short *)(e + 0x10 + 2 * d); dteam[d] = (mask & (1u << d)) && t >= 0 && t < 8 ? t : -1; }
	}
	if (g_game == GAME_CTF || g_game == GAME_ODDBALL || g_game == GAME_ASSAULT)
	{	/* the items: where each lies, or its carrier */
		long count = *(long *)(e + 0xc18);
		for (k = 0; k < count && k < ITEMS; k++)
		{
			unsigned char *r = e + 0xc1c + k * 0x10, *obj, *carrier;
			goal_item *it = &g_item[g_nitems];
			long object = *(long *)r, player = *(long *)(r + 0xc);
			if (object == -1 || !(obj = object_get(object))) continue;
			it->object = object; it->team = *(short *)(r + 4); it->unit = *(long *)(r + 8);
			it->carrier = player != -1 && (player & 0xffff) < 16 ? (int)(player & 0xffff) : -1;
			if (it->unit != -1 && (carrier = object_get(it->unit))) memcpy(it->at, carrier + 0x64, sizeof(it->at));
			else { it->unit = -1; it->carrier = -1; memcpy(it->at, obj + 0x64, sizeof(it->at)); }
			g_nitems++;
		}
	}
	n = netgame_flag_count();
	switch (g_game)
	{
	case GAME_CTF:
		for (k = 0; k < n; k++)
			if (netgame_flag(k, at, &type, &d) && (type == FLAG_CTF_SPAWN || type == FLAG_CTF_RETURN)) spot_add(type, d >= 0 && d < 9 ? dteam[d] : -1, at);
		break;
	case GAME_ASSAULT:
	{
		unsigned char *a = *(unsigned char **)0x51ec80u, *gg = *(unsigned char **)0x4e6948u;
		unsigned short active = *(unsigned short *)(e + 0xc);
		if (readable(a, 0x1f8))
		{
			int team;
			if (gg && readable(gg + 0x240, 4) && *(long *)(gg + 0x240) == 1) { long t = *(long *)(a + 0x1f4); g_defending = t >= 0 && t < 8 ? (int)t : -1; }
			for (team = 0; team < 9; team++)
			{
				unsigned char st = a[0x170 + team];
				if (st & 2) g_planted |= 1u << team;
				if (st & 8) g_armed |= 1u << team;
				if (*(short *)(a + 0x1a0 + 2 * team) >= 0) g_arming |= 1u << team;
			}
			for (d = 0; d < 9; d++)
			{	/* (the plates the engine keeps, of the teams in play) */
				int o;
				for (o = 0; o < 2; o++)
				{
					unsigned short index = *(unsigned short *)(a + (o ? 0x26 : 0x14) + 2 * d);
					if (index != 0xffff && netgame_flag(index, at, &type, NULL) && type == FLAG_BOMB_PLATE && dteam[d] >= 0 && (active & (1u << dteam[d])))
						spot_add(FLAG_BOMB_PLATE, dteam[d], at);
				}
			}
		}
		for (k = 0; k < n; k++)
			if (netgame_flag(k, at, &type, &d) && type == FLAG_BOMB_SPAWN) spot_add(type, d >= 0 && d < 9 ? dteam[d] : -1, at);
		break;
	}
	case GAME_ODDBALL:
	{
		unsigned char *b = *(unsigned char **)0x51ecc4u;
		if (readable(b, 0x18))
			for (k = 0; k < 3; k++)
			{
				long index = *(long *)(b + 0xc + 4 * k);
				if (netgame_flag(index, at, &type, NULL) && type == FLAG_BALL_SPAWN) spot_add(FLAG_BALL_SPAWN, -1, at);
			}
		if (!g_nspots)
			for (k = 0; k < n; k++) if (netgame_flag(k, at, &type, NULL) && type == FLAG_BALL_SPAWN) spot_add(FLAG_BALL_SPAWN, -1, at);
		break;
	}
	case GAME_KOTH:
	{
		unsigned char *h = *(unsigned char **)0x51ecc8u;
		if (readable(h, 0x1ac))
		{
			int id = *(int *)(h + 0x1a0), count = *(int *)(h + 0x60);
			g_hill_in = *(unsigned short *)(h + 0x1a8);
			if (id >= 0 && id < 8 && count >= 4 && count <= 16 && !(count & 1))
			{
				float c[3] = { 0, 0, 0 }, r = 0;
				for (k = 0; k < count; k++)
				{
					if (!netgame_flag(*(int *)(h + 4 * k), g_corner[k], &type, NULL) || type != FLAG_HILL + id) break;
					c[0] += g_corner[k][0] / count; c[1] += g_corner[k][1] / count; c[2] += g_corner[k][2] / count;
				}
				if (k == count)
				{
					g_ncorners = count; g_hill_id = id; memcpy(g_hill_c, c, sizeof(c));
					for (k = 0; k < count; k++) r += dist_xy(g_corner[k], c) / count;
					g_hill_r = r;
				}
			}
		}
		break;
	}
	case GAME_TERRITORIES:
	{
		unsigned char *t = *(unsigned char **)0x51eccc;
		if (readable(t, 0x118))
		{
			int count = *(short *)(t + 0x114), p;
			if (count < 0) count = 0;
			if (count > 8) count = 8;
			for (k = 0; k < count; k++)
			{
				goal_site *s = &g_site[g_nsites];
				long owner = *(long *)(t + 0x70 + 4 * k);
				if (!netgame_flag(*(unsigned short *)(t + 0x60 + 2 * k), s->at, &type, NULL) || type != FLAG_TERRITORY) continue;
				s->owner = owner != -1 && (owner & 0xffff) < 16 && g_pl[owner & 0xffff].present ? (int)(owner & 0xffff) : -1;
				s->owner_team = s->owner >= 0 ? g_pl[s->owner].team : -1;
				s->occupants = 0;
				for (p = 0; p < 16; p++) if (g_pl[p].present && g_pl[p].alive && t[0x95 + 8 * p] == k) s->occupants |= 1u << p;
				g_nsites++;
			}
		}
		break;
	}
	case GAME_JUGGERNAUT:
	{
		unsigned char *j = *(unsigned char **)0x510c9cu;
		if (readable(j, 4)) { g_juggernauts = *(unsigned short *)j; g_jugg_teams = *(unsigned short *)(j + 2); }
		break;
	}
	}
}
static void describe(long tick)
{
	char text[900];
	size_t at = 0;
	int k;
	text[0] = 0;
	for (k = 0; k < g_nspots && at < sizeof(text) - 80; k++)
		at += snprintf(text + at, sizeof(text) - at, "%s%s%s%d at %.2f %.2f %.2f", k ? "; " : "",
			g_spot[k].type == FLAG_CTF_SPAWN ? "flag spawn" : g_spot[k].type == FLAG_CTF_RETURN ? "flag return" : g_spot[k].type == FLAG_BOMB_SPAWN ? "bomb spawn"
			: g_spot[k].type == FLAG_BOMB_PLATE ? "bomb plate" : g_spot[k].type == FLAG_BALL_SPAWN ? "ball spawn" : "spot", " of team ", g_spot[k].team, g_spot[k].at[0], g_spot[k].at[1], g_spot[k].at[2]);
	for (k = 0; k < g_nsites && at < sizeof(text) - 80; k++)
		at += snprintf(text + at, sizeof(text) - at, "%sterritory %d at %.2f %.2f %.2f", at ? "; " : "", k, g_site[k].at[0], g_site[k].at[1], g_site[k].at[2]);
	if (g_hill_id >= 0) at += snprintf(text + at, sizeof(text) - at, "%shill %d at %.2f %.2f %.2f, %d corners, %.2f wu across (half)", at ? "; " : "", g_hill_id, g_hill_c[0], g_hill_c[1], g_hill_c[2], g_ncorners, g_hill_r);
	h2n_log("bots: goal: tick %ld: %s on %s (%s): %d item%s registered; %s\n", tick, k_games[g_game], bots_nav_map_name(), g_teams ? "teams" : "free for all",
		g_nitems, g_nitems == 1 ? "" : "s", at ? text : "no spots");
	for (k = 0; k < g_nitems; k++)
		h2n_log("bots: goal:   item %d: object %08lx, team %d, at %.2f %.2f %.2f%s\n", k, g_item[k].object, g_item[k].team, g_item[k].at[0], g_item[k].at[1], g_item[k].at[2], g_item[k].carrier >= 0 ? ", carried" : "");
}

void bots_goal_tick(long tick)
{	/* (read and logged with the plans off too: an A/B's baseline) */
	int k;
	if (tick < g_last_tick)
	{	/* a new game */
		memset(g_memo, 0, sizeof(g_memo)); g_described = 0; g_minute = -1; g_last_hill = -1;
		for (k = 0; k < ITEMS; k++) { g_last_carrier[k] = -1; g_last_object[k] = -1; }
	}
	g_last_tick = tick;
	read_state();
	if (g_game == GAME_NONE) return;
	if (!g_described && tick > 30) { g_described = 1; describe(tick); }
	for (k = 0; k < g_nitems && k < ITEMS; k++)
	{	/* (the log) an item taken up or let go */
		const goal_item *it = &g_item[k];
		if (g_last_object[k] != it->object) { g_last_object[k] = it->object; g_last_carrier[k] = it->carrier; continue; }
		if (it->carrier != g_last_carrier[k])
		{
			int was = g_last_carrier[k];
			if (it->carrier >= 0 && g_pl[it->carrier].bot) g_taken++;
			if (was >= 0 && g_pl[was].bot) g_lost++;
			if (it->carrier >= 0)
				h2n_log("bots: goal: tick %ld: item %d (team %d) taken up by player %d (%s, team %d) at %.2f %.2f %.2f\n", tick, k, it->team, it->carrier,
					g_pl[it->carrier].bot ? "a bot" : "a person", g_pl[it->carrier].team, it->at[0], it->at[1], it->at[2]);
			else h2n_log("bots: goal: tick %ld: item %d (team %d) let go by player %d at %.2f %.2f %.2f\n", tick, k, it->team, was, it->at[0], it->at[1], it->at[2]);
			g_last_carrier[k] = it->carrier;
		}
	}
	if (g_game == GAME_KOTH)
	{
		int p, bots_in = 0;
		if (g_hill_id != g_last_hill)
		{
			if (g_last_hill >= 0) g_hill_moves++;
			if (g_hill_id >= 0) h2n_log("bots: goal: tick %ld: the hill is hill %d now, at %.2f %.2f %.2f (%.2f wu to its corners)\n", tick, g_hill_id, g_hill_c[0], g_hill_c[1], g_hill_c[2], g_hill_r);
			g_last_hill = g_hill_id;
		}
		for (p = 0; p < 16; p++) if (member(g_hill_in, p) && g_pl[p].bot) bots_in++;
		g_hill_bot_ticks += bots_in; if (bots_in) g_hill_held_ticks++;
	}
	if (g_minute < 0) g_minute = tick;
	if (tick - g_minute >= 1800)
	{
		char text[400];
		size_t at = 0;
		text[0] = 0;
		if (g_game == GAME_KOTH) at += snprintf(text + at, sizeof(text) - at, "; the hill had a bot in it %.0f%% of the time (%.1f bots on average), moved %ld times", g_hill_held_ticks * 100.0f / 1800, g_hill_bot_ticks / 1800.0f, g_hill_moves);
		if (g_game == GAME_TERRITORIES)
		{
			int team_held[9] = { 0 }, none = 0;
			for (k = 0; k < g_nsites; k++) { if (g_site[k].owner_team >= 0 && g_site[k].owner_team < 9) team_held[g_site[k].owner_team]++; else none++; }
			at += snprintf(text + at, sizeof(text) - at, "; territories held: team 0 %d, team 1 %d, none %d%s", team_held[0], team_held[1], none, g_teams ? "" : " (free for all: by the owner's team)");
		}
		if (g_game == GAME_ASSAULT) at += snprintf(text + at, sizeof(text) - at, "; bombs planted %04x armed %04x arming %04x, defending %d", g_planted, g_armed, g_arming, g_defending);
		h2n_log("bots: goal: tick %ld: the last minute (%s): bot-seconds going %.0f, holding %.0f, carrying %.0f, hunting %.0f, none %.0f; %ld items taken up by bots, %ld let go; %ld ticks X held on an item, %ld ways there failed, %ld hold spots%s\n",
			tick, k_games[g_game], g_kind_ticks[GOAL_GO] / 30.0f, g_kind_ticks[GOAL_HOLD] / 30.0f, g_kind_ticks[GOAL_CARRY] / 30.0f, g_kind_ticks[GOAL_HUNT] / 30.0f, g_kind_ticks[GOAL_NONE] / 30.0f,
			g_taken, g_lost, g_take_holds, g_route_fails, g_hold_spots, text);
		memset(g_kind_ticks, 0, sizeof(g_kind_ticks));
		g_carry_ticks = g_taken = g_lost = g_take_holds = g_route_fails = g_hold_spots = g_hill_bot_ticks = g_hill_held_ticks = g_hill_moves = 0;
		g_minute = tick;
	}
}

/* ---- the plans ---- */
static int friend_of(int i, int k) { return k == i || (g_teams && k >= 0 && k < 16 && g_pl[k].present && g_pl[k].team == g_pl[i].team); }
/* a bot's part (CTF, Assault) by its rank among its team's players (by index, the same in every bot's mind): one alone
   attacks; of two, the higher defends; from three, a third (the highest ranks) defend. `but` left out (-1 none) */
static int defends(int i, int but)
{
	int k, rank = 0, size = 0, defenders;
	for (k = 0; k < 16; k++)
	{
		if (!g_pl[k].present || k == but || !friend_of(i, k)) continue;
		if (k < i) rank++;
		size++;
	}
	defenders = size <= 1 ? 0 : size == 2 ? 1 : size / 3;
	return rank >= size - defenders;
}
static void go(bot_goal *g, const float *at, long take, const char *why) { g->kind = GOAL_GO; memcpy(g->at, at, sizeof(g->at)); g->take = take; g->press = 1; g->why = why; }
static void hold(bot_goal *g, const float *at, float r, int zone, const char *why) { g->kind = GOAL_HOLD; memcpy(g->at, at, sizeof(g->at)); g->radius = r; g->zone = zone; g->why = why; }
static void hunt(bot_goal *g, const float *at, int player, const char *why) { g->kind = GOAL_HUNT; memcpy(g->at, at, sizeof(g->at)); g->prefer = player; g->press = 1; g->why = why; }
static void carry(bot_goal *g, const float *at, const char *why) { g->kind = GOAL_CARRY; memcpy(g->at, at, sizeof(g->at)); g->carrying = 1; g->press = 1; g->why = why; }
/* the nearest enemy bot i sees now of a mask of players (0: any), -1 none */
static int seen_enemy(int i, long tick, unsigned short mask, const float *p)
{
	sense_target t;
	int k, best = -1;
	float bd = 1e30f;
	for (k = 0; k < 16; k++)
	{
		float d;
		if (k == i || (mask && !member(mask, k)) || !bots_sense_get(i, k, tick, &t) || !t.seen) continue;
		if ((d = dist3(p, t.at)) < bd) { bd = d; best = k; }
	}
	return best;
}
/* where an escort stands: between the carrier and the nearest enemy it knows of within SCREEN_REACH of it, fanned out by
   rank so two escorts do not stand in one spot; with no threat, by the carrier (h2r zones::screen) */
static void screen(int i, long tick, const goal_item *it, float out[3])
{
	sense_target t;
	int k, rank = 0, threat = -1;
	float bd = SCREEN_REACH, dx = 0, dy = 0, l, turn, c, s, reach;
	static const float k_turns[5] = { 0, 0.6f, -0.6f, 1.2f, -1.2f };
	memcpy(out, it->at, 3 * sizeof(float));
	for (k = 0; k < 16; k++)
	{
		float d;
		if (!bots_sense_get(i, k, tick, &t) || tick - t.last > 90) continue;
		if ((d = dist3(t.at, it->at)) < bd) { bd = d; threat = k; dx = t.at[0] - it->at[0]; dy = t.at[1] - it->at[1]; }
	}
	if (threat < 0) return;
	l = sqrtf(dx * dx + dy * dy);
	if (l < 1.0f) return;
	for (k = 0; k < i; k++) if (g_pl[k].present && friend_of(i, k) && k != it->carrier) rank++;
	turn = k_turns[rank % 5]; c = cosf(turn); s = sinf(turn);
	dx /= l; dy /= l; reach = SCREEN < l * 0.5f ? SCREEN : l * 0.5f;
	out[0] = it->at[0] + (dx * c - dy * s) * reach; out[1] = it->at[1] + (dx * s + dy * c) * reach;
}
/* (carrying the ball) a spot away from the enemies it knows of: of the map's goals and a dozen points, 5 to 30 wu off, the one
   furthest from the nearest threat (less a third of the way there); no threat known, where it is */
static int keep_spot(int i, long tick, const float *p, float out[3])
{
	float threat[17][3], best = -1e30f;
	int nt = 0, k, c, goals = bots_nav_goal_count(), who;
	sense_target t;
	for (k = 0; k < 16; k++) if (bots_sense_get(i, k, tick, &t) && tick - t.last < 150) memcpy(threat[nt++], t.at, sizeof(threat[0]));
	if (!nt && bots_sense_lead(i, tick, 300, threat[0], &who) != LEAD_NONE) nt = 1;
	if (!nt) return 0;
	for (c = 0; c < goals + 12; c++)
	{
		float q[3], d, closest = 1e30f, score;
		int j;
		if (c < goals) memcpy(q, bots_nav_goal(c, NULL, NULL), sizeof(q));
		else if (bots_nav_random_point(hash(i, tick, 300 + c), q) < 0) continue;
		d = dist3(p, q);
		if (d < 5 || d > 30) continue;
		for (j = 0; j < nt; j++) { float e = dist3(q, threat[j]); if (e < closest) closest = e; }
		score = closest - d * 0.33f;
		if (score > best) { best = score; memcpy(out, q, 3 * sizeof(float)); }
	}
	return best > -1e29f;
}

static int plan_ctf(int i, long tick, const float *p, bot_goal *g)
{
	int team = g_pl[i].team, k, role = defends(i, -1), own = -1, target = -1, escort = -1;
	float home[3], goal[3], bt = 1e30f;
	int has_home = spot_near(FLAG_CTF_SPAWN, team, 1, p, home), has_goal = spot_near(FLAG_CTF_RETURN, team, 1, p, goal);
	if (!has_goal && has_home) { memcpy(goal, home, sizeof(goal)); has_goal = 1; }
	for (k = 0; k < g_nitems; k++)
		if (g_item[k].carrier == i) { carry(g, has_goal ? goal : p, "takes the enemy flag home"); return 1; }
	for (k = 0; k < g_nitems; k++)
	{
		const goal_item *it = &g_item[k];
		if (it->team == team) { if (own < 0) own = k; continue; }
		if (it->carrier >= 0 && friend_of(i, it->carrier)) { if (escort < 0) escort = k; continue; }
		if (dist3(p, it->at) < bt) { bt = dist3(p, it->at); target = k; }
	}
	if (own >= 0)
	{
		const goal_item *f = &g_item[own];
		if (f->carrier >= 0 && !friend_of(i, f->carrier))
		{	/* (an enemy has our flag: its carrier hunted - defenders always, attackers when it is the nearer) */
			if (role || target < 0 || dist3(f->at, p) < bt) { hunt(g, f->at, f->carrier, "hunts our flag's carrier"); return 1; }
		}
		else if (f->carrier < 0 && has_home && dist3(home, f->at) > HOME && (role || dist3(f->at, p) < RETURN_RANGE))
		{ go(g, f->at, 0, "returns our flag (walks onto it)"); return 1; }
	}
	if (escort >= 0)
	{	/* (a teammate has theirs: the others, ranked without it, escort it - a defender among them guards home) */
		if (defends(i, g_item[escort].carrier) && has_home) { hold(g, home, GUARD, 1, "guards our base while a teammate brings their flag"); return 1; }
		{ float at[3]; screen(i, tick, &g_item[escort], at); hold(g, at, 4.0f, 1, "escorts our flag's taker"); g->press = 1; return 1; }
	}
	if (!role)
	{
		if (target >= 0)
		{
			const goal_item *t = &g_item[target];
			if (t->carrier >= 0) { hunt(g, t->at, t->carrier, "hunts the carrier of the flag it wants"); return 1; }
			go(g, t->at, t->object, "goes for the enemy flag"); return 1;
		}
		if (has_home) return 0;                             /* (nothing known to take: Slayer until it turns up) */
	}
	if (has_home) { hold(g, home, GUARD, 1, "guards our flag"); return 1; }
	if (target >= 0) { go(g, g_item[target].at, g_item[target].object, "goes for the enemy flag"); return 1; }
	return 0;
}
static int plan_ball(int i, long tick, const float *p, bot_goal *g)
{
	int k, loose = -1, enemy = -1, mate = -1;
	float bl = 1e30f, be = 1e30f, at[3];
	goal_memo *m = &g_memo[i];
	for (k = 0; k < g_nitems; k++)
		if (g_item[k].carrier == i)
		{	/* (carrying: away from the threat it knows of - a new spot each 3 s, or once there; none known, about where it is) */
			if (!m->carried) { m->carried = 1; m->has_keep = 0; }
			if (!m->has_keep || tick >= m->keep_until || dist_xy(p, m->keep) < 1.5f)
			{
				m->has_keep = keep_spot(i, tick, p, m->keep) ? 1 : 2;
				if (m->has_keep == 2) memcpy(m->keep, p, sizeof(m->keep));
				m->keep_until = tick + 90;
			}
			if (m->has_keep == 2) { hold(g, m->keep, 3.0f, 0, "keeps the ball (no threat known)"); g->carrying = 1; }
			else carry(g, m->keep, "keeps the ball away from the enemy");
			g->prefer = seen_enemy(i, tick, 0, p);
			return 1;
		}
	m->carried = 0;
	for (k = 0; k < g_nitems; k++)
	{
		const goal_item *it = &g_item[k];
		float d = dist3(p, it->at);
		if (it->carrier < 0) { if (d < bl) { bl = d; loose = k; } }
		else if (!friend_of(i, it->carrier)) { if (d < be) { be = d; enemy = k; } }
		else if (mate < 0) mate = k;
	}
	if (loose >= 0)
	{	/* (the nearest two of its team take it, the rest cover it) */
		const goal_item *b = &g_item[loose];
		int ahead = 0;
		for (k = 0; k < 16; k++)
			if (k != i && g_teams && g_pl[k].present && g_pl[k].alive && friend_of(i, k))
			{ float d = dist3(g_pl[k].at, b->at); if (d < bl || (d == bl && k < i)) ahead++; }
		if (ahead < RUSHERS) go(g, b->at, b->object, "goes for the ball");
		else hold(g, b->at, BALL_COVER, 1, "covers the ball");
		return 1;
	}
	if (enemy >= 0) { hunt(g, g_item[enemy].at, g_item[enemy].carrier, "hunts the ball's carrier"); return 1; }
	if (mate >= 0) { screen(i, tick, &g_item[mate], at); hold(g, at, SCREEN, 1, "screens our ball carrier"); g->press = 1; return 1; }
	if (spot_near(FLAG_BALL_SPAWN, -1, -1, p, at)) { hold(g, at, BALL_COVER, 0, "waits by a ball spawn"); return 1; }
	return 0;
}
static int plan_hill(int i, long tick, const float *p, bot_goal *g)
{
	float caution = (hash(i, 0, 61) % 1000) / 1000.0f;
	unsigned short foes = 0;
	int k;
	if (g_hill_id < 0 || g_ncorners < 4) return 0;
	if (g_way_hill != g_hill_id || ((tick % 300) == 0 && g_way_tick != tick)) { hill_way(g_way_hill); g_way_hill = g_hill_id; g_way_tick = tick; }   /* (again now and then: the bots move) */
	for (k = 0; k < 16; k++) if (member(g_hill_in, k) && !friend_of(i, k)) foes |= 1u << k;
	g->prefer = foes ? seen_enemy(i, tick, foes, p) : -1;
	if (member(g_hill_in, i) || hill_contains(p)) g_memo[i].in_tick = tick;
	if (tick - g_memo[i].in_tick < 30 && g_memo[i].in_tick)
	{	/* (in it - as the game counts it, or inside its corners, or a second ago: held, fighting from it, about its middle) */
		float keep = g_hill_r * (HILL_KEEP + HILL_KEEP_CAUTION * caution);
		hold(g, g_hill_c, keep > 0.8f ? keep : 0.8f, 1, "holds the hill");
		g->zone_r = g_hill_r * 0.85f > g->radius ? g_hill_r * 0.85f : g->radius;   /* (the fight keeps in the whole hill) */
		return 1;
	}
	if (g_hill_noway) return 0;
	go(g, g_hill_way, 0, "goes into the hill");
	return 1;
}
static int plan_territories(int i, long tick, const float *p, bot_goal *g)
{
	/* every bot ranks the pairs of teammate and site the same way - a friendly site with an enemy in it (or one being taken, it
	   in it), then one not ours, then ours; nearer first - and gives each site one taker (two with an enemy in it) */
	int pri[16][8], load[8] = { 0 }, placed = 0, mine = -1, k, s, n = 0, who[16];
	float d[16][8];
	if (!g_nsites) return 0;
	for (k = 0; k < 16; k++) if (g_pl[k].present && g_pl[k].alive && friend_of(i, k)) who[n++] = k;
	for (k = 0; k < n; k++)
		for (s = 0; s < g_nsites; s++)
		{
			const goal_site *t = &g_site[s];
			int allied = t->owner == who[k] || (g_teams && t->owner_team == g_pl[i].team), hostile = 0, q;
			for (q = 0; q < 16; q++) if (member(t->occupants, q) && !friend_of(i, q)) hostile = 1;
			pri[k][s] = (allied && hostile) || (!allied && member(t->occupants, who[k])) ? 0 : !allied ? 1 : 2;
			d[k][s] = dist3(g_pl[who[k]].at, t->at);
		}
	for (;;)
	{	/* (the best pair left: its bot placed there) */
		int bk = -1, bs = -1;
		for (k = 0; k < n; k++)
		{
			if (placed & (1 << k)) continue;
			for (s = 0; s < g_nsites; s++)
			{
				int room = 1, q;
				for (q = 0; q < 16; q++) if (member(g_site[s].occupants, q) && !friend_of(i, q)) room = 2;
				if (load[s] >= room) continue;
				if (bk < 0 || pri[k][s] < pri[bk][bs] || (pri[k][s] == pri[bk][bs] && (d[k][s] < d[bk][bs] || (d[k][s] == d[bk][bs] && who[k] < who[bk])))) { bk = k; bs = s; }
			}
		}
		if (bk < 0) break;
		load[bs]++; placed |= 1 << bk;
		if (who[bk] == i) { mine = bs; break; }
	}
	if (mine < 0)
	{	/* (left over: where it would go alone) */
		int me = -1;
		for (k = 0; k < n; k++) if (who[k] == i) me = k;
		if (me < 0) return 0;
		for (s = 0; s < g_nsites; s++) if (mine < 0 || pri[me][s] < pri[me][mine] || (pri[me][s] == pri[me][mine] && d[me][s] < d[me][mine])) mine = s;
	}
	{
		unsigned short foes = 0;
		int q;
		for (q = 0; q < 16; q++) if (member(g_site[mine].occupants, q) && !friend_of(i, q)) foes |= 1u << q;
		g->prefer = foes ? seen_enemy(i, tick, foes, p) : -1;
	}
	if (member(g_site[mine].occupants, i)) hold(g, g_site[mine].at, TERRITORY_KEEP, 1, "holds a territory");
	else go(g, g_site[mine].at, 0, "goes to take a territory");
	return 1;
}
/* a spot clear of the blast of the bomb planted at b: out along the line from it to the bot (h2r clear_of) */
static void clear_of(const float *b, const float *p, float out[3])
{
	float dx = p[0] - b[0], dy = p[1] - b[1], l = sqrtf(dx * dx + dy * dy);
	if (l < 0.5f) { dx = -1; dy = 0; l = 1; }
	out[0] = b[0] + dx / l * (BLAST_CLEAR + CLEAR_HOLD); out[1] = b[1] + dy / l * (BLAST_CLEAR + CLEAR_HOLD); out[2] = p[2];
}
static int plan_bomb_goal(int i, long tick, const float *p, bot_goal *g)
{
	int team = g_pl[i].team, k, incoming = -1, escort = -1, bomb = -1, role = defends(i, -1), has_theirs = 0, has_home;
	float theirs[3], home[3], bi = 1e30f, be = 1e30f, bb = 1e30f;
	{	/* (the enemy plate: of the team that defends, if one does) */
		float bd = 1e30f;
		for (k = 0; k < g_nspots; k++)
		{
			const goal_spot *s = &g_spot[k];
			if (s->type != FLAG_BOMB_PLATE || s->team < 0 || s->team == team || (g_defending >= 0 && s->team != g_defending)) continue;
			if (dist3(p, s->at) < bd) { bd = dist3(p, s->at); memcpy(theirs, s->at, sizeof(theirs)); has_theirs = 1; }
		}
	}
	has_home = spot_near(FLAG_BOMB_PLATE, team, 1, p, home);
	for (k = 0; k < g_nitems; k++)
		if (g_item[k].carrier == i)
		{	/* (onto the plate - the arming zone is 0.5 wu about its marker, ctf_compute_goal_bounds retail 0x243c00 - and it stands
			   there while the bomb arms) */
			int t = g_item[k].team;
			if (has_theirs && dist_xy(p, theirs) < 1.5f && t >= 0 && t < 9 && member(g_arming, t) && !member(g_armed, t)) { carry(g, p, "stands on the enemy plate while the bomb arms"); g->stand = 1; return 1; }
			carry(g, has_theirs ? theirs : p, "takes the bomb to the enemy plate");
			return 1;
		}
	for (k = 0; k < g_nitems; k++)
	{
		const goal_item *it = &g_item[k];
		float d = dist3(p, it->at);
		if (it->carrier >= 0 && !friend_of(i, it->carrier)) { if (d < bi) { bi = d; incoming = k; } }
		else if (it->carrier >= 0) { if (d < be) { be = d; escort = k; } }
		else if ((it->team == team || it->team == 8) && !member(g_planted, it->team)) { if (d < bb) { bb = d; bomb = k; } }
	}
	if (g_defending == team)
	{
		if (incoming >= 0) { hunt(g, g_item[incoming].at, g_item[incoming].carrier, "hunts the bomb's carrier"); return 1; }
		if (has_home) { hold(g, home, GUARD, 1, "guards our plate"); return 1; }
		return 0;
	}
	if (incoming >= 0 && (role || (escort < 0 && bomb < 0) || (has_home && dist3(home, g_item[incoming].at) <= 10.0f)))
	{ hunt(g, g_item[incoming].at, g_item[incoming].carrier, "hunts the bomb's carrier"); return 1; }
	if (escort >= 0)
	{
		if (has_theirs && dist3(theirs, g_item[escort].at) < GUARD) { hold(g, theirs, GUARD, 1, "covers the enemy plate for our bomb"); return 1; }
		{ float at[3]; screen(i, tick, &g_item[escort], at); hold(g, at, 4.0f, 1, "escorts our bomb's carrier"); g->press = 1; return 1; }
	}
	if (bomb >= 0 && (!role || !has_home || g_defending >= 0)) { go(g, g_item[bomb].at, g_item[bomb].object, "goes for the bomb"); return 1; }
	if (has_home) { hold(g, home, GUARD, 1, "guards our plate"); return 1; }
	if (bomb >= 0) { go(g, g_item[bomb].at, g_item[bomb].object, "goes for the bomb"); return 1; }
	return 0;
}
static int plan_bomb(int i, long tick, const float *p, bot_goal *g)
{
	int k, r = plan_bomb_goal(i, tick, p, g);
	float closest[3], bd = 1e30f;
	if (g->carrying) return r;
	for (k = 0; k < g_nitems; k++)
		if (g_item[k].carrier < 0 && member(g_planted, g_item[k].team) && dist_xy(p, g_item[k].at) < bd) { bd = dist_xy(p, g_item[k].at); memcpy(closest, g_item[k].at, sizeof(closest)); }
	if (bd < 1e29f && (r ? dist_xy(g->at, closest) < BLAST_CLEAR : bd < BLAST_CLEAR))
	{	/* (a planted bomb: its blast kept clear of) */
		float at[3];
		clear_of(closest, p, at);
		memset(g, 0, sizeof(*g)); g->prefer = -1;
		hold(g, at, CLEAR_HOLD, 1, "keeps clear of a planted bomb");
		return 1;
	}
	return r;
}
static int plan_juggernaut(int i, long tick, const float *p, bot_goal *g)
{
	int k, best = -1;
	float bd = 1e30f;
	if (!g_juggernauts) return 0;
	if (member(g_juggernauts, i)) { g->prefer = seen_enemy(i, tick, 0, p); g->why = "is the juggernaut"; return 0; }
	for (k = 0; k < 16; k++) if (member(g_juggernauts, k) && g_pl[k].alive && dist3(p, g_pl[k].at) < bd) { bd = dist3(p, g_pl[k].at); best = k; }
	if (best < 0) return 0;
	hunt(g, g_pl[best].at, best, "hunts the juggernaut");
	return 1;
}

int bots_goal_bot(int i, long tick, long unit_index, const char *name, bot_goal *g)
{
	unsigned char *unit = object_get(unit_index);
	const float *p;
	int r = 0;
	goal_memo *m;
	memset(g, 0, sizeof(*g)); g->prefer = -1;
	if (!g_on || g_game == GAME_NONE || i < 0 || i >= 16 || !unit) return 0;
	p = (const float *)(unit + 0x64);
	switch (g_game)
	{
	case GAME_CTF: r = plan_ctf(i, tick, p, g); break;
	case GAME_ODDBALL: r = plan_ball(i, tick, p, g); break;
	case GAME_KOTH: r = plan_hill(i, tick, p, g); break;
	case GAME_TERRITORIES: r = plan_territories(i, tick, p, g); break;
	case GAME_ASSAULT: r = plan_bomb(i, tick, p, g); break;
	case GAME_JUGGERNAUT: r = plan_juggernaut(i, tick, p, g); break;
	}
	if (!r) { g->kind = GOAL_NONE; if (!g->why) g->why = "plays as in Slayer"; }
	g_kind_ticks[g->kind]++;
	m = &g_memo[i];
	if (m->kind != g->kind || m->why != g->why)
	{
		if (g_log) h2n_log("bots: goal: %s %s (%s %.2f %.2f %.2f%s)%s\n", name, g->why, k_kinds[g->kind], g->at[0], g->at[1], g->at[2],
			g->kind == GOAL_HOLD ? (g->radius > 0 ? ", within a few wu" : ", standing") : "", g->prefer >= 0 ? " - fights its mark first" : "");
		m->kind = g->kind; m->why = g->why; m->since = tick;
	}
	return g->kind != GOAL_NONE || g->prefer >= 0;
}
int bots_goal_foes(int i, int k)
{
	int a, b;
	if (!g_on || g_game != GAME_JUGGERNAUT || !g_jugg_teams || i < 0 || i >= 16 || k < 0 || k >= 16 || !g_pl[i].present || !g_pl[k].present) return -1;
	a = g_pl[i].team; b = g_pl[k].team;
	if (a == b) return 0;
	if (a < 0 || a >= 16 || b < 0 || b >= 16) return -1;
	return ((g_jugg_teams >> a) & 1) || ((g_jugg_teams >> b) & 1);
}
int bots_goal_is_item(long object)
{
	int k;
	if (!g_on || g_game == GAME_NONE || object == -1) return 0;
	for (k = 0; k < g_nitems; k++) if (g_item[k].object == object) return 1;
	return 0;
}
void bots_goal_install(void)
{
	g_on = h2n_env_int("H2N_BOTS_OBJECTIVES", 1);
	g_log = h2n_env_int("H2N_BOTS_GOAL_LOG", 0) || h2n_env_int("H2N_BOTS_FIGHT_LOG", 0);
	h2n_log("bots: goal: %s\n", g_on ? "the objective games played (CTF, Oddball, King of the Hill, Territories, Assault, Juggernaut)" : "off (H2N_BOTS_OBJECTIVES=0): each game played as Slayer (its state still read and logged)");
}

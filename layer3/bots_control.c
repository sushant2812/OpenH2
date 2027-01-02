/* bots_control.c - the bots' controls (bots, phase 1): each tick each bot that has a unit gets a player action - the
 * input a controller gives a player - which the game applies as it applies a human player's.
 *
 * Where: game_loop_tick (retail 0x137fe0) takes the tick's update (the players' actions at +0xc, 0x5c bytes each, by the
 * player's index; the mask of those present at +8), applies it (simulation_apply_tick_update) and calls
 * players_update_spawns_and_actions (retail 0x14d3a0), which spawns the players and applies each action present to its
 * player's unit. That call goes through bots_players_update here: each bot's action is written into the update and its bit
 * set first. The input recorder (input.c block_take) records or puts back the update before this, so a recording keeps
 * the humans' input only and a replay works the bots' actions out again - from the game's state alone (each bot's own
 * memory starts again with each game and each spawn), so they come out the same.
 *
 * The action (s_player_action, player_lifecycle.cpp; the bits as player_control_read_gamepad, retail 0x185be0, sets them
 * from the default button layout, input_preferences_set_defaults, retail 0x218420):
 *   +0x00 buttons: bit 0 crouch (left stick), 1 jump (A), 4 and 5 melee (B), 6 and 16 fire (right trigger), 2/20/25 the
 *         flashlight (white), 11/14/17/21/26 throw a grenade (left trigger)
 *   +0x04 the facing's yaw, +0x08 its pitch (radians, where the player looks, not a turn)
 *   +0x0c the throttle forward (-1 back .. 1), +0x10 to the left (-1 right .. 1)
 *   +0x14 the right trigger's pull, +0x18 the left's (0 .. 1: the unit's first weapon, then its left hand's, 0x1505f0)
 *   +0x1c flags: bit 0 X pressed (reload), 1 X held (pick up), 4 Y pressed, 5 Y held
 *   +0x1e the weapons wanted: the unit's weapon set (+0x214: an identifier, then the slot in the right hand and in the
 *         left, -1 none) with the slot wanted - another slot switches weapons
 *   +0x22 the grenade type (0, 1; -1 none)   +0x24 the zoom level (-1 none)   +0x28 the interaction target (none)
 * A unit (the object array at retail 0x4e0300: 12-byte entries, the object at +8): +0x64 its position, +0x168 the way it
 * faces, +0x212 the slot of the weapon it holds, +0x214 its weapon set, +0x218 its four weapons, +0x23e its two grenade
 * counts; a weapon: +0x22a the rounds in reserve, +0x22c the rounds loaded (h2r crates/live/bots/src/arms.rs).
 *
 * What the bots do (H2N_BOTS_DRIVE):
 *   "roam" (the default): goes from place to place over the map's navigation mesh (bots_nav.c: a route to a player start,
 *          a weapon spawn or any area in the map, picked in turn); on a map with no mesh file it wanders
 *   "visit": the navigation test - each bot goes to every goal (the player starts and weapon spawns) in turn, each bot
 *          starting at another, and logs each one reached or failed and why ("bots: nav:" lines, for scripts/bots_run.py)
 *   "cover": the whole test - the bots share the goals out, each tried once by one bot, and the game stops when every
 *          bot is through its share (h2n_bots_done, timing.c)
 *   "wander": walks, turns away where it is stopped and jumps now and then (phase 1, no mesh)
 *   "test": runs each bot through each control in turn from its spawn and logs whether the unit did it ("bots: drive:")
 *   "stand": sends no action (phase 0)
 * In roam and wander the bots also see (phase 3, bots_sense.c) and fight (phase 4, bots_fight.c). The fight's routed moves
 * are goals here (goal_k -5 closing in, -6 a retreat spot; -4 is a hunt, where an enemy was last seen), and two roams in
 * three go toward the senses' latest clue to an enemy (roam_goal). In an objective game (bots_goal.c) the objective is the
 * goal instead of a roam (goal_k -7): the item to take or the place to take it, the carrier to hunt, the zone to hold - about
 * which it goes from spot to spot, or stands - and the fight is told what it asks (bots_fight.h: carry, prefer, press, zone). */
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "h2n.h"
#include "bots_nav.h"
#include "bots_sense.h"
#include "bots_fight.h"
#include "bots_goal.h"
#include "bots_vehicle.h"

int h2n_env_int(const char *name, int otherwise);
int h2n_bots_running(void);
int h2n_bots_is_bot_player(const unsigned char *player);
int h2n_bots_redirect(BYTE *from, unsigned span, void *callee, void *to);

extern char game_loop_tick_code[] __asm__("?game_loop_tick@@YIXXZ");
extern void __attribute__((stdcall)) game_players_update(const unsigned char *update) __asm__("?players_update_spawns_and_actions@@YGXPBE@Z");

#define PI_F 3.14159265f
#define ACTION_SIZE 0x5c
#define BTN_CROUCH (1u << 0)
#define BTN_JUMP (1u << 1)
#define BTN_MELEE ((1u << 4) | (1u << 5))
#define BTN_FIRE ((1u << 6) | (1u << 16))
#define BTN_GRENADE ((1u << 11) | (1u << 14) | (1u << 17) | (1u << 21) | (1u << 26))
#define FLAG_RELOAD (1u << 0)
#define FLAG_PICKUP ((1u << 0) | (1u << 1))
/* (phase 4) Y held on a weapon: into the left hand (dual wielding). The action's flags are the held buttons (players.c's input
   mapping, retail 0x185be0: bit 0 X down, 1 X held, 4 Y down, 5 Y held); players_update (retail 0x14f820) takes the interaction
   target into the right hand on bit 1 and into the left on bit 5 (0x151940) */
#define FLAG_PICKUP_LEFT ((1u << 4) | (1u << 5))
/* (phase 4) dual wielding: the left trigger's bits - the grenade button's without bit 26, the throw request (players_update's
   request 0x16), which the player's control clears while both hands hold a gun (0x185be0) - fire the left gun; Y down drops it,
   as a player's Y press does (tested: H2N_BOTS_DROPTEST in bots38d - Y down, a blow and the throw request each dropped it at
   once; flag 7, which players_update passes to 0x151aa0 / 0x151b80, the unit's request 0x13, never did) */
#define BTN_FIRE_LEFT ((1u << 11) | (1u << 14) | (1u << 17) | (1u << 21))
#define FLAG_DROP_LEFT (1u << 4)
/* (vehicles) X tapped: X down (bit 0) a tick after a tick without - players_update's latches (player_action_update_latches,
   retail 0x14f6f0) make that bit 2, a press, which player_apply_unit_action (0x14f820) takes first as the player's turning
   over its target, an overturned vehicle the game offers at priority 8 (player_interaction_flip_vehicle, 0x151c10: the
   vehicle's request 0x21), else as a reload */
#define FLAG_TAP (1u << 0)

/* what a bot asks of its controller this tick */
typedef struct
{
	float forward, left;        /* the throttle, -1 .. 1 */
	float yaw, pitch;           /* where it looks */
	float fire;                 /* the right trigger, 0 .. 1 */
	float fire_left;            /* (phase 4) dual wielding: the left trigger, which fires the left-hand gun, 0 .. 1 */
	int jump, crouch, melee, grenade, reload, pickup, swap, zoom;
	int pickup_left;            /* (phase 4, with pickup_object) Y held on it: into the left hand */
	int drop_left;              /* (phase 4) dual wielding: the left-hand gun dropped */
	long assist_target, assist_player;   /* (phase 4) what a player's aim assist would find under its aim (scores 0: none) */
	float assist_score, assist_score2;
	long assist_marker;         /* (fighting vehicles) the target's model target - a vehicle's part a lock takes - (-1 none) */
	long pickup_object;         /* (with pickup) the weapon to take (0 none): the interaction target the game finds for a
	                               local player (player_interaction_consider_weapon, retail 0x151780) and none for a bot */
	int pickup_special;         /* (objectives) it is a flag, a ball or a bomb: the target's priority 7, as the game offers one */
	short target_seat, target_priority;   /* (vehicles, with pickup and pickup_object) a seat the game offers it: the target's seat and priority (4 to 6) */
	int flip;                   /* (vehicles, with pickup_object) X tapped on an overturned vehicle: turned over */
} bot_input;

/* a bot's own memory, by its player's index: started again at each spawn */
typedef struct
{
	long unit;                  /* the unit it was set up for (-1 none) */
	long spawned;               /* the tick it got it */
	float yaw, pitch;           /* where it looks */
	unsigned long weapons;      /* the weapon set it asks for (the unit's +0x214, its slot changed to switch) */
	float x, y, z;              /* last tick's position */
	/* wander */
	int stuck, turning;
	float turn_rate;
	/* test */
	int phase;
	float x0, y0, z0, top_z, top_speed, top_away, facing0, yaw0;
	int rounds0, reserve0, grenades0, slot0;
	/* roam, visit: the goal it is going to and the route there */
	int goal_set, goal_k, routed, routes, navoid, avoid[NAV_AVOID_MAX];
	long goal_since, off_since, idle_until, deadline;
	float goal[3], goal_length;
	float walk[2], thumb;        /* (nav) the stick, world XY, as the feet last had it; this bot's own full pace (h2r Feet) */
	int link_on, link_near;     /* (links) the link it is to take, plus one (0 none); it got near its takeoff */
	int link_strikes;           /* (links) links in a row it had no route to from where it is */
	float link_from[3];
	nav_follower route;
	/* (phase 3) arms: the weapon lying about it is going for (0 none), X held until; its weapons last tick; a switch tried */
	long weapon_goal, pickup_until, pickup_object, held[4], swap_at, weapon_tried, weapon_tried_until;
	int arms_seen, swap_tried, swap_from;
	/* (phase 4) it fought last tick (its route is planned again after); the tick its feet last went by the fight's route (goal_k -5
	   closing in, -6 a retreat); no fight's route before fight_block (one failed); its goal moved with the enemy no sooner than
	   fight_goal_next */
	int fought;
	long fight_route, fight_block, fight_goal_next;
	long steered;               /* the tick the route last steered it */
	/* (phase 4 arms) how it takes the weapon it goes for (PICK_), switching weapons first; no switch again before; the power
	   weapon spawns it last went to check and when */
	int weapon_how, weapon_first; long arms_swap_next;
	int power_goal[4]; long power_at[4];
	/* (arms, the log) the left hand's slot last tick and what the bot asked then (a left gun gone: why) */
	signed char last_left; long last_left_object; int last_asked[10];
	long drop_until;            /* (dual wielding) Y down until then: the left gun dropped */
	/* (objectives) this tick's objective (GOAL_), it carries the item; the spot it holds the zone from, when to pick the next;
	   its goal moved no sooner than obj_next; ways there failed in a row (and where), none tried before obj_block_until */
	int obj_kind, obj_carry, obj_stand, hold_set, obj_fails;
	long obj_next, obj_block_until, hold_next;
	float hold_pt[3], obj_fail_at[3];
} bot_state;

enum { DRIVE_STAND, DRIVE_WANDER, DRIVE_TEST, DRIVE_ROAM, DRIVE_VISIT, DRIVE_COVER, DRIVE_LINKS };
#define TESTING_GOALS (g_drive == DRIVE_VISIT || g_drive == DRIVE_COVER)
static bot_state g_bot[16];
static int g_drive;             /* DRIVE_ */

static unsigned char *object_get(long index)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data;
	if (index == -1 || !pool || !(data = *(unsigned char **)(pool + 0x44))) return NULL;
	return *(unsigned char **)(data + (index & 0xffff) * 12 + 8);
}
static float facing_yaw(const unsigned char *unit) { const float *f = (const float *)(unit + 0x168); float a = atan2f(f[1], f[0]); return a < 0 ? a + 2 * PI_F : a; }
static float angle_wrap(float a) { while (a >= 2 * PI_F) a -= 2 * PI_F; while (a < 0) a += 2 * PI_F; return a; }
static float angle_between(float a, float b) { float d = angle_wrap(a - b); return d > PI_F ? d - 2 * PI_F : d; }
static unsigned char *held_weapon(const unsigned char *unit)
{
	signed char slot = (signed char)unit[0x212];
	return slot >= 0 && slot < 4 ? object_get(*(const long *)(unit + 0x218 + slot * 4)) : NULL;
}
static int rounds_loaded(const unsigned char *unit) { unsigned char *w = held_weapon(unit); return w ? *(short *)(w + 0x22c) : -1; }
static int rounds_reserve(const unsigned char *unit) { unsigned char *w = held_weapon(unit); return w ? *(short *)(w + 0x22a) : -1; }
static int grenades(const unsigned char *unit) { return unit[0x23e] + unit[0x23f]; }
static int weapons_held(const unsigned char *unit) { int s, n = 0; for (s = 0; s < 4; s++) if (*(const long *)(unit + 0x218 + s * 4) != -1) n++; return n; }
/* a number from the bot, the tick and a purpose, the same in a replay (no state of the game's random numbers touched) */
static unsigned bot_hash(int bot, long tick, unsigned salt)
{
	unsigned h = (unsigned)bot * 0x9e3779b1u ^ (unsigned)tick * 0x85ebca77u ^ salt * 0xc2b2ae3du;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return h;
}

/* the action from what the bot asks */
static void action_make(unsigned char *a, bot_state *b, const bot_input *in, const unsigned char *unit)
{
	unsigned buttons = 0, flags = 0;
	memset(a, 0, ACTION_SIZE);
	*(float *)(a + 0x04) = in->yaw;
	*(float *)(a + 0x08) = in->pitch;
	*(float *)(a + 0x0c) = in->forward < -1 ? -1 : in->forward > 1 ? 1 : in->forward;
	*(float *)(a + 0x10) = in->left < -1 ? -1 : in->left > 1 ? 1 : in->left;
	*(float *)(a + 0x14) = in->fire < 0 ? 0 : in->fire > 1 ? 1 : in->fire;   /* (the pulls: +0x14 the right hand's - the unit's first weapon, unit +0x1c0 - and +0x18 the left's, unit +0x1c4 (0x1505f0); a charge trigger - the plasma pistol's - goes by the pull alone, the others by the buttons) */
	if (in->crouch) buttons |= BTN_CROUCH;
	if (in->jump) buttons |= BTN_JUMP;
	if (in->melee) buttons |= BTN_MELEE;
	if (in->fire > 0.5f) buttons |= BTN_FIRE;
	if (in->grenade) buttons |= BTN_GRENADE;
	if (in->fire_left > 0.5f) buttons |= BTN_FIRE_LEFT;
	*(float *)(a + 0x18) = in->fire_left < 0 ? 0 : in->fire_left > 1 ? 1 : in->fire_left;
	if (in->reload) flags |= FLAG_RELOAD;
	if (in->pickup) flags |= FLAG_PICKUP;
	if (in->pickup_left) flags |= FLAG_PICKUP_LEFT;
	if (in->drop_left) flags |= FLAG_DROP_LEFT;
	*(unsigned *)a = buttons;
	*(unsigned short *)(a + 0x1c) = (unsigned short)flags;
	/* the weapons: the unit's set, kept as asked until the unit's own set changes (as the local player's control keeps it,
	   player_control_build_action, retail 0x186ab0) */
	if ((short)b->weapons != *(const short *)(unit + 0x214)) b->weapons = *(const unsigned long *)(unit + 0x214);
	if (in->swap)
	{	/* (the next slot holding a weapon; dual wielding, not the left-hand one - a switch drops it, as Y does) */
		signed char now = (signed char)(b->weapons >> 16), left = (signed char)unit[0x213], s;
		int k;
		for (k = 1; k < 4; k++)
		{
			s = (signed char)(((now < 0 ? 0 : now) + k) % 4);
			if (s != left && *(const long *)(unit + 0x218 + s * 4) != -1) { b->weapons = (b->weapons & 0xff00ffffu) | ((unsigned long)(unsigned char)s << 16); break; }
		}
		if (left >= 0 || (signed char)(b->weapons >> 24) == (signed char)(b->weapons >> 16)) b->weapons |= 0xff000000u;
	}
	memcpy(a + 0x1e, &b->weapons, 4);
	*(short *)(a + 0x22) = unit[0x23e] ? 0 : unit[0x23f] ? 1 : -1;   /* (a grenade type it has) */
	*(short *)(a + 0x24) = in->zoom ? 0 : -1;                        /* (the first zoom level, or none) */
	*(long *)(a + 0x2c) = -1; *(long *)(a + 0x30) = -1;              /* (no interaction target) */
	if ((in->pickup || in->pickup_left) && in->pickup_object)
	{	/* (a weapon to take: the target as the game offers one in reach - priority 1, the hand, the weapon - which X held takes,
		   player_interaction_pick_up_weapon, retail 0x151... via players_update) */
		*(short *)(a + 0x28) = in->pickup_special ? 7 : 1; a[0x2a] = 1; a[0x2b] = 0;
		*(long *)(a + 0x2c) = in->pickup_object;
	}
	if (in->flip && in->pickup_object)
	{	/* (vehicles) the overturned vehicle the game offers it (priority 8, player_interaction_consider_vehicle), X tapped */
		flags |= FLAG_TAP;
		*(unsigned short *)(a + 0x1c) = (unsigned short)flags;
		*(short *)(a + 0x28) = 8; *(short *)(a + 0x2a) = 0;
		*(long *)(a + 0x2c) = in->pickup_object;
	}
	if (in->pickup && in->pickup_object && in->target_priority)
	{	/* (vehicles) the seat the game offers it there (unit_get_enterable_seat, as player_interaction_consider_vehicle, retail
		   0x151430, offers it a local player): the vehicle, the seat in the flags' place, its priority - which X held takes
		   (player_interaction_use_target, 0x151c90: the unit's request 0x1c) */
		*(short *)(a + 0x28) = in->target_priority; *(short *)(a + 0x2a) = in->target_seat;
		*(long *)(a + 0x2c) = in->pickup_object;
	}
	/* (the aim assist, as the player's control fills it, retail 0x1a4900: the target object, its marker - none -, its player,
	   flags 0, the right gun's score and the left's; the game copies it to the unit's +0x1c8, where a shot bends toward it, a
	   homing round or a charged bolt follows it and the sword lunges at it with a score of 1) */
	*(long *)(a + 0x34) = -1; *(long *)(a + 0x38) = -1; *(long *)(a + 0x3c) = -1;
	if (in->assist_score > 0 || in->assist_score2 > 0)
	{
		*(long *)(a + 0x34) = in->assist_target; *(long *)(a + 0x38) = in->assist_marker; *(long *)(a + 0x3c) = in->assist_player;
		*(float *)(a + 0x50) = in->assist_score; *(float *)(a + 0x54) = in->assist_score2;
	}
}

/* ---- wander: walk, turn away where stopped, jump now and then ---- */
static void drive_wander(int i, bot_state *b, long t, const unsigned char *unit, bot_input *in)
{
	const float *p = (const float *)(unit + 0x64);
	float moved = sqrtf((p[0] - b->x) * (p[0] - b->x) + (p[1] - b->y) * (p[1] - b->y));
	in->forward = 1;
	if (b->turning > 0)
	{
		in->yaw = angle_wrap(in->yaw + b->turn_rate);
		in->forward = 0.25f;
		b->turning--;
		return;
	}
	if (t > 30 && moved < 0.02f) b->stuck++; else if (b->stuck > 0) b->stuck--;
	if (b->stuck > 10)
	{
		unsigned h = bot_hash(i, t, 1);
		float turn = (0.5f + (h % 1000) / 1000.0f * 0.5f) * PI_F;         /* (90 to 180 degrees) */
		b->turn_rate = (h & 0x10000 ? turn : -turn) / 20.0f;
		b->turning = 20;
		b->stuck = 0;
	}
	if (t % 45 < 4 && bot_hash(i, t / 45, 2) % 6 == 0) in->jump = 1;     /* (now and then) */
}

/* ---- roam and visit: routes over the map's navigation mesh (bots_nav.c) ---- */
/* a bot's goals in the visit test, kept over its deaths (each game starts them again) */
typedef struct
{
	int pos;                    /* the goals it has been through */
	int active;                 /* the goal it is on, plus one (0 none): a death on the way fails it */
	int reached, failed;
	int done;                   /* (cover) through its share */
} bot_visits;
static bot_visits g_visits[16];
/* (cover) each bot's rank among the bots and their number, this tick; all through their shares */
static int g_cover_rank[16], g_cover_n = 1, g_cover_over;
static int g_trace;             /* H2N_BOTS_NAV_TRACE=1: each route and, each second, how it goes */
/* (a test switch) H2N_BOTS_FALLLOG=1: each bot's last ticks, logged when it falls fast - how Lockout's pit falls were found */
#define FALL_TICKS 90
typedef struct { long tick; float p[3], v[3], fwd, left, yaw, w[3]; int area, mode, goal_k, wk, side_left, unstick; long still; } fall_rec;
static fall_rec g_fall[16][FALL_TICKS];
static int g_fall_logged[16], g_falllog;
/* (links) the links under test on this map (-1: not listed yet), each one's state (0 open, 1 a bot on it, 2 tried), and
   what came of them by kind: landed, came down elsewhere, failed, never got to it, the route over with none seen */
#define LINKS_MAX 4096
enum { LINK_LANDED, LINK_ELSEWHERE, LINK_FAILED, LINK_UNREACHED, LINK_UNSEEN, LINK_RESULTS };
static int g_links[LINKS_MAX], g_nlinks = -1, g_link_tally[NAV_KINDS][LINK_RESULTS];
static unsigned char g_link_state[LINKS_MAX];
static unsigned g_links_mask;   /* H2N_BOTS_LINKS: the kinds tested (default all but walk and drop) */
static const char *const k_link_results[LINK_RESULTS] = { "landed", "came down elsewhere", "FAILED", "never got to it", "route over, no traversal seen" };

/* the visit test's k-th goal for bot i: a stride through the list prime to its length, so a run cut short still has
   goals from all over the map, each bot from another place in it */
static int visit_goal(int i, int pos, int goals)
{
	unsigned stride = (unsigned)(goals * 0.618f) + 1, a, b, t;
	for (;; stride++)
	{
		for (a = stride, b = (unsigned)goals; b; t = a % b, a = b, b = t) ;
		if (a == 1) break;
	}
	return (int)(((unsigned)i * (unsigned)goals / 4u + (unsigned)pos * stride) % (unsigned)goals);
}
static float dist_xy2(const float *a, const float *b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1])); }
/* a goal reached or given up: logged (roaming logs what fails only), counted in the visit test */
/* (links) the link a bot was on: tried, and what came of it */
static void link_over(bot_state *b, const char *name, long tick, const float *p, int result, const char *why)
{
	int k = b->link_on - 1, kind;
	float a[3], c[3];
	if (k < 0) return;
	kind = bots_nav_link_where(g_links[k], a, c);
	g_link_state[k] = 2; b->link_on = 0; b->link_near = 0;
	if (kind >= 0) g_link_tally[kind][result]++;
	h2n_log("bots: nav: links: %s: %s %d from %.2f %.2f %.2f to %.2f %.2f %.2f: %s after %.1f s%s%s (at %.2f %.2f %.2f)\n", name, bots_nav_kind_name(kind), g_links[k],
		a[0], a[1], a[2], c[0], c[1], c[2], k_link_results[result], (tick - b->goal_since) / 30.0f, why ? " - " : "", why ? why : "", p[0], p[1], p[2]);
	b->goal_set = 0; b->routed = 0;
	if (result >= LINK_FAILED) b->idle_until = tick + 30;
}
/* (links) the nearest open link to p that the bot has a route to, taken: 0 none (*left: the open links there are) */
static int link_pick(bot_state *b, const float *p, long tick, int *left)
{
	int k, best_k = -1, reach = bots_nav_reach_from(p);
	float best = 1e30f, a[3], c[3];
	*left = 0;
	for (k = 0; k < g_nlinks; k++)
	{
		float d;
		if (g_link_state[k] || bots_nav_link_where(g_links[k], a, c) < 0) continue;
		++*left;
		if (reach && !bots_nav_link_reached(g_links[k])) continue;   /* (off the mesh, in the air: all are taken as in reach) */
		d = sqrtf((a[0] - p[0]) * (a[0] - p[0]) + (a[1] - p[1]) * (a[1] - p[1])) + fabsf(a[2] - p[2]) * 2.0f;
		if (d < best) { best = d; best_k = k; }
	}
	if (best_k < 0) return 0;
	g_link_state[best_k] = 1; b->link_on = best_k + 1; b->link_near = 0;
	bots_nav_link_where(g_links[best_k], b->link_from, b->goal);
	b->goal_k = -1; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
	return 1;
}
static void nav_goal_over(int i, bot_state *b, const char *name, long tick, const float *p, int reached, const char *why)
{
	const char *what = "a point";
	int index = -1;
	bot_visits *v = &g_visits[i];
	if (b->link_on) { link_over(b, name, tick, p, reached ? LINK_UNSEEN : b->link_near ? LINK_FAILED : LINK_UNREACHED, why); return; }
	if (b->weapon_goal)
	{	/* (there: it stands on it half a second, X held; tried, it is not gone for again for 30 s) */
		what = "a weapon lying there";
		if (reached && b->weapon_how != PICK_WALK) { b->pickup_until = tick + 20; b->pickup_object = b->weapon_goal; b->idle_until = tick + 15; }
		b->weapon_tried = b->weapon_goal; b->weapon_tried_until = tick + 900;
		b->weapon_goal = 0;
	}
	if (b->goal_k >= 0) bots_nav_goal(b->goal_k, &what, &index);
	if (b->goal_k == -5) what = "the fight's way in"; else if (b->goal_k == -6) what = "the fight's retreat spot"; else if (b->goal_k == -4) what = "where an enemy was last seen";
	else if (b->goal_k == -7) what = "the objective's spot";
	else if (b->goal_k == -8) { what = "a vehicle's door"; if (!reached) bots_vehicle_failed(i, tick, name, why); }
	if (b->goal_k == -7 && !reached)
	{	/* (the objective's way failed: three in a row about one spot and it plays as in Slayer 10 s) */
		bots_goal_note(1);
		if (b->obj_fails && dist_xy2(b->obj_fail_at, b->goal) > 3.0f) b->obj_fails = 0;
		memcpy(b->obj_fail_at, b->goal, sizeof(b->obj_fail_at));
		if (++b->obj_fails >= 3) { b->obj_fails = 0; b->obj_block_until = tick + 300; }
	}
	if (TESTING_GOALS || !reached)
	{
		char goal[64];
		if (index >= 0) snprintf(goal, sizeof(goal), "%s %d", what, index); else snprintf(goal, sizeof(goal), "%s", what);
		if (reached)
			h2n_log("bots: nav: %s reached %s (%.2f %.2f %.2f) in %.1f s (route %.1f wu, %d route%s)%s%s\n", name, goal, b->goal[0], b->goal[1], b->goal[2],
				(tick - b->goal_since) / 30.0f, b->goal_length, b->routes, b->routes == 1 ? "" : "s", why ? " - " : "", why ? why : "");
		else
			h2n_log("bots: nav: %s FAILED %s (%.2f %.2f %.2f) after %.1f s: %s (%d route%s, now at %.2f %.2f %.2f, %.1f wu away)\n", name, goal, b->goal[0], b->goal[1], b->goal[2],
				(tick - b->goal_since) / 30.0f, why, b->routes, b->routes == 1 ? "" : "s", p[0], p[1], p[2], dist_xy2(p, b->goal));
	}
	if (TESTING_GOALS && b->goal_k >= 0)
	{
		int goals = bots_nav_goal_count();
		v->pos++; v->active = 0;
		if (reached) v->reached++; else v->failed++;
		if (g_drive == DRIVE_VISIT && goals && v->pos % goals == 0)
			h2n_log("bots: nav: %s went through all %d goals of %s: %d reached, %d failed\n", name, goals, bots_nav_map_name(), v->reached, v->failed);
	}
	b->goal_set = 0; b->routed = 0;
	if (b->goal_k == -5 || b->goal_k == -6) { if (!reached) b->fight_block = tick + 45; return; }   /* (the fight's: the fight's own steps, at once) */
	if (!reached) b->idle_until = tick + 30;                /* (given up: a second before the next goal; reached: on at once) */
}
/* (a new unit) the bot died on the way to its goal */
static void nav_died(int i, bot_state *b, const char *name, long tick)
{
	bot_visits *v = &g_visits[i];
	if (b->link_on)
	{
		float p[3] = { b->x, b->y, b->z };
		link_over(b, name, tick, p, b->link_near ? LINK_FAILED : LINK_UNREACHED, b->link_near ? "died in it" : "died on the way");
	}
	if (TESTING_GOALS && v->active && b->goal_set)
	{
		float p[3] = { b->x, b->y, b->z };
		nav_goal_over(i, b, name, tick, p, 0, "died on the way");
	}
	v->active = 0;
}
/* (H2N_BOTS_FEET, a test switch: 1 the default, 0 off) the stick eased toward the way to go (h2r mind/pad.rs Feet: at most 0.4 of a full
   stick a tick, a half turn in five ticks) - unless the eased way leads off the floor, or a traversal, a jump or a step
   aside wants it now; each bot its own full pace (0.91-0.995 of the stick, h2r's) */
static int g_feet = -1;
static void nav_feet(bot_state *b, const nav_steer *s, const float *p, float want[2])
{
	float d0, d1, l, e[2], q[3];
	if (g_feet < 0) g_feet = h2n_env_int("H2N_BOTS_FEET", 1);
	if (!g_feet) return;
	if (!s->traversing && !s->jump && s->pace > 0.9f) { want[0] *= b->thumb / 0.94f; want[1] *= b->thumb / 0.94f; }
	if (!(want[0] || want[1]) || s->traversing || s->jump || s->crouch) { b->walk[0] = want[0]; b->walk[1] = want[1]; return; }
	d0 = want[0] - b->walk[0]; d1 = want[1] - b->walk[1]; l = sqrtf(d0 * d0 + d1 * d1);
	if (l > 0.4f) { d0 *= 0.4f / l; d1 *= 0.4f / l; }
	e[0] = b->walk[0] + d0; e[1] = b->walk[1] + d1;
	l = sqrtf(e[0] * e[0] + e[1] * e[1]);
	q[0] = p[0] + (l > 1e-3f ? e[0] / l : 0) * 0.6f; q[1] = p[1] + (l > 1e-3f ? e[1] / l : 0) * 0.6f; q[2] = p[2];
	if ((fabsf(e[0] * want[1] - e[1] * want[0]) > 0.005f || e[0] * want[0] + e[1] * want[1] < 0) && !bots_nav_floor_level(q)) { e[0] = want[0]; e[1] = want[1]; }
	b->walk[0] = want[0] = e[0]; b->walk[1] = want[1] = e[1];
}
/* (phase 3) the view turned toward a point: half the way a tick, at most rate (the skill's) */
static void look_at(bot_input *in, const float *eye, const float *at, float rate)
{
	float dx = at[0] - eye[0], dy = at[1] - eye[1], dz = at[2] - eye[2], turn;
	turn = angle_between(angle_wrap(atan2f(dy, dx)), in->yaw) * 0.5f;
	if (turn > rate) turn = rate; else if (turn < -rate) turn = -rate;
	in->yaw = angle_wrap(in->yaw + turn);
	turn = (atan2f(dz, sqrtf(dx * dx + dy * dy)) - in->pitch) * 0.5f;
	if (turn > rate) turn = rate; else if (turn < -rate) turn = -rate;
	in->pitch += turn;
	if (in->pitch > 1.4f) in->pitch = 1.4f; else if (in->pitch < -1.4f) in->pitch = -1.4f;
}
/* the follower's steering as the controls: the view eases toward the way to look (a third of the way a tick, at most
   0.25 rad: a half turn in about half a second), the throttle the way to go whatever the view (sideways in a turn).
   (phase 3) What has its attention (bots_sense.c: an enemy it noticed, where one went, who shot it, a shot heard, a
   tracker dot) has its eyes instead - except on a jump, a crouch jump or a traversal, where its eyes stay on the way */
static void nav_input(int i, long tick, bot_state *b, const nav_steer *s, const float *p, bot_input *in)
{
	float c, sn, want[2], at[3], rate;
	const float *v = s->look[0] || s->look[1] ? s->look : s->dir;
	int kind = s->traversing || s->jump || s->crouch ? ATTEND_NONE : bots_sense_attend(i, tick, at, &rate);
	if (kind) look_at(in, bots_sense_eye(i), at, rate);
	else
	{
		if (v[0] || v[1])
		{
			float turn = angle_between(angle_wrap(atan2f(v[1], v[0])), in->yaw) * 0.33f;
			if (turn > 0.25f) turn = 0.25f; else if (turn < -0.25f) turn = -0.25f;
			in->yaw = angle_wrap(in->yaw + turn);
		}
		in->pitch *= 0.8f;
	}
	c = cosf(in->yaw); sn = sinf(in->yaw);
	want[0] = s->dir[0] * s->pace; want[1] = s->dir[1] * s->pace;
	nav_feet(b, s, p, want);
	in->forward = want[0] * c + want[1] * sn;
	in->left = want[1] * c - want[0] * sn;
	in->jump = s->jump; in->crouch = s->crouch;
}
/* giving way: another player just ahead (within 0.9, in front, about level) has the bot step to its right - two bots
   meeting both step right and pass - not on a jump, a drop or a traversal, where a step aside can take it off a ledge */
/* another player within r of p (about level): a bot stuck there is jammed on it, not on something the mesh lacks */
static int player_near(int i, const float *p, float r)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	DWORD *bitmap;
	long high, size, k;
	if (!pool || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48))) return 0;
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	for (k = 0; k < high && k < 16; k++)
	{
		const unsigned char *other;
		const float *q;
		if (k == i || !(bitmap[k >> 5] & (1u << (k & 31))) || !(other = object_get(*(long *)(data + size * k + 0x2c)))) continue;
		q = (const float *)(other + 0x64);
		if (dist_xy2(p, q) < r && fabsf(q[2] - p[2]) < 1.0f) return 1;
	}
	return 0;
}
static void nav_give_way(int i, const float *p, nav_steer *s, const nav_follower *f)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	DWORD *bitmap;
	long high, size, k;
	float push = 0;
	if (s->traversing || !(s->dir[0] || s->dir[1]) || f->next >= f->count || f->path[f->next].kind != NAV_WALK) return;
	if (f->next + 1 < f->count && f->path[f->next + 1].kind != NAV_WALK) return;
	if (!pool || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48))) return;
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	for (k = 0; k < high && k < 16; k++)
	{
		const unsigned char *other;
		const float *q;
		float o0, o1, d, ahead;
		if (k == i || !(bitmap[k >> 5] & (1u << (k & 31))) || !(other = object_get(*(long *)(data + size * k + 0x2c)))) continue;
		q = (const float *)(other + 0x64);
		o0 = q[0] - p[0]; o1 = q[1] - p[1];
		d = sqrtf(o0 * o0 + o1 * o1);
		if (d > 0.9f || d < 1e-3f || fabsf(q[2] - p[2]) > 0.8f) continue;
		ahead = (o0 * s->dir[0] + o1 * s->dir[1]) / d;
		if (ahead < 0.3f) continue;
		push += ahead * (1.0f - d / 0.9f);
	}
	if (push > 0)
	{
		float r0 = s->dir[1], r1 = -s->dir[0], l, d0, d1, q[3];   /* (the bot's right) */
		if (push > 0.6f) push = 0.6f;
		d0 = s->dir[0] + r0 * push; d1 = s->dir[1] + r1 * push;
		l = sqrtf(d0 * d0 + d1 * d1);
		d0 /= l; d1 /= l;
		/* (only onto floor: the step right and the way ahead - not off a bridge or a ledge; a narrow way is walked in line) */
		q[0] = p[0] + r0 * 0.45f; q[1] = p[1] + r1 * 0.45f; q[2] = p[2];
		if (!bots_nav_floor_safe(q)) return;
		q[0] = p[0] + d0 * 0.6f; q[1] = p[1] + d1 * 0.6f;
		if (!bots_nav_floor_safe(q)) return;
		s->dir[0] = d0; s->dir[1] = d1;
	}
}
/* ---- (objectives) the objective as the drive's goal (goal_k -7) ---- */
/* standing: the feet still, the eyes on what has its attention */
static void stand_look(int i, bot_state *b, long tick, bot_input *in, const float *want)
{
	float at[3], rate, c, sn, w[2] = { want ? want[0] : 0, want ? want[1] : 0 };
	if (bots_sense_attend(i, tick, at, &rate)) look_at(in, bots_sense_eye(i), at, rate);
	else in->pitch *= 0.8f;
	c = cosf(in->yaw); sn = sinf(in->yaw);
	in->forward = w[0] * c + w[1] * sn; in->left = w[1] * c - w[0] * sn;
	b->walk[0] = w[0]; b->walk[1] = w[1];
	b->steered = tick;
}
/* at the objective's spot: a point to take, touch or carry the item to is stepped onto (the item lies within the feet's reach
   of it, not always on it; a bomb arms within 0.5 of its plate); a hold spot reached, it stands a moment before the next */
static void objective_there(int i, bot_state *b, long tick, const float *p, bot_input *in)
{
	float dx = b->goal[0] - p[0], dy = b->goal[1] - p[1], d = sqrtf(dx * dx + dy * dy), want[2] = { 0, 0 };
	if (b->obj_kind == GOAL_HOLD) { b->hold_set = 0; b->hold_next = tick + 15 + (long)(bot_hash(i, tick, 71) % 45); b->goal_set = 0; b->routed = 0; }
	else if (d > 0.12f) { float pace = d < 0.4f ? 0.5f : 1.0f; want[0] = dx / d * pace; want[1] = dy / d * pace; }
	b->obj_fails = 0;
	stand_look(i, b, tick, in, want);
}
/* a spot to hold a zone from: a point within most of its size, on the mesh at its level (not a ledge); 0 none found */
static int hold_spot(int i, long tick, const bot_goal *g, float out[3])
{
	int k;
	for (k = 0; k < 8; k++)
	{
		unsigned h = bot_hash(i, tick, 80 + k);
		float a = (h % 6283) / 1000.0f, r = g->radius * 0.85f * sqrtf(((h >> 13) % 1000) / 1000.0f), q[3];
		q[0] = g->at[0] + cosf(a) * r; q[1] = g->at[1] + sinf(a) * r; q[2] = g->at[2];
		if (bots_nav_area(q) < 0 || !bots_nav_floor_safe(q) || bots_nav_ledge_at(q)) continue;
		memcpy(out, q, 3 * sizeof(float));
		return 1;
	}
	return 0;
}
/* the goal from the objective: the item, the carrier, the place to take it - moved with it at most each half second (at once
   when it moves far); a zone held from spot to spot inside it (the next picked a moment after one is reached), its middle
   while the bot is out of it; a weapon by the way (holding a zone) and the fight's route keep their goal */
static void objective_goal(int i, bot_state *b, long tick, const float *p, const bot_goal *g, const char *name)
{
	float want[3];
	b->obj_stand = 0;
	if (b->goal_set && b->goal_k == -3 && g->kind == GOAL_HOLD && !g->carrying) return;
	if (b->goal_set && (b->goal_k == -5 || b->goal_k == -6)) return;
	if (g->kind == GOAL_CARRY && g->stand) { b->obj_stand = 1; if (b->goal_k == -7) { b->goal_set = 0; b->routed = 0; } return; }
	memcpy(want, g->at, sizeof(want));
	if ((g->kind == GOAL_HUNT || g->kind == GOAL_GO) && (bots_nav_area(want) < 0 || !bots_nav_floor_level(want))) return;   /* (off the mesh or the floor - falling, on a lift: its last goal kept) */
	if (g->kind == GOAL_HOLD)
	{
		if (g->radius < 0.3f) { if (dist_xy2(p, g->at) < 0.5f) { b->obj_stand = 1; if (b->goal_k == -7) { b->goal_set = 0; b->routed = 0; } return; } }
		else if (dist_xy2(p, g->at) <= g->radius)
		{
			if (b->hold_set && dist_xy2(b->hold_pt, g->at) > g->radius) b->hold_set = 0;   /* (the zone moved) */
			if (!b->hold_set)
			{
				if (tick < b->hold_next || !hold_spot(i, tick, g, b->hold_pt))
				{
					if (tick >= b->hold_next) b->hold_next = tick + 30;
					b->obj_stand = 1; if (b->goal_k == -7) { b->goal_set = 0; b->routed = 0; }
					return;
				}
				b->hold_set = 1; bots_goal_note(2);
			}
			memcpy(want, b->hold_pt, sizeof(want));
		}
		else
		{	/* (out of it: to its middle - where that is no floor, to a spot in it) */
			b->hold_set = 0;
			if ((bots_nav_area(want) < 0 || !bots_nav_floor_level(want)) && g->radius >= 0.3f)
			{
				if (b->goal_set && b->goal_k == -7 && dist_xy2(b->goal, g->at) <= g->radius) return;   /* (one picked already) */
				if (!hold_spot(i, tick, g, want)) return;
			}
		}
	}
	if (b->goal_set && b->goal_k == -7)
	{
		float moved = dist_xy2(b->goal, want) + fabsf(b->goal[2] - want[2]) * 0.5f;
		if (moved < 1.0f || (moved < 4.0f && tick < b->obj_next)) return;
	}
	if (g_trace) h2n_log("bots: goal: trace: tick %ld: %s's goal: %s to %.2f %.2f %.2f (%.1f wu away)\n", tick, name, bots_goal_kind_name(g->kind), want[0], want[1], want[2], dist_xy2(p, want));
	if (b->goal_k == -3) b->weapon_goal = 0;
	memcpy(b->goal, want, sizeof(b->goal));
	b->goal_k = -7; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
	b->obj_next = tick + 15;
}
/* roaming's next goal: of a few picks (a goal or a point in the map), not one a few steps off - that is a stop, not a
   trip - and mostly one ahead, so a bot keeps going instead of turning back at each goal */
static int roam_goal(int i, long tick, const float *p, float yaw, float goal[3], const char *name)
{
	int goals = bots_nav_goal_count(), c, best_k = -2;
	float best = -1e9f, f0 = cosf(yaw), f1 = sinf(yaw);
	if (bots_fight_on() && goals && bots_fight_wants_power(g_bot[i].unit) && bot_hash(i, tick, 33) % 100 < 35)
	{	/* (phase 4) no power weapon: a third of its roams go to check a power weapon's spawn (a sword's, a shotgun's, a sniper
		   rifle's, a rocket launcher's: where the map puts them out, as a player knows the map) - the nearest, give or take 4 wu,
		   not one it checked in the last minute */
		bot_state *b = &g_bot[i];
		int k, pick = -1, j;
		float bd = 1e9f;
		for (k = 0; k < goals; k++)
		{
			long item = bots_nav_goal_item(k);
			const float *q;
			float d;
			if (item == -1 || !bots_fight_is_power(item)) continue;
			for (j = 0; j < 4 && !(b->power_goal[j] == k + 1 && tick - b->power_at[j] < 1800); j++) ;
			if (j < 4) continue;
			q = bots_nav_goal(k, NULL, NULL);
			if ((d = dist_xy2(p, q)) < 4.0f) continue;
			d += (bot_hash(i, tick, 200 + k) % 800) / 100.0f;
			if (d < bd) { bd = d; pick = k; }
		}
		if (pick >= 0)
		{
			int oldest = 0;
			for (j = 1; j < 4; j++) if (b->power_at[j] < b->power_at[oldest]) oldest = j;
			b->power_goal[oldest] = pick + 1; b->power_at[oldest] = tick;
			memcpy(goal, bots_nav_goal(pick, NULL, NULL), 3 * sizeof(float));
			bots_fight_note(2);
			if (g_trace || bots_sense_test())
				h2n_log("bots: arms: %s goes to check a %s's spawn at %.2f %.2f %.2f, %.1f wu away\n", name, bots_fight_kind_name(bots_nav_goal_item(pick)), goal[0], goal[1], goal[2], dist_xy2(p, goal));
			return pick;
		}
	}
	if (bots_fight_on() && bot_hash(i, tick, 31) % 100 < 65)
	{	/* (phase 4) two times in three (OpenCE's hunt chance), toward what its senses last told of an enemy in the last 30 s - seen,
		   a shot heard, a tracker dot, who shot it (bots_sense_lead, no more than a player knows): the goal nearest it (each
		   goal's distance give or take 3 wu, so not always the same one; legendary, one above it counts up to 6 wu nearer), else
		   the spot itself */
		float at[3], closest = 1e9f;
		int who, kind = bots_sense_lead(i, tick, 900, at, &who), k, s = bots_sense_skill();
		if (kind != LEAD_NONE && dist_xy2(p, at) > 6.0f)
		{
			for (k = 0; k < goals; k++)
			{
				const float *q = bots_nav_goal(k, NULL, NULL);
				float dz = q[2] - at[2], d = sqrtf((q[0] - at[0]) * (q[0] - at[0]) + (q[1] - at[1]) * (q[1] - at[1]) + dz * dz), score;
				if (dist_xy2(p, q) < 4.0f) continue;
				score = d + (bot_hash(i, tick, 100 + k) % 600) / 100.0f - 3.0f;
				if (s == 3 && dz > 0) score -= dz * 2 > 6 ? 6 : dz * 2;
				if (score < closest) { closest = score; best_k = k; }
			}
			if (best_k >= 0 && closest < 8.0f) memcpy(goal, bots_nav_goal(best_k, NULL, NULL), 3 * sizeof(float));
			else if (bots_nav_area(at) >= 0) { best_k = -1; memcpy(goal, at, 3 * sizeof(float)); }
			else if (best_k >= 0 && closest < 20.0f) memcpy(goal, bots_nav_goal(best_k, NULL, NULL), 3 * sizeof(float));
			else best_k = -2;
			if (best_k != -2)
			{
				bots_fight_note(1);
				if (g_trace || bots_sense_test())
					h2n_log("bots: fight: %s roams toward an enemy (%s at %.2f %.2f %.2f): to %.2f %.2f %.2f, %.1f wu away\n", name,
						kind == LEAD_SEEN ? "seen" : kind == LEAD_HEARD ? "heard" : kind == LEAD_FAR ? "heard far off" : kind == LEAD_DOT ? "a tracker dot" : "it shot",
						at[0], at[1], at[2], goal[0], goal[1], goal[2], dist_xy2(p, goal));
				return best_k;
			}
		}
	}
	for (c = 0; c < 6; c++)
	{
		unsigned h = bot_hash(i, tick, 7 + c);
		float q[3], d, score;
		int k;
		if (goals && (h & 1)) { k = (int)((h >> 1) % (unsigned)goals); memcpy(q, bots_nav_goal(k, NULL, NULL), sizeof(q)); }
		else if (bots_nav_random_point(h >> 1, q) >= 0) k = -1;
		else continue;
		d = dist_xy2(p, q);
		score = d < 6.0f ? -10.0f + d : ((q[0] - p[0]) * f0 + (q[1] - p[1]) * f1) / d + (h >> 20) % 100 / 100.0f;
		if (score > best) { best = score; best_k = k; memcpy(goal, q, sizeof(q)); }
	}
	return best_k;
}
static void drive_nav(int i, bot_state *b, long t, long tick, const unsigned char *unit, bot_input *in, const char *name)
{
	const float *p = (const float *)(unit + 0x64);
	bot_visits *v = &g_visits[i];
	int goals = bots_nav_goal_count(), pass;
	nav_steer s;
	const char *why = NULL;
	if (!b->thumb) b->thumb = 0.91f + 0.085f * (bot_hash(i, 0, 11) % 1000) / 1000.0f;
	if (t < 15 || tick < b->idle_until || v->done) { b->walk[0] = b->walk[1] = 0; return; }   /* (settle after the spawn; a second after a goal given up) */
	if (g_drive == DRIVE_ROAM && (tick + i) % 15 == 0 && !b->link_on && !b->route.transit && !bots_nav_jumping(&b->route, tick) && b->fight_route != tick
		&& !b->obj_carry && (b->obj_kind == GOAL_NONE || b->obj_kind == GOAL_HOLD)   /* (objectives: not carrying, nor pressing on to it) */
		&& !(b->goal_set && b->goal_k == -8))                                          /* (vehicles: not on its way to one) */
	{	/* (phase 3) a weapon lying in its sight, of a kind it does not hold, while it holds one: it goes for it; one gone
		   (another took it) is left. (phase 4, the fight on) the fight's choice (bots_fight_pickup): a power weapon, a second gun
		   for the left hand, rounds, a better gun - switching weapons first when taking it would drop the better one */
		float at[3];
		int how = PICK_TAKE, first = 0;
		const char *pick_why = NULL;
		long w = bots_fight_on() ? bots_fight_pickup(i, tick, b->unit, name, 1, at, &how, &first, &pick_why)
			: weapons_held(unit) < 2 ? bots_sense_weapon(i, tick, b->unit, at) : -1;
		/* (one gone - taken by another - is left: with the fight on, once it sees its spot without it, as a player finds out) */
		if (b->weapon_goal && !(bots_fight_on() ? bots_fight_knows(i, b->weapon_goal) : bots_sense_weapon_lying(b->weapon_goal))) { b->weapon_goal = 0; b->goal_set = 0; b->routed = 0; }
		if (w != -1 && w != b->weapon_goal && !(w == b->weapon_tried && tick < b->weapon_tried_until) && bots_nav_area(at) >= 0)
		{
			if (g_trace || bots_sense_test()) h2n_log("bots: arms: %s sees a weapon lying %.1f wu away (%.2f %.2f %.2f) - goes for it\n", name, dist_xy2(p, at), at[0], at[1], at[2]);
			b->weapon_goal = w; memcpy(b->goal, at, sizeof(at));
			b->goal_k = -3; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
		}
		if (w == b->weapon_goal && w != -1) { b->weapon_how = how; b->weapon_first = first; }
	}
	if (b->weapon_goal && b->weapon_first && dist_xy2(p, b->goal) < 6.0f && tick >= b->arms_swap_next)
	{	/* (taking it drops the one in hand, the better: the other in hand first) */
		in->swap = 1; b->arms_swap_next = tick + 60; b->weapon_first = 0;
		if (g_trace || bots_sense_test()) h2n_log("bots: arms: %s switches weapons first: the one in hand is the better\n", name);
	}
	if (b->weapon_goal && dist_xy2(p, b->goal) < 1.0f && b->weapon_how == PICK_DUAL && bots_fight_on() && !bots_fight_pick_ok(b->weapon_goal))
	{	/* (on it, its rounds gone into its own gun of that kind: not worth a hand) */
		if (g_trace || bots_sense_test()) h2n_log("bots: arms: %s leaves the gun it went for: its rounds are gone (into its own)\n", name);
		b->weapon_tried = b->weapon_goal; b->weapon_tried_until = tick + 900; b->weapon_goal = 0; b->goal_set = 0; b->routed = 0;
	}
	if (b->weapon_goal && dist_xy2(p, b->goal) < 1.0f && b->weapon_how != PICK_WALK)
	{	/* (X held, the weapon its target; Y held for the left hand) */
		if (b->weapon_how == PICK_DUAL) in->pickup_left = 1; else in->pickup = 1;
		in->pickup_object = b->weapon_goal;
	}
	/* (a goal reached, or a route to plan again, carries on in the same tick: the bot never stands to think) */
	for (pass = 0; pass < 3; pass++)
	{
		if (!b->goal_set)
		{
			if (b->fight_route == tick) return;                 /* (the fight's goal over: the fight steps) */
			if (g_drive == DRIVE_LINKS)
			{
				int left;
				if (!link_pick(b, p, tick, &left))
				{
					v->done = 1;
					if (left) h2n_log("bots: nav: links: %s is through: no route from %.2f %.2f %.2f to any of the %d links left\n", name, p[0], p[1], p[2], left);
					else h2n_log("bots: nav: links: %s is through: no link left to try\n", name);
					return;
				}
				continue;
			}
			if (g_drive == DRIVE_VISIT && goals) b->goal_k = visit_goal(i, v->pos, goals);
			else if (g_drive == DRIVE_COVER && goals)
			{	/* (its share: every g_cover_n-th of the scattered order, from its rank) */
				int at = g_cover_rank[i] + v->pos * g_cover_n;
				if (at >= goals)
				{
					v->done = 1;
					h2n_log("bots: nav: %s is through its share of the goals: %d reached, %d failed\n", name, v->reached, v->failed);
					return;
				}
				b->goal_k = visit_goal(0, at, goals);
			}
			else if ((b->goal_k = roam_goal(i, tick, p, in->yaw, b->goal, name)) == -2) return;
			if (b->goal_k >= 0) memcpy(b->goal, bots_nav_goal(b->goal_k, NULL, NULL), sizeof(b->goal));
			b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
			v->active = b->goal_k + 1;
		}
		if (!b->link_on && dist_xy2(p, b->goal) < 0.5f && fabsf(p[2] - b->goal[2]) < 1.2f)
		{
			if (b->goal_k == -7) { objective_there(i, b, tick, p, in); return; }   /* (the objective's spot: onto it, or stands there) */
			nav_goal_over(i, b, name, tick, p, 1, NULL); continue;
		}
		if (!b->routed)
		{
			if (b->routes >= 6) { nav_goal_over(i, b, name, tick, p, 0, "lost its way (6 routes)"); return; }
			int ok = b->link_on ? bots_nav_route_link(p, g_links[b->link_on - 1], &b->route, tick, b->goal, &why)
				: bots_nav_route(p, b->goal, b->avoid, b->navoid, &b->route, tick, &why);
			if (!ok && !b->link_on && b->navoid && bots_nav_area(p) >= 0)
			{	/* (the links it got stuck on were the only ways on: try them again - its own avoid list never shuts a bot in) */
				b->navoid = 0;
				ok = bots_nav_route(p, b->goal, NULL, 0, &b->route, tick, &why);
			}
			if (!ok)
			{
				/* off the mesh: in the air (a jump, a fall) - it lands, or dies, before the goal is given up */
				if (bots_nav_area(p) < 0)
				{
					if (!b->off_since) b->off_since = tick;
					if (tick - b->off_since < 90) return;
					/* (not in h2r) off the mesh 3 s on, beyond reach of any area (a fall into a corner the mesh does not have,
					   Waterworks'): it wanders, as with no mesh, for up to 20 s, until a route is found again - standing, it failed
					   goal after goal there */
					if (why && !strcmp(why, "the bot is off the mesh") && tick - b->off_since < 600) { drive_wander(i, b, t, unit, in); return; }
				}
				if (b->link_on && b->routes == 0)
				{	/* (no way from here to it: back for another bot - a bot stranded off the mesh took every link nearest it and
					   failed them all, Beavercreek's; three in a row and it stops) */
					g_link_state[b->link_on - 1] = 0; b->link_on = 0; b->goal_set = 0;
					if (++b->link_strikes >= 3)
					{
						v->done = 1;
						h2n_log("bots: nav: links: %s is stranded at %.2f %.2f %.2f: no route from there to 3 links in a row (%s) - it stops, its links left to the others\n", name, p[0], p[1], p[2], why);
					}
					return;
				}
				nav_goal_over(i, b, name, tick, p, 0, why);
				return;
			}
			b->off_since = 0; b->link_strikes = 0;
			b->routed = 1; b->routes++;
			if (b->routes == 1) b->goal_length = b->route.length;
			{	/* (each route has its time: a longer way round after a lift that failed gets the longer time) */
				long until = tick + 300 + (long)(b->route.length * 27);
				if (until > b->deadline) b->deadline = until;
			}
			if (g_trace)
			{
				static char text[2400];
				bots_nav_route_text(&b->route, text, sizeof(text));
				h2n_log("bots: nav: trace: tick %ld: %s route %d from %.2f %.2f %.2f to %.2f %.2f %.2f (%d link(s) avoided): %s\n", tick, name, b->routes,
					p[0], p[1], p[2], b->goal[0], b->goal[1], b->goal[2], b->navoid, text);
			}
		}
		if (tick > b->deadline) { nav_goal_over(i, b, name, tick, p, 0, "out of time"); return; }
		bots_nav_steer(&b->route, p, tick, &s);
		if (s.transit_end)
			h2n_log("bots: nav: %s traversal %s from %.2f %.2f %.2f to %.2f %.2f %.2f: %s after %.1f s (at %.2f %.2f %.2f, top %+.2f)\n", name,
				bots_nav_kind_name(s.transit_kind), s.transit_from[0], s.transit_from[1], s.transit_from[2], s.transit_to[0], s.transit_to[1], s.transit_to[2],
				s.transit_end == 1 ? "landed" : s.transit_end == 2 ? "came down elsewhere" : "FAILED", s.transit_ticks / 30.0f, p[0], p[1], p[2], s.transit_top);
		if (b->link_on && dist_xy2(p, b->link_from) < 1.0f && fabsf(p[2] - b->link_from[2]) < 1.5f) b->link_near = 1;
		if (b->link_on && s.transit_end && bots_nav_transit_was(g_links[b->link_on - 1], &s))
		{
			link_over(b, name, tick, p, s.transit_end == 1 ? LINK_LANDED : s.transit_end == 2 ? LINK_ELSEWHERE : LINK_FAILED, NULL);
			if (tick < b->idle_until) return;
			continue;
		}
		if (b->link_on && s.replan && !s.transit_end)
		{	/* (a teleporter's trigger, bigger than its entry, met on the way to it: out at its receiver is taken - Waterworks') */
			float a[3], c[3];
			if (bots_nav_link_where(g_links[b->link_on - 1], a, c) == NAV_TELEPORTER && dist_xy2(p, c) < 1.5f && fabsf(p[2] - c[2]) < 1.5f)
			{
				link_over(b, name, tick, p, LINK_LANDED, "sent on by its trigger before its entry");
				continue;
			}
		}
		if (g_trace && (tick % 30 == 0 || s.replan || (g_trace >= 2 && (s.traversing || s.jump || s.crouch))))
		{
			const nav_waypoint *w = b->route.next < b->route.count ? &b->route.path[b->route.next] : NULL;
			h2n_log("bots: nav: trace: tick %ld: %s at %.2f %.2f %.2f: waypoint %d of %d (%s %.2f %.2f %.2f) dir %.2f %.2f pace %.2f%s%s%s%s\n", tick, name, p[0], p[1], p[2],
				b->route.next, b->route.count, w ? bots_nav_kind_name(w->kind) : "-", w ? w->at[0] : 0, w ? w->at[1] : 0, w ? w->at[2] : 0, s.dir[0], s.dir[1], s.pace,
				s.jump ? " jump" : "", s.crouch ? " crouch" : "", s.traversing ? " traversing" : "", s.replan ? (s.stuck ? " - REPLAN (stuck)" : " - REPLAN") : "");
		}
		if (s.replan)
		{
			if (b->route.next >= b->route.count)
			{	/* the route's end: the goal, or as near it as the mesh goes */
				float d = dist_xy2(p, b->goal);
				if (d < 1.5f && fabsf(p[2] - b->goal[2]) < 1.5f)
				{
					if (b->goal_k == -7) { objective_there(i, b, tick, p, in); return; }
					nav_goal_over(i, b, name, tick, p, 1, "as near as the mesh goes"); continue;
				}
			}
			if (s.transit_end == 3 && !s.stuck && (s.transit_kind == NAV_JUMP || s.transit_kind == NAV_DROP) && b->navoid < NAV_AVOID_MAX)
			{	/* (fell off a jump or a drop: not that way again for this goal - a bot fell off the same jump six times, Headlong's) */
				int link = bots_nav_transit_link(&b->route, &s), k, have = 0;
				for (k = 0; k < b->navoid; k++) have |= b->avoid[k] == link;
				if (link >= 0 && !have) b->avoid[b->navoid++] = link;
				bots_nav_link_failed(link);
			}
			if (s.stuck && b->navoid < NAV_AVOID_MAX)
			{
				int link = bots_nav_stuck_link(&b->route, p), k, have = 0;
				for (k = 0; k < b->navoid; k++) have |= b->avoid[k] == link;
				if (link >= 0 && !have) b->avoid[b->navoid++] = link;
				bots_nav_link_failed(link);
				if (!s.transit_end && !player_near(i, p, 1.5f)) bots_nav_blocked(&b->route, p, tick);
			}
			b->routed = 0;
			continue;                                           /* (a new route now) */
		}
		nav_give_way(i, p, &s, &b->route);
		nav_input(i, tick, b, &s, p, in);
		b->steered = tick;
		return;
	}
}

/* ---- test: each control in turn from the spawn, and what the unit did ---- */
enum { T_SETTLE, T_WALK, T_TURN, T_STRAFE_JUMP, T_CROUCH_WALK, T_FIRE, T_RELOAD, T_MELEE, T_GRENADE, T_SWAP, T_PHASES };
static const struct { long from; const char *name; } g_test[T_PHASES + 1] = {
	{ 0, "settle" }, { 30, "walk" }, { 120, "turn" }, { 150, "strafe and jump" }, { 210, "crouch walk" }, { 270, "fire" },
	{ 330, "reload" }, { 390, "melee" }, { 420, "grenade" }, { 450, "switch weapons" }, { 480, "" } };
#define TEST_CYCLE 480
static void test_begin(bot_state *b, int phase, const unsigned char *unit, const bot_input *in)
{
	const float *p = (const float *)(unit + 0x64);
	b->phase = phase;
	b->x0 = p[0]; b->y0 = p[1]; b->z0 = p[2]; b->top_z = p[2]; b->top_speed = 0; b->top_away = 0;
	b->facing0 = facing_yaw(unit); b->yaw0 = in->yaw;
	b->rounds0 = rounds_loaded(unit); b->reserve0 = rounds_reserve(unit); b->grenades0 = grenades(unit); b->slot0 = (signed char)unit[0x212];
}
static void test_end(const char *name, bot_state *b, const unsigned char *unit, const bot_input *in)
{
	float moved = b->top_away;
	char what[160];
	const char *verdict = "ok";
	switch (b->phase)
	{
	case T_WALK: case T_CROUCH_WALK:
		snprintf(what, sizeof(what), "got %.2f wu away, top speed %.3f wu a tick", moved, b->top_speed);
		if (moved < 0.3f && b->top_speed < 0.03f) verdict = "FAIL";
		break;
	case T_TURN:
	{
		float asked = angle_between(in->yaw, b->yaw0), did = angle_between(facing_yaw(unit), b->facing0);
		snprintf(what, sizeof(what), "asked %.0f degrees, the unit turned %.0f", asked * 180 / PI_F, did * 180 / PI_F);
		if (fabsf(did - asked) > 0.35f) verdict = "FAIL";
		break;
	}
	case T_STRAFE_JUMP:
		snprintf(what, sizeof(what), "moved %.2f wu sideways, rose %.2f wu", moved, b->top_z - b->z0);
		if (b->top_z - b->z0 < 0.25f) verdict = "FAIL";
		break;
	case T_FIRE:
		snprintf(what, sizeof(what), "rounds loaded %d -> %d", b->rounds0, rounds_loaded(unit));
		if (b->rounds0 > 0 && rounds_loaded(unit) >= b->rounds0) verdict = "FAIL";
		if (b->rounds0 <= 0) verdict = "skipped (no rounds)";
		break;
	case T_RELOAD:
		snprintf(what, sizeof(what), "rounds loaded %d -> %d, reserve %d -> %d", b->rounds0, rounds_loaded(unit), b->reserve0, rounds_reserve(unit));
		if (b->reserve0 <= 0) verdict = "skipped (no reserve)";
		else if (rounds_loaded(unit) <= b->rounds0) verdict = "FAIL";
		break;
	case T_MELEE:
		snprintf(what, sizeof(what), "pressed (nothing to measure)");
		break;
	case T_GRENADE:
		snprintf(what, sizeof(what), "grenades %d -> %d", b->grenades0, grenades(unit));
		if (b->grenades0 <= 0) verdict = "skipped (none)";
		else if (grenades(unit) >= b->grenades0) verdict = "FAIL";
		break;
	case T_SWAP:
		snprintf(what, sizeof(what), "held slot %d -> %d (%d weapons)", b->slot0, (signed char)unit[0x212], weapons_held(unit));
		if (weapons_held(unit) < 2) verdict = "skipped (one weapon)";
		else if ((signed char)unit[0x212] == b->slot0) verdict = "FAIL";
		break;
	default:
		return;
	}
	h2n_log("bots: drive: %s %s: %s - %s\n", name, g_test[b->phase].name, what, verdict);
}
static void drive_test(bot_state *b, long t, const unsigned char *unit, bot_input *in, const char *name)
{
	long c = t % TEST_CYCLE, at;
	int phase = 0;
	const float *p = (const float *)(unit + 0x64);
	float step = sqrtf((p[0] - b->x) * (p[0] - b->x) + (p[1] - b->y) * (p[1] - b->y));
	while (phase + 1 < T_PHASES && c >= g_test[phase + 1].from) phase++;
	if (phase != b->phase || c == 0)
	{
		if (c != 0 || t != 0) test_end(name, b, unit, in);
		test_begin(b, phase, unit, in);
	}
	if (p[2] > b->top_z) b->top_z = p[2];
	{ float away = sqrtf((p[0] - b->x0) * (p[0] - b->x0) + (p[1] - b->y0) * (p[1] - b->y0)); if (away > b->top_away) b->top_away = away; }
	if (step > b->top_speed) b->top_speed = step;
	at = c - g_test[phase].from;
	switch (phase)
	{
	case T_WALK: in->forward = at < 45 ? 1.0f : -1.0f; break;                      /* (forward, then back: one way is open) */
	case T_TURN: in->yaw = angle_wrap(in->yaw - (PI_F / 2) / 30); break;         /* (90 degrees to the right over the phase) */
	case T_STRAFE_JUMP: in->left = 1; in->jump = (at < 5) || (at >= 30 && at < 35); break;
	case T_CROUCH_WALK: in->forward = at < 30 ? 1.0f : -1.0f; in->crouch = 1; break;
	case T_FIRE: in->pitch = 0; in->fire = 1; break;
	case T_RELOAD: in->reload = at < 5; break;
	case T_MELEE: in->melee = at < 5; break;
	case T_GRENADE: in->pitch = 0.3f; in->grenade = at < 5; break;
	case T_SWAP: in->swap = at == 0; break;
	}
}

/* ---- each tick: the bots' actions into the update, then the game's own ---- */
int __cdecl h2n_bots_done(void) { return g_cover_over; }
static void bots_fill_actions(unsigned char *update)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	DWORD *bitmap, time = *(DWORD *)0x510C54u;
	long high, size, i, tick;
	int nav;
	if (!pool || !time || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48))) return;
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	tick = *(long *)(time + 8);
	{
		static long last_tick = -1;
		if (tick < last_tick) { memset(g_visits, 0, sizeof(g_visits)); g_cover_over = 0; g_nlinks = -1; }   /* (a new game) */
		last_tick = tick;
	}
	bots_sense_tick(tick, update);
	bots_fight_tick(tick);
	bots_goal_tick(tick);
	bots_vehicle_tick(tick);
	nav = (g_drive == DRIVE_ROAM || TESTING_GOALS || g_drive == DRIVE_LINKS) && bots_nav_map();
	if (g_drive == DRIVE_LINKS && nav)
	{
		int n = 0, done = 0, busy = 0, k, r;
		if (g_nlinks < 0)
		{
			int count[NAV_KINDS] = { 0 };
			char text[256];
			size_t at = 0;
			const char *only = getenv("H2N_BOTS_LINKS_ONLY");
			g_nlinks = bots_nav_links_of(g_links_mask, g_links, LINKS_MAX);
			if (only && *only)
			{	/* (H2N_BOTS_LINKS_ONLY=2440,2442: just those links - a failure tried again) */
				int w = 0, j;
				for (k = 0; k < g_nlinks; k++)
				{
					const char *at = only;
					for (j = 0; *at; )
					{
						if (atoi(at) == g_links[k]) { j = 1; break; }
						while (*at && *at != ',') at++;
						if (*at) at++;
					}
					if (j) g_links[w++] = g_links[k];
				}
				g_nlinks = w;
			}
			memset(g_link_state, 0, sizeof(g_link_state)); memset(g_link_tally, 0, sizeof(g_link_tally));
			for (k = 0; k < g_nlinks; k++) { float a[3], c[3]; int kind = bots_nav_link_where(g_links[k], a, c); if (kind >= 0) count[kind]++; }
			text[0] = 0;
			for (k = 0; k < NAV_KINDS; k++) if (count[k] && at < sizeof(text)) at += snprintf(text + at, sizeof(text) - at, "%s%s %d", at ? ", " : "", bots_nav_kind_name(k), count[k]);
			h2n_log("bots: nav: links: %d links to try on %s: %s\n", g_nlinks, bots_nav_map_name(), text);
		}
		for (i = 0; i < high && i < 16; i++)
			if ((bitmap[i >> 5] & (1u << (i & 31))) && h2n_bots_is_bot_player(data + size * i)) { n++; done += g_visits[i].done; }
		for (k = 0; k < g_nlinks; k++) busy += g_link_state[k] == 1;
		if (n && done == n && !busy && !g_cover_over)
		{
			int total[LINK_RESULTS] = { 0 };
			for (k = 0; k < g_nlinks; k++)
				if (!g_link_state[k])
				{	/* (no bot had a route to it: behind a link given up) */
					float a[3], c[3];
					int kind = bots_nav_link_where(g_links[k], a, c);
					g_link_state[k] = 2;
					if (kind >= 0) g_link_tally[kind][LINK_UNREACHED]++;
					h2n_log("bots: nav: links: (none): %s %d from %.2f %.2f %.2f to %.2f %.2f %.2f: %s after 0.0 s - no bot had a route to it (at %.2f %.2f %.2f)\n", bots_nav_kind_name(kind), g_links[k],
						a[0], a[1], a[2], c[0], c[1], c[2], k_link_results[LINK_UNREACHED], a[0], a[1], a[2]);
				}
			for (k = 0; k < NAV_KINDS; k++)
			{
				int *t = g_link_tally[k], all = 0;
				for (r = 0; r < LINK_RESULTS; r++) { all += t[r]; total[r] += t[r]; }
				if (all) h2n_log("bots: nav: links: %s: %d of %d landed, %d came down elsewhere, %d failed, %d never got to it, %d unseen\n",
					bots_nav_kind_name(k), t[LINK_LANDED], all, t[LINK_ELSEWHERE], t[LINK_FAILED], t[LINK_UNREACHED], t[LINK_UNSEEN]);
			}
			h2n_log("bots: nav: links: every link tried: %d links, %d landed, %d came down elsewhere, %d failed, %d never got to it, %d unseen\n",
				g_nlinks, total[LINK_LANDED], total[LINK_ELSEWHERE], total[LINK_FAILED], total[LINK_UNREACHED], total[LINK_UNSEEN]);
			g_cover_over = 1;
		}
	}
	if (g_drive == DRIVE_COVER)
	{
		int n = 0, done = 0, reached = 0, failed = 0;
		for (i = 0; i < high && i < 16; i++)
			if ((bitmap[i >> 5] & (1u << (i & 31))) && h2n_bots_is_bot_player(data + size * i))
			{
				g_cover_rank[i] = n++;
				done += g_visits[i].done; reached += g_visits[i].reached; failed += g_visits[i].failed;
			}
		g_cover_n = n ? n : 1;
		if (n && done == n && !g_cover_over)
		{
			h2n_log("bots: nav: cover: every goal tried: %d goals, %d reached, %d failed\n", bots_nav_goal_count(), reached, failed);
			g_cover_over = 1;
		}
	}
	for (i = 0; i < high && i < 16; i++)
	{
		unsigned char *player = data + size * i, *unit;
		bot_state *b = &g_bot[i];
		bot_input in;
		fight_io fio;
		bot_goal og;
		vehicle_io vio;
		long unit_index;
		char name[17];
		int k, fighting, routed, dodge = 0, dodge_jump = 0;
		float dodge_step[2] = { 0, 0 };
		if (!(bitmap[i >> 5] & (1u << (i & 31))) || !h2n_bots_is_bot_player(player)) continue;
		unit_index = *(long *)(player + 0x2c);
		for (k = 0; k < 16 && ((const wchar_t *)(player + 0x44))[k]; k++) name[k] = (char)((const wchar_t *)(player + 0x44))[k];
		name[k] = 0;
		if (unit_index == -1 || !(unit = object_get(unit_index))) { if (b->unit != -1) { nav_died((int)i, b, name, tick); bots_fight_died((int)i, tick, name); bots_vehicle_died((int)i, tick, name); } b->unit = -1; continue; }
		if (b->unit != unit_index || tick < b->spawned)
		{	/* a new unit (spawned): look where it faces, nothing held */
			const float *f = (const float *)(unit + 0x168), *p = (const float *)(unit + 0x64);
			if (tick >= b->spawned) { nav_died((int)i, b, name, tick); bots_fight_died((int)i, tick, name); bots_vehicle_died((int)i, tick, name); }
			memset(b, 0, sizeof(*b));
			b->unit = unit_index; b->spawned = tick; b->fight_route = b->steered = -1; b->last_left = -1;
			b->yaw = facing_yaw(unit); b->pitch = atan2f(f[2], sqrtf(f[0] * f[0] + f[1] * f[1]));
			b->weapons = *(const unsigned long *)(unit + 0x214);
			b->x = p[0]; b->y = p[1]; b->z = p[2];
		}
		memset(&in, 0, sizeof(in));
		in.yaw = b->yaw; in.pitch = b->pitch;
		bots_sense_bot((int)i, tick, unit_index, b->yaw, b->pitch, name);
		/* (objectives) what the objective asks of it (none: it plays as in Slayer; ways there that failed: as in Slayer 10 s) */
		memset(&og, 0, sizeof(og)); og.prefer = -1;
		if (bots_fight_on() && g_drive == DRIVE_ROAM && nav && bots_goal_game())
		{
			bots_goal_bot((int)i, tick, unit_index, name, &og);
			if (tick < b->obj_block_until && !og.carrying) og.kind = GOAL_NONE;
		}
		b->obj_kind = og.kind; b->obj_carry = og.carrying;
		if (og.carrying) { b->weapon_goal = 0; b->pickup_until = 0; if (b->goal_k == -3) b->goal_set = 0; }
		if (og.kind == GOAL_NONE && b->goal_set && b->goal_k == -7) { b->goal_set = 0; b->routed = 0; }
		if (og.kind == GOAL_NONE) b->obj_stand = 0;
		memset(&vio, 0, sizeof(vio));
		if (bots_vehicle_on() && nav && g_drive == DRIVE_ROAM && bots_vehicle_riding(unit_index))
		{	/* (phase 5) riding: the vehicle's controls (bots_vehicle.c) - no fight, no route, no weapons lying about */
			vio.yaw = b->yaw; vio.pitch = b->pitch; vio.busy = og.kind != GOAL_NONE;
			bots_vehicle_bot((int)i, tick, unit_index, name, &vio);
			in.yaw = vio.yaw; in.pitch = vio.pitch; in.forward = vio.forward; in.left = vio.left; in.fire = vio.fire; in.pickup = vio.exit;
			if (vio.shoots && !vio.exit && bots_fight_on())
			{	/* (a gunner, a passenger: the fight's eyes and triggers, seated - never a reload: X in a seat is out) */
				memset(&fio, 0, sizeof(fio));
				fio.yaw = vio.yaw; fio.pitch = vio.pitch; fio.seated = 1; fio.gun = vio.gun; fio.prefer = og.prefer;
				if (bots_fight_bot((int)i, tick, unit_index, name, &fio) && fio.aim) { in.yaw = fio.yaw; in.pitch = fio.pitch; }
				in.fire = fio.fire; in.fire_left = fio.fire_left; in.zoom = fio.zoom;
				in.assist_target = fio.assist_target; in.assist_player = fio.assist_player; in.assist_score = fio.assist_score; in.assist_score2 = fio.assist_score2; in.assist_marker = fio.assist_marker;
				bots_vehicle_crew_fire((int)i, in.fire > 0.5f || in.fire_left > 0.5f);
			}
			if (in.fire > 0.5f) bots_sense_fired((int)i, tick);   /* (heard, as on foot: a driver's gun, a crew's) */
			b->goal_set = 0; b->routed = 0; b->weapon_goal = 0; b->pickup_until = 0; b->obj_stand = 0; b->link_on = 0; b->walk[0] = b->walk[1] = 0;
			b->yaw = in.yaw; b->pitch = in.pitch; b->x = vio.at[0]; b->y = vio.at[1]; b->z = vio.at[2];
			action_make(update + 0xc + i * ACTION_SIZE, b, &in, unit);
			*(DWORD *)(update + 8) |= 1u << i;
			continue;
		}
		fighting = 0;
		memset(&fio, 0, sizeof(fio));
		if (bots_fight_on() && (g_drive == DRIVE_ROAM || g_drive == DRIVE_WANDER))
		{	/* (phase 4) the fight first: it may take the feet (the route waits, planned again after), the eyes and the hands */
			memset(&fio, 0, sizeof(fio));
			fio.yaw = b->yaw; fio.pitch = b->pitch; fio.transit = b->route.transit || b->link_on || bots_nav_jumping(&b->route, tick); fio.arms_busy = b->weapon_goal != 0;   /* (a jump under way keeps to the route: one the fight stopped short fell) */
			fio.carry = og.carrying; fio.prefer = og.prefer; fio.press = og.kind != GOAL_NONE && og.press;
			fio.zone_r = og.zone_r > 0 ? og.zone_r : og.radius; memcpy(fio.zone_at, og.at, sizeof(fio.zone_at)); memcpy(fio.press_at, og.at, sizeof(fio.press_at));
			fio.zone = og.kind == GOAL_HOLD && og.zone && fio.zone_r >= 1.0f;
			fighting = bots_fight_bot((int)i, tick, unit_index, name, &fio);
			if (fio.hunt && nav && g_drive == DRIVE_ROAM && !b->weapon_goal && og.kind == GOAL_NONE && bots_nav_area(fio.hunt_at) >= 0)
			{	/* (an enemy out of sight: where it was last seen is its goal) */
				if (g_trace || bots_sense_test()) h2n_log("bots: fight: %s hunts: goes where an enemy was last seen (%.2f %.2f %.2f)\n", name, fio.hunt_at[0], fio.hunt_at[1], fio.hunt_at[2]);
				memcpy(b->goal, fio.hunt_at, sizeof(b->goal));
				b->goal_k = -4; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
			}
		}
		routed = 0;
		if (fighting && fio.route && nav && g_drive == DRIVE_ROAM && tick >= b->fight_block && bots_nav_area(fio.route_to) >= 0)
		{	/* (the fight's feet by route: its goal the enemy, or its retreat spot - moved with the enemy at most each half second; none
			   changed on a traversal) */
			int kind = fio.route == 2 ? -6 : -5;
			if (!fio.transit && (!b->goal_set || b->goal_k != kind || (dist_xy2(b->goal, fio.route_to) > 2.5f && tick >= b->fight_goal_next)))
			{
				if (g_trace && (!b->goal_set || b->goal_k != kind))
					h2n_log("bots: fight: %s %s by route: to %.2f %.2f %.2f\n", name, kind == -5 ? "closes in" : "retreats", fio.route_to[0], fio.route_to[1], fio.route_to[2]);
				memcpy(b->goal, fio.route_to, sizeof(b->goal));
				b->goal_k = kind; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
				b->weapon_goal = 0; b->fight_goal_next = tick + 15;
			}
			b->fight_route = tick; routed = 1;
		}
		else if (b->goal_set && (b->goal_k == -5 || b->goal_k == -6) && !fio.transit) { b->goal_set = 0; b->routed = 0; }   /* (the fight's route over) */
		if (og.kind != GOAL_NONE && !routed && !fio.transit && !b->link_on) objective_goal((int)i, b, tick, (const float *)(unit + 0x64), &og, name);
		if (bots_vehicle_on() && nav && g_drive == DRIVE_ROAM)
		{	/* (phase 5) on foot: a vehicle to take - to the spot by its door by route (goal_k -8), then onto it by itself */
			vio.yaw = b->yaw; vio.pitch = b->pitch; vio.calm = !fighting && !routed;
			vio.busy = og.kind != GOAL_NONE || og.carrying || fio.transit || b->link_on || (b->goal_set && b->goal_k == -3) || tick < b->pickup_until;
			bots_vehicle_bot((int)i, tick, unit_index, name, &vio);
			if (vio.go && (!b->goal_set || b->goal_k != -8 || dist_xy2(b->goal, vio.goal) > 1.0f))
			{
				memcpy(b->goal, vio.goal, sizeof(b->goal));
				b->goal_k = -8; b->goal_set = 1; b->goal_since = tick; b->routes = 0; b->navoid = 0; b->routed = 0; b->goal_length = 0; b->deadline = 0;
			}
			else if (!vio.go && b->goal_set && b->goal_k == -8) { b->goal_set = 0; b->routed = 0; }
		}
		dodge = 0;
		if (bots_vehicle_on() && bots_fight_on() && nav && g_drive == DRIVE_ROAM && (!vio.at_door || vio.boarding) && !fio.transit && !b->link_on && !og.carrying)
			dodge = bots_vehicle_dodge((int)i, tick, unit_index, dodge_step, &dodge_jump);   /* (fighting vehicles: a vehicle coming at it - out of its way; boarding one too, its seat beside the path) */
		if ((fighting && fio.move && !routed && !vio.at_door) || dodge) { b->fought = 1; b->walk[0] = b->walk[1] = 0; }   /* (by a vehicle's door: the door's steps) */
		else
		{
			if (b->fought) { b->fought = 0; b->routed = 0; b->deadline = 0; }   /* (after a fight: a new route from where it is) */
			if (vio.at_door)
			{	/* (vehicles) by its door: onto the spot, eyes on the seat's marker, X held on the seat the game offers */
				float c, sn;
				look_at(&in, bots_sense_eye((int)i), vio.look, bots_sense_turn_rate());
				c = cosf(in.yaw); sn = sinf(in.yaw);
				in.forward = vio.step[0] * c + vio.step[1] * sn; in.left = vio.step[1] * c - vio.step[0] * sn;
				b->walk[0] = vio.step[0]; b->walk[1] = vio.step[1]; b->steered = tick;
				if (b->goal_set && b->goal_k == -8) { b->goal_set = 0; b->routed = 0; }
				if (vio.press && vio.priority == 8) { in.flip = 1; in.pickup_object = vio.target; in.target_priority = 8; }   /* (turning it over: X tapped) */
				else if (vio.press) { in.pickup = 1; in.pickup_object = vio.target; in.target_seat = vio.seat; in.target_priority = vio.priority; }
			}
			else if (nav && b->obj_stand && og.kind != GOAL_NONE && !routed && tick - b->spawned >= 15) stand_look((int)i, b, tick, &in, NULL);   /* (objectives: it stands there) */
			else if (nav) drive_nav((int)i, b, tick - b->spawned, tick, unit, &in, name);
			else if (g_drive == DRIVE_WANDER || g_drive == DRIVE_ROAM || TESTING_GOALS || g_drive == DRIVE_LINKS) drive_wander((int)i, b, tick - b->spawned, unit, &in);
			else if (g_drive == DRIVE_TEST) drive_test(b, tick - b->spawned, unit, &in, name);
			if (routed && b->steered != tick) { routed = 0; in.forward = in.left = 0; in.jump = in.crouch = 0; b->fought = 1; }   /* (no route steered: the fight's own step) */
			if (routed) bots_fight_note(0);
		}
		if (bots_fight_on() && (g_drive == DRIVE_ROAM || g_drive == DRIVE_WANDER))
		{
			float want[2], c, sn;
			c = cosf(in.yaw); sn = sinf(in.yaw);
			want[0] = in.forward * c - in.left * sn; want[1] = in.forward * sn + in.left * c;   /* (the drive's throttle, world XY) */
			if (fighting && fio.move && !routed && !vio.at_door) { want[0] = fio.step[0]; want[1] = fio.step[1]; in.jump = fio.jump; in.crouch = fio.crouch; }
			if (dodge) { want[0] = dodge_step[0]; want[1] = dodge_step[1]; in.jump = dodge_jump; in.crouch = 0; }
			if (fio.aim && !vio.at_door) { in.yaw = fio.yaw; in.pitch = fio.pitch; }
			c = cosf(in.yaw); sn = sinf(in.yaw);
			in.forward = want[0] * c + want[1] * sn; in.left = want[1] * c - want[0] * sn;
			if (fio.fire > in.fire) in.fire = fio.fire;
			in.fire_left = fio.fire_left;
			in.assist_target = fio.assist_target; in.assist_player = fio.assist_player; in.assist_score = fio.assist_score; in.assist_score2 = fio.assist_score2; in.assist_marker = fio.assist_marker;
			if (fio.drop_left) b->drop_until = tick + 3;   /* (Y down a moment, as a press) */
			in.melee |= fio.melee; in.grenade |= fio.grenade; in.reload |= fio.reload; in.swap |= fio.swap; in.zoom = fio.zoom;
		}
		if (bots_sense_test() == 2 && nav && !bots_fight_on())
		{	/* (the sense test's shooter, not phase 4: bursts at whom it noticed, once its aim is within 3 degrees) */
			float at[3];
			if (bots_sense_target((int)i, tick, at) >= 0)
			{
				const float *eye = bots_sense_eye((int)i);
				float dx = at[0] - eye[0], dy = at[1] - eye[1], dz = at[2] - eye[2];
				float off = fabsf(angle_between(angle_wrap(atan2f(dy, dx)), in.yaw)) + fabsf(atan2f(dz, sqrtf(dx * dx + dy * dy)) - in.pitch);
				if (off < 0.05f && (tick - b->spawned) % 45 < 12) in.fire = 1;
			}
		}
		if (in.fire > 0.5f) bots_sense_fired((int)i, tick);
		if (tick < b->pickup_until && !in.target_priority && !(b->weapon_how == PICK_DUAL && bots_fight_on() && !bots_fight_pick_ok(b->pickup_object)))
		{ if (b->weapon_how == PICK_DUAL) in.pickup_left = 1; else in.pickup = 1; in.pickup_object = b->pickup_object; }
		if (og.take && !og.carrying && !in.target_priority && !(fighting && fio.foe_d > 0 && fio.foe_d < 10.0f))
		{	/* (objectives) the item in reach: X held on it, as the game offers it (priority 7) - not while it fights an enemy it sees
			   within 10: it cannot shoot with the item in hand, so the enemy first */
			const float *p = (const float *)(unit + 0x64);
			if (dist_xy2(p, og.at) < 1.0f && fabsf(p[2] - og.at[2]) < 1.0f) { in.pickup = 1; in.pickup_left = 0; in.pickup_object = og.take; in.pickup_special = 1; bots_goal_note(0); }
		}
		{	/* (phase 3) its weapons: each one picked up logged; (the sense test) a switch tried once it holds two */
			long held[4];
			int s, changed = 0;
			for (s = 0; s < 4; s++) { held[s] = *(const long *)(unit + 0x218 + s * 4); changed |= held[s] != b->held[s]; }
			if (changed && b->arms_seen)
				h2n_log("bots: arms: %s now holds %d weapon%s (slot %d in hand)\n", name, weapons_held(unit), weapons_held(unit) == 1 ? "" : "s", (signed char)unit[0x212]);
			memcpy(b->held, held, sizeof(held)); b->arms_seen = 1;
			if (bots_sense_test() && weapons_held(unit) >= 2 && !b->swap_tried) { b->swap_tried = 1; b->swap_at = tick + 30; b->swap_from = (signed char)unit[0x212]; }
			if (b->swap_tried && tick == b->swap_at) in.swap = 1;
			if (b->swap_tried && tick == b->swap_at + 45)
				h2n_log("bots: arms: %s switched weapons: slot %d -> %d - %s\n", name, b->swap_from, (signed char)unit[0x212], (signed char)unit[0x212] != b->swap_from ? "ok" : "FAIL");
		}
		b->yaw = in.yaw; b->pitch = in.pitch;
		{ const float *p = (const float *)(unit + 0x64); b->x = p[0]; b->y = p[1]; b->z = p[2]; }
		in.drop_left = tick < b->drop_until && (signed char)unit[0x213] >= 0;
		if (bots_fight_on())
		{	/* (arms, the log) a left-hand gun gone, and what the bot had asked the tick before (f fire, l left trigger, m melee, g
			   grenade, r reload, s switch, x X held, y Y held, d the left gun dropped, z zoom, c crouch, j jump) */
			signed char left = (signed char)unit[0x213];
			if (b->last_left >= 0 && left < 0 && tick > b->spawned + 1)
			{
				char asked[160]; int n = 0, k, t;
				for (t = 9; t >= 0; t--)
				{
					int a = b->last_asked[(tick - 1 - t + 100000) % 10];
					for (k = 0; k < 12; k++) if (a & (1 << k)) asked[n++] = "flmgrsxydzcj"[k];
					asked[n++] = t ? '.' : 0;
				}
				h2n_log("bots: arms: %s's left gun gone (slot %d: %s) - it had asked, the last 10 ticks: %s\n", name, b->last_left,
					bots_sense_weapon_lying(b->last_left_object) ? "lying on the ground" : "not lying about", asked);
			}
			b->last_left = left; b->last_left_object = left >= 0 ? *(const long *)(unit + 0x218 + left * 4) : -1;
			b->last_asked[tick % 10] = (in.fire > 0.5f) | (in.fire_left > 0.5f) << 1 | in.melee << 2 | in.grenade << 3 | in.reload << 4 | in.swap << 5
				| in.pickup << 6 | in.pickup_left << 7 | in.drop_left << 8 | in.zoom << 9 | in.crouch << 10 | in.jump << 11;
		}
		if (g_falllog)
		{	/* (H2N_BOTS_FALLLOG=1: each bot's last 3 s, logged once it falls fast) */
			fall_rec *r = &g_fall[i][tick % FALL_TICKS];
			const float *p = (const float *)(unit + 0x64), *v = (const float *)(unit + 0x88);
			const nav_waypoint *w = b->route.next < b->route.count ? &b->route.path[b->route.next] : NULL;
			r->tick = tick; memcpy(r->p, p, sizeof(r->p)); memcpy(r->v, v, sizeof(r->v));
			r->fwd = in.forward; r->left = in.left; r->yaw = in.yaw; r->area = bots_nav_area(p);
			r->mode = (fighting ? 1 : 0) | (fio.move ? 2 : 0) | (routed ? 4 : 0) | (in.jump ? 8 : 0) | (in.crouch ? 16 : 0) | (b->route.transit ? 32 : 0);
			r->goal_k = b->goal_set ? b->goal_k : 99; r->wk = w ? w->kind : -1; r->side_left = b->route.side_left; r->unstick = b->route.unstick; r->still = tick - b->route.best_tick;
			if (w) memcpy(r->w, w->at, sizeof(r->w)); else r->w[0] = r->w[1] = r->w[2] = 0;
			if (v[2] < -6.0f && !g_fall_logged[i] && tick > b->spawned + 5)
			{
				long t;
				g_fall_logged[i] = 1;
				h2n_log("bots: fall: %s falls fast at %.2f %.2f %.2f (tick %ld); its last %d ticks:\n", name, p[0], p[1], p[2], tick, FALL_TICKS);
				for (t = tick - FALL_TICKS + 1; t <= tick; t++)
				{
					const fall_rec *q = &g_fall[i][t % FALL_TICKS];
					if (q->tick != t) continue;
					h2n_log("bots: fall:   %ld %.2f %.2f %.2f v %.2f %.2f %.2f in %.2f %.2f yaw %.2f area %d mode %s%s%s%s%s%s goal %d wp %d %.2f %.2f %.2f side %d unstick %d still %ld\n", t,
						q->p[0], q->p[1], q->p[2], q->v[0], q->v[1], q->v[2], q->fwd, q->left, q->yaw, q->area,
						q->mode & 1 ? "F" : "-", q->mode & 2 ? "M" : "-", q->mode & 4 ? "R" : "-", q->mode & 8 ? "J" : "-", q->mode & 16 ? "C" : "-", q->mode & 32 ? "T" : "-",
						q->goal_k, q->wk, q->w[0], q->w[1], q->w[2], q->side_left, q->unstick, q->still);
				}
			}
			if (v[2] > -1.0f) g_fall_logged[i] = 0;
		}
		action_make(update + 0xc + i * ACTION_SIZE, b, &in, unit);
		*(DWORD *)(update + 8) |= 1u << i;
	}
}
/* (input.c block_take: the update before simulation_apply_tick_update, where a recording takes each tick's state and a
   replay lays the recorded one over the game's) the bots' actions filled in there, so a recording - a film - keeps them
   and its replay plays the recorded ones whatever the bots' code does now; players_update then leaves them be. Without
   block_take (no recording, no replay) they are filled in players_update below. */
static const unsigned char *g_filled;
void __cdecl h2n_bots_block(unsigned char *update)
{
	g_filled = NULL;
	if (update && g_drive && h2n_bots_running()) { bots_fill_actions(update); g_filled = update; }
}
static void __attribute__((stdcall)) bots_players_update(const unsigned char *update)
{
	if (update && update != g_filled && g_drive && h2n_bots_running()) bots_fill_actions((unsigned char *)update);
	g_filled = NULL;
	game_players_update(update);
}

void h2n_bots_control_install(void)
{
	const char *drive = getenv("H2N_BOTS_DRIVE");
	g_trace = h2n_env_int("H2N_BOTS_NAV_TRACE", 0);
	g_falllog = h2n_env_int("H2N_BOTS_FALLLOG", 0);
	static const char *const names[] = { "stand", "wander", "test", "roam (routes over the map's navigation mesh; wander without one)", "visit (the navigation test: every player start and weapon spawn in turn)",
		"cover (the whole navigation test: every goal once, shared out; the game stops when all are tried)",
		"links (the links test: every jump, crouch jump, lift, teleporter, elevator and long drop taken once, nearest first; the game stops when all are tried)" };
	g_drive = !drive || !*drive || !_stricmp(drive, "roam") ? DRIVE_ROAM : !_stricmp(drive, "visit") ? DRIVE_VISIT : !_stricmp(drive, "cover") ? DRIVE_COVER : !_stricmp(drive, "links") ? DRIVE_LINKS
		: !_stricmp(drive, "wander") ? DRIVE_WANDER : !_stricmp(drive, "test") ? DRIVE_TEST : DRIVE_STAND;
	if (!g_drive) { h2n_log("bots: no controls (H2N_BOTS_DRIVE=%s): the bots stand where they spawn\n", drive); return; }
	bots_sense_install();
	bots_fight_install();
	bots_goal_install();
	bots_vehicle_install();
	if (g_drive == DRIVE_LINKS)
	{
		const char *kinds = getenv("H2N_BOTS_LINKS");
		int k;
		g_links_mask = 0;
		for (k = 1; k < NAV_KINDS; k++)
		{
			const char *name = bots_nav_kind_name(k), *at;
			size_t l = strlen(name);
			if (!kinds || !*kinds) { if (k != NAV_DROP) g_links_mask |= 1u << k; continue; }
			if (!_stricmp(kinds, "all")) { g_links_mask |= 1u << k; continue; }
			for (at = kinds; *at; )
			{	/* (a comma list of kinds: \"crouch jump\" or its first word) */
				const char *end = strchr(at, ',');
				size_t n = end ? (size_t)(end - at) : strlen(at);
				if (n && ((n == l && !_strnicmp(at, name, n)) || (n < l && name[n] == ' ' && !_strnicmp(at, name, n)))) g_links_mask |= 1u << k;
				at += n + (end ? 1 : 0);
			}
		}
	}
	if (!h2n_bots_redirect((BYTE *)game_loop_tick_code, 0x300, (void *)game_players_update, (void *)bots_players_update))
	{ h2n_log("bots: WARNING: players_update_spawns_and_actions' call not found in game_loop_tick - the bots have no controls\n"); g_drive = 0; return; }
	h2n_log("bots: their controls each tick: %s (H2N_BOTS_DRIVE)\n", names[g_drive]);
}

/* bots_fight.c - the bots' fight (bots, phase 4): what a bot does about an enemy it has noticed (bots_sense.c) - aims,
 * fires its weapon as the weapon wants, strikes close up, throws grenades, moves as a player moves in a fight - and
 * what it does when the enemy is gone (goes where it was last seen, reloads, takes out its better weapon), and which weapons
 * lying about it goes for - those it sees and those it remembers seeing (a minute, until it sees the spot empty).
 *
 * The rules and their numbers by skill are OpenCE's (port/linux/game/bots_combat.c and bots.c, Halo 1 bots tuned in bot
 * games against players): the aim's error on a new target that settles while it stays in sight, a floor to the error at
 * range, a lead by the projectile's flight, bursts and pauses, strafes, halts, jumps and crouches of the skill's rhythm, a
 * blow when near, grenades at middle range, a retreat when losing (by route, to a spot away from the enemy), a run in to
 * finish a won fight. Closing in goes by the map's routes (bots_control.c's drive) when the enemy is on another level, the
 * straight way is no floor or is walled, or the bot is stuck; a strafe turns along a wall or round a corner or crate it
 * would meet. How each weapon is
 * used is read from the weapon's own tag as h2r reads it (crates/live/bots/src/arms.rs: the trigger's behaviour at weap
 * +0x2c8 / +6, the zoom levels at +0x1fe, the aim assist's reach at +0x20c/+0x214, the magazine at +0x2c0, the first
 * barrel at +0x2d0 - its rate at +8, pellets at +0x6a, projectile at +0x90 whose speed is proj +0x17c): a blade, a
 * scatter gun, a spray gun, a precise one, a sniper rifle or a blast weapon, each with the distances it is good at.
 *
 * Switches: H2N_BOTS_FIGHT=0 no fight (the phase 3 bots: they see, and do nothing about it); H2N_BOTS_FIGHT_LOG=1 each
 * fight's start and end in the log; H2N_BOTS_AIM_ASSIST=0 no aim assist sent (a player's control finds it for the player: the sword lunges, the charged
 * plasma bolt follows the target; the game's bend of a shot toward it made no measured difference to the bots');
 * H2N_BOTS_TEST_PLASMA=1 the plasma pistol gone for as a power weapon, to test its charge. The skill is the senses' (H2N_BOTS_SKILL). */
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
int h2n_bots_is_bot_player(const unsigned char *player);

extern long __attribute__((fastcall)) game_player_score(unsigned long player) __asm__("?game_engine_get_player_score@@YIJK@Z");

#define PI_F 3.14159265f
#define DEG (PI_F / 180)

enum { ROLE_UNKNOWN, ROLE_BLADE, ROLE_SCATTER, ROLE_SPRAY, ROLE_PRECISE, ROLE_SNIPER, ROLE_BLAST, ROLES };
enum { TRIG_UNKNOWN, TRIG_AUTO, TRIG_SINGLE, TRIG_CHARGE, TRIG_NONE };
static const char *const k_role_names[ROLES] = { "unknown", "blade", "scatter gun", "spray gun", "precise gun", "sniper rifle", "blast weapon" };
/* the distances each kind is good at (h2r Role::band), the one it keeps (the fight's feet), what it is worth */
static const float k_band_lo[ROLES] = { 2.5f, 0.0f, 0.0f, 1.5f, 5.0f, 12.0f, 5.0f };
static const float k_band_hi[ROLES] = { 15.0f, 1.5f, 4.0f, 9.0f, 28.0f, 60.0f, 25.0f };
static const float k_keep[ROLES] = { 6.0f, 0.0f, 2.0f, 5.0f, 12.0f, 22.0f, 10.0f };
static const int k_rating[ROLES] = { 1, 4, 4, 2, 3, 5, 5 };
#define SEAT_GUN_REACH 40.0f          /* (vehicles) a gunner's seat's gun - a Warthog's, a turret's: fired at targets this far */
#define POWER(role) ((role) == ROLE_BLADE || (role) == ROLE_SCATTER || (role) == ROLE_SNIPER || (role) == ROLE_BLAST)
/* a dual-wieldable gun's family (h2r DualGun: the weapon's flags +0x12c bits 22 and 23, then what it does) and the pairs a bot
   takes: an SMG or magnum with another, or with a plasma rifle or pistol; a needler with a needler */
enum { DUAL_NONE, DUAL_SMG, DUAL_PLASMA_RIFLE, DUAL_PLASMA_PISTOL, DUAL_NEEDLER };
static const char *const k_dual_names[5] = { "none", "SMG", "plasma rifle", "plasma pistol", "needler" };
static int dual_pairs(int a, int b)
{
	return (a == DUAL_SMG && (b == DUAL_SMG || b == DUAL_PLASMA_RIFLE || b == DUAL_PLASMA_PISTOL))
		|| ((a == DUAL_PLASMA_RIFLE || a == DUAL_PLASMA_PISTOL) && b == DUAL_SMG) || (a == DUAL_NEEDLER && b == DUAL_NEEDLER);
}
/* the chance a bot takes a second gun into its left hand, by skill (h2r's dual-wield weight, about) */
static const float k_dual[4] = { 0.35f, 0.6f, 0.75f, 0.85f };
/* (the plasma pistol) the chance it means to charge its shots in a fight, to let go before the charge is full (a plain bolt), and
   to take out its other gun after a charged bolt (the noob combo); a grenade where an enemy went out of sight (a prenade) */
static const float k_charge[4] = { 0.25f, 0.55f, 0.8f, 0.9f };
static const float k_early[4] = { 0.35f, 0.1f, 0.0f, 0.0f };
static const float k_combo[4] = { 0.2f, 0.55f, 0.85f, 0.95f };
static const float k_prenade[4] = { 0.05f, 0.25f, 0.45f, 0.6f };
/* (the noob combo's kit) the chance it takes a plasma pistol it sees to go with its precise gun (for a weapon it holds no more
   than a spray gun's worth, or a free slot) */
static const float k_combo_take[4] = { 0.15f, 0.45f, 0.7f, 0.85f };

/* the skills (easy, normal, heroic, legendary: OpenCE's rows) */
static const float k_error[4] = { 12.0f, 7.0f, 4.0f, 2.2f };     /* degrees off on taking a target */
static const float k_settle[4] = { 1.4f, 0.9f, 0.6f, 0.35f };    /* seconds for the error to settle to a third */
static const float k_cone[4] = { 2.2f, 1.8f, 1.5f, 1.25f };      /* fires while the aim is within this many times the target's size */
static const float k_lead[4] = { 0.3f, 0.7f, 0.8f, 1.0f };       /* how much of a moving target's lead it takes */
static const float k_grenade[4] = { 0.04f, 0.10f, 0.16f, 0.22f };/* grenades a second at middle range (the rules start from it) */
static const int k_burst[4] = { 6, 9, 12, 16 }, k_pause[4] = { 14, 9, 6, 4 };   /* a burst's ticks, a pause's */
static const float k_floor[4] = { 2.6f, 2.0f, 1.6f, 0.0f };      /* degrees of error kept for every 10 wu past 10 */

/* what the bots know of a weapon definition, read once a map */
typedef struct
{
	long definition;
	int role, trigger, behaviour, zoom, pellets, capacity, battery, dual, reserve_max;
	float rate, speed, cone, pull;
	/* (aim assist: weap +0x208 its cone's angle, radians, +0x20c its range - `cone` - +0x200 the first zoom's magnification, flags
	   +0x12c bit 5 none unzoomed) (a charging trigger: +0x1c seconds to charge, +0x20 seconds the charge holds, +0x24 what then;
	   weap +0x294 its class) (charge: the plasma pistol - a charging trigger, no zoom) */
	float aa_angle, zoom_min, charge_time, charged_hold;
	int aa_zoom_only, charged_act, wclass, charge;
} weapon_kind;
#define KINDS 32
static weapon_kind g_kinds[KINDS], g_spare;
static int g_nkinds;

/* a bot's fight, started again at each spawn */
#define TRACK 16
typedef struct
{
	long unit;
	int target; long target_since, target_seen;
	float err_yaw, err_pitch;
	long burst_until, pause_until, next_press, blade_next;
	long melee_ready, melee_next;
	long grenade_next, throw_aim_until, throw_hold_until; float throw_at[3];
	long strafe_until, halt_until, last_strafe_until, next_jump, last_fight;
	float strafe;
	long crouch_until, crouch_next;
	long reload_next, swap_next, zoom_block_until;
	long hunted;                /* the loss it last went hunting for */
	int retreat, charging; long low_since, retreat_started, retreat_next;
	float shield, body;         /* last tick's (hurt: the zoom knocked out) */
	float tshield, tbody; int tplayer;   /* its target's last tick (a hit, when it fired a moment ago) */
	long hurt_tick, jumped; float at[3], vz;   /* (its death's log) when it was last hurt and jumped, where it was, how fast it fell */
	long fired;                 /* the last tick it pulled its trigger at its target */
	long fight_shots, fight_hits;
	float track[TRACK][3]; long track_tick[TRACK]; int track_player[TRACK];
	/* (routed moves) 1 closing in by the map's routes, 2 a retreat by them; to where; how long; the straight way last looked at */
	int route; float route_to[3]; long route_until, route_check, route_next;
	/* (arms) dual wielding last tick; the left-hand gun's bursts and taps; power weapons it held last tick */
	int dual; long lburst_until, lpause_until, lnext_press; int power;
	int dry_pick;               /* its guns dry in a fight, a weapon in sight to take: the drive has its feet */
	int stuck;                  /* ticks it wanted to move and hardly did (against a wall, a rail) */
	int retreat_spot;           /* its retreat has a spot to go to (route_to) */
	/* (the plasma pistol) charging a shot (the trigger held) since, too soon at (a plain bolt), not again before; its plan for this
	   fight (the fight's start it was rolled for); the noob combo's switch until */
	int pp_charging, pp_plan, pp_bolt_player; long pp_since, pp_s1, pp_early, pp_next, pp_plan_fight, combo_until, pp_full, pp_bolt; float pp_bolt_shield;
	/* (a prenade) what it last saw of an enemy: whose, when, its feet and motion then; the sighting it last threw at */
	int seen_player; long seen_tick, prenaded; float seen_legs[3], seen_v[3];
	/* (the noob combo) the fight it took the plasma pistol out for, to open with a charged bolt; it held the pair last tick */
	long pp_open_fight, swap_at; int kit;
	/* (strafes round corners) the turn given to its step, when it is looked at again */
	float bend; long bend_next;
	/* (objectives) the straight way to the objective it presses on to was floor on its level when last looked at */
	int press_ok; long press_check;
	/* (fighting vehicles) the rocket launcher's trigger held for a lock since; the lock on offer so many ticks running */
	long lock_hold; int lock_ok;
} fight_state;
static fight_state g_f[16];
/* (arms) the weapons each bot saw lying about, as a player remembers them: where, its rounds then, when it last saw it. Kept a
   minute, across its deaths; forgotten when it has the spot in sight and the weapon is not there (taken, or gone) */
#define MEMORY 10
typedef struct { long object, definition, seen; float at[3]; int loaded, reserve; float full; } arm_memory;
static arm_memory g_mem[16][MEMORY];
static int g_nmem[16];
static long g_mem_tick[16];
/* (the grenade check) each grenade a bot threw, followed until it goes off: where it first struck something and where it
   went off, against the point it was thrown at */
#define NADES 8
static struct { int bot; long datum, thrown; float aim[3], at[3], v[3], hit[3]; int struck; } g_nade[NADES];
static int g_nnade;
static long g_nade_pending[16]; static float g_nade_aim[16][3];
static long g_nade_checked, g_nade_near, g_nade_blocked; static double g_nade_off;
static int g_on = 1, g_log, g_skill = 1;
static float g_gravity, g_grenade_speed;
static long g_minute = -1;
/* the minute's counts */
static long g_died_shot, g_died_other;
static long g_fights, g_presses, g_fire_ticks, g_hits, g_melees, g_grenades, g_reloads, g_swaps, g_hunts, g_retreats, g_charges, g_jumps, g_crouches, g_zooms, g_downs;
static long g_ways_in, g_ways_out, g_routed, g_roams, g_stucks;
static long g_duals, g_left_pulls, g_left_ticks, g_power_taken, g_power_spawns, g_left_drops;
static long g_pp_charges, g_pp_charged, g_pp_early, g_pp_stripped, g_combos, g_prenades, g_prenade_blocked, g_assist_ticks, g_lunges;
static long g_mem_goes, g_forgot, g_kits, g_pp_opens, g_bends;
static int g_assist = 1;        /* (H2N_BOTS_AIM_ASSIST=0 none) the aim assist a player's control finds, sent with the action */
static int g_test_plasma;       /* (H2N_BOTS_TEST_PLASMA=1, a test) the plasma pistol is gone for as a power weapon is */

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
/* a tag's data (the tag instances at retail 0x4e3b44: 16 bytes each, the data at +8) */
static unsigned char *tag_data(long index)
{
	unsigned char *tags = *(unsigned char **)0x4e3b44u, *inst, *data;
	if (index == -1 || !tags) return NULL;
	inst = tags + (index & 0xffff) * 16;
	if (!readable(inst, 16)) return NULL;
	data = *(unsigned char **)(inst + 8);
	return readable(data, 16) ? data : NULL;
}
static float dist3(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float dist_xy(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
static float angle_wrap(float a) { while (a >= 2 * PI_F) a -= 2 * PI_F; while (a < 0) a += 2 * PI_F; return a; }
static float angle_between(float a, float b) { float d = angle_wrap(a - b); return d > PI_F ? d - 2 * PI_F : d; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
/* a number from 0 to 1 from the bot, the tick and a purpose (the same in a replay) */
static float rnd(int i, long tick, unsigned salt)
{
	unsigned h = (unsigned)i * 0x9e3779b1u ^ (unsigned)tick * 0x85ebca77u ^ salt * 0xc2b2ae3du;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return (h & 0xffffff) / (float)0x1000000;
}
static float rnd_signed(int i, long tick, unsigned salt) { return rnd(i, tick, salt) * 2 - 1; }
static long seconds(float lo, float hi, float r) { return (long)((lo + (hi - lo) * clampf(r, 0, 1)) * 30 + 0.5f); }

static const weapon_kind *kind_of(long definition)
{
	weapon_kind *w;
	unsigned char *def;
	int k;
	for (k = 0; k < g_nkinds; k++) if (g_kinds[k].definition == definition) return &g_kinds[k];
	w = g_nkinds < KINDS ? &g_kinds[g_nkinds++] : &g_spare;
	memset(w, 0, sizeof(*w));
	w->definition = definition; w->behaviour = -1;
	def = tag_data(definition);
	if (def && readable(def, 0x2d8))
	{
		long triggers = *(long *)(def + 0x2c8), magazines = *(long *)(def + 0x2c0), barrels = *(long *)(def + 0x2d0);
		unsigned char *tr = *(unsigned char **)(def + 0x2cc), *mag = *(unsigned char **)(def + 0x2c4), *bar = *(unsigned char **)(def + 0x2d4);
		w->zoom = *(short *)(def + 0x1fe);
		w->cone = *(float *)(def + 0x20c); w->pull = *(float *)(def + 0x214);
		w->aa_angle = *(float *)(def + 0x208); w->zoom_min = *(float *)(def + 0x200);
		w->aa_zoom_only = (*(unsigned *)(def + 0x12c) >> 5) & 1; w->wclass = *(short *)(def + 0x294);
		if (magazines > 0 && readable(mag, 0x5c)) { w->capacity = *(short *)(mag + 0xa); w->reserve_max = *(short *)(mag + 0xc); }
		w->battery = w->capacity <= 0;                          /* (a plasma weapon: no magazine, or one of no rounds) */
		if (triggers <= 0) w->trigger = TRIG_NONE;
		else if (readable(tr, 0x40))
		{
			w->behaviour = *(unsigned short *)(tr + 6);
			w->charge_time = *(float *)(tr + 0x1c); w->charged_hold = *(float *)(tr + 0x20); w->charged_act = *(short *)(tr + 0x24);
			w->trigger = w->behaviour == 0 ? TRIG_AUTO : w->behaviour == 1 || w->behaviour == 4 || w->behaviour == 5 ? TRIG_SINGLE : w->behaviour == 2 || w->behaviour == 3 ? TRIG_CHARGE : TRIG_UNKNOWN;
		}
		if (barrels > 0 && readable(bar, 0xec))
		{
			unsigned char *proj;
			w->rate = *(float *)(bar + 8); w->pellets = *(short *)(bar + 0x6a);
			if ((proj = tag_data(*(long *)(bar + 0x90))) && readable(proj, 0x180)) w->speed = *(float *)(proj + 0x17c);
		}
	}
	/* (h2r Profile::role) */
	if (w->trigger == TRIG_NONE) w->role = w->cone > 0 || w->pull > 0 ? ROLE_BLADE : ROLE_UNKNOWN;
	else if (w->trigger == TRIG_UNKNOWN) w->role = ROLE_UNKNOWN;
	else if (w->zoom >= 2 || (w->trigger == TRIG_CHARGE && w->zoom >= 1)) w->role = ROLE_SNIPER;
	else if (w->trigger == TRIG_SINGLE && w->speed > 0 && w->speed < 100.0f) w->role = ROLE_BLAST;
	else if (w->pellets >= 4) w->role = ROLE_SCATTER;
	else if (w->trigger == TRIG_SINGLE) w->role = ROLE_PRECISE;
	else w->role = ROLE_SPRAY;
	w->charge = w->trigger == TRIG_CHARGE && w->role != ROLE_SNIPER && w->charge_time > 0;
	if (def && readable(def, 0x130) && (*(unsigned *)(def + 0x12c) & (3u << 22)))
	{	/* (h2r DualGun::classify) */
		if (w->battery) w->dual = w->trigger == TRIG_CHARGE ? DUAL_PLASMA_PISTOL : w->trigger == TRIG_AUTO ? DUAL_PLASMA_RIFLE : DUAL_NONE;
		else if (w->trigger == TRIG_AUTO && w->speed > 0 && w->speed < 100.0f) w->dual = DUAL_NEEDLER;
		else if (w->trigger == TRIG_AUTO || w->trigger == TRIG_SINGLE) w->dual = DUAL_SMG;
	}
	{
		char charged[80] = "";
		if (w->charge) snprintf(charged, sizeof(charged), ", charged in %.2f s, the charge held %.2f s (then %d)", w->charge_time, w->charged_hold, w->charged_act);
		h2n_log("bots: fight: weapon %08lx: trigger behaviour %d, %d zoom level(s) (x%.1f first), %d pellet(s) a shot, %s %d, %.1f rounds a second, projectile speed %.1f, aim assist %.1f/%.1f wu, %.1f degrees%s, class %d%s - a %s%s%s%s\n",
			definition, w->behaviour, w->zoom, w->zoom_min, w->pellets, w->battery ? "battery" : "magazine", w->capacity, w->rate, w->speed, w->cone, w->pull, w->aa_angle / DEG,
			w->aa_zoom_only ? " (zoomed only)" : "", w->wclass, charged, k_role_names[w->role],
			w->dual ? ", dual-wieldable (" : "", w->dual ? k_dual_names[w->dual] : "", w->dual ? " family)" : "");
	}
	return w;
}
/* a power weapon (with H2N_BOTS_TEST_PLASMA, the plasma pistol too) */
static int power_kind(const weapon_kind *k) { return k && (POWER(k->role) || (g_test_plasma && k->charge)); }
/* a weapon's rounds: loaded (a battery's: 1 while it has charge) and in reserve */
static void ammo(const unsigned char *w, const weapon_kind *k, int *loaded, int *reserve)
{
	if (k->battery) { float age = *(const float *)(w + 0x184); *loaded = age < 0.98f; *reserve = 0; }
	else { *loaded = *(const short *)(w + 0x22c); *reserve = *(const short *)(w + 0x22a); }
}
/* (the log) a weapon's rounds as text: loaded and in reserve, or a battery's charge */
static void rounds_text(const unsigned char *w, const weapon_kind *k, char *out, size_t size)
{
	if (!w || !k) snprintf(out, size, "-");
	else if (k->battery) snprintf(out, size, "%.0f%% charge", 100.0f * (1 - *(const float *)(w + 0x184)));
	else snprintf(out, size, "%d loaded, %d in reserve", *(const short *)(w + 0x22c), *(const short *)(w + 0x22a));
}
static float misfit(int role, float d)
{
	float lo = k_band_lo[role], hi = k_band_hi[role];
	return d < lo ? (lo - d) / (lo > 0.5f ? lo : 0.5f) : d > hi ? (d - hi) / hi : 0;
}
/* the floor goes on that way - in-map floor of the nav mesh at about its level at each step out to `reach` - so a strafe or a
   jump in a fight never takes it off a ledge (a jump carries about 2 wu); not onto a narrow raised strip by a drop (a curb, a
   wall top: nav_ledges) from the floor beside it - a strafe along one slips off */
static int floor_ok(const float *p, const float *v, float reach)
{
	float l = sqrtf(v[0] * v[0] + v[1] * v[1]), q[3], at;
	int on_ledge;
	if (l < 1e-3f) return 1;
	on_ledge = bots_nav_ledge_at(p);
	for (at = 0.4f; at <= reach + 0.01f; at += 0.4f)
	{
		q[0] = p[0] + v[0] / l * at; q[1] = p[1] + v[1] / l * at; q[2] = p[2];
		if (!bots_nav_floor_safe(q) || (!on_ledge && bots_nav_ledge_at(q))) return 0;
	}
	return 1;
}
/* (strafes round corners) a step that way is floor out to 1.2 and clear a little over the knee out to 0.7 (the file's walls and
   the game's line test: a wall, a crate, a vehicle, a machine) */
static int way_ok(const float *p, const float *v)
{
	float l = sqrtf(v[0] * v[0] + v[1] * v[1]), a[3], b[3];
	if (l < 1e-3f) return 1;
	if (!floor_ok(p, v, 1.2f)) return 0;
	a[0] = p[0]; a[1] = p[1]; a[2] = p[2] + 0.5f;
	b[0] = p[0] + v[0] / l * 0.7f; b[1] = p[1] + v[1] / l * 0.7f; b[2] = a[2];
	return bots_nav_seg_clear(a, b) && bots_sense_clear(a, b);
}
static void turned(const float *v, float a, float out[2]) { float c = cosf(a), s = sinf(a); out[0] = v[0] * c - v[1] * s; out[1] = v[0] * s + v[1] * c; }
/* OpenCE bots_combat_confidence: how sure the bot is it wins (0.5 even) */
static float confidence(float own_shield, float own_body, float t_shield, float t_body, float d, float keep, float loaded, float above)
{
	float own = 0.6f * clampf(own_shield, 0, 2) + 0.4f * clampf(own_body, 0, 1);
	float them = 0.6f * clampf(t_shield, 0, 2) + 0.4f * clampf(t_body, 0, 1);
	float c = 0.5f + 0.5f * (own - them);
	if (loaded < 0.15f) c -= 0.15f;
	if (keep > 0 && d > keep * 2.0f) c -= 0.05f;
	c += clampf(above / 5.0f, -0.1f, 0.1f);
	return clampf(c, 0, 1);
}
/* the pitch that lofts a grenade to a point h away and dz up (the low arc; 45 degrees past its reach) */
static float loft(float h, float dz)
{
	float v = g_grenade_speed, g = g_gravity, v2, disc;
	if (v <= 0 || g <= 0 || h < 0.5f) return atan2f(dz, h > 0.1f ? h : 0.1f);
	v2 = v * v; disc = v2 * v2 - g * (g * h * h + 2 * dz * v2);
	if (disc < 0) return PI_F / 4;
	return atanf((v2 - sqrtf(disc)) / (g * h));
}
/* the grenade's arc from the eye to a point is clear (the game's line test over 8 pieces of it, up to 85% of the way: a
   throw into a railing, a wall or a ceiling is not made) */
static int arc_clear(const float *eye, const float *at)
{
	float gx = at[0] - eye[0], gy = at[1] - eye[1], h = sqrtf(gx * gx + gy * gy), th = loft(h, at[2] - eye[2]);
	float vh = g_grenade_speed * cosf(th), vz = g_grenade_speed * sinf(th), T, a[3], b[3];
	int n;
	if (g_grenade_speed <= 0 || h < 0.5f || vh < 0.1f) return 1;
	T = h / vh;
	memcpy(a, eye, sizeof(a));
	for (n = 1; n <= 8; n++)
	{
		float t = T * 0.85f * n / 8;
		b[0] = eye[0] + gx / h * vh * t; b[1] = eye[1] + gy / h * vh * t; b[2] = eye[2] + vz * t - 0.5f * g_gravity * t * t;
		if (!bots_sense_clear(a, b)) return 0;
		memcpy(a, b, sizeof(a));
	}
	return 1;
}
/* turning toward a yaw and pitch at most the skill's rate */
static void turn_to(fight_io *io, float yaw, float pitch)
{
	float turn = bots_sense_turn_rate(), d = angle_between(angle_wrap(yaw), io->yaw);
	io->yaw = angle_wrap(io->yaw + clampf(d, -turn, turn));
	io->pitch = clampf(io->pitch + clampf(pitch - io->pitch, -turn, turn), -1.4f, 1.4f);
	io->aim = 1;
}
/* (aim assist) the game's falloff (retail 0x1a4870): 1 up to half the maximum, falling evenly to 0 at it */
static float falloff(float v, float max)
{
	float lo = max * 0.5f;
	if (v >= max) return 0;
	if (lo >= v) return 1;
	return (max - v) / (max - lo);
}
/* the score a player's aim assist gives a target with this weapon (retail 0x1a60f0, its cone 0x1a50a0): the angle from the aim to
   the nearest of the target (a ball of `radius` about `point`) against the cone's angle, times its distance against the cone's
   range - the angle divided by the zoom's magnification, the range times it; none unzoomed for a weapon with aim assist only
   zoomed. The left gun's (secondary) cone is its own, not zoomed */
static float assist_score(const weapon_kind *k, int zoomed, const float *eye, float yaw, float pitch, const float *point, float radius, int secondary)
{
	float dir[3], o[3], dist, angle, mag = 1;
	if (!k || k->aa_angle <= 0 || k->cone <= 0) return 0;
	if (!secondary)
	{
		if (k->aa_zoom_only && !zoomed) return 0;
		if (zoomed && k->zoom > 0 && k->zoom_min > 1) mag = k->zoom_min;
	}
	dir[0] = cosf(pitch) * cosf(yaw); dir[1] = cosf(pitch) * sinf(yaw); dir[2] = sinf(pitch);
	o[0] = point[0] - eye[0]; o[1] = point[1] - eye[1]; o[2] = point[2] - eye[2];
	dist = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
	if (dist < 0.05f) return 1;
	angle = acosf(clampf((dir[0] * o[0] + dir[1] * o[1] + dir[2] * o[2]) / dist, -1, 1)) - asinf(clampf(radius / dist, 0, 1));
	if (angle < 0) angle = 0;
	return falloff(angle, k->aa_angle / mag) * falloff(dist, k->cone * mag);
}
/* a grenade being thrown: the aim turned to the arc to throw_at, the throw once the aim is on (standing, or the time nearly up),
   the aim held while it leaves the hand */
static void throw_step(int i, fight_state *f, long tick, const float *eye, const unsigned char *unit, fight_io *io)
{
	float gx = f->throw_at[0] - eye[0], gy = f->throw_at[1] - eye[1], gh = sqrtf(gx * gx + gy * gy);
	float gyaw = atan2f(gy, gx), gpitch = loft(gh, f->throw_at[2] - eye[2]);
	const float *v = (const float *)(unit + 0x88);
	turn_to(io, gyaw, gpitch);
	if (tick < f->throw_aim_until && fabsf(angle_between(angle_wrap(gyaw), io->yaw)) < 0.08f && fabsf(gpitch - io->pitch) < 0.08f
		&& (v[0] * v[0] + v[1] * v[1] < 0.5f * 0.5f || f->throw_aim_until - tick <= 3))
	{
		io->grenade = 1; g_grenades++;
		g_nade_pending[i] = tick; memcpy(g_nade_aim[i], f->throw_at, sizeof(f->throw_at));
		f->throw_aim_until = 0; f->throw_hold_until = tick + 12;
	}
}
/* (a prenade) a grenade where an enemy went out of sight, from a third of a second to 3 s after: there, or a little on the way it
   was going (onto floor; led 0.8 s, 3.5 wu at most), else 1.5 wu short of either, the arc clear; a roll once a sighting, by skill; 5 to 18 wu off; not with
   a gun in the left hand (the throw would drop it) or the plasma pistol charging. Only what it saw: where and how the enemy
   was moving when it last saw it */
static void prenade(int i, fight_state *f, long tick, const float *eye, const unsigned char *unit, int s, int left_gun, const char *name)
{
	float at[3], lx, ly, ll, hx, hy, h;
	long gone = tick - f->seen_tick;
	if (f->seen_tick <= 0 || f->prenaded == f->seen_tick || gone < 10 || gone > 90 || left_gun || f->pp_charging) return;
	if (unit[0x23e] + unit[0x23f] <= 0 || tick < f->throw_aim_until || tick < f->throw_hold_until || tick < f->grenade_next) return;
	hx = f->seen_legs[0] - eye[0]; hy = f->seen_legs[1] - eye[1]; h = sqrtf(hx * hx + hy * hy);
	if (h < 5 || h > 18) return;
	f->prenaded = f->seen_tick;
	if (rnd(i, f->seen_tick, 53) >= k_prenade[s]) return;
	lx = f->seen_v[0] * 0.8f; ly = f->seen_v[1] * 0.8f; ll = sqrtf(lx * lx + ly * ly);
	if (ll > 3.5f) { lx *= 3.5f / ll; ly *= 3.5f / ll; }
	{	/* (where it went, where it was seen, then each of those 1.5 wu short - this side of the cover it went behind, in the blast) */
		static const float lead[4] = { 1, 0, 1, 0 }, shy[4] = { 0, 0, 1.5f, 1.5f };
		int n;
		for (n = 0; n < 4; n++)
		{
			at[0] = f->seen_legs[0] + lx * lead[n] - hx / h * shy[n]; at[1] = f->seen_legs[1] + ly * lead[n] - hy / h * shy[n]; at[2] = f->seen_legs[2] - 0.2f;
			if ((lead[n] == 0 && shy[n] == 0) || bots_nav_floor_safe(at))
				if (arc_clear(eye, at)) break;
		}
		if (n == 4) { g_prenade_blocked++; return; }
	}
	memcpy(f->throw_at, at, sizeof(at));
	f->throw_aim_until = tick + 20; f->grenade_next = tick + 90; g_prenades++;
	if (g_log) h2n_log("bots: fight: %s throws a grenade where player %d went out of sight %.1f s ago (%.1f wu off, %.1f wu on from where it was seen)\n",
		name, f->seen_player, gone / 30.0f, h, sqrtf((at[0] - f->seen_legs[0]) * (at[0] - f->seen_legs[0]) + (at[1] - f->seen_legs[1]) * (at[1] - f->seen_legs[1])));
}
/* (routed moves) the straight way from p toward `to` is floor at each half step (up to 8 wu, or a wu short of it; its level
   rising or falling evenly), clear of the file's walls and the game's at the knee */
static int straight_way(const float *p, const float *to)
{
	float dx = to[0] - p[0], dy = to[1] - p[1], dz = to[2] - p[2], l = sqrtf(dx * dx + dy * dy), reach = l - 1.0f, at, q[3], a[3], b[3];
	if (reach > 8) reach = 8;
	if (reach < 0.5f) return 1;
	for (at = 0.5f; at <= reach + 0.01f; at += 0.5f)
	{
		q[0] = p[0] + dx / l * at; q[1] = p[1] + dy / l * at; q[2] = p[2] + dz * at / l;
		if (!bots_nav_floor_safe(q)) return 0;
	}
	a[0] = p[0]; a[1] = p[1]; a[2] = p[2] + 0.4f;
	b[0] = q[0]; b[1] = q[1]; b[2] = q[2] + 0.4f;
	return bots_nav_seg_clear(a, b) && bots_sense_clear(a, b);
}
/* (routed moves) a retreat's spot (OpenCE's retreat: away from the enemy): of the map's goals and a dozen points in it, 5 to 35
   wu off and not toward the enemy, the furthest from it for the least way; one of the six best out of its sight is worth 8 wu
   more */
static int retreat_spot(int i, long tick, const float *p, const float *foe, const float *foe_eye, float out[3])
{
	int goals = bots_nav_goal_count(), n = goals + 12, k, c, nbest = 0, pick = 0;
	float bq[6][3], bs[6], fx = foe[0] - p[0], fy = foe[1] - p[1], fl = sqrtf(fx * fx + fy * fy);
	for (k = 0; k < n; k++)
	{
		float q[3], ax, ay, d, score, gx, gy;
		if (k < goals) memcpy(q, bots_nav_goal(k, NULL, NULL), sizeof(q));
		else if (bots_nav_random_point((unsigned)(rnd(i, tick, 60 + k) * 16777216.0f), q) < 0) continue;
		ax = q[0] - p[0]; ay = q[1] - p[1]; d = sqrtf(ax * ax + ay * ay);
		if (d < 5 || d > 35) continue;
		if (fl > 0.5f && ax * fx + ay * fy > 0.3f * d * fl) continue;
		if (bots_nav_area(q) < 0) continue;
		gx = q[0] - foe[0]; gy = q[1] - foe[1];
		score = sqrtf(gx * gx + gy * gy) - 0.6f * (d + fabsf(q[2] - p[2]));
		if (nbest < 6) c = nbest++;
		else if (score > bs[5]) c = 5;
		else continue;
		for (; c > 0 && bs[c - 1] < score; c--) { memcpy(bq[c], bq[c - 1], sizeof(bq[0])); bs[c] = bs[c - 1]; }
		memcpy(bq[c], q, sizeof(q)); bs[c] = score;
	}
	if (!nbest) return 0;
	for (c = 0; c < nbest; c++)
	{
		float e[3];
		e[0] = bq[c][0]; e[1] = bq[c][1]; e[2] = bq[c][2] + 0.6f;
		if (!bots_sense_clear(foe_eye, e)) bs[c] += 8;
		if (bs[c] > bs[pick]) pick = c;
	}
	memcpy(out, bq[pick], sizeof(bq[0]));
	return 1;
}

int bots_fight_on(void) { return g_on; }

/* ---- (phase 4) arms: what a bot goes for among the weapons lying in its sight (h2r arms::plan, OpenCE's weapon pickup) ---- */
typedef struct { unsigned char *w; const weapon_kind *k; int loaded, reserve, dry; long definition; } arm;
/* its weapons: the one in hand, the left-hand one when dual wielding (unit +0x213, h2r UNIT_LEFT_WEAPON_INDEX), the other one */
static int arms_read(const unsigned char *unit, arm *held, arm *left, arm *other)
{
	int k, n = 0, hslot = (signed char)unit[0x212], lslot = (signed char)unit[0x213];
	memset(held, 0, sizeof(*held)); memset(left, 0, sizeof(*left)); memset(other, 0, sizeof(*other));
	for (k = 0; k < 4; k++)
	{
		unsigned char *w = object_get(*(const long *)(unit + 0x218 + k * 4));
		arm *a;
		if (!w) continue;
		n++;
		a = k == hslot ? held : k == lslot ? left : !other->w ? other : NULL;
		if (!a) continue;
		a->w = w; a->definition = *(long *)w; a->k = kind_of(a->definition);
		ammo(w, a->k, &a->loaded, &a->reserve);
		a->dry = a->loaded <= 0 && a->reserve <= 0;
	}
	if (!held->w) held->dry = 1;
	return n;
}
static int worth(const arm *a) { return !a->w ? -2 : a->dry ? -1 : k_rating[a->k->role]; }
/* walking onto a gun of a kind it carries takes its rounds first, while that gun's reserve is not full: nothing left to hold */
static int drains(const arm *held, const arm *other, long definition)
{
	return (held->w && held->definition == definition && !held->k->battery && held->reserve < held->k->reserve_max)
		|| (other->w && other->definition == definition && !other->k->battery && other->reserve < other->k->reserve_max);
}
/* (the noob combo's kit) it carries a precise gun with rounds, and its other slot is free or holds a lesser gun (a spray gun, a
   second precise one, a dry one - not a power weapon, not a plasma pistol): a plasma pistol would make the pair */
static int combo_kit(const arm *held, const arm *other, int count)
{
	const arm *partner = held->w && !held->dry && held->k->role == ROLE_PRECISE ? held : other->w && !other->dry && other->k->role == ROLE_PRECISE ? other : NULL;
	const arm *rest;
	if (!partner) return 0;
	if (count <= 1) return 1;
	rest = partner == held ? other : held;
	return rest->w && !power_kind(rest->k) && !rest->k->charge && worth(rest) <= 3;
}
/* (arms) what bot i remembers of the weapons lying about: those it sees now (their places and rounds read again), the others
   kept a minute; one whose spot it has in sight and does not see there is forgotten (taken, or gone). Once a tick at most */
static void remember(int i, long tick, long unit_index)
{
	sense_weapon seen[16];
	arm_memory *m = g_mem[i];
	int n, k, j;
	if (i < 0 || i >= 16 || g_mem_tick[i] == tick) return;
	g_mem_tick[i] = tick;
	n = bots_sense_weapons_seen(i, tick, unit_index, seen, 16);
	for (k = 0; k < n; k++)
	{
		unsigned char *w = object_get(seen[k].object);
		const weapon_kind *ck;
		if (!w || bots_goal_is_item(seen[k].object)) continue;   /* (a flag, a ball or a bomb is no weapon to fight with) */
		ck = kind_of(seen[k].definition);
		for (j = 0; j < g_nmem[i] && m[j].object != seen[k].object; j++) ;
		if (j == g_nmem[i])
		{	/* (a new one: a free place, else the one seen longest ago - not one seen now) */
			if (g_nmem[i] < MEMORY) g_nmem[i]++;
			else
			{
				int old = 0, q;
				for (q = 1; q < MEMORY; q++) if (m[q].seen < m[old].seen) old = q;
				if (m[old].seen == tick) continue;
				j = old;
			}
		}
		m[j].object = seen[k].object; m[j].definition = seen[k].definition; m[j].seen = tick;
		memcpy(m[j].at, seen[k].at, sizeof(m[j].at));
		ammo(w, ck, &m[j].loaded, &m[j].reserve);
		m[j].full = ck->battery ? 1 - *(const float *)(w + 0x184) : ck->capacity > 0 ? (m[j].loaded + m[j].reserve) / (float)(ck->capacity * 2) : 1;
	}
	for (j = 0; j < g_nmem[i]; )
	{
		if (m[j].seen != tick && (tick - m[j].seen > 1800 || bots_sense_in_sight(i, m[j].at)))
		{	/* (one it took itself is in its hands: no news, not logged) */
			unsigned char *u = object_get(unit_index);
			int own = 0, q;
			for (q = 0; u && q < 4; q++) own |= *(const long *)(u + 0x218 + q * 4) == m[j].object;
			if (g_log && !own) h2n_log("bots: arms: player %d forgets the %s it saw %.0f s ago at %.2f %.2f %.2f: %s\n", i, k_role_names[kind_of(m[j].definition)->role],
				(tick - m[j].seen) / 30.0f, m[j].at[0], m[j].at[1], m[j].at[2], tick - m[j].seen > 1800 ? "a minute gone by" : "it is not there now");
			g_forgot += !own && tick - m[j].seen <= 1800;
			m[j] = m[--g_nmem[i]];
			continue;
		}
		j++;
	}
}
/* (the drive) bot i still knows of this weapon lying about: seen now, or remembered and not seen gone */
int bots_fight_knows(int i, long object)
{
	int j;
	if (i < 0 || i >= 16) return 0;
	for (j = 0; j < g_nmem[i]; j++) if (g_mem[i][j].object == object) return 1;
	return 0;
}
static long g_picks[16];
long bots_fight_pickup(int i, long tick, long unit_index, const char *name, int calm, float at[3], int *how, int *first, const char **why)
{
	unsigned char *unit = object_get(unit_index);
	arm held, left, other;
	arm_memory *m;
	const float *eye;
	int k, count, s = bots_sense_skill(), has_power, bk = -1, kit, combo, roll, pair, combo_pp = 0;
	long best = -1;
	float bcost = 1e30f, bd = 0;
	*how = PICK_NONE; *first = 0; *why = NULL;
	if (!g_on || i < 0 || i >= 16 || !unit) return -1;
	count = arms_read(unit, &held, &left, &other);
	remember(i, tick, unit_index);
	if (!g_nmem[i]) return -1;
	m = g_mem[i]; eye = bots_sense_eye(i);
	has_power = (held.w && !held.dry && power_kind(held.k)) || (other.w && !other.dry && power_kind(other.k));
	/* (the noob combo) one roll a life, by skill: a bot that means to play it takes a plasma pistol for its right hand to go with its
	   precise gun, never into its left (a left-hand pistol does not charge), and holding the pair takes no second gun into its
	   left hand (dual wielding, the precise gun could not come out for the head); nor while it knows of a pistol it would take
	   (a plasma rifle for the left hand with its spray gun out, the pistol with its precise gun out: its goal went back and
	   forth as its fight changed its gun) */
	roll = rnd(i, unit_index & 0xffff, 71) < k_combo_take[s];
	kit = combo_kit(&held, &other, count); combo = kit && roll;
	pair = held.w && other.w && !left.w && ((held.k->charge && other.k->role == ROLE_PRECISE) || (other.k->charge && held.k->role == ROLE_PRECISE));
	for (k = 0; combo && !combo_pp && k < g_nmem[i]; k++)
		combo_pp = tag_data(m[k].definition) && kind_of(m[k].definition)->charge && m[k].full >= 0.35f && dist3(eye, m[k].at) < 15
			&& held.definition != m[k].definition && other.definition != m[k].definition && left.definition != m[k].definition;
	for (k = 0; k < g_nmem[i]; k++)
	{
		const weapon_kind *ck;
		int cl = m[k].loaded, cr = m[k].reserve, carried, rate, chow = PICK_NONE, now = m[k].seen == tick;
		float d = dist3(eye, m[k].at), cost;
		const char *cwhy = NULL;
		if (!tag_data(m[k].definition)) continue;
		ck = kind_of(m[k].definition);
		if (cl <= 0 && cr <= 0) continue;                       /* (nothing in it) */
		carried = held.definition == m[k].definition || other.definition == m[k].definition || left.definition == m[k].definition;
		/* (not one nearly empty - a fifth of two magazines, a battery four fifths used - unless its own guns are dry) */
		if (m[k].full < 0.2f && !(held.dry && (!other.w || other.dry)) && !(carried && !ck->battery && cl + cr >= 5)) continue;
		rate = k_rating[ck->role];
		cost = d - 3.0f * rate;                                 /* (h2r RATING_PULL: a better one counts 3 wu nearer a point) */
		if (!now) cost += 4;                                    /* (one out of sight: its way is not seen, and it may be gone) */
		if (held.dry && (!other.w || other.dry) && d < 30) { chow = PICK_TAKE; cwhy = "its guns are dry"; }
		else if (!calm) continue;                               /* (in a fight: only when it has nothing to shoot) */
		else if (left.w && !(power_kind(ck) && !has_power) && !carried) continue;   /* (dual wielding, X drops the left gun: a power weapon only) */
		else if (!has_power && power_kind(ck) && !carried && d < 25) { chow = PICK_TAKE; cwhy = "a power weapon"; cost -= 20; }
		else if (!carried && ck->charge && d < 15 && m[k].full >= 0.35f && combo)
		{ chow = PICK_TAKE; cwhy = "a plasma pistol for the noob combo"; cost -= 8; }
		else if (!now) continue;                                /* (out of sight: only a gun when its own are dry, a power weapon, the combo's pistol) */
		else if (ck->charge && combo) continue;                  /* (kept for its right hand: no combo pistol in the left) */
		else if (held.w && !held.dry && held.k->dual && !left.w && ck->dual && dual_pairs(held.k->dual, ck->dual) && d < 12 && !drains(&held, &other, m[k].definition) && !(pair && roll) && !combo_pp
			&& rnd(i, m[k].object & 0xffff, 70) < k_dual[s]) { chow = PICK_DUAL; cwhy = "a second gun for its left hand"; cost -= 5; }
		else if (other.w && !other.dry && other.k->dual && !left.w && ck->dual && dual_pairs(other.k->dual, ck->dual) && d < 12 && !drains(&held, &other, m[k].definition) && !(pair && roll) && !combo_pp
			&& (!held.w || (!power_kind(held.k) && worth(&held) <= 3)) && rnd(i, m[k].object & 0xffff, 70) < k_dual[s] * 0.5f)
		{ chow = PICK_DUAL; cwhy = "a second gun for its left hand, its other gun out first"; cost -= 3; }
		else if (carried && d < 12 && !ck->battery && ((held.definition == m[k].definition && held.reserve < held.k->capacity)
			|| (other.definition == m[k].definition && other.reserve < other.k->capacity))) { chow = PICK_WALK; cwhy = "rounds for its gun"; }
		else if (!carried && count == 1 && rate > worth(&held) && d < 12) { chow = PICK_TAKE; cwhy = "a gun for its free slot"; }
		else if (!carried && count >= 2 && other.w && rate >= (worth(&held) < worth(&other) ? worth(&held) : worth(&other)) + 2 && d < 12)
		{ chow = PICK_TAKE; cwhy = "a better gun"; }
		if (!chow || cost >= bcost) continue;
		bcost = cost; best = m[k].object; bk = k; bd = d; *how = chow; *why = cwhy; memcpy(at, m[k].at, 3 * sizeof(float));
		/* (taking it with two held drops the one in hand: switch first when that is the better one) */
		*first = (chow == PICK_TAKE && count >= 2 && other.w && !left.w && worth(&held) > worth(&other))
			|| (chow == PICK_DUAL && !(held.w && held.k->dual && dual_pairs(held.k->dual, ck->dual)));
	}
	if (best != -1 && g_picks[i] != best)
	{
		if (m[bk].seen != tick) g_mem_goes++;
		if (g_log)
		{
			const weapon_kind *bk_kind = kind_of(m[bk].definition);
			char rounds[48], ago[40] = "";
			if (bk_kind->battery) snprintf(rounds, sizeof(rounds), "%.0f%% charge", 100.0f * m[bk].full);
			else snprintf(rounds, sizeof(rounds), "%d loaded, %d in reserve", m[bk].loaded, m[bk].reserve);
			if (m[bk].seen != tick) snprintf(ago, sizeof(ago), ", out of sight, seen %.0f s ago", (tick - m[bk].seen) / 30.0f);
			h2n_log("bots: arms: %s goes for a %s (%s) lying %.1f wu away (%.2f %.2f %.2f%s): %s%s\n", name, k_role_names[bk_kind->role],
				rounds, bd, at[0], at[1], at[2], ago, *why, *first ? " - switching weapons first" : "");
		}
	}
	g_picks[i] = best;
	return best;
}
/* (roaming) it carries no power weapon with rounds; a weapon definition is a power weapon (a sword, a shotgun, a sniper rifle, a
   blast weapon) */
int bots_fight_wants_power(long unit_index)
{
	unsigned char *unit = object_get(unit_index);
	arm held, left, other;
	if (!g_on || !unit) return 0;
	arms_read(unit, &held, &left, &other);
	return !((held.w && !held.dry && power_kind(held.k)) || (other.w && !other.dry && power_kind(other.k)));
}
/* (arms) a weapon lying about is still worth taking (walking onto one of a kind it holds takes its rounds first) */
int bots_fight_pick_ok(long object)
{
	unsigned char *w = object_get(object);
	const weapon_kind *k;
	int l, r;
	if (!g_on || !w || !tag_data(*(long *)w)) return 0;
	k = kind_of(*(long *)w); ammo(w, k, &l, &r);
	return k->battery ? *(const float *)(w + 0x184) < 0.8f : k->capacity > 0 ? (l + r) >= k->capacity * 2 * 0.2f : 1;
}
int bots_fight_is_power(long definition) { return definition != -1 && tag_data(definition) && power_kind(kind_of(definition)); }
const char *bots_fight_kind_name(long definition) { return definition != -1 && tag_data(definition) ? k_role_names[kind_of(definition)->role] : "nothing"; }
void bots_fight_note(int what) { if (what == 0) g_routed++; else if (what == 1) g_roams++; else if (what == 2) g_power_spawns++; }
/* bot i died (its unit gone): logged, shot or not (a fall, its own grenade), and where */
void bots_fight_died(int i, long tick, const char *name)
{
	fight_state *f = &g_f[i];
	if (!g_on || i < 0 || i >= 16 || !f->unit) return;
	if (tick - f->hurt_tick <= 90) g_died_shot++; else g_died_other++;
	h2n_log("bots: fight: %s died at %.2f %.2f %.2f: %s%s%s%s%s\n", name, f->at[0], f->at[1], f->at[2],
		tick - f->hurt_tick <= 90 ? "hurt a moment before" : "not hurt in the last 3 s", f->vz < -6.0f ? ", falling fast" : "",
		tick - f->last_fight <= 60 ? (f->retreat ? ", in a fight, retreating" : ", in a fight") : "", tick - f->jumped <= 60 ? ", jumped a moment before" : "",
		g_nade_pending[i] || tick - f->throw_hold_until < 60 ? ", a grenade thrown a moment before" : "");
	f->unit = 0;
}

void bots_fight_tick(long tick)
{
	static long last = -1;
	int k;
	if (!g_on) return;
	if (tick < last)
	{	/* (a new game: new tags, perhaps; nothing lying about it saw) */
		memset(g_f, 0, sizeof(g_f)); g_nkinds = 0; g_minute = -1; g_nnade = 0; memset(g_nade_pending, 0, sizeof(g_nade_pending));
		memset(g_nmem, 0, sizeof(g_nmem)); memset(g_mem_tick, 0xff, sizeof(g_mem_tick));
	}
	last = tick;
	if (!g_gravity)
	{	/* the world's gravity (physics constants, retail 0x51e9c4 +0; 4.17 wu a second a second) and a biped's grenade speed
		   (unit definition +0x1b0; 10 wu a second) */
		unsigned char *phys = *(unsigned char **)0x51e9c4u;
		if (readable(phys, 4)) g_gravity = *(float *)phys;
	}
	/* (the grenade check) a grenade come out of a thrower's hand: the new projectile nearest its eye; those followed: gone,
	   logged */
	{
		unsigned char *objects = *(unsigned char **)0x4e0300u, *od;
		long oh, j;
		if (objects && (od = *(unsigned char **)(objects + 0x44)))
		{
			oh = *(long *)(objects + 0x38);
			for (k = 0; k < 16; k++)
			{
				long pick = -1; float bd = 2.5f;
				const float *eye = bots_sense_eye(k);
				if (!g_nade_pending[k]) continue;
				if (tick - g_nade_pending[k] > 45) { g_nade_pending[k] = 0; continue; }
				for (j = 0; j < oh; j++)
				{
					unsigned char *e = od + j * 12, *o = *(unsigned char **)(e + 8);
					long datum; int n, have = 0;
					float d;
					if (!*(unsigned short *)e || e[3] != 5 || !o) continue;
					datum = (long)(((unsigned long)*(unsigned short *)e << 16) | (unsigned long)j);
					for (n = 0; n < g_nnade; n++) have |= g_nade[n].datum == datum;
					if (have || (d = dist3((const float *)(o + 0x64), eye)) > bd) continue;
					bd = d; pick = datum;
				}
				if (pick != -1 && g_nnade < NADES)
				{
					unsigned char *o = object_get(pick);
					memset(&g_nade[g_nnade], 0, sizeof(g_nade[0]));
					g_nade[g_nnade].bot = k; g_nade[g_nnade].datum = pick; g_nade[g_nnade].thrown = g_nade_pending[k];
					memcpy(g_nade[g_nnade].aim, g_nade_aim[k], sizeof(g_nade_aim[k]));
					memcpy(g_nade[g_nnade].at, o + 0x64, 12); memcpy(g_nade[g_nnade].v, o + 0x88, 12);
					g_nnade++; g_nade_pending[k] = 0;
				}
			}
			for (k = 0; k < g_nnade; )
			{
				long j2 = g_nade[k].datum & 0xffff;
				unsigned char *e = j2 < oh ? od + j2 * 12 : NULL, *o = e ? *(unsigned char **)(e + 8) : NULL;
				if (e && o && *(unsigned short *)e == (unsigned short)((unsigned long)g_nade[k].datum >> 16) && e[3] == 5)
				{
					const float *v = (const float *)(o + 0x88);
					float was = sqrtf(g_nade[k].v[0] * g_nade[k].v[0] + g_nade[k].v[1] * g_nade[k].v[1] + g_nade[k].v[2] * g_nade[k].v[2]);
					float now = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
					if (!g_nade[k].struck && tick - g_nade[k].thrown > 3 && (now < was * 0.7f || (g_nade[k].v[2] < 0 && v[2] >= 0)))
					{ g_nade[k].struck = 1; memcpy(g_nade[k].hit, o + 0x64, 12); }
					memcpy(g_nade[k].at, o + 0x64, 12); memcpy(g_nade[k].v, v, 12);
					k++;
					continue;
				}
				{	/* gone: it went off */
					float hx = g_nade[k].struck ? dist3(g_nade[k].hit, g_nade[k].aim) : -1, ox = dist3(g_nade[k].at, g_nade[k].aim);
					g_nade_checked++; g_nade_off += ox; g_nade_near += ox < 3.0f;
					if (g_log)
						h2n_log("bots: fight: player %d's grenade: thrown at %.2f %.2f %.2f; first struck %s%.1f wu from it; went off at %.2f %.2f %.2f, %.1f wu from it, %.1f s after the throw\n", g_nade[k].bot,
							g_nade[k].aim[0], g_nade[k].aim[1], g_nade[k].aim[2], g_nade[k].struck ? "" : "(not seen) ", hx, g_nade[k].at[0], g_nade[k].at[1], g_nade[k].at[2], ox, (tick - g_nade[k].thrown) / 30.0f);
					g_nade[k] = g_nade[--g_nnade];
				}
			}
		}
	}
	if (g_minute < 0) g_minute = tick;
	if (tick - g_minute >= 1800)
	{
		unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
		DWORD *bitmap;
		char text[600];
		size_t at = 0;
		text[0] = 0;
		if (pool && (data = *(unsigned char **)(pool + 0x44)) && (bitmap = *(DWORD **)(pool + 0x48)))
		{
			long size = *(long *)(pool + 0x24), high = *(long *)(pool + 0x38);
			for (k = 0; k < high && k < 16 && at < sizeof(text) - 40; k++)
			{
				const wchar_t *wn;
				char name[17];
				int n;
				if (!(bitmap[k >> 5] & (1u << (k & 31)))) continue;
				wn = (const wchar_t *)(data + size * k + 0x44);
				for (n = 0; n < 16 && wn[n]; n++) name[n] = (char)wn[n];
				name[n] = 0;
				at += snprintf(text + at, sizeof(text) - at, "%s%s %ld", at ? ", " : "", name, game_player_score((unsigned long)k));
			}
		}
		h2n_log("bots: fight: tick %ld: the last minute: %ld fights, %ld trigger pulls (%ld ticks firing), %ld hits, %ld enemies down after its shots, %ld blows, %ld grenades, %ld reloads, %ld weapon switches, %ld zooms, %ld hunts, %ld retreats, %ld runs in, %ld jumps, %ld crouches, %ld ways in by route, %ld retreats by route, %ld ticks on a fight's route, %ld roams toward an enemy, %ld times stuck, %ld dual wields, %ld left trigger pulls, %ld ticks firing the left gun, %ld left guns dropped, %ld power weapons taken, %ld power weapon spawns checked, %ld plasma pistol charges, %ld charged bolts, %ld charged bolts that took the shields, %ld let go too soon, %ld noob combo switches, %ld prenades, %ld prenades not thrown for a blocked arc, %ld ticks with an aim assist target, %ld sword lunges, %ld weapons gone for from memory, %ld remembered weapons found gone, %ld noob combo pairs taken up, %ld plasma pistols out to open, %ld ticks of a strafe turned round something; grenades followed: %ld, %ld went off within 3 wu of where thrown (%.1f wu on average), %ld not thrown (the arc blocked); bots died: %ld hurt a moment before, %ld not; scores: %s\n",
			tick, g_fights, g_presses, g_fire_ticks, g_hits, g_downs, g_melees, g_grenades, g_reloads, g_swaps, g_zooms, g_hunts, g_retreats, g_charges, g_jumps, g_crouches,
			g_ways_in, g_ways_out, g_routed, g_roams, g_stucks, g_duals, g_left_pulls, g_left_ticks, g_left_drops, g_power_taken, g_power_spawns, g_pp_charges, g_pp_charged, g_pp_stripped, g_pp_early, g_combos, g_prenades, g_prenade_blocked, g_assist_ticks, g_lunges, g_mem_goes, g_forgot, g_kits, g_pp_opens, g_bends, g_nade_checked, g_nade_near, g_nade_checked ? g_nade_off / g_nade_checked : 0.0, g_nade_blocked, g_died_shot, g_died_other, text);
		g_nade_checked = g_nade_near = g_nade_blocked = 0; g_nade_off = 0;
		g_died_shot = g_died_other = 0;
		g_fights = g_presses = g_fire_ticks = g_hits = g_downs = g_melees = g_grenades = g_reloads = g_swaps = g_zooms = g_hunts = g_retreats = g_charges = g_jumps = g_crouches = 0;
		g_ways_in = g_ways_out = g_routed = g_roams = g_stucks = 0;
		g_duals = g_left_pulls = g_left_ticks = g_left_drops = g_power_taken = g_power_spawns = 0;
		g_pp_charges = g_pp_charged = g_pp_stripped = g_pp_early = g_combos = g_prenades = g_prenade_blocked = g_assist_ticks = g_lunges = 0;
		g_mem_goes = g_forgot = g_kits = g_pp_opens = g_bends = 0;
		g_minute = tick;
	}
}

static void fight_over(int i, fight_state *f, long tick, const char *name, const char *why)
{
	if (g_log && f->target >= 0)
		h2n_log("bots: fight: %s's fight with player %d over (%s) after %.1f s: %ld trigger pulls, %ld hits\n", name, f->target, why, (tick - f->target_since) / 30.0f, f->fight_shots, f->fight_hits);
	f->target = -1; f->fight_shots = f->fight_hits = 0; f->retreat = 0; f->charging = 0;
}

int bots_fight_bot(int i, long tick, long unit_index, const char *name, fight_io *io)
{
	fight_state *f = &g_f[i];
	unsigned char *unit = object_get(unit_index), *w = NULL, *other = NULL, *lw = NULL;
	const weapon_kind *kind = NULL, *okind = NULL, *lkind = NULL;
	int lslot, lloaded = 0, lreserve = 0, power;
	const float *eye, *p;
	sense_target t, c;
	int k, best = -1, loaded = 0, reserve = 0, oloaded = 0, oreserve = 0, s = bots_sense_skill(), slot, hurt;
	float bd = 1e30f, own_shield, own_body;
	g_skill = s;
	io->aim = io->move = 0; io->fire = 0; io->fire_left = 0; io->drop_left = 0; io->jump = io->crouch = io->melee = io->grenade = io->reload = io->swap = io->hunt = 0; io->calm = 1;
	io->zoom = 0; io->route = 0; io->foe_d = 0;
	io->assist_target = io->assist_player = -1; io->assist_score = io->assist_score2 = 0; io->assist_marker = -1;
	if (!g_on || i < 0 || i >= 16 || !unit) return 0;
	if (f->unit != unit_index) { memset(f, 0, sizeof(*f)); f->unit = unit_index; f->target = -1; f->tplayer = -1; f->power = -1; f->kit = -1; }
	if (!g_grenade_speed)
	{
		unsigned char *def = tag_data(*(long *)unit);
		if (def && readable(def, 0x1b4)) g_grenade_speed = *(float *)(def + 0x1b0);
		h2n_log("bots: fight: %s skill: aim %.0f degrees off at first, settling in %.2f s; a grenade thrown at %.2f wu a second, gravity %.2f wu a second a second\n",
			s == 0 ? "easy" : s == 1 ? "normal" : s == 2 ? "heroic" : "legendary", k_error[s], k_settle[s], g_grenade_speed, g_gravity);
	}
	eye = bots_sense_eye(i); p = io->seated ? eye : (const float *)(unit + 0x64);   /* (seated: its +0x64 is its seat's, in the vehicle) */
	bots_sense_vitality(i, &own_shield, &own_body);
	hurt = own_shield < f->shield - 0.01f || own_body < f->body - 0.01f;
	f->shield = own_shield; f->body = own_body;
	if (hurt) f->hurt_tick = tick;
	memcpy(f->at, p, sizeof(f->at)); f->vz = *(float *)(unit + 0x88 + 8);
	/* its weapons */
	slot = (signed char)unit[0x212];
	if (slot >= 0 && slot < 4 && (w = object_get(*(long *)(unit + 0x218 + slot * 4)))) { kind = kind_of(*(long *)w); ammo(w, kind, &loaded, &reserve); }
	lslot = (signed char)unit[0x213];
	if (lslot >= 0 && lslot < 4 && lslot != slot && (lw = object_get(*(long *)(unit + 0x218 + lslot * 4)))) { lkind = kind_of(*(long *)lw); ammo(lw, lkind, &lloaded, &lreserve); }
	else lw = NULL;
	for (k = 0; k < 4; k++)
		if (k != slot && k != lslot && (other = object_get(*(long *)(unit + 0x218 + k * 4)))) { okind = kind_of(*(long *)other); ammo(other, okind, &oloaded, &oreserve); break; }
	if (!okind) other = NULL;
	if (io->seated && io->gun != 0 && io->gun != -1)
	{	/* (vehicles) a gunner's seat: the seat's weapon, the only one */
		unsigned char *gw = object_get(io->gun);
		w = lw = other = NULL; kind = lkind = okind = NULL; loaded = reserve = 0;
		if (gw) { w = gw; kind = kind_of(*(long *)gw); if (kind) ammo(w, kind, &loaded, &reserve); }
	}
	if (!kind || !kind->charge || !w) f->pp_charging = 0;
	/* (arms, for the log) dual wielding begun or over; a power weapon newly held */
	if (!!lw != f->dual)
	{
		if (lw) g_duals++;
		if (g_log) h2n_log("bots: fight: %s %s\n", name, lw ? "dual wields" : "holds one gun again");
		if (g_log && lw)
		{
			char r[48], l[48];
			rounds_text(w, kind, r, sizeof(r)); rounds_text(lw, lkind, l, sizeof(l));
			h2n_log("bots: fight: %s's guns: a %s (%s) in its right hand, a %s (%s) in its left\n", name, kind ? k_role_names[kind->role] : "nothing", r, k_role_names[lkind->role], l);
		}
		f->dual = !!lw;
	}
	if (g_log && lw && tick % 150 == 0)
	{	/* (the log) each 5 s of dual wielding: its two guns' rounds */
		char r[48], l[48];
		rounds_text(w, kind, r, sizeof(r)); rounds_text(lw, lkind, l, sizeof(l));
		h2n_log("bots: fight: %s dual wielding: right %s, left %s\n", name, r, l);
	}
	power = io->seated && io->gun != 0 && io->gun != -1 ? f->power : (kind && POWER(kind->role)) + (okind && POWER(okind->role));   /* (a gunner's seat's gun is not its own) */
	if (f->power >= 0 && power > f->power) { g_power_taken++; if (g_log) h2n_log("bots: fight: %s takes a power weapon: it holds a %s and a %s\n", name, kind ? k_role_names[kind->role] : "nothing", okind ? k_role_names[okind->role] : "nothing"); }
	f->power = power;
	{	/* (the noob combo's kit: a plasma pistol and a precise gun, newly held - not the weapons it spawned with) */
		int kit = kind && okind && ((kind->charge && okind->role == ROLE_PRECISE) || (okind->charge && kind->role == ROLE_PRECISE));
		if (kit && f->kit == 0) { g_kits++; if (g_log) h2n_log("bots: fight: %s holds a plasma pistol and a precise gun (the noob combo's pair)\n", name); }
		f->kit = kit;
	}
	/* (arms) what it sees lying about, remembered (each half second; the drive looks more often when calm) */
	if ((tick + i) % 15 == 0) remember(i, tick, unit_index);

	/* its target: the one it fights while it stays about, else the nearest noticed in sight (a much nearer one takes over) */
	if (f->target >= 0 && bots_sense_get(i, f->target, tick, &t)) { best = f->target; bd = dist3(eye, t.point); }
	for (k = 0; k < 16; k++)
	{
		float d;
		if (k == best || !bots_sense_get(i, k, tick, &c) || !c.seen) continue;
		d = dist3(eye, c.point);
		if (best < 0 || d < bd * 0.6f) { best = k; bd = d; t = c; }
	}
	/* (objectives) the player to fight first - a carrier, the juggernaut, one in the hill - once it is in sight */
	if (io->prefer >= 0 && io->prefer != best && bots_sense_get(i, io->prefer, tick, &c) && c.seen) { best = io->prefer; bd = dist3(eye, c.point); t = c; }
	/* (its target's vitality: a drop a moment after its shot is a hit; gone after its shots, an enemy down) */
	if (f->tplayer >= 0)
	{
		sense_target tt;
		int alive = bots_sense_get(i, f->tplayer, tick, &tt);
		if (alive && tick - f->fired <= 15 && (tt.shield < f->tshield - 0.01f || tt.body < f->tbody - 0.01f)) { g_hits++; f->fight_hits++; }
		if (f->pp_bolt && f->tplayer == f->pp_bolt_player && tick - f->pp_bolt <= 60 && (!alive || tt.shield < f->pp_bolt_shield - 0.3f || tt.shield <= 0.01f))
		{	/* (a charged bolt a moment ago and its shields gone down, or it down: the bolt took them) */
			g_pp_stripped++; f->pp_bolt = 0;
			if (g_log) h2n_log("bots: fight: %s's charged bolt took player %d's shields (%.2f to %.2f) after %.2f s\n", name, f->pp_bolt_player, f->pp_bolt_shield, alive ? tt.shield : 0.0f, (tick - f->pp_bolt) / 30.0f);
		}
		else if (f->pp_bolt && tick - f->pp_bolt > 60) f->pp_bolt = 0;
		if (!alive && tick - f->fired <= 30)
		{
			unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
			long who = -1;
			if (pool && (data = *(unsigned char **)(pool + 0x44))) who = *(long *)(data + *(long *)(pool + 0x24) * f->tplayer + 0x2c);
			if (who == -1 || !object_get(who) || (object_get(who)[0x10a] & 4)) g_downs++;
		}
		if (alive) { f->tshield = tt.shield; f->tbody = tt.body; }
	}
	if (best != f->target)
	{
		if (f->target >= 0) fight_over(i, f, tick, name, best >= 0 ? "another enemy nearer" : "its enemy gone");
		if (best >= 0)
		{	/* a new target: the aim's error as it first turns to it */
			f->target = best; f->target_since = tick;
			f->err_yaw = rnd_signed(i, tick, 21) * k_error[s] * DEG;
			f->err_pitch = rnd_signed(i, tick, 22) * k_error[s] * DEG * 0.6f;
			if (tick - f->last_fight > 60)
			{	/* (a new fight: a halt at its start, its first jump) */
				long halt = s == 0 ? 0 : seconds(0, s == 3 ? 0.1f : 0.2f, rnd(i, tick, 23));
				f->halt_until = tick + halt;
				f->next_jump = s == 0 ? 0 : tick + (s == 1 ? seconds(3, 5, rnd(i, tick, 24)) : s == 2 ? seconds(1, 4, rnd(i, tick, 24)) : seconds(1, 3, rnd(i, tick, 24)));
			}
			g_fights++;
			if (g_log) h2n_log("bots: fight: %s fights player %d: %.1f wu, with a %s (%d loaded, %d in reserve)\n", name, best, bd, kind ? k_role_names[kind->role] : "nothing", loaded, reserve);
		}
	}
	f->tplayer = best;
	if (best >= 0) { f->tshield = t.shield; f->tbody = t.body; if (t.seen) io->foe_d = dist3(eye, t.at) > 0.01f ? dist3(eye, t.at) : 0.01f; }

	if (io->carry)
	{	/* (objectives) it carries a flag, a ball or a bomb: no gun in hand - its eyes on an enemy close by and a blow when it comes
		   within reach (after the skill's cooldown), its feet left to the route; no switch, reload or grenade (a switch drops it) */
		f->route = 0; f->retreat = 0; f->retreat_spot = 0; f->charging = 0; f->pp_charging = 0; f->stuck = 0;
		if (best < 0) return 0;
		io->calm = 0; f->last_fight = tick;
		if (t.seen && dist3(p, t.at) < 5.0f)
		{
			float dx = t.chest[0] - eye[0], dy = t.chest[1] - eye[1], dz = t.chest[2] - eye[2];
			turn_to(io, atan2f(dy, dx), atan2f(dz, sqrtf(dx * dx + dy * dy)));
			if (tick >= f->melee_next && dist3(p, t.at) < 1.45f)
			{
				io->melee = 1; g_melees++;
				f->melee_next = tick + (s == 0 ? seconds(2, 3, rnd(i, tick, 34)) : seconds(0.9f, 1.5f, rnd(i, tick, 34)));
			}
		}
		return 1;
	}

	if (best < 0) { f->lock_hold = 0; f->lock_ok = 0; }
	if (best >= 0)
	{
		float aim[3], dx, dy, dz, h, d, yaw, pitch, yaw_off, pitch_off, cone, fire_lo, fire_hi, settle, fl;
		int role = kind ? kind->role : ROLE_UNKNOWN, ready = kind && loaded > 0, can, veh, marked = 0, lock;
		vehicle_mark vm;
		io->calm = 0;
		f->last_fight = tick;
		if (t.seen)
		{	/* (what it saw of it: a prenade's mark once it goes out of sight) */
			f->target_seen = tick;
			f->seen_player = best; f->seen_tick = tick; memcpy(f->seen_legs, t.legs, sizeof(f->seen_legs)); memcpy(f->seen_v, t.velocity, sizeof(f->seen_v));
		}
		/* the aim point: the part seen; the head of one whose shields are down with a precise gun or a sniper rifle (normal and
		   up); the feet with a blast weapon */
		memcpy(aim, t.point, sizeof(aim));
		if (t.seen && s >= 1 && t.shield <= 0 && (role == ROLE_PRECISE || role == ROLE_SNIPER)) memcpy(aim, t.head, sizeof(aim));
		if (t.seen && role == ROLE_BLAST) memcpy(aim, t.legs, sizeof(aim));
		/* (fighting vehicles) a blast weapon at one in a vehicle that is driven: at the vehicle - the part of it a lock takes,
		   nearest the aim - and the rocket launcher locks on to it */
		veh = t.seen && t.vehicle != -1 && bots_vehicle_driven(t.vehicle);
		if (veh && role == ROLE_BLAST && bots_vehicle_mark(t.vehicle, eye, io->yaw, io->pitch, &vm)) { memcpy(aim, vm.at, sizeof(aim)); marked = 1; }
		lock = marked && kind && kind->behaviour == 5 && w && !io->seated;
		if (!lock) { f->lock_hold = 0; f->lock_ok = 0; }
		/* (easy: where it was 6 ticks ago - a target that turns back is missed a moment, as a person misses it) */
		{
			int at = (int)(tick % TRACK), back = (int)((tick - 6) % TRACK);
			memcpy(f->track[at], aim, sizeof(aim)); f->track_tick[at] = tick; f->track_player[at] = best;
			if (s == 0 && tick >= 6 && f->track_tick[back] == tick - 6 && f->track_player[back] == best) memcpy(aim, f->track[back], sizeof(aim));
		}
		d = dist3(eye, aim);
		/* the lead: its motion over the projectile's flight */
		if (t.seen && kind && kind->speed > 1.0f && k_lead[s] > 0 && !lock)   /* (a locked rocket homes: the aim on the part to lock) */
		{
			float flight = d / kind->speed;
			if (flight > 1.0f) flight = 1.0f;
			aim[0] += t.velocity[0] * flight * k_lead[s]; aim[1] += t.velocity[1] * flight * k_lead[s]; aim[2] += t.velocity[2] * flight * k_lead[s] * 0.5f;
		}
		dx = aim[0] - eye[0]; dy = aim[1] - eye[1]; dz = aim[2] - eye[2]; h = sqrtf(dx * dx + dy * dy);
		/* the error settles while the target stays in sight, with a tremble; at range it never goes below the skill's floor */
		settle = expf(-1.1f / (k_settle[s] * 30));
		f->err_yaw = f->err_yaw * settle + rnd_signed(i, tick, 25) * k_error[s] * 0.04f * DEG;
		f->err_pitch = f->err_pitch * settle + rnd_signed(i, tick, 26) * k_error[s] * 0.03f * DEG;
		fl = d > 10 ? k_floor[s] * (d - 10) / 10 * DEG : 0;
		if (fl > 0)
		{
			float r = rnd_signed(i, tick, 27);
			if (fabsf(f->err_yaw) < fl) f->err_yaw = (f->err_yaw < 0 ? -1 : 1) * fl * (1 + 0.3f * fabsf(r));
			if (fabsf(f->err_pitch) < fl * 0.6f) f->err_pitch = (f->err_pitch < 0 ? -1 : 1) * fl * 0.6f * (1 + 0.3f * fabsf(r));
		}
		yaw = atan2f(dy, dx); pitch = atan2f(dz, h);
		/* a grenade: aimed first (the arc to the target's feet, ahead of it from heroic; a prenade's, where it went out of sight),
		   thrown once the aim is on, the aim held while it leaves the hand */
		if (!t.seen && !io->seated) prenade(i, f, tick, eye, unit, s, lw && (lloaded > 0 || lreserve > 0), name);
		if (!io->seated && (tick < f->throw_aim_until || tick < f->throw_hold_until)) throw_step(i, f, tick, eye, unit, io);
		else turn_to(io, yaw + f->err_yaw, pitch + f->err_pitch);
		/* fire: at a target in sight, the aim on it (its size at that distance, times the skill's cone), within the weapon's
		   reach (not so near a blast weapon hurts itself), no teammate in the line */
		yaw_off = fabsf(angle_between(angle_wrap(yaw), io->yaw)); pitch_off = fabsf(pitch - io->pitch);
		cone = atanf(0.35f / (d > 0.5f ? d : 0.5f)) * k_cone[s] + 0.01f;
		fire_hi = k_band_hi[role] * 1.25f; fire_lo = role == ROLE_BLAST ? 3.5f : 0;
		if (io->seated && io->gun != 0 && io->gun != -1 && fire_hi < SEAT_GUN_REACH) fire_hi = SEAT_GUN_REACH;   /* (a vehicle's gun: the Warthog's chaingun carries further than a rifle in hand) */
		can = t.seen && ready && yaw_off < cone && pitch_off < cone * 1.5f && d >= fire_lo && d <= fire_hi && tick >= f->throw_aim_until && tick >= f->throw_hold_until
			&& !bots_sense_friend_in_line(i, eye, aim);
		/* (a sniper rifle zoomed at a target past 6, a precise gun past 15 from heroic; a hit knocks the zoom out: again after the
		   skill's moment, not firing past 10 meanwhile) */
		if (hurt && s >= 1) f->zoom_block_until = tick + (s == 1 ? seconds(0.6f, 0.8f, rnd(i, tick, 28)) : s == 2 ? seconds(0.4f, 0.5f, rnd(i, tick, 28)) : seconds(0.15f, 0.22f, rnd(i, tick, 28)));
		if (kind && kind->zoom > 0 && s >= 1 && ((role == ROLE_SNIPER && d > 6) || (role == ROLE_PRECISE && s >= 2 && d > 15)))
		{
			if (tick >= f->zoom_block_until) { io->zoom = 1; g_zooms += tick == f->target_since; }
			else if (role == ROLE_SNIPER && d > 10) can = 0;
		}
		/* (aim assist) what a player's control finds under this aim: the enemy in sight, scored by the guns' cones (the chest, a ball
		   of 0.3 wu) - sent with the action, as a player's is */
		if (g_assist && lock)
		{	/* (the lock) the vehicle's part under the aim, scored as the game scores it (the weapon's cone, unzoomed - tracking
			   unzooms -, the part's radius, the lock's reach): a full score with the trigger held locks on
			   (weapon_set_control_input, retail 0x100430; unit_get_lock_on_target, 0x1061c0) */
			float sc = assist_score(kind, 0, eye, io->yaw, io->pitch, vm.at, vm.radius > 0.05f ? vm.radius : 0.3f, 0);
			if (vm.reach > 0 && d > vm.reach) sc = 0;
			if (sc > 0) { io->assist_target = vm.object; io->assist_marker = vm.marker; io->assist_player = vm.player; io->assist_score = sc; g_assist_ticks++; }
		}
		else if (g_assist && t.seen && t.vehicle == -1)
		{
			float sc = assist_score(kind, io->zoom, eye, io->yaw, io->pitch, t.chest, 0.3f, 0);
			float sc2 = lw ? assist_score(lkind, 0, eye, io->yaw, io->pitch, t.chest, 0.3f, 1) : 0;
			if (sc > 0 || sc2 > 0)
			{
				unsigned char *tu = object_get(t.unit);
				io->assist_target = t.unit; io->assist_player = tu ? *(long *)(tu + 0x13c) : -1;
				io->assist_score = sc; io->assist_score2 = sc2; g_assist_ticks++;
			}
		}
		if (role == ROLE_BLADE)
		{	/* (the sword: a press within reach; with the aim assist's full score the game lunges at the target, from further) */
			int lunge = io->assist_score >= 1.0f;
			if (t.seen && ((d < 2.0f && yaw_off < cone * 2) || lunge) && tick >= f->blade_next)
			{ io->fire = 1; f->blade_next = tick + 20; g_presses++; f->fight_shots++; f->fired = tick; if (lunge && d >= 2.0f) g_lunges++; }
		}
		else if (kind && kind->charge && w)
		{	/* (the plasma pistol) a charged bolt at an enemy whose shields are up: the trigger held until the charge is full (its
			   trigger's state 2, weapon +0x20c), let go with the aim on it - the bolt follows the aim assist's target and takes its
			   shields - then (the noob combo) the other gun out for the head; a plain bolt a press otherwise */
			int st = (signed char)w[0x20c];
			short left_ticks = *(const short *)(w + 0x20e);
			int hot = *(const unsigned short *)(w + 0x16c) & 2;   /* (overheated, venting - after a charged bolt: weapon +0x16c bit 1; no trigger works) */
			if (f->pp_plan_fight != f->target_since) { f->pp_plan_fight = f->target_since; f->pp_plan = rnd(i, f->target_since, 49) < k_charge[s]; }
			if (!f->pp_charging && f->pp_plan && ready && t.seen && t.shield > 0.4f && d <= 18 && tick >= f->pp_next && tick >= f->throw_aim_until
				&& tick >= f->throw_hold_until && !hot && *(const float *)(w + 0x184) < 0.85f && !bots_sense_friend_in_line(i, eye, aim))
			{
				f->pp_charging = 1; f->pp_since = tick; f->pp_s1 = 0; f->pp_full = 0; g_pp_charges++;
				f->pp_early = rnd(i, tick, 50) < k_early[s] ? tick + 4 + (long)(rnd(i, tick, 51) * (kind->charge_time * 30 - 6)) : 0;
			}
			if (f->pp_charging)
			{
				int let_go = 0;
				io->fire = 1;
				if (st != 2) f->pp_full = 0; else if (!f->pp_full) f->pp_full = tick;
				if (st == 1 && !f->pp_s1) f->pp_s1 = tick;
				if (st == 2 && t.seen && yaw_off < cone * 1.5f && pitch_off < cone * 2 && (io->assist_score > 0 || !g_assist)) let_go = 1;
				else if (st == 2 && ((kind->charged_hold > 0 && kind->charged_act && left_ticks <= 6) || tick - f->pp_full > 90)) let_go = 2;   /* (the charge about to go by itself, or held 3 s) */
				else if (f->pp_early && tick >= f->pp_early && st == 1) let_go = 3;          /* (too soon: a plain bolt) */
				else if (st != 2 && (f->pp_s1 ? tick - f->pp_s1 > (long)(30 * kind->charge_time) + 15 : tick - f->pp_since > 20)) let_go = 4;   /* (no charge came: the hold not taken in 20 ticks, or no full charge in its time) */
				if (let_go)
				{
					io->fire = 0; f->pp_charging = 0; f->pp_next = tick + 20; f->fired = tick; g_presses++; f->fight_shots++;
					if (st != 2) g_pp_early++;
					else
					{
						g_pp_charged++;
						if (t.shield > 0.3f) { f->pp_bolt = tick; f->pp_bolt_player = best; f->pp_bolt_shield = t.shield; }
						if (!lw && other && okind && oloaded > 0 && !okind->charge && (okind->role == ROLE_PRECISE || okind->role == ROLE_SPRAY || okind->role == ROLE_SCATTER)
							&& rnd(i, tick, 52) < k_combo[s])
						{ f->combo_until = tick + 90; f->swap_next = tick; }
					}
					if (g_log) h2n_log("bots: fight: %s lets go of its plasma pistol's charge after %.2f s (trigger state %d: %s) at player %d, %.1f wu, its shields %.2f, aim assist %.2f%s\n",
						name, (tick - f->pp_since) / 30.0f, st, let_go == 1 ? "charged, on it" : let_go == 2 ? "charged, held long" : let_go == 3 ? "too soon" : "no charge came",
						best, d, t.shield, io->assist_score, tick < f->combo_until ? " - the noob combo: its other gun out" : "");
				}
				else { f->fired = tick; g_fire_ticks++; }
			}
			else if (can && tick >= f->next_press)
			{
				io->fire = 1; g_presses++; f->fight_shots++; f->fired = tick; g_fire_ticks++;
				f->next_press = tick + 7 + (long)(rnd(i, tick, 31) * (1 + k_pause[s] / 3));
			}
		}
		else if (lock && ready && (f->lock_hold || d <= kind->cone * 0.5f))
		{	/* (fighting vehicles: the rocket launcher at a vehicle within the lock's reach) the trigger held once the lock has been on
			   offer two ticks running; the game locks on half a second later (the trigger's state, weapon +0x20c: 5, then 6 -
			   weapons.cpp 0x103c40, 0x103bd0): let go then, the rocket homes on it. The lock lost (state 7: nothing fires), the
			   rocket gone at the press (state 0: no lock was taken) or 2 s held: let go */
			int st = w[0x20c];
			int can_lock = t.seen && d >= fire_lo && tick >= f->throw_aim_until && tick >= f->throw_hold_until && !bots_sense_friend_in_line(i, eye, aim);
			if (f->lock_hold)
			{
				if (st == 6)
				{
					if (g_log) h2n_log("bots: fight: %s fires a locked rocket at player %d's vehicle, %.1f wu, after %.2f s\n", name, best, d, (tick - f->lock_hold) / 30.0f);
					f->lock_hold = 0; f->next_press = tick + 24; f->fired = tick; f->fight_shots++; g_presses++; bots_vehicle_note_rocket(1);
				}
				else if (st == 7 || (st == 0 && tick - f->lock_hold > 3) || tick - f->lock_hold > 60)
				{
					if (g_log) h2n_log("bots: fight: %s lets go of the rocket launcher's trigger unlocked (state %d, %.2f s)\n", name, st, (tick - f->lock_hold) / 30.0f);
					if (st != 7) { f->fired = tick; f->fight_shots++; g_presses++; }
					f->lock_hold = 0; f->next_press = tick + 15; bots_vehicle_note_rocket(2);
				}
				else io->fire = 1;
			}
			else if (can_lock && tick >= f->next_press && io->assist_score >= 1.0f)
			{
				if (++f->lock_ok >= 2) { io->fire = 1; f->lock_hold = tick; f->lock_ok = 0; bots_vehicle_note_rocket(0); }
			}
			else f->lock_ok = 0;
			if (io->fire) g_fire_ticks++;
		}
		else if (can)
		{
			if (kind->trigger == TRIG_AUTO)
			{	/* bursts, with pauses between */
				if (tick < f->burst_until) io->fire = 1;
				else if (tick >= f->pause_until)
				{
					f->burst_until = tick + k_burst[s] + (long)(rnd(i, tick, 29) * 4);
					f->pause_until = f->burst_until + k_pause[s] + (long)(rnd(i, tick, 30) * 4);
					io->fire = 1; g_presses++; f->fight_shots++;
				}
			}
			else if (tick >= f->next_press)
			{	/* a press a shot, let go between: as fast as the weapon fires, a little slower for the less skilled */
				long tap = kind->rate > 0.1f ? (long)(30 / kind->rate + 0.5f) : 7;
				/* (a burst gun - the battle rifle: its rate is its rounds' within a burst - a burst each 0.37 s; a sniper rifle, a
				   blast weapon: their own cycle, a human's pace) */
				if (role == ROLE_PRECISE && kind->rate > 6) tap = 11;
				else if (role == ROLE_SNIPER && tap < 18) tap = 18;
				else if (role == ROLE_BLAST && tap < 24) tap = 24;
				if (tap < 2) tap = 2; else if (tap > 60) tap = 60;
				io->fire = 1; g_presses++; f->fight_shots++;
				f->next_press = tick + tap + (long)(rnd(i, tick, 31) * (1 + k_pause[s] / 3));
			}
			if (io->fire) { f->fired = tick; g_fire_ticks++; }
		}
		/* (dual wielding) the left-hand gun by the left trigger, on the same aim, within its own reach: bursts with an automatic, a
		   press a shot otherwise, at its own pace */
		if (lw && lkind && t.seen && lloaded > 0 && yaw_off < cone && pitch_off < cone * 1.5f && d <= k_band_hi[lkind->role] * 1.25f
			&& tick >= f->throw_aim_until && tick >= f->throw_hold_until && !bots_sense_friend_in_line(i, eye, aim))
		{
			if (lkind->trigger == TRIG_AUTO)
			{
				if (tick < f->lburst_until) io->fire_left = 1;
				else if (tick >= f->lpause_until)
				{
					f->lburst_until = tick + k_burst[s] + (long)(rnd(i, tick, 46) * 4);
					f->lpause_until = f->lburst_until + k_pause[s] + (long)(rnd(i, tick, 47) * 4);
					io->fire_left = 1; g_left_pulls++;
				}
			}
			else if (tick >= f->lnext_press)
			{
				long tap = lkind->rate > 0.1f ? (long)(30 / lkind->rate + 0.5f) : 7;
				if (tap < 3) tap = 3; else if (tap > 30) tap = 30;
				io->fire_left = 1; g_left_pulls++;
				f->lnext_press = tick + tap + (long)(rnd(i, tick, 48) * (1 + k_pause[s] / 3));
			}
			if (io->fire_left) { f->fired = tick; g_left_ticks++; }
		}
		if (io->seated) { f->route = 0; f->retreat = 0; f->retreat_spot = 0; f->stuck = 0; f->dry_pick = 0; return 1; }   /* (a seat: its aim and trigger only) */
		/* its weapon: empty with rounds to load, a reload; dry, the other; the other much better at this distance, a switch.
		   Dual wielding: no switch (the game keeps both guns out while both hands hold one); the left gun dry, it is dropped (Y) */
		if (kind && loaded <= 0 && reserve > 0 && tick >= f->reload_next) { io->reload = 1; f->reload_next = tick + 45; g_reloads++; }
		if (lw && lkind && lloaded <= 0 && lreserve > 0 && tick >= f->reload_next) { io->reload = 1; f->reload_next = tick + 45; g_reloads++; }
		if (lw)
		{
			if (tick >= f->swap_next && lloaded <= 0 && lreserve <= 0) { io->drop_left = 1; f->swap_next = tick + 90; g_left_drops++; }
		}
		else if (other && okind && okind->charge && kind && kind->role == ROLE_PRECISE && loaded + reserve > 0 && tick - f->swap_at >= 30 && !f->pp_charging
			&& tick >= f->combo_until && f->pp_open_fight != f->target_since && t.seen && t.shield > 0.4f && d >= 4 && d <= 16 && oloaded > 0
			&& *(const float *)(other + 0x184) < 0.85f && tick >= f->throw_aim_until && tick >= f->throw_hold_until)
		{	/* (the noob combo: a new fight, its precise gun out and a plasma pistol its other gun, the enemy's shields up - by the skill's
			   chance the pistol out, to open with a charged bolt; once it is let go the precise gun comes back for the head. Once a
			   fight, a second after its last switch: not held back by the switches' wait - a switch when calm, just before, held
			   it back past the enemy's shields) */
			f->pp_open_fight = f->target_since;
			if (rnd(i, f->target_since, 54) < k_charge[s])
			{
				io->swap = 1; f->swap_next = tick + 90; f->swap_at = tick; g_swaps++; g_pp_opens++;
				f->pp_plan_fight = f->target_since; f->pp_plan = 1;
				if (g_log) h2n_log("bots: fight: %s takes out its plasma pistol to open on player %d with a charged bolt (%.1f wu, its shields %.2f)\n", name, best, d, t.shield);
			}
		}
		else if (other && okind && okind->role == ROLE_PRECISE && kind && kind->charge && loaded > 0 && f->pp_plan_fight == f->target_since && f->pp_plan
			&& tick >= f->combo_until && t.seen && t.shield > 0.4f && d <= 18)
		{	/* (the noob combo the other way: the pistol in hand - just taken up - and the precise gun its other, a new fight with the
			   enemy's shields up and its charge meant (k_charge): the pistol kept out to open, not put away for the precise gun at
			   this distance before the aim is on and the charge begun) */
			if (f->pp_open_fight != f->target_since)
			{
				f->pp_open_fight = f->target_since; g_pp_opens++;
				if (g_log) h2n_log("bots: fight: %s keeps its plasma pistol out to open on player %d with a charged bolt (%.1f wu, its shields %.2f)\n", name, best, d, t.shield);
			}
		}
		else if (other && tick >= f->swap_next && oloaded > 0 && !f->pp_charging
			&& ((tick < f->combo_until && kind && kind->charge) || (kind && loaded <= 0 && reserve <= 0) || !kind
				|| (veh && okind->role == ROLE_BLAST && role != ROLE_BLAST && d > 5 && d < 30)   /* (fighting vehicles: a blast weapon out for a vehicle) */
				|| (!(tick < f->combo_until && okind->charge) && !(veh && role == ROLE_BLAST && loaded + reserve > 0) && misfit(role, d) - misfit(okind->role, d) > 0.6f)))
		{
			io->swap = 1; f->swap_next = tick + 90; f->swap_at = tick; g_swaps++;
			if (tick < f->combo_until && kind && kind->charge) { g_combos++; if (g_log) h2n_log("bots: fight: %s takes out its %s (the noob combo)\n", name, k_role_names[okind->role]); }
		}
		/* a blow close up: the skill's reach, a moment's wait within it, a cooldown after (OpenCE bots_combat_melee) */
		{
			float reach = 1.1f, chance = 1.0f, fx = t.facing[0], fy = t.facing[1], bx = eye[0] - t.at[0], by = eye[1] - t.at[1];
			float fl2 = sqrtf(fx * fx + fy * fy), bl = sqrtf(bx * bx + by * by);
			int back = fl2 > 0.01f && bl > 0.01f && (fx * bx + fy * by) / (fl2 * bl) < -0.416f;
			if (s == 0) chance = 0.8f;
			else if (s >= 2 && !back && t.shield >= (s == 3 ? 0.4f : 0.1f) && !f->charging && role != ROLE_BLADE) reach = 0.6f;
			if (role == ROLE_BLADE) reach = 1.3f;
			/* (dual wielding a blow drops the left gun: none unless the left gun is about dry - two guns close up are the better) */
			if (lw && (lkind->battery ? *(const float *)(lw + 0x184) < 0.9f : lloaded + lreserve >= 5)) reach = 0;
			if (tick >= f->melee_next && t.seen && dist3(p, t.at) < reach + 0.35f)
			{
				if (!f->melee_ready) f->melee_ready = tick + (s == 0 ? seconds(0.6f, 1.5f, rnd(i, tick, 32)) : s == 1 ? seconds(0.35f, 0.7f, rnd(i, tick, 32)) : s == 2 ? seconds(0.25f, 0.5f, rnd(i, tick, 32)) : seconds(0.1f, 0.3f, rnd(i, tick, 32)));
				if (tick >= f->melee_ready)
				{
					f->melee_ready = 0;
					if (rnd(i, tick, 33) < chance) { io->melee = 1; g_melees++; }
					f->melee_next = tick + (s == 0 ? seconds(2, 3, rnd(i, tick, 34)) : s == 1 ? seconds(1.2f, 1.7f, rnd(i, tick, 34)) : s == 2 ? seconds(1, 1.5f, rnd(i, tick, 34)) : seconds(0.9f, 1.3f, rnd(i, tick, 34)));
				}
			}
			else f->melee_ready = 0;
		}
		/* a grenade at middle range (OpenCE bots_combat_grenade: easy rarely, but often about to die; the others at the skill's
		   rate, heroic and up more at first contact and about to die) */
		if (t.seen && d > 6 && d < 18 && tick >= f->grenade_next && unit[0x23e] + unit[0x23f] > 0 && tick >= f->throw_hold_until && tick >= f->throw_aim_until && !lw && !f->pp_charging)
		{
			int dying = own_shield <= 0.02f && own_body < 0.6f, first = tick - t.noticed < 45;
			float rate = s == 0 ? (dying ? 0.6f : 0.02f) : k_grenade[s] * 3 + (s >= 2 ? (first ? 0.5f : 0) + (dying ? 0.6f : 0) : 0);
			if (rnd(i, tick, 35) < rate / 30)
			{
				float lead = s >= 2 ? 1.0f : 0.0f, flight = g_grenade_speed > 0 ? h / g_grenade_speed : 1.0f;
				float lx = t.velocity[0] * flight * lead, ly = t.velocity[1] * flight * lead, ll = sqrtf(lx * lx + ly * ly);
				if (ll > 3.5f) { lx *= 3.5f / ll; ly *= 3.5f / ll; }
				f->throw_at[0] = t.legs[0] + lx; f->throw_at[1] = t.legs[1] + ly; f->throw_at[2] = t.legs[2] - 0.2f;
				if (lead > 0 && !bots_nav_floor_safe(f->throw_at))
				{	/* (ahead of it there is no floor: at its feet) */
					f->throw_at[0] = t.legs[0]; f->throw_at[1] = t.legs[1];
				}
				if (!arc_clear(eye, f->throw_at)) { f->grenade_next = tick + 30; g_nade_blocked++; goto no_throw; }
				f->throw_aim_until = tick + 20;
				f->grenade_next = tick + (s == 0 ? seconds(3, 10.5f, rnd(i, tick, 36)) : s == 1 ? seconds(1, 6, rnd(i, tick, 36)) : s == 2 ? seconds(0.5f, 5.5f, rnd(i, tick, 36)) : seconds(0.1f, 5.1f, rnd(i, tick, 36)));
			no_throw:;
			}
		}
		/* its feet (not on a traversal): a strafe to a side for a while, nearer or further to keep its weapon's distance, halts,
		   a retreat when losing, a run in to finish a won fight, a step in for a blow, jumps and crouches of the skill's rhythm */
		if ((!kind || (loaded <= 0 && reserve <= 0)) && (!other || (oloaded <= 0 && oreserve <= 0)) && (!lw || (lloaded <= 0 && lreserve <= 0)))
		{	/* (nothing to shoot: a weapon in sight is gone for - the drive takes it - and it strikes whoever comes close) */
			if ((tick + i) % 15 == 0)
			{
				float at[3]; int how, first; const char *why;
				f->dry_pick = bots_fight_pickup(i, tick, unit_index, name, 0, at, &how, &first, &why) != -1;
			}
		}
		else f->dry_pick = 0;
		{	/* (objectives) pressing on to the objective, the fight has the feet only for an enemy within 8 or a retreat; holding a
			   zone from outside it, only for one within 4 (else the drive takes it back in) */
			float txy = dist_xy(p, t.at);
			if ((io->press && txy > 8.0f && !f->retreat) || (io->zone && dist_xy(p, io->zone_at) > io->zone_r + 1.0f && txy > 4.0f))
			{ f->route = 0; f->retreat = 0; f->retreat_spot = 0; f->charging = 0; f->stuck = 0; goto feet_done; }
		}
		if (!io->transit && !f->dry_pick)
		{
			float to = atan2f(t.at[1] - p[1], t.at[0] - p[0]), fwd = 0, side, step[2], l, keep = k_keep[role];
			float dxy = sqrtf((t.at[0] - p[0]) * (t.at[0] - p[0]) + (t.at[1] - p[1]) * (t.at[1] - p[1]));
			float conf = confidence(own_shield, own_body, t.shield, t.body, dxy, keep, kind && kind->capacity > 0 ? (float)loaded / kind->capacity : 1.0f, p[2] - t.at[2]);
			if (tick >= f->strafe_until)
			{
				if (f->strafe_until && s >= 1)
				{	/* (a halt at a new strafe: normal 2 in 10 for 1-2 s, heroic 1 in 10 briefly, legendary 1 in 20 more briefly) */
					float chance = s == 1 ? 0.2f : s == 2 ? 0.1f : 0.05f;
					if (rnd(i, tick, 37) < chance) f->halt_until = tick + (s == 1 ? seconds(1, 2, rnd(i, tick, 38)) : s == 2 ? seconds(0.1f, 0.2f, rnd(i, tick, 38)) : seconds(0.05f, 0.1f, rnd(i, tick, 38)));
				}
				f->strafe = rnd(i, tick, 39) < 0.5f ? -1.0f : 1.0f; f->bend_next = tick;
				f->strafe_until = tick + (s == 0 ? seconds(1.5f, 3, rnd(i, tick, 40)) : s == 1 ? seconds(2, 4, rnd(i, tick, 40)) : s == 2 ? seconds(1, 2, rnd(i, tick, 40)) : seconds(0.2f, 0.8f, rnd(i, tick, 40)));
			}
			side = f->strafe;
			if (role == ROLE_BLADE || role == ROLE_SCATTER) fwd = dxy > keep + 0.6f ? 1.0f : 0;
			else fwd = dxy > keep * 1.3f ? 0.8f : dxy < keep * 0.6f ? -0.5f : 0;
			if (tick < f->halt_until) side = 0;
			/* (retreat, normal and up: losing - confidence under 0.1, its shields under 0.3 - for a moment; at least 2 s (heroic 3),
			   over when its shields or its confidence are back, 7 s at most, not again for 6 s) */
			if (f->retreat)
			{
				long length = tick - f->retreat_started;
				if (length >= 210 || (length >= (s >= 2 ? 90 : 60) && (own_shield >= 0.95f || conf >= 0.6f))) { f->retreat = 0; f->retreat_next = tick + 180; if (f->route == 2) f->route = 0; }
			}
			else if (s >= 1 && tick >= f->retreat_next && ((conf < 0.1f && own_shield < 0.3f) || (s == 3 && own_shield <= 0 && conf < 0.35f)))
			{
				if (!f->low_since) f->low_since = tick;
				if (tick - f->low_since >= 6 + (long)(12 * rnd(i, f->low_since, 41))) {
					f->retreat = 1; f->retreat_started = tick; f->low_since = 0; g_retreats++;
					/* (a spot to retreat to, by route: away from the enemy, out of its sight if it can) */
					if ((f->retreat_spot = io->zone ? 0 : retreat_spot(i, tick, p, t.at, t.head, f->route_to)))   /* (holding a zone: it backs off in it) */
					{
						f->route = 2; g_ways_out++;
						if (g_log) h2n_log("bots: fight: %s retreats by route to %.2f %.2f %.2f (%.1f wu off, %.1f wu from its enemy)\n", name,
							f->route_to[0], f->route_to[1], f->route_to[2], dist3(p, f->route_to), dist3(t.at, f->route_to));
					}
				}
			}
			else f->low_since = 0;
			if (f->retreat && f->route == 2 && (p[0] - f->route_to[0]) * (p[0] - f->route_to[0]) + (p[1] - f->route_to[1]) * (p[1] - f->route_to[1]) < 1.5f * 1.5f
				&& fabsf(p[2] - f->route_to[2]) < 1.2f) { f->route = 0; f->retreat_spot = 2; }   /* (there) */
			if (f->retreat && f->retreat_spot == 2) { fwd = 0; side = f->strafe * 0.6f; }   /* (at its spot: strafes there) */
			else if (f->retreat) { fwd = -1; side = f->strafe * 0.5f; }
			else if (s >= 2 && conf >= 0.6f && t.shield <= 0.05f && t.body < 0.5f && dxy < 6 && dxy > 0.8f)
			{	/* (run in to finish it, heroic and up) */
				if (!f->charging) g_charges++;
				f->charging = 1; fwd = 1; side = f->strafe * 0.25f;
			}
			else
			{
				f->charging = 0;
				if ((s == 0 && dxy < 2.5f && t.shield < 0.5f) || (s == 1 && dxy < 3.5f && t.shield < 0.8f) || (s >= 2 && dxy < 4.0f)) { fwd = 1; side = f->strafe * 0.3f; }   /* (a step in for a blow) */
			}
			/* (routed moves) closing in by the map's routes when the enemy is on another level, the straight way is no floor or is
			   walled at the knee, or it is stuck; looked at again each 3 s (once the straight way is clear on the same level, at once) */
			{
				float dz = t.at[2] - p[2];
				int in = !f->retreat && !f->charging && (fwd > 0 || ((role == ROLE_BLADE || role == ROLE_SCATTER) && fabsf(dz) > 1.2f && dxy > 1.0f));
				if (!in) { if (f->route == 1) { f->route = 0; f->route_next = tick + 10; } }
				else if (f->route == 1 && fabsf(dz) < 1.0f && f->stuck < 20 && tick - f->route_check >= 15 && tick < f->route_until)
				{
					f->route_check = tick;
					if (straight_way(p, t.at)) { f->route = 0; f->route_next = tick + 15; }
				}
				else if (f->route != 2 && (f->route == 1 ? tick >= f->route_until : tick >= f->route_next))
				{
					int why = io->zone ? 0 : fabsf(dz) > 1.2f ? 1 : f->stuck >= 20 ? 3 : 0;   /* (holding a zone: no way in by route) */
					if (!why && !io->zone && (f->route == 1 || tick - f->route_check >= 10)) { f->route_check = tick; if (!straight_way(p, t.at)) why = 2; }
					if (why && f->route != 1)
					{
						g_ways_in++;
						if (g_log) h2n_log("bots: fight: %s closes in by route: %s (%.1f wu off, %+.1f wu up)\n", name,
							why == 1 ? "its enemy on another level" : why == 2 ? "the straight way is no floor or is walled" : "stuck", dxy, dz);
					}
					if (why) { f->route = 1; f->route_until = tick + 90; f->stuck = 0; }
					else f->route = 0;
				}
				if (f->route == 1) memcpy(f->route_to, t.at, sizeof(f->route_to));
			}
			step[0] = cosf(to) * fwd - sinf(to) * side; step[1] = sinf(to) * fwd + cosf(to) * side;
			l = sqrtf(step[0] * step[0] + step[1] * step[1]);
			if (l > 1) { step[0] /= l; step[1] /= l; }
			if (io->press && !f->retreat && !f->charging && !f->route)
			{	/* (objectives) pressing on: the step leans toward the objective where the straight way there is floor on its level
				   (looked at each half second) - a fight on the way moves it on */
				float ox = io->press_at[0] - p[0], oy = io->press_at[1] - p[1], od = sqrtf(ox * ox + oy * oy);
				if (tick - f->press_check >= 15) { f->press_check = tick; f->press_ok = od > 1.0f && fabsf(io->press_at[2] - p[2]) < 1.5f && straight_way(p, io->press_at); }
				if (f->press_ok && od > 1.0f)
				{
					step[0] += ox / od * 0.6f; step[1] += oy / od * 0.6f;
					l = sqrtf(step[0] * step[0] + step[1] * step[1]);
					if (l > 1) { step[0] /= l; step[1] /= l; }
				}
			}
			if (!f->route && (step[0] || step[1]))
			{	/* (strafes round corners) a way that is floor and clear at the knee, looked at each 4 ticks (at once when the floor ends
				   under the way it goes): the step as it is, else turned toward the enemy or away from it by 30, 60, then 90 degrees -
				   the way that keeps its weapon's distance first - so it goes along a wall, round a corner or a crate instead of into
				   it; none clear, the other side (below) */
				float bent[2];
				turned(step, f->bend == 9 ? 0 : f->bend, bent);
				if (tick >= f->bend_next || !floor_ok(p, bent, 1.2f))
				{
					static const float k_turns[7] = { 0, 0.52f, -0.52f, 1.05f, -1.05f, 1.57f, -1.57f };
					float ex = cosf(to), ey = sinf(to), toward = step[0] * ey - step[1] * ex >= 0 ? 1.0f : -1.0f;   /* (the turn toward the enemy) */
					float pref = fwd < 0 || (fwd == 0 && dxy < keep) ? -toward : toward;
					int n;
					for (n = 0; n < 7; n++) { turned(step, k_turns[n] * pref, bent); if (way_ok(p, bent)) break; }
					f->bend = n < 7 ? k_turns[n] * pref : 0; f->bend_next = tick + 4;
					if (n == 7) f->bend = 9;                                /* (none clear) */
				}
				if (f->bend != 9 && f->bend) { turned(step, f->bend, bent); step[0] = bent[0]; step[1] = bent[1]; g_bends++; }
			}
			else f->bend = 0;
			if (f->bend == 9 || !floor_ok(p, step, 1.2f))
			{	/* (no floor that way: the other side; straight on or back; to the side alone; else stand - and the other side next) */
				float tries[3][2] = { { fwd, -side }, { fwd, 0 }, { 0, -side } };
				int n;
				for (n = 0; n < 3; n++)
				{
					step[0] = cosf(to) * tries[n][0] - sinf(to) * tries[n][1]; step[1] = sinf(to) * tries[n][0] + cosf(to) * tries[n][1];
					l = sqrtf(step[0] * step[0] + step[1] * step[1]);
					if (l > 1) { step[0] /= l; step[1] /= l; }
					if ((step[0] || step[1]) && floor_ok(p, step, 1.2f)) break;
				}
				if (n == 3) step[0] = step[1] = 0;
				if (n != 1) { f->strafe = -f->strafe; f->bend = 0; f->bend_next = tick + 1; }   /* (the other side looked at afresh) */
			}
			if (io->zone && io->zone_r >= 1.0f)
			{	/* (objectives: holding a zone) past half its size the step loses the part that leads out (h2r zones::within) */
				float ox = p[0] - io->zone_at[0], oy = p[1] - io->zone_at[1], od = sqrtf(ox * ox + oy * oy), radial;
				if (od > 0.5f * io->zone_r && od > 1e-4f && (radial = (step[0] * ox + step[1] * oy) / od) > 0)
				{ step[0] -= ox / od * radial; step[1] -= oy / od * radial; }
			}
			if (tick < f->throw_aim_until || tick < f->throw_hold_until) step[0] = step[1] = 0;   /* (a grenade carries the thrower's speed: it stands to throw) */
			io->move = 1; io->step[0] = step[0]; io->step[1] = step[1];
			{	/* (stuck: wanting half a stick or more and moving under 0.4 wu a second for 2/3 s - against a wall, a rail - closing in
				   goes by route; strafing, the other way) */
				const float *v = (const float *)(unit + 0x88);
				if (!f->route && step[0] * step[0] + step[1] * step[1] > 0.25f && v[0] * v[0] + v[1] * v[1] < 0.16f) f->stuck++; else f->stuck = 0;
				if (f->stuck == 20)
				{
					g_stucks++;
					if (fwd <= 0 || f->retreat) { f->strafe = -f->strafe; f->strafe_until = tick + seconds(1, 2, rnd(i, tick, 45)); f->stuck = 0; f->bend = 0; f->bend_next = tick + 1; }
				}
			}
			if (f->next_jump && tick >= f->next_jump && tick >= f->throw_aim_until && tick >= f->throw_hold_until && !f->route && !io->zone)   /* (holding a zone: no jump carries it out) */
			{
				f->next_jump = tick + (s == 1 ? seconds(3, 5, rnd(i, tick, 42)) : s == 2 ? seconds(1, 4, rnd(i, tick, 42)) : seconds(1, 3, rnd(i, tick, 42)));
				{	/* (a jump flies on the way it is going - the air hardly steers it - as well as the way it steps: floor both ways, out
					   to as far as it carries, 1.3 s at its speed) */
					const float *v = (const float *)(unit + 0x88);
					float speed = sqrtf(v[0] * v[0] + v[1] * v[1]), carry = speed * 1.3f > 2.4f ? speed * 1.3f : 2.4f;
					if (floor_ok(p, step[0] || step[1] ? step : v, 2.4f) && (speed < 0.3f || floor_ok(p, v, carry))) { io->jump = 1; g_jumps++; f->jumped = tick; }
				}
			}
			if (s >= 1 && !f->retreat && !f->charging && !f->route)
			{	/* (a crouch now and then while it strafes: normal 0.12 a second, heroic 0.2, legendary 0.28; 0.3-0.6 s, then none for 2.5 s) */
				float chance = s == 1 ? 0.12f : s == 2 ? 0.2f : 0.28f;
				if (tick < f->crouch_until) io->crouch = 1;
				else if (tick >= f->crouch_next && rnd(i, tick, 43) < chance / 30)
				{
					f->crouch_until = tick + seconds(0.3f, 0.6f, rnd(i, tick, 44)); f->crouch_next = f->crouch_until + 75;
					io->crouch = 1; g_crouches++;
				}
			}
		}
	feet_done:
		/* (routed moves: the drive's route to route_to takes its feet - kept on a traversal, not while it stands to throw) */
		if (f->route && tick >= f->throw_aim_until && tick >= f->throw_hold_until) { io->route = f->route; memcpy(io->route_to, f->route_to, sizeof(io->route_to)); }
		return 1;
	}
	f->route = 0; f->retreat_spot = 0; f->stuck = 0;

	/* no enemy about: one lost from sight a moment ago is hunted (where it was last seen) - a prenade there, the plasma pistol's
	   charge held a while; a reload or the better weapon out when calm */
	if (!io->seated)
	{
		prenade(i, f, tick, eye, unit, s, lw && (lloaded > 0 || lreserve > 0), name);
		if (tick < f->throw_aim_until || tick < f->throw_hold_until) { throw_step(i, f, tick, eye, unit, io); io->calm = 0; }
	}
	if (f->pp_charging)
	{
		int st = (signed char)w[0x20c];
		if ((st == 1 || st == 2) && !(st == 2 && ((kind->charged_hold > 0 && kind->charged_act && *(const short *)(w + 0x20e) <= 6) || (f->pp_full && tick - f->pp_full > 90)))
			&& tick - f->seen_tick < 120) { io->fire = 1; io->calm = 0; if (st == 2 && !f->pp_full) f->pp_full = tick; }
		else { f->pp_charging = 0; f->pp_next = tick + 20; }
	}
	{
		float at[3];
		long lost = 0;
		if (bots_sense_lost_spot(i, tick, 150, at, &lost) >= 0)
		{
			io->calm = 0;
			if (!io->transit && lost != f->hunted && dist3(p, at) > 2.0f) { f->hunted = lost; io->hunt = 1; memcpy(io->hunt_at, at, sizeof(at)); g_hunts++; }
		}
	}
	if (tick - f->last_fight > 60 && !io->seated)
	{
		if (kind && !kind->battery && reserve > 0 && loaded < kind->capacity && (loaded < kind->capacity * 0.35f || tick - f->last_fight > 150) && tick >= f->reload_next)
		{ io->reload = 1; f->reload_next = tick + 90; g_reloads++; }
		else if (lw && lkind && !lkind->battery && lreserve > 0 && lloaded < lkind->capacity && (lloaded < lkind->capacity * 0.35f || tick - f->last_fight > 150) && tick >= f->reload_next)
		{ io->reload = 1; f->reload_next = tick + 90; g_reloads++; }
		else if (lw && lloaded <= 0 && lreserve <= 0 && tick >= f->swap_next) { io->drop_left = 1; f->swap_next = tick + 150; g_left_drops++; }
		else if (!lw && !io->arms_busy && other && tick >= f->swap_next && oloaded + oreserve > 0
			&& (!kind || (loaded <= 0 && reserve <= 0) || (k_rating[okind->role] > k_rating[kind->role] && tick - f->last_fight > 90)))
		{ io->swap = 1; f->swap_next = tick + 150; f->swap_at = tick; g_swaps++; }
	}
	return 0;
}

void bots_fight_install(void)
{
	g_on = h2n_env_int("H2N_BOTS_FIGHT", 1);
	g_log = h2n_env_int("H2N_BOTS_FIGHT_LOG", 0) || bots_sense_test();
	g_assist = h2n_env_int("H2N_BOTS_AIM_ASSIST", 1);
	g_test_plasma = h2n_env_int("H2N_BOTS_TEST_PLASMA", 0);
	if (!g_on) h2n_log("bots: fight: off (H2N_BOTS_FIGHT=0): the bots see and do nothing about it\n");
	else h2n_log("bots: fight: on: the bots aim, fire, strike, throw grenades and move in a fight by the skill's rules%s\n", g_log ? "; each fight logged" : "");
}

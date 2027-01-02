/* bots_vehicle.c - the bots' vehicles (bots, phase 5): the vehicles about the map, and a bot getting into one, driving it
 * and getting out, for bots_control.c. After h2r's design (crates/live/bots/src/vehicle, docs/live/bots/bots-vehicles-firefight.md).
 *
 * The vehicles: the object array's entries of type 1 (retail 0x4e0300: 12-byte entries, the type at +3, the object at +8).
 * An object's +0x14 is what it is mounted on (the Warthog's gun is a vehicle of its own, on the Warthog), +0x64/+0x70/+0x7c
 * its position, forward and up (relative to that when mounted), +0x88 its velocity (world units a second), +0xec its body's
 * vitality (0 .. 1), +0x10a bit 2 dead. Its vehi tag: +0x1f0 its type (VT_), the seats at +0x1c8 (a count, then the
 * pointer; 0xb0 bytes each: +0 the flags - bit 2 the driver's, 3 a gunner's, 5 its rider may fire, 11 boarding (13 the
 * boarder takes the boarded seat, 14 only with an enemy aboard), 16 none for a player -, +0xc its entry
 * marker's name, +0x3e the seat a boarding seat boards, +0x98 the reach from the marker, +0x9c the marker's cone, +0xa0
 * the look's, +0xa4 the speed apart).
 * A rider: its unit's +0x14 the vehicle, +0x1fc its seat (-1 none), its +0x64 its seat's place (relative).
 *
 * Getting in is the game's own, as a player's: the bot goes to the spot by the seat's entry marker that the seat takes a
 * player from (within the reach, in the marker's cone: h2r's stand point, 0.72 of the reach out along the marker's
 * forward, 0.42 the second try), looks at the marker and holds X - on the seat the game itself offers it there
 * (unit_get_enterable_seat, retail 0xc8ef0: the seat in reach, facing it, free, the weapons fitting it, a clear line to
 * the vehicle - the search the game makes for a local player's X each tick, player_interaction_consider_vehicle 0x151430),
 * with the priority the game gives it (4 to 6). player_interaction_use_target (0x151c90), by way of players_update, then
 * asks the unit in (request 0x1c). Nothing is offered that a player standing there would not be offered.
 * Getting out: X held while seated (players_update: request 0x1d, once the seat's entry animation is a second on).
 *
 * Which seat: on foot, calm (no enemy about for 1.5 s), no business of its own: the nearest free seat it sees within the
 * skill's reach (12, 20, 28, 35 world units; height counts three times) by a count - a ground vehicle's driver's seat
 * (a Warthog, a Ghost, a Scorpion - no Banshee; parked, slower than 0.5, upright, in good shape, 0.4) its distance; the
 * gun (0.6 of it) or a passenger's seat it fires from (1.3) of a Warthog a teammate drives or a teammate bot goes to
 * drive, slower than 1.5; a turret standing alone within 12 with an enemy known of within 35 of it in 10 s (1.5) - no
 * enemy aboard, no other bot going for the seat and no human nearer it; gun and passenger seats from normal skill up.
 * One it gave up on, or got out of, it leaves alone 10 s (a minute when it had nowhere to drive it or got stuck).
 *
 * A crew (a gunner, a passenger): bots_control runs the fight seated (io->shoots: aim and triggers only, the seat's gun
 * for a gunner); with nothing to shoot it looks where an enemy was last known of, else along the vehicle. Out when the
 * vehicle is wrecked or flipped, nobody has driven it 4 s, or (a turret alone) nothing to shoot 10 s or an enemy at its
 * side. A driver still waits for a crew coming: a teammate bot on its way to a seat, a human teammate by it, a teammate
 * bot near just after it got in.
 *
 * Turning one over, as a player does: one it got out of because it lay flipped, or an empty one it finds overturned, it
 * walks up to and taps X on once the game offers it (player_interaction_consider_vehicle: overturned, no one in it, the
 * bot's bounding sphere within 0.2 of the vehicle's) - the vehicle as the target at the game's priority, 8, X down a tick
 * (players_update's latches make that the press that player_interaction_flip_vehicle, 0x151c10, takes); upright, it gets in.
 *
 * Driving (h2r vehicle/drive.rs): a route the vehicle fits (bots_nav_route_vehicle: walk links only, crossed where the
 * chassis goes through), the driver looking at a carrot down it (the furthest of the next few crossings within 8, where
 * the chassis' lanes are clear) with the stick that way - the vehicle steers toward the view, as a player's -, slower the
 * more it has to turn; a Warthog eases off into a sharp turn at speed and when it tips (it rolls over otherwise), and backs
 * round to a carrot behind it (a three point turn). Where to: toward what its senses last told of an enemy (two times in
 * three), else a goal about the map. An enemy on foot within 45 degrees of its nose, 3 to 15 away: at it (running it
 * over). Stuck (slower than 0.4 with the stick on, 1.5 s): backs up a second, the view the way it wants to go; three times
 * in 15 s and it gets out. It gets out, too, when the vehicle is nearly wrecked (0.2), lies flipped for a second, has had
 * nowhere to go for 4 s, or an objective wants the bot. A driver's gun (the Ghost's, the Scorpion's) it fires at the
 * nearest enemy it sees in range, the vehicle turning to it while the stick keeps the way.
 *
 * Fighting vehicles (normal skill up): on foot, a vehicle coming at it - its enemy driver seen, or any within 12 heard -
 * it steps out of the way of (bots_vehicle_dodge, from bots_control; heroic up jumps too); an enemy's vehicle it sees, a
 * boarding seat for the rider it boards (the game's offer at the seat's marker, X held, as getting in: vehicle_seat_can_take_unit
 * 0xc92c0 lets a boarding seat be taken with a hostile rider in the seat it boards; players_update then asks 0x1f, the
 * board, unit_action_vehicle_board 0xeb090); a driver with a crew circles an enemy about 14 off for the gun. bots_fight
 * aims blast weapons at a vehicle's lockable mark (bots_vehicle_mark: the model's targets a human's tracking lock takes)
 * and holds the rocket launcher's trigger for its lock.
 *
 * Switches: H2N_BOTS_VEHICLES (1, the default: the bots take vehicles; 0 not), H2N_BOTS_VEHICLE_LOG=1 (each pick, seat and
 * route; each vehicle's seats; 2 also a trace of each driver and each crew each second), H2N_BOTS_VEHICLE_FIGHT (31, the
 * default: 1 dodging, 2 boarding, 4 circling for a crew, 8 blast weapons and the rocket's lock at vehicles, 16 dodging one
 * heard; bits off turn each off). */
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "h2n.h"
#include "bots_nav.h"
#include "bots_sense.h"
#include "bots_fight.h"
#include "bots_vehicle.h"

int h2n_env_int(const char *name, int otherwise);
int h2n_bots_is_bot_player(const unsigned char *player);

extern short __attribute__((stdcall)) game_enterable_seat(long unit, long vehicle, long *object, short *seat)
	__asm__("?unit_get_enterable_seat@@YGFJJPAJPAF@Z");
extern short __attribute__((fastcall)) game_find_markers(long object, long name, void *markers, short count, unsigned char flag)
	__asm__("?object_find_markers@@YIFJJPAUs_object_marker@@F_N@Z");
extern unsigned char __attribute__((fastcall)) game_overturned(long vehicle) __asm__("?vehicle_is_overturned@@YI_NJ@Z");
extern unsigned char __attribute__((stdcall)) game_trace_line(long flags, const float *point, const float *vector, long ignore, long ignore2, void *result)
	__asm__("?collision_trace_line@@YG_NJPBTpoint3f@@PBTvector3f@@JJPAUs_collision_test_result@@@Z");

#define PI_F 3.14159265f
#define FLAGS_SIGHT 0x14a08c2dL          /* (bots_sense.c) what stops sight: the structure, its instanced geometry, vehicles, scenery, machines, crates */
#define VEH_MAX 48
#define SEATS_MAX 16
#define MARKER_SIZE 0x70                /* s_object_marker: the world matrix at +0x38 - its forward at +0x3c, position at +0x60 */
#define ROUTE_MAX 256
#define EYE 0.6f                        /* (h2r mind::EYE) a standing player's eye over its feet */
enum { VT_TANK, VT_JEEP, VT_BOAT, VT_PLANE, VT_SCOUT, VT_FIGHTER, VT_TURRET, VT_KINDS };
static const char *const k_types[VT_KINDS] = { "tank (Scorpion)", "jeep (Warthog)", "boat", "plane", "scout (Ghost, Spectre)", "fighter (Banshee)", "turret" };
static const char *const k_short[VT_KINDS] = { "Scorpion", "Warthog", "boat", "plane", "Ghost", "Banshee", "turret" };
/* (h2r vehicle.rs Class::spec) the chassis: half its width, its height; a driver's gun */
static const float k_half_width[VT_KINDS] = { 1.25f, 0.85f, 0, 0, 0.85f, 1.0f, 0 };
static const float k_height[VT_KINDS] = { 1.4f, 1.4f, 0, 0, 0.85f, 1.2f, 0 };
static const float k_take_range[4] = { 12.0f, 20.0f, 28.0f, 35.0f };   /* (h2r vehicle.rs Wheels) by the skill */
static const float k_gun_range[VT_KINDS] = { 60.0f, 0, 0, 0, 40.0f, 40.0f, 0 };   /* a driver's gun (the Scorpion's cannon, the Ghost's and the Banshee's bolts): how far it shoots */
/* (h2r vehicle/plan.rs, drive.rs) */
#define TAKE_HEALTH 0.4f
#define TAKE_SPEED 0.5f
#define CLAIM_RANGE 6.0f
#define CLAIM_SHARE 0.8f
#define CLIMB_COST 3.0f
#define DOOR_NEAR 1.5f                       /* within this (XY) of its spot it steps onto it by itself, looking at the marker */
#define ENTER_TICKS 40                  /* X held this long from one spot, then the nearer one */
#define MOUNT_TIMEOUT (12 * 30)
#define SHUN_TICKS (10 * 30)
#define SHUN_LONG (60 * 30)             /* (not h2r's) one it got out of with nowhere to drive, or stuck: a minute - not in and out again */
#define CALM_TICKS 45
#define REACHED 1.5f
#define ARRIVED 2.0f
#define CARROT 8.0f                     /* (h2r's 4: the crossings lie on no straight line - a carrot further on, where the lanes are clear, drives straighter and faster) */
#define CARROT_AHEAD 6                  /* crossings looked at past the next (h2r's 3) */
#define SHARP_TURN 1.6f
#define TURN_THROTTLE 0.6f              /* (h2r's 0.35 left a Warthog crawling, too slow to turn) */
#define STUCK_SPEED 0.4f
#define STUCK_TICKS 45
#define REVERSE_TICKS 30
#define STUCK_TRIES 3
#define STUCK_WINDOW (15 * 30)
#define LEAVE_HEALTH 0.2f
#define FLIPPED_TICKS 30
#define NOWHERE_TICKS (4 * 30)
#define FAILED_PLAN 16
#define SPLATTER_RANGE 15.0f
#define SPLATTER_CONE 0.7f              /* (not h2r's 0.3) one within 45 degrees of its nose, */
#define SPLATTER_NEAR 3.0f              /* and further than this: one nearer, or off to the side, it only circles - into walls, over */
#define CORNER_SPEED 4.0f               /* (not h2r's) a Warthog faster than this into a turn of more than CORNER_TURN: off the throttle - */
#define CORNER_TURN 0.5f                /* it rolls over on Burial Mounds' bumps otherwise - */
#define CORNER_THROTTLE 0.25f
#define TILT_UP 0.87f                   /* and tipping more than 30 degrees, half the throttle */
#define TURN_ROUND 1.9f                 /* (not h2r's) a Warthog's carrot this far off its nose (110 degrees), */
#define TURN_ROUND_NEAR 8.0f            /* this near, and the Warthog slow: it backs round to it (a three point turn), */
#define TURN_ROUND_TICKS 30             /* a second, once each 3 s at most - circling for it, it only ends up against a wall */
#define RIGHT_TIMEOUT (10 * 30)         /* turning one over: this long to get there and do it */
#define RIGHT_SPEED 1.0f                /* one still tumbling: not yet */
/* (crews) a gun or a passenger's seat */
#define CREW_SPEED 1.5f                 /* a teammate's vehicle slower than this: a seat on it may be gone for */
#define CREW_GUN_SHARE 0.6f             /* the gun of a teammate's vehicle counts as this much nearer than a vehicle to drive, */
#define CREW_RIDE_SHARE 1.3f            /* a passenger's seat as this much further */
#define CREW_DASH 5.0f                  /* a gun or a passenger's seat this near (its spot): got into even with an enemy come */
#define CREW_NEAR 15.0f                 /* a driver just in, a teammate bot on foot within this: */
#define WAIT_START 75                   /* 2.5 s still, for it to come along (its calm moment and a look about: CALM_TICKS, and more); */
#define WAIT_TICKS (8 * 30)             /* one on its way to a seat of the vehicle: waited for this long */
#define WAIT_HUMAN 3.0f                 /* a human teammate on foot this near it: waited for (it may be getting in), */
#define WAIT_HUMAN_TICKS (3 * 30)       /* this long */
#define DRIVERLESS_TICKS (4 * 30)       /* (h2r) a gunner or a passenger with nobody driving this long: out */
#define TURRET_RANGE 12.0f              /* a turret standing alone within this of a bot, */
#define TURRET_LEAD 35.0f               /* with an enemy known of within this of it in the last 10 s: manned */
#define TURRET_IDLE (10 * 30)           /* its gunner with nothing to shoot this long: out */
#define TURRET_FLANK 1.8f               /* (h2r) an enemy this near its gunner: out */
/* (fighting vehicles) dodging an enemy's vehicle on foot, boarding one, circling for a gunner */
static const float k_dodge_ahead[4] = { 0, 0.8f, 1.0f, 1.2f };   /* a hit this many seconds off is seen coming, by the skill (easy: none) */
static const int k_dodge_react[4] = { 0, 8, 5, 3 };              /* ticks it is seen coming before the bot moves */
#define DODGE_SPEED 3.0f                /* a vehicle closing faster than this (world units a second), */
#define DODGE_MARGIN 0.9f               /* its path passing within its half width and this of the bot: a hit */
#define DODGE_JUMP 0.35f                /* (heroic and up) a jump this many seconds before the hit */
#define DODGE_HOLD 8                    /* the step kept this many ticks after the hit is last seen coming (out of the path, not straight back in) */
#define DODGE_HEAR 12.0f                /* a vehicle coming at it unseen (behind it, a teammate's) heard this near - its engine - */
#define DODGE_HEAR_REACT 6              /* and the bot moves this many ticks later than for one it sees */
static const float k_board_range[4] = { 0, 3.0f, 4.5f, 6.0f };   /* an enemy's vehicle whose boarding seat's marker is this near: boarded, by the skill (easy: never) */
#define BOARD_SLACK 1.5f                /* the vehicle no faster than the seat's speed apart (+0xa4) and this */
#define BOARD_TICKS (4 * 30)            /* on in this long, or it gives up */
#define BOARD_SEAT_TICKS (5 * 30)       /* in a boarding seat this long and no further: out */
#define CIRCLE_RADIUS 14.0f             /* (a driver with a crew) round the enemy at about this far, */
#define CIRCLE_MAX 35.0f                /* one within this, */
#define CIRCLE_STEP 0.6f                /* a point this far round the circle (radians) at a time */
enum { ROLE_RIDE, ROLE_DRIVER, ROLE_GUNNER, ROLE_PASSENGER, ROLE_BOARD, ROLES_N };
static const char *const k_roles[ROLES_N] = { "a seat it cannot shoot from", "the driver's seat", "the gunner's seat", "a passenger's seat", "a boarding seat" };

typedef struct
{
	long object;                /* its object (with its salt) */
	int type;                   /* the vehi tag's (VT_) */
	long parent;                /* what it is mounted on (-1 none) */
	unsigned char *obj, *tag;
	int nseats, driver_seat;    /* its seats; the driver's (-1 none) */
	int rider[SEATS_MAX];       /* the player in each seat (-1 none) */
	float at[3], fwd[3], up[3], centre[3];
	float world[3];             /* where it is in the world (mounted: its bounds' centre, its own place being its parent's) */
	float body, speed;
	int dead, upright;
	long weapon;                /* the weapon it holds (a turret's gun, a Warthog's gun: the vehicle is a unit), -1 none */
} vehicle;
static vehicle g_v[VEH_MAX];
static int g_nv;

enum { VS_NONE, VS_GOING, VS_RIDING, VS_LEAVING, VS_RIGHTING, VS_BOARDING };
typedef struct
{
	long unit;                  /* the unit this is for (each spawn starts again) */
	int state;
	long vehicle;               /* the one it goes for, rides or gets out of */
	int type;
	int seat;                   /* (going) the seat it wants */
	int role;                   /* (going, riding) that seat's (ROLE_) */
	float stand[3], marker[3];  /* (going) the spot to get in from; the seat's entry marker there; (righting) the spot to turn it from */
	float stand_from[3];        /* (going, righting) where the vehicle was when the spot was worked out */
	int attempt;                /* (going) 0: the spot at 0.72 of the reach, 1: at 0.42 */
	long since, near_since, calm_since, pressed;
	long shun[4], shun_until[4];
	/* riding */
	long seated;
	const char *why;            /* (leaving) */
	float route[ROUTE_MAX][3], goal[3], carrot[3];
	int nroute, rnext, has_route, has_carrot, goal_lead;
	long replan_at, carrot_tick, slow_since, reverse_until, tries[STUCK_TRIES], flipped, planless, turn_round_at;
	float reverse_yaw;          /* the way it wanted to go when it got stuck (backing up, the view that way) */
	float last_at[3], driven;
	long wait_since, human_since, driverless_since, idle_since;   /* (a driver) waiting for a crew; (a crew) nobody driving, nothing to shoot */
	char vname[32];             /* (the log) what it goes for or rides: a Warthog, the Warthog's gun */
	int fire_last;              /* (the log: a crew's trigger pulls) its trigger last tick */
	/* (fighting vehicles) boarding: the seat boarded for and who held it; dodging: the vehicle seen coming, when first and last,
	   the side it steps to, its step, jumped, logged; circling: the way round, when last turned the other way; the run-over check:
	   when an enemy's vehicle last struck it, whose, how fast, what */
	int board_target, board_victim;
	long dodge_vehicle, dodge_first, dodge_last; float dodge_side, dodge_step[2]; int dodge_jumped, dodge_logged, dodge_heard;
	long dodge_called, dodge_unknown;   /* (the log) the last tick it looked for one coming; the last a vehicle came at it neither seen nor heard */
	int circle_dir; long circle_flip;
	long struck_tick; int struck_by, struck_type, struck_friend; float struck_speed;
} vehicle_bot;
static vehicle_bot g_vb[16];
static int g_on, g_log;
static int g_vfight = 31;        /* (H2N_BOTS_VEHICLE_FIGHT) fighting vehicles: 1 dodging one, 2 boarding one, 4 circling for a crew, 8 blast weapons (the rocket's lock) at one, 16 dodging one heard */
static long g_last_tick = -1, g_minute, g_plan_tick = -1;
static int g_listed;             /* the vehicles logged for this game */
/* the minute's counts */
static long g_went, g_in, g_gave_up, g_out, g_out_why[9], g_routes, g_routes_failed, g_reverses, g_ride_ticks, g_splats, g_shots, g_rights, g_righted, g_turn_rounds;
static long g_in_role[ROLES_N], g_crew_ticks[ROLES_N], g_waits, g_crew_fire, g_crew_pulls;
static long g_dodges, g_dodges_heard, g_dodge_jumps, g_run_over, g_run_over_dodging, g_run_over_unknown, g_boards, g_board_took, g_board_out, g_rocket_holds, g_rocket_locked, g_rocket_plain, g_circle_ticks;
static float g_driven;
static const char *const k_out_why[9] = { "wrecked", "flipped", "stuck", "nowhere to drive", "an objective", "other", "nobody driving", "nothing to shoot", "an enemy at its side" };

static unsigned char *object_get(long index)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data;
	if (index == -1 || !pool || !(data = *(unsigned char **)(pool + 0x44))) return NULL;
	return *(unsigned char **)(data + (index & 0xffff) * 12 + 8);
}
static int readable(const void *p, size_t n)
{
	MEMORY_BASIC_INFORMATION m;
	if (!p || !VirtualQuery(p, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return 0;
	return (const char *)p + n <= (const char *)m.BaseAddress + m.RegionSize;
}
static unsigned char *tag_data(long index)
{
	unsigned char *tags = *(unsigned char **)0x4e3b44u, *inst, *data;
	if (index == -1 || !tags) return NULL;
	inst = tags + (index & 0xffff) * 16;
	if (!readable(inst, 16)) return NULL;
	data = *(unsigned char **)(inst + 8);
	return readable(data, 0x200) ? data : NULL;
}
static float dist_xy(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
static float dist3(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float angle_wrap(float a) { while (a >= 2 * PI_F) a -= 2 * PI_F; while (a < 0) a += 2 * PI_F; return a; }
static float angle_between(float a, float b) { float d = angle_wrap(a - b); return d > PI_F ? d - 2 * PI_F : d; }
static unsigned hash(int bot, long tick, unsigned salt)
{
	unsigned h = (unsigned)bot * 0x9e3779b1u ^ (unsigned)tick * 0x85ebca77u ^ salt * 0xc2b2ae3du;
	h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
	return h;
}
static const char *type_name(int t) { return t >= 0 && t < VT_KINDS ? k_short[t] : "vehicle"; }
static int drivable(int t) { return t == VT_TANK || t == VT_JEEP || t == VT_SCOUT; }
static const unsigned char *seat_def(const vehicle *v, int s)
{
	unsigned char *seats;
	if (!v->tag || s < 0 || s >= v->nseats || !(seats = *(unsigned char **)(v->tag + 0x1cc)) || !readable(seats + s * 0xb0, 0xb0)) return NULL;
	return seats + s * 0xb0;
}
static vehicle *vehicle_of(long object)
{
	int k;
	for (k = 0; k < g_nv; k++) if (g_v[k].object == object) return &g_v[k];
	return NULL;
}
/* what v is mounted on at the bottom (the Warthog its gun is on; v itself when on nothing) */
static const vehicle *root_of(const vehicle *v)
{
	int n;
	for (n = 0; v && v->parent != -1 && n < 4; n++) { const vehicle *p = vehicle_of(v->parent); if (!p) break; v = p; }
	return v;
}
/* what seat s of v is to a bot (its flags, H2's unit seat block: bit 2 the driver's, 3 a gunner's, 5 its rider's weapons
   allowed, 11 boarding - an enemy's way on: +0x3e the seat it boards, bit 13 the boarder takes that seat after - 16 none for
   a player): the driver's; a gunner's (a turret's seat, a Warthog's gun's); a passenger's it shoots from; a boarding seat
   (taken only to board an enemy's vehicle); else one it cannot shoot from, not taken */
static int seat_role(const vehicle *v, int s)
{
	const unsigned char *sd = seat_def(v, s);
	unsigned f;
	if (!sd) return ROLE_RIDE;
	f = *(const unsigned *)sd;
	if (f & (1u << 16)) return ROLE_RIDE;
	if (f & (1u << 11)) return ROLE_BOARD;
	if (f & (1u << 2)) return ROLE_DRIVER;
	if (f & (1u << 3)) return ROLE_GUNNER;
	if (f & (1u << 5)) return ROLE_PASSENGER;
	return ROLE_RIDE;
}
/* (the log) what v is: a Warthog, or the Warthog's gun */
static const char *vehicle_name(const vehicle *v, char *out, size_t size)
{
	const vehicle *r = root_of(v);
	static const char *const names[VT_KINDS] = { "Scorpion", "Warthog", "boat", "plane", "Ghost", "Banshee", "turret" };
	if (r && r != v) snprintf(out, size, "%s's gun", r->type >= 0 && r->type < VT_KINDS ? names[r->type] : "vehicle");
	else snprintf(out, size, "%s", v->type >= 0 && v->type < VT_KINDS ? names[v->type] : "vehicle");
	return out;
}
/* the players pool: player k's record (NULL none) */
static unsigned char *player_get(int k)
{
	unsigned char *pool = *(unsigned char **)0x4e8c24u, *data;
	DWORD *bitmap;
	if (!pool || !(data = *(unsigned char **)(pool + 0x44)) || !(bitmap = *(DWORD **)(pool + 0x48)) || k < 0 || k >= 16 || k >= *(long *)(pool + 0x38)) return NULL;
	return (bitmap[k >> 5] & (1u << (k & 31))) ? data + *(long *)(pool + 0x24) * k : NULL;
}
/* (the log) player k's name */
static const char *name_of(int k, char *out, size_t size)
{
	unsigned char *p = player_get(k);
	size_t n;
	for (n = 0; p && n + 1 < size && n < 16 && ((const wchar_t *)(p + 0x44))[n]; n++) out[n] = (char)((const wchar_t *)(p + 0x44))[n];
	out[n] = 0;
	return out;
}
static int g_teams;
static int friend_of(int i, int k)
{
	unsigned char *a = player_get(i), *b = player_get(k);
	return g_teams && a && b && (signed char)a[0xc0] == (signed char)b[0xc0];
}
/* what an object is mounted on at the bottom (itself when on nothing) */
static long object_root(long object)
{
	int n;
	unsigned char *o;
	for (n = 0; n < 4 && (o = object_get(object)) && *(long *)(o + 0x14) != -1; n++) object = *(long *)(o + 0x14);
	return object;
}
/* nothing between a and b for the eyes but the vehicle itself (or what is mounted on it, or what it is mounted on) */
static int sight_clear(const float *a, const float *b, long vehicle_object)
{
	union { unsigned char bytes[0x80]; long words[0x20]; } r;
	float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
	long root = object_root(vehicle_object);
	memset(&r, 0, sizeof(r)); *(short *)(r.bytes + 0x24) = -1;
	if (!game_trace_line(FLAGS_SIGHT, a, d, vehicle_object, root, r.bytes)) return 1;
	if (r.words[0] != 4) return 0;
	return object_root(r.words[0x40 / 4]) == root;
}

/* ---- each tick: the vehicles ---- */
void bots_vehicle_tick(long tick)
{
	unsigned char *pool = *(unsigned char **)0x4e0300u, *data, *view = *(unsigned char **)0x4e6948u;
	long high, j;
	int k;
	if (!g_on) return;
	if (tick < g_last_tick) { memset(g_vb, 0, sizeof(g_vb)); g_minute = 0; g_listed = 0; }   /* (a new game) */
	g_last_tick = tick;
	if (view) g_teams = *(unsigned *)(view + 8 + 0x134 + 0x48) & 1;
	g_nv = 0;
	if (!pool || !(data = *(unsigned char **)(pool + 0x44))) return;
	high = *(long *)(pool + 0x38);
	for (j = 0; j < high && g_nv < VEH_MAX; j++)
	{
		unsigned char *e = data + j * 12, *o = *(unsigned char **)(e + 8), *tag;
		vehicle *v;
		if (!*(unsigned short *)e || e[3] != 1 || !o || !(tag = tag_data(*(long *)o))) continue;
		v = &g_v[g_nv++];
		memset(v, 0, sizeof(*v));
		v->object = (long)(((unsigned long)*(unsigned short *)e << 16) | (unsigned long)j);
		v->obj = o; v->tag = tag;
		v->type = *(unsigned short *)(tag + 0x1f0);
		v->parent = *(long *)(o + 0x14);
		v->nseats = *(long *)(tag + 0x1c8);
		if (v->nseats < 0) v->nseats = 0; else if (v->nseats > SEATS_MAX) v->nseats = SEATS_MAX;
		v->driver_seat = -1;
		for (k = 0; k < v->nseats; k++)
		{
			const unsigned char *s = seat_def(v, k);
			v->rider[k] = -1;
			if (s && (*(const unsigned *)s & (1u << 2)) && !(*(const unsigned *)s & (1u << 16)) && v->driver_seat < 0) v->driver_seat = k;
		}
		memcpy(v->at, o + 0x64, 12); memcpy(v->fwd, o + 0x70, 12); memcpy(v->up, o + 0x7c, 12); memcpy(v->centre, o + 0x30, 12);
		{ const float *vel = (const float *)(o + 0x88); v->speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]); }
		v->body = *(float *)(o + 0xec);
		v->dead = (*(unsigned short *)(o + 0x10a) & 4) != 0;
		v->upright = v->up[2] > 0.5f;
		memcpy(v->world, v->parent == -1 ? v->at : v->centre, 12);
		{ signed char slot = (signed char)o[0x212]; v->weapon = slot >= 0 && slot < 4 ? *(long *)(o + 0x218 + slot * 4) : -1; }
	}
	for (k = 0; k < 16; k++)
	{	/* who rides where */
		unsigned char *p = player_get(k), *u;
		vehicle *v;
		short seat;
		if (!p || !(u = object_get(*(long *)(p + 0x2c))) || *(long *)(u + 0x14) == -1) continue;
		seat = *(short *)(u + 0x1fc);
		if ((v = vehicle_of(*(long *)(u + 0x14))) && seat >= 0 && seat < v->nseats) v->rider[seat] = k;
	}
	for (k = 0; k < 16; k++)
	{	/* (the run-over check, for the log) each bot on foot: a vehicle someone else drives coming into it fast - its bounding
		   sphere touching the bot's, closing faster than 3 */
		unsigned char *p = player_get(k), *u;
		int j;
		if (!p || !h2n_bots_is_bot_player(p) || !(u = object_get(*(long *)(p + 0x2c))) || *(long *)(u + 0x14) != -1) continue;
		for (j = 0; j < g_nv; j++)
		{
			const vehicle *v = &g_v[j];
			const float *cu = (const float *)(u + 0x30), *cv = (const float *)(v->obj + 0x30), *vu = (const float *)(u + 0x88), *vv = (const float *)(v->obj + 0x88);
			float rel[3], to[3], sp;
			int d = v->parent == -1 && v->driver_seat >= 0 ? v->rider[v->driver_seat] : -1;
			if (d < 0 || d == k || dist3(cu, cv) > *(const float *)(u + 0x3c) + *(const float *)(v->obj + 0x3c) + 0.3f) continue;
			rel[0] = vv[0] - vu[0]; rel[1] = vv[1] - vu[1]; rel[2] = vv[2] - vu[2]; to[0] = cu[0] - cv[0]; to[1] = cu[1] - cv[1]; to[2] = cu[2] - cv[2];
			sp = sqrtf(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]);
			if (sp < 3.0f || rel[0] * to[0] + rel[1] * to[1] + rel[2] * to[2] <= 0) continue;
			g_vb[k].struck_tick = tick; g_vb[k].struck_by = d; g_vb[k].struck_speed = sp; g_vb[k].struck_type = v->type; g_vb[k].struck_friend = friend_of(k, d);
		}
	}
	if (!g_listed && tick >= 60 && bots_nav_map() && g_log)
	{	/* (the log, once a game) each vehicle's seats: what each is to a bot, its flags; a gun's kind */
		for (k = 0; k < g_nv; k++)
		{
			const vehicle *v = &g_v[k];
			char text[1024], vn[32];
			size_t at = 0;
			int s;
			unsigned char *w = object_get(v->weapon);
			text[0] = 0;
			for (s = 0; s < v->nseats && at < sizeof(text) - 64; s++)
			{
				const unsigned char *sd = seat_def(v, s);
				at += snprintf(text + at, sizeof(text) - at, "%s%d %s (flags 0x%x)", s ? ", " : "", s, k_roles[seat_role(v, s)], sd ? *(const unsigned *)sd : 0u);
				if (sd && seat_role(v, s) == ROLE_BOARD && at < sizeof(text) - 64)
					at += snprintf(text + at, sizeof(text) - at, " boarding seat %d (reach %.2f, cones %.0f/%.0f, speed apart %.1f)", *(const short *)(sd + 0x3e),
						*(const float *)(sd + 0x98), *(const float *)(sd + 0x9c) * 180 / PI_F, *(const float *)(sd + 0xa0) * 180 / PI_F, *(const float *)(sd + 0xa4));
			}
			h2n_log("bots: vehicle: %s %d (object 0x%lx%s): seats %s; its weapon %s\n", vehicle_name(v, vn, sizeof(vn)), k, (unsigned long)v->object, v->parent != -1 ? ", mounted" : "", text,
				w ? bots_fight_kind_name(*(long *)w) : "none");
		}
	}
	if (!g_listed && tick >= 60 && bots_nav_map())
	{	/* (once a game, two seconds in) the vehicles it has */
		char text[1024];
		size_t at = 0;
		g_listed = 1;
		text[0] = 0;
		for (k = 0; k < g_nv && at < sizeof(text) - 96; k++)
		{
			const vehicle *v = &g_v[k];
			float floor[3];
			int area = bots_nav_snap(v->at, 1.2f, 0.5f, 1.5f, floor);
			at += snprintf(text + at, sizeof(text) - at, "%s%s at %.1f %.1f %.1f (%d seat%s%s%s, %.1f over the mesh)", k ? "; " : "", k_types[v->type < VT_KINDS ? v->type : VT_TURRET],
				v->at[0], v->at[1], v->at[2], v->nseats, v->nseats == 1 ? "" : "s", v->driver_seat >= 0 ? ", a driver's" : "", v->parent != -1 ? ", mounted" : "", area >= 0 ? v->at[2] - floor[2] : -1.0f);
		}
		h2n_log("bots: vehicle: %s: %d vehicle%s%s%s\n", bots_nav_map_name(), g_nv, g_nv == 1 ? "" : "s", g_nv ? ": " : "", text);
	}
	if (tick / 1800 > g_minute)
	{
		g_minute = tick / 1800;
		h2n_log("bots: vehicle: tick %ld: the last minute: %ld went for one, %ld got in (%ld to drive, %ld to a gun, %ld to a passenger's seat, %ld to one it cannot shoot from), %ld gave up, "
			"%ld got out (%s %ld, %s %ld, %s %ld, %s %ld, %s %ld, %s %ld, %s %ld, %s %ld, %s %ld); "
			"%.1f s driven, %.0f wu, %ld routes (%ld failed), %ld backed up stuck, %ld three point turns, %ld s driving at an enemy on foot, %ld s firing a driver's gun; %ld went to turn one over, %ld turned one over; "
			"%.1f s on a gun, %.1f s a passenger, %.1f s waiting for a crew, a crew's trigger pulled %ld times (%.1f s); "
			"fighting vehicles: %ld dodges (%ld of one heard, %ld with a jump), %ld run over (%ld while dodging, %ld of one neither seen nor heard), %ld boardings tried, %ld got on, %ld took the seat or threw its rider out, "
			"%ld rockets held for a lock, %ld fired locked, %ld fired unlocked, %.1f s circling for a crew\n",
			tick, g_went, g_in, g_in_role[ROLE_DRIVER], g_in_role[ROLE_GUNNER], g_in_role[ROLE_PASSENGER], g_in_role[ROLE_RIDE], g_gave_up, g_out,
			k_out_why[0], g_out_why[0], k_out_why[1], g_out_why[1], k_out_why[2], g_out_why[2], k_out_why[3], g_out_why[3], k_out_why[4], g_out_why[4], k_out_why[5], g_out_why[5],
			k_out_why[6], g_out_why[6], k_out_why[7], g_out_why[7], k_out_why[8], g_out_why[8],
			g_ride_ticks / 30.0f, g_driven, g_routes, g_routes_failed, g_reverses, g_turn_rounds, g_splats, g_shots, g_rights, g_righted,
			g_crew_ticks[ROLE_GUNNER] / 30.0f, g_crew_ticks[ROLE_PASSENGER] / 30.0f, g_waits / 30.0f, g_crew_pulls, g_crew_fire / 30.0f,
			g_dodges, g_dodges_heard, g_dodge_jumps, g_run_over, g_run_over_dodging, g_run_over_unknown, g_boards, g_in_role[ROLE_BOARD], g_board_took, g_rocket_holds, g_rocket_locked, g_rocket_plain, g_circle_ticks / 30.0f);
		g_went = g_in = g_gave_up = g_out = g_routes = g_routes_failed = g_reverses = g_ride_ticks = g_splats = g_shots = g_rights = g_righted = g_turn_rounds = 0; g_driven = 0;
		g_waits = g_crew_fire = g_crew_pulls = 0;
		g_dodges = g_dodges_heard = g_dodge_jumps = g_run_over = g_run_over_dodging = g_run_over_unknown = g_boards = g_board_took = g_board_out = g_rocket_holds = g_rocket_locked = g_rocket_plain = g_circle_ticks = 0;
		memset(g_out_why, 0, sizeof(g_out_why)); memset(g_in_role, 0, sizeof(g_in_role)); memset(g_crew_ticks, 0, sizeof(g_crew_ticks));
	}
}
int bots_vehicle_riding(long unit)
{
	unsigned char *u = object_get(unit);
	return u && *(long *)(u + 0x14) != -1 && *(short *)(u + 0x1fc) >= 0;
}

/* ---- on foot: which vehicle, and the spot to get in from ---- */
static int shunned(const vehicle_bot *b, long object, long tick)
{
	int k;
	for (k = 0; k < 4; k++) if (b->shun[k] == object && tick < b->shun_until[k]) return 1;
	return 0;
}
static void shun(vehicle_bot *b, long object, long tick, long ticks)
{
	int k, oldest = 0;
	for (k = 0; k < 4; k++) { if (b->shun[k] == object) { oldest = k; break; } if (b->shun_until[k] < b->shun_until[oldest]) oldest = k; }
	b->shun[oldest] = object; b->shun_until[oldest] = tick + ticks;
}
/* (h2r plan.rs approach) the spot nearest `from` that seat s takes a player from: by one of its entry markers, out along the
   marker's forward (0.72 of the reach, 0.42 the second try), on the mesh within 0.55, its eye within the reach and in the
   marker's cone, in the clear to it. 0 none */
static int stand_point(const vehicle *v, int s, const float *from, int attempt, float stand[3], float marker[3])
{
	const unsigned char *sd = seat_def(v, s);
	unsigned char markers[4 * MARKER_SIZE];
	float reach, cone, best = 1e30f;
	int n, m, found = 0;
	if (!sd) return 0;
	reach = *(const float *)(sd + 0x98); cone = *(const float *)(sd + 0x9c);
	if (!(reach > 0.05f && reach < 10.0f)) return 0;
	n = game_find_markers(v->object, *(const long *)(sd + 0xc), markers, 4, 0);
	for (m = 0; m < n && m < 4; m++)
	{
		const float *pos = (const float *)(markers + m * MARKER_SIZE + 0x60), *fwd = (const float *)(markers + m * MARKER_SIZE + 0x3c);
		float fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1]), raw[3], q[3], eye[3], to[3], d, cost;
		if (fl < 0.1f) continue;
		raw[0] = pos[0] + fwd[0] / fl * reach * (attempt ? 0.42f : 0.72f); raw[1] = pos[1] + fwd[1] / fl * reach * (attempt ? 0.42f : 0.72f); raw[2] = pos[2];
		if (bots_nav_snap(raw, 0.55f, 0.3f, 2.5f, q) < 0) continue;
		eye[0] = q[0]; eye[1] = q[1]; eye[2] = q[2] + EYE;
		to[0] = eye[0] - pos[0]; to[1] = eye[1] - pos[1]; to[2] = eye[2] - pos[2];
		d = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
		if (d > reach) continue;
		if (d > 1e-4f && (to[0] * fwd[0] + to[1] * fwd[1] + to[2] * fwd[2]) < d * cosf(cone)) continue;
		if (!sight_clear(eye, pos, v->object)) continue;
		cost = dist_xy(from, q) + CLIMB_COST * fabsf(q[2] - from[2]);
		if (cost < best) { best = cost; memcpy(stand, q, 12); memcpy(marker, pos, 12); found = 1; }
	}
	return found;
}
/* someone not on bot i's side rides v, or what is mounted on it */
static int enemy_aboard(int i, const vehicle *v)
{
	int k, s;
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *w = &g_v[k];
		if (w != v && w->parent != v->object) continue;
		for (s = 0; s < w->nseats; s++) if (w->rider[s] >= 0 && w->rider[s] != i && !friend_of(i, w->rider[s])) return 1;
	}
	return 0;
}
/* seat s of v: another bot goes for it (or turns the vehicle over), or a human on foot is nearer the vehicle (within 6, and
   0.8 of the bot's way): theirs */
static int claimed(int i, const vehicle *v, int s, float d)
{
	const vehicle *r = root_of(v);
	int k;
	for (k = 0; k < 16; k++)
	{
		unsigned char *p, *u;
		if (k == i || !(p = player_get(k))) continue;
		if (h2n_bots_is_bot_player(p))
		{
			if (g_vb[k].state == VS_GOING && g_vb[k].vehicle == v->object && g_vb[k].seat == s) return 1;
			if (g_vb[k].state == VS_RIGHTING && g_vb[k].vehicle == r->object) return 1;
		}
		else if ((u = object_get(*(long *)(p + 0x2c))) && *(long *)(u + 0x14) == -1)
		{
			float rr = d * CLAIM_SHARE < CLAIM_RANGE ? d * CLAIM_SHARE : CLAIM_RANGE;
			if (dist_xy((const float *)(u + 0x64), v->world) < rr) return 1;
		}
	}
	return 0;
}
/* (crews) the vehicle r (a root) is driven by one on bot i's side, or a bot on its side goes for the driver's seat */
static int crewed_by_friend(int i, const vehicle *r)
{
	int k, d = r->driver_seat;
	if (d < 0) return 0;
	if (r->rider[d] >= 0) return r->rider[d] != i && friend_of(i, r->rider[d]);
	for (k = 0; k < 16; k++) if (k != i && g_vb[k].state == VS_GOING && g_vb[k].vehicle == r->object && g_vb[k].seat == d && friend_of(i, k)) return 1;
	return 0;
}
/* (crews) a turret standing alone is worth manning: an enemy known of within its reach in the last 10 s (what its senses
   told it: seen, heard, on the tracker, who shot) */
static int turret_wanted(int i, long tick, const vehicle *v)
{
	float lead[3];
	int who;
	return bots_sense_lead(i, tick, 300, lead, &who) != LEAD_NONE && dist3(lead, v->world) < TURRET_LEAD;
}
/* no one in v, nor on what is mounted on it */
static int empty(const vehicle *v)
{
	int k, s;
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *w = &g_v[k];
		if (w != v && w->parent != v->object) continue;
		for (s = 0; s < w->nseats; s++) if (w->rider[s] >= 0) return 0;
	}
	return 1;
}
/* (player_interaction_consider_vehicle, retail 0x151430) the game offers a player on foot an overturned vehicle to turn
   over: not dead, overturned (vehicle_is_overturned: its up tilted past the game's angle), no one in it (+0x248), not
   turning over now (+0x348 bit 6), the player's bounding sphere (+0x30, its radius +0x3c) within 0.2 of the vehicle's.
   gap: how far the spheres are from that (negative: offered) */
static int flip_offered(const vehicle *v, const unsigned char *u, float *gap)
{
	const float *cu = (const float *)(u + 0x30), *cv = (const float *)(v->obj + 0x30);
	float d = dist3(cu, cv) - (*(const float *)(u + 0x3c) + *(const float *)(v->obj + 0x3c) + 0.2f);
	if (gap) *gap = d;
	return !v->dead && v->parent == -1 && game_overturned(v->object) && *(const long *)(v->obj + 0x248) == -1 && !(*(const unsigned short *)(v->obj + 0x348) & 0x40) && d < 0;
}
/* a spot on the mesh by v to turn it over from: around its bounding centre, the side nearest `from` first, near enough
   that the bot's sphere (its centre as high over its feet as now) is well within the game's reach. 0 none */
static int flip_spot(const vehicle *v, const unsigned char *u, const float *from, float spot[3])
{
	const float *cv = (const float *)(v->obj + 0x30), *cu = (const float *)(u + 0x30), *feet = (const float *)(u + 0x64);
	float r = *(const float *)(u + 0x3c) + *(const float *)(v->obj + 0x3c) + 0.2f, lift = cu[2] - feet[2], base = atan2f(from[1] - cv[1], from[0] - cv[0]);
	int k, f;
	if (!(r > 0.3f && r < 20.0f)) return 0;
	for (f = 0; f < 2; f++)
		for (k = 0; k < 8; k++)
		{
			float a = base + ((k & 1) ? 1 : -1) * (float)((k + 1) / 2) * (PI_F / 4), h = r * (f ? 0.35f : 0.6f), raw[3], q[3], c[3];
			raw[0] = cv[0] + cosf(a) * h; raw[1] = cv[1] + sinf(a) * h; raw[2] = cv[2];
			if (bots_nav_snap(raw, 0.8f, 1.0f, 2.5f, q) < 0) continue;
			c[0] = q[0]; c[1] = q[1]; c[2] = q[2] + lift;
			if (dist3(c, cv) > r - 0.25f) continue;
			memcpy(spot, q, 12);
			return 1;
		}
	return 0;
}
static void right_start(vehicle_bot *b, const vehicle *v, long tick, const char *name, const char *how)
{
	b->state = VS_RIGHTING; b->vehicle = v->object; b->type = v->type; b->seat = v->driver_seat; b->role = ROLE_DRIVER;
	vehicle_name(v, b->vname, sizeof(b->vname));
	b->stand_from[0] = b->stand_from[1] = b->stand_from[2] = 1e30f;   /* (the spot worked out at once) */
	b->since = tick; b->near_since = 0; b->pressed = 0;
	g_rights++;
	h2n_log("bots: vehicle: %s goes to turn the %s over (%s), at %.2f %.2f %.2f\n", name, type_name(v->type), how, v->at[0], v->at[1], v->at[2]);
}
/* the seat to take: each seat of each vehicle it sees within the skill's reach - a driver's seat of a vehicle it drives (one
   lying over: turned over first), the gun or a passenger's seat it shoots from on a teammate's vehicle (normal skill and
   up; the gun counted nearer, a passenger's seat further), a turret standing alone near it with an enemy lately known of
   in its reach - the nearest by that count */
static int pick(int i, long tick, vehicle_bot *b, const float *at, const char *name)
{
	const float *eye = bots_sense_eye(i);
	float range = k_take_range[bots_sense_skill() & 3], best = 1e30f, stand[3], marker[3], bs[3] = { 0 }, bm[3] = { 0 };
	int k, best_k = -1, best_s = -1, best_role = 0, best_over = 0, skill = bots_sense_skill();
	char text[32];
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *v = &g_v[k], *r = root_of(v);
		float d = dist_xy(at, v->world) + CLIMB_COST * fabsf(v->world[2] - at[2]), c[3];
		int s, seen = -1;
		if (v->dead || r->dead || r->body < TAKE_HEALTH || d > range || d * CREW_GUN_SHARE >= best || shunned(b, v->object, tick) || enemy_aboard(i, r)) continue;
		for (s = 0; s < v->nseats; s++)
		{
			int role = seat_role(v, s), over = 0;
			float cost;
			if (v->rider[s] >= 0 || role == ROLE_RIDE || role == ROLE_BOARD) continue;
			if (role == ROLE_DRIVER)
			{
				if (v->parent != -1 || !drivable(v->type) || s != v->driver_seat || v->speed > TAKE_SPEED) continue;
				if (!v->upright || game_overturned(v->object))
				{	/* (one lying on its side or its back: to turn over first, as a player does - empty, overturned as the game has it) */
					if (!game_overturned(v->object) || !empty(v)) continue;
					over = 1;
				}
				cost = d;
			}
			else
			{
				if (skill < 1 || !r->upright || game_overturned(r->object) || r->speed > CREW_SPEED) continue;
				if (r == v && v->type == VT_TURRET && role == ROLE_GUNNER)
				{	/* (a turret standing alone) */
					if (d > TURRET_RANGE || !turret_wanted(i, tick, v)) continue;
					cost = d * 1.5f;
				}
				else if (drivable(r->type) && crewed_by_friend(i, r)) cost = d * (role == ROLE_GUNNER ? CREW_GUN_SHARE : CREW_RIDE_SHARE);
				else continue;
			}
			if (cost >= best || claimed(i, v, s, d)) continue;
			if (seen < 0)
			{	/* (one it sees: a player knows no more) */
				memcpy(c, v->centre, 12);
				seen = dist3(eye, c) <= 3.0f || sight_clear(eye, c, v->object);
			}
			if (!seen) break;
			if (!over && !stand_point(v, s, at, 0, stand, marker)) continue;
			best = cost; best_k = k; best_s = s; best_role = role; best_over = over; memcpy(bs, stand, 12); memcpy(bm, marker, 12);
		}
	}
	if (best_k < 0) return 0;
	if (best_over) { right_start(b, &g_v[best_k], tick, name, "found so"); return 1; }
	b->state = VS_GOING; b->vehicle = g_v[best_k].object; b->type = g_v[best_k].type; b->seat = best_s; b->role = best_role;
	vehicle_name(&g_v[best_k], b->vname, sizeof(b->vname));
	memcpy(b->stand, bs, 12); memcpy(b->marker, bm, 12); memcpy(b->stand_from, g_v[best_k].world, 12);
	b->attempt = 0; b->since = tick; b->near_since = 0; b->pressed = 0;
	g_went++;
	h2n_log("bots: vehicle: %s goes for the %s %.1f wu away (at %.2f %.2f %.2f): %s (seat %d), from %.2f %.2f %.2f\n", name, vehicle_name(&g_v[best_k], text, sizeof(text)), dist_xy(at, g_v[best_k].world),
		g_v[best_k].world[0], g_v[best_k].world[1], g_v[best_k].world[2], k_roles[best_role], best_s, bs[0], bs[1], bs[2]);
	return 1;
}
static void give_up(int i, vehicle_bot *b, long tick, const char *name, const char *why, int keep_off)
{
	if (name) h2n_log("bots: vehicle: %s gives up on the %s after %.1f s: %s\n", name, b->vname, (tick - b->since) / 30.0f, why);
	if (keep_off) shun(b, b->vehicle, tick, SHUN_TICKS);
	b->state = VS_NONE; b->vehicle = -1;
	g_gave_up++;
	(void)i;
}
void bots_vehicle_failed(int i, long tick, const char *name, const char *why)
{
	vehicle_bot *b;
	char text[96];
	if (i < 0 || i >= 16 || (b = &g_vb[i])->state != VS_GOING) return;
	snprintf(text, sizeof(text), "no way to it (%s)", why ? why : "the route failed");
	give_up(i, b, tick, name, text, 1);
}
static void going(int i, long tick, long unit, vehicle_bot *b, const unsigned char *u, const char *name, vehicle_io *io)
{
	const vehicle *v = vehicle_of(b->vehicle), *r;
	const float *at = (const float *)(u + 0x64);
	float d;
	if (!v || v->dead || !(r = root_of(v)) || r->dead) { give_up(i, b, tick, name, "it is gone", 0); return; }
	if (v->rider[b->seat] >= 0) { give_up(i, b, tick, name, "another got in first", 0); return; }
	if (enemy_aboard(i, r)) { give_up(i, b, tick, name, "an enemy got in", 1); return; }
	if (b->role == ROLE_DRIVER && !v->upright && game_overturned(v->object) && v->body >= TAKE_HEALTH && empty(v)) { right_start(b, v, tick, name, "it turned over"); return; }
	if (!r->upright || r->body < TAKE_HEALTH) { give_up(i, b, tick, name, !r->upright ? "it lies on its side" : "it is too beaten up", 1); return; }
	if (b->role != ROLE_DRIVER && r != v && !crewed_by_friend(i, r)) { give_up(i, b, tick, name, "its driver is gone", 0); return; }
	if (b->role != ROLE_DRIVER && r->speed > 2 * CREW_SPEED) { give_up(i, b, tick, name, "it drove off", 0); return; }
	if (!io->calm && (b->role == ROLE_DRIVER || dist_xy(at, b->stand) > CREW_DASH)) { give_up(i, b, tick, name, "an enemy came", 0); return; }   /* (a gun or a seat a few steps off: on, a fight or not) */
	if (io->busy) { give_up(i, b, tick, name, "other business", 0); return; }
	if (tick - b->since > MOUNT_TIMEOUT) { give_up(i, b, tick, name, "no seat offered in 12 s", 1); return; }
	if (dist_xy(v->world, b->stand_from) > 0.5f || fabsf(v->world[2] - b->stand_from[2]) > 0.5f)
	{	/* (it moved: the spot again) */
		if (!stand_point(v, b->seat, at, b->attempt, b->stand, b->marker)) { give_up(i, b, tick, name, "no spot to get in from now", 1); return; }
		memcpy(b->stand_from, v->world, 12);
	}
	d = dist_xy(at, b->stand);
	if (d < DOOR_NEAR && fabsf(at[2] - b->stand[2]) < 1.2f)
	{	/* by it: onto the spot, eyes on the marker, X held on the seat the game offers it (the driver's) */
		long object = -1;
		short seat = -1, type;
		io->at_door = 1;
		memcpy(io->look, b->marker, 12);
		if (d > 0.12f) { float pace = d < 0.5f ? 0.45f : 0.8f; io->step[0] = (b->stand[0] - at[0]) / d * pace; io->step[1] = (b->stand[1] - at[1]) / d * pace; }
		if (!b->near_since) b->near_since = tick;
		type = game_overturned(v->object) ? 0 : game_enterable_seat(unit, v->object, &object, &seat);
		if (type >= 1 && type <= 3 && object == v->object && seat == b->seat)
		{
			io->press = 1; io->target = object; io->seat = seat; io->priority = (short)(3 + type);
			if (!b->pressed) b->pressed = tick;
		}
		if (tick - b->near_since > ENTER_TICKS && !b->pressed)
		{	/* (no seat from this spot: the nearer one, then give up) */
			if (b->attempt) { give_up(i, b, tick, name, "the game offered it no seat from either spot", 1); return; }
			b->attempt = 1; b->near_since = tick;
			if (!stand_point(v, b->seat, at, 1, b->stand, b->marker)) { give_up(i, b, tick, name, "no nearer spot to get in from", 1); return; }
			if (g_log) h2n_log("bots: vehicle: %s tries the nearer spot by the %s: %.2f %.2f %.2f\n", name, b->vname, b->stand[0], b->stand[1], b->stand[2]);
		}
		if (b->pressed && tick - b->pressed > 30) { b->pressed = 0; b->near_since = tick; }   /* (pressed and not in: on again) */
		return;
	}
	b->near_since = 0;
	io->go = 1; memcpy(io->goal, b->stand, 12);
}

/* turning one over: to a spot by it (by route, then by itself), eyes on it, X tapped once the game offers it (a tap each
   third of a second, the vehicle as the target with the game's priority, 8); upright again, the next pick gets in */
static void righting(int i, long tick, long unit, vehicle_bot *b, const unsigned char *u, const char *name, vehicle_io *io)
{
	const vehicle *v = vehicle_of(b->vehicle);
	const float *at = (const float *)(u + 0x64);
	float gap = 0, d;
	if (!v || v->dead) { give_up(i, b, tick, name, "it is gone", 0); return; }
	if (!empty(v)) { give_up(i, b, tick, name, "someone got in", 0); return; }
	if (v->upright && !game_overturned(v->object))
	{
		if (b->pressed) g_righted++;
		h2n_log("bots: vehicle: %s %s the %s, %.1f s after it went to\n", name, b->pressed ? "turned over" : "finds upright", b->vname, (tick - b->since) / 30.0f);
		b->state = VS_NONE; b->vehicle = -1;
		return;
	}
	if (!io->calm) { give_up(i, b, tick, name, "an enemy came", 0); return; }
	if (io->busy) { give_up(i, b, tick, name, "other business", 0); return; }
	if (tick - b->since > RIGHT_TIMEOUT) { give_up(i, b, tick, name, b->pressed ? "it would not turn over" : "not there in 10 s", 1); return; }
	if (!game_overturned(v->object)) { io->go = 0; return; }   /* (on its side, not yet as the game has it overturned: it may settle) */
	if (dist3(v->centre, b->stand_from) > 0.5f)
	{	/* (it moved, or the start: the spot again) */
		if (!flip_spot(v, u, at, b->stand)) { give_up(i, b, tick, name, "no spot by it to turn it over from", 1); return; }
		memcpy(b->stand_from, v->centre, 12);
	}
	if (flip_offered(v, u, &gap) && v->speed < RIGHT_SPEED)
	{
		io->at_door = 1;
		memcpy(io->look, v->centre, 12);
		if (!b->near_since) b->near_since = tick;
		if ((tick - b->near_since) % 10 == 0) { io->press = 1; io->target = v->object; io->seat = 0; io->priority = 8; if (!b->pressed) b->pressed = tick; }
		return;
	}
	b->near_since = 0;
	d = dist_xy(at, b->stand);
	if (d < DOOR_NEAR && fabsf(at[2] - b->stand[2]) < 1.2f)
	{
		io->at_door = 1;
		memcpy(io->look, v->centre, 12);
		if (d > 0.12f) { float pace = d < 0.5f ? 0.45f : 0.8f; io->step[0] = (b->stand[0] - at[0]) / d * pace; io->step[1] = (b->stand[1] - at[1]) / d * pace; }
		return;
	}
	io->go = 1; memcpy(io->goal, b->stand, 12);
}

/* ---- (fighting vehicles) boarding an enemy's vehicle ---- */
/* the nearest to `at` of seat s's entry markers: its place and its forward; 0 none */
static int seat_marker(const vehicle *v, int s, const float *at, float pos[3], float fwd[3])
{
	const unsigned char *sd = seat_def(v, s);
	unsigned char markers[4 * MARKER_SIZE];
	float best = 1e30f;
	int n, m, found = 0;
	if (!sd) return 0;
	n = game_find_markers(v->object, *(const long *)(sd + 0xc), markers, 4, 0);
	for (m = 0; m < n && m < 4; m++)
	{
		const float *p = (const float *)(markers + m * MARKER_SIZE + 0x60);
		float d = dist_xy(at, p) + CLIMB_COST * fabsf(p[2] - at[2]);
		if (d < best) { best = d; memcpy(pos, p, 12); memcpy(fwd, markers + m * MARKER_SIZE + 0x3c, 12); found = 1; }
	}
	return found;
}
/* another bot boards v by seat s */
static int board_claimed(int i, const vehicle *v, int s)
{
	int k;
	for (k = 0; k < 16; k++) if (k != i && g_vb[k].state == VS_BOARDING && g_vb[k].vehicle == v->object && g_vb[k].seat == s) return 1;
	return 0;
}
/* a boarding seat to take (normal skill and up): on an enemy's vehicle whose seat's entry marker is within the skill's reach
   (3, 4.5, 6), slow enough (its seat's speed apart and 1.5), the seat it boards held by an enemy the bot sees - the driver's
   first, then the nearest. As a player does: it runs up beside it and holds X once the game offers that seat */
static int board_pick(int i, long tick, vehicle_bot *b, const float *at, const char *name)
{
	int s = bots_sense_skill(), k, seat, best_k = -1, best_s = -1;
	float best = 1e30f;
	char text[32];
	if (s < 1 || !(g_vfight & 2)) return 0;
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *v = &g_v[k], *r = root_of(v);
		if (v->dead || !r || r->dead || dist_xy(at, v->world) > k_board_range[s] + 3.0f || fabsf(v->world[2] - at[2]) > 2.5f) continue;
		if (shunned(b, v->object, tick) || shunned(b, r->object, tick)) continue;   /* (one it was just thrown out of: not straight back on - a Ghost went back and forth between two bots) */
		for (seat = 0; seat < v->nseats; seat++)
		{
			const unsigned char *sd = seat_def(v, seat);
			sense_target t;
			float pos[3], fwd[3], md, cost;
			short tgt;
			int victim;
			if (!sd || seat_role(v, seat) != ROLE_BOARD || v->rider[seat] >= 0 || (*(const unsigned *)sd & (1u << 14))) continue;   /* (bit 14: an enemy aboard wanted - its board went nowhere, Waterworks, Burial Mounds) */
			tgt = *(const short *)(sd + 0x3e);
			if (tgt < 0 || tgt >= v->nseats || (victim = v->rider[tgt]) < 0 || victim == i || friend_of(i, victim)) continue;
			if (!bots_sense_get(i, victim, tick, &t) || !t.seen || r->speed > *(const float *)(sd + 0xa4) + BOARD_SLACK || board_claimed(i, v, seat)) continue;
			if (!seat_marker(v, seat, at, pos, fwd) || (md = dist_xy(at, pos)) > k_board_range[s] || fabsf(pos[2] - at[2]) > 2.0f) continue;
			cost = md + (seat_role(v, tgt) == ROLE_DRIVER ? 0 : 3.0f);
			if (cost < best) { best = cost; best_k = k; best_s = seat; b->board_target = tgt; b->board_victim = victim; }
		}
	}
	if (best_k < 0) return 0;
	b->state = VS_BOARDING; b->vehicle = g_v[best_k].object; b->type = g_v[best_k].type; b->seat = best_s; b->role = ROLE_BOARD;
	vehicle_name(&g_v[best_k], b->vname, sizeof(b->vname));
	b->since = tick; b->pressed = 0;
	g_boards++;
	h2n_log("bots: vehicle: %s boards player %d's %s (seat %d, boarding %s), %.1f wu off, the %s going %.1f wu a second\n", name, b->board_victim,
		vehicle_name(&g_v[best_k], text, sizeof(text)), best_s, k_roles[seat_role(&g_v[best_k], b->board_target)], best, type_name(root_of(&g_v[best_k])->type), root_of(&g_v[best_k])->speed);
	return 1;
}
static void board_end(vehicle_bot *b, long tick, const char *name, const char *why)
{
	h2n_log("bots: vehicle: %s gives up boarding the %s after %.1f s: %s\n", name, b->vname, (tick - b->since) / 30.0f, why);
	b->state = VS_NONE; b->vehicle = -1;
}
/* boarding: beside the seat's marker (out along its forward, where the seat takes one, a little ahead where the vehicle goes),
   eyes on it, X held once the game offers that seat (priority 4 to 6, as getting in). It gives up after 4 s, when the rider it
   boards for is out, another gets on first, or it gets away */
static void boarding(int i, long tick, long unit, vehicle_bot *b, const unsigned char *u, const char *name, vehicle_io *io)
{
	const vehicle *v = vehicle_of(b->vehicle), *r;
	const unsigned char *sd;
	const float *at = (const float *)(u + 0x64);
	float pos[3], fwd[3], spot[3], fl, d, reach;
	long object = -1;
	short seat = -1, type;
	int s = bots_sense_skill();
	if (!v || v->dead || !(r = root_of(v)) || r->dead || !(sd = seat_def(v, b->seat))) { board_end(b, tick, name, "it is gone"); return; }
	if (b->board_target < 0 || b->board_target >= v->nseats || v->rider[b->board_target] != b->board_victim) { board_end(b, tick, name, "its rider is out"); return; }
	if (v->rider[b->seat] >= 0) { board_end(b, tick, name, "another got on first"); return; }
	if (io->busy) { board_end(b, tick, name, "other business"); return; }
	if (tick - b->since > BOARD_TICKS) { board_end(b, tick, name, b->pressed ? "the game took it on nowhere" : "the game offered it no seat"); return; }
	if (!seat_marker(v, b->seat, at, pos, fwd) || dist_xy(at, pos) > k_board_range[s] + 3.0f) { board_end(b, tick, name, "it got away"); return; }
	reach = *(const float *)(sd + 0x98);
	fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1]);
	{
		const float *vel = (const float *)(r->obj + 0x88);
		float out = fl > 0.1f && reach > 0.05f && reach < 10.0f ? reach * 0.45f / fl : 0;
		spot[0] = pos[0] + fwd[0] * out + vel[0] * 0.25f; spot[1] = pos[1] + fwd[1] * out + vel[1] * 0.25f; spot[2] = at[2];
	}
	io->at_door = 1; io->boarding = 1;
	memcpy(io->look, pos, 12);
	d = dist_xy(at, spot);
	if (d > 0.1f)
	{
		float pace = d < 0.4f ? 0.6f : 1.0f, q[3];
		io->step[0] = (spot[0] - at[0]) / d * pace; io->step[1] = (spot[1] - at[1]) / d * pace;
		q[0] = at[0] + io->step[0] * 0.6f; q[1] = at[1] + io->step[1] * 0.6f; q[2] = at[2];
		if (!bots_nav_floor_safe(q)) io->step[0] = io->step[1] = 0;   /* (not off a ledge after it) */
	}
	type = game_enterable_seat(unit, v->object, &object, &seat);
	if (type >= 1 && type <= 3 && object == v->object && seat == b->seat)
	{
		io->press = 1; io->target = object; io->seat = seat; io->priority = (short)(3 + type);
		if (!b->pressed) b->pressed = tick;
	}
	(void)i;
}

/* ---- riding: the route, the carrot, the stick ---- */
static void leave(vehicle_bot *b, long tick, const char *name, int why_k, const char *why)
{
	if (b->state != VS_RIDING) return;
	b->state = VS_LEAVING; b->why = why; b->since = tick;
	g_out_why[why_k]++;
	h2n_log("bots: vehicle: %s gets out of the %s: %s (%.1f s in it, %.0f wu driven)\n", name, b->vname, why, (tick - b->seated) / 30.0f, b->driven);
}
static int plan(int i, long tick, vehicle_bot *b, const vehicle *v, const char *name)
{
	float cand[8][3], lead[3];
	int nc = 0, k, who, goals = bots_nav_goal_count(), lead_kind;
	const char *why = NULL;
	g_plan_tick = tick;
	lead_kind = bots_sense_lead(i, tick, 900, lead, &who);
	if (lead_kind != LEAD_NONE && dist_xy(lead, v->at) > 8.0f && hash(i, tick, 41) % 100 < 65) memcpy(cand[nc++], lead, 12);
	for (k = 0; k < 12 && nc < 6; k++)
	{
		unsigned h = hash(i, tick, 50 + k);
		float q[3];
		if (goals && (h & 1)) memcpy(q, bots_nav_goal((int)((h >> 1) % (unsigned)goals), NULL, NULL), 12);
		else if (bots_nav_random_point(h >> 1, q) < 0) continue;
		if (dist_xy(q, v->at) < 12.0f) continue;
		memcpy(cand[nc++], q, 12);
	}
	for (k = 0; k < nc; k++)
	{
		int n = bots_nav_route_vehicle(v->at, cand[k], k_half_width[v->type], k_height[v->type], b->route, ROUTE_MAX, tick, &why);
		g_routes++;
		if (n > 0)
		{
			b->nroute = n; b->rnext = 0; b->has_route = 1; b->has_carrot = 0; memcpy(b->goal, cand[k], 12);
			b->goal_lead = k == 0 && lead_kind != LEAD_NONE && nc && cand[0][0] == lead[0] && cand[0][1] == lead[1];
			b->replan_at = tick + (b->goal_lead ? 150 : 900);
			if (g_log) h2n_log("bots: vehicle: %s drives the %s to %.2f %.2f %.2f%s: %d crossings\n", name, b->vname, cand[k][0], cand[k][1], cand[k][2], b->goal_lead ? " (toward an enemy)" : "", n);
			return 1;
		}
		g_routes_failed++;
		if (k >= 1) break;   /* (two searches a tick at most) */
		{	/* (the goal out of the vehicle's reach: the rest from where the failed search got to - the places it can drive to) */
			int j, w = k + 1;
			for (j = 0; j < 40 && w < 8; j++)
			{
				unsigned h = hash(i, tick, 90 + j);
				float q[3];
				if (goals && (h & 1)) memcpy(q, bots_nav_goal((int)((h >> 1) % (unsigned)goals), NULL, NULL), 12);
				else if (bots_nav_random_point(h >> 1, q) < 0) continue;
				if (dist_xy(q, v->at) < 12.0f || !bots_nav_last_reached(q)) continue;
				memcpy(cand[w++], q, 12);
			}
			nc = w;
		}
	}
	if (g_log) h2n_log("bots: vehicle: %s finds no way to drive the %s from %.2f %.2f %.2f (%s)\n", name, b->vname, v->at[0], v->at[1], v->at[2], why ? why : "no goal");
	b->has_route = 0; b->planless += FAILED_PLAN; b->replan_at = tick + 15;   /* (h2r: each failed plan counts against the time it has had nowhere to go) */
	return 0;
}
/* the carrot: passed crossings dropped, then the furthest of the next few within CARROT whose lanes are clear (checked
   every 5 ticks; between, the last one) */
static int carrot(vehicle_bot *b, const vehicle *v, long tick)
{
	const float *at = v->at;
	int k;
	while (b->rnext + 1 < b->nroute && dist_xy(b->route[b->rnext + 1], at) <= dist_xy(b->route[b->rnext], at)) b->rnext++;   /* (overshot) */
	while (b->rnext < b->nroute && dist_xy(b->route[b->rnext], at) <= (b->rnext + 1 == b->nroute ? ARRIVED : REACHED)) { b->rnext++; b->has_carrot = 0; }
	if (b->rnext >= b->nroute) { b->has_route = 0; b->replan_at = tick; return 0; }
	if (b->has_carrot && tick - b->carrot_tick < 5) return 1;
	memcpy(b->carrot, b->route[b->rnext], 12);
	for (k = b->rnext + 1; k < b->nroute && k <= b->rnext + CARROT_AHEAD; k++)
	{
		if (dist_xy(b->route[k], at) > CARROT || !bots_nav_vehicle_clear(at, b->route[k], k_half_width[v->type], k_height[v->type])) break;
		memcpy(b->carrot, b->route[k], 12);
	}
	b->has_carrot = 1; b->carrot_tick = tick;
	return 1;
}
/* (a driver) one of its side in a seat of v, or of what is mounted on it, that shoots: a gunner, a passenger */
static int crew_aboard(int i, const vehicle *v)
{
	int k, s;
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *w = &g_v[k];
		if (w != v && w->parent != v->object) continue;
		for (s = 0; s < w->nseats; s++)
		{
			int role = seat_role(w, s);
			if (w->rider[s] >= 0 && w->rider[s] != i && friend_of(i, w->rider[s]) && (role == ROLE_GUNNER || role == ROLE_PASSENGER)) return 1;
		}
	}
	return 0;
}
/* (a driver with a crew) round the enemy its senses tell it of within 35 (seen now, else in the last 2 s), about 14 off -
   a point on that circle a little further round (0.6 radians, half that, then the other way round: once each 2 s at most), on
   the mesh, the chassis' lanes to it clear: the way there into dir. The gun turns to it as it goes round. 0 none */
static int circle(int i, long tick, vehicle_bot *b, const vehicle *v, float dir[2])
{
	float foe[3], best = CIRCLE_MAX, dd, a0, rr;
	int k, found = 0, who, tries;
	for (k = 0; k < 16; k++)
	{
		sense_target t;
		float d;
		if (k == i || !bots_sense_get(i, k, tick, &t) || !t.seen || (d = dist_xy(t.at, v->at)) > best) continue;
		best = d; memcpy(foe, t.at, 12); found = 1;
	}
	if (!found && (bots_sense_lead(i, tick, 60, foe, &who) == LEAD_NONE || dist_xy(foe, v->at) > CIRCLE_MAX)) return 0;
	if (!b->circle_dir) b->circle_dir = (hash(i, tick, 73) & 1) ? 1 : -1;
	dd = dist_xy(v->at, foe); a0 = atan2f(v->at[1] - foe[1], v->at[0] - foe[0]);
	rr = CIRCLE_RADIUS - dd; if (rr > 5.0f) rr = 5.0f; else if (rr < -5.0f) rr = -5.0f;
	rr += dd;
	for (tries = 0; tries < 3; tries++)
	{
		float a, p[3], q[3], to[2], l;
		if (tries == 2)
		{
			if (b->circle_flip && tick - b->circle_flip < 60) break;
			b->circle_dir = -b->circle_dir; b->circle_flip = tick;
		}
		a = a0 + b->circle_dir * (tries == 1 ? CIRCLE_STEP * 0.5f : CIRCLE_STEP);
		p[0] = foe[0] + cosf(a) * rr; p[1] = foe[1] + sinf(a) * rr; p[2] = v->at[2];
		if (bots_nav_snap(p, 2.0f, 1.5f, 3.0f, q) < 0 || !bots_nav_vehicle_clear(v->at, q, k_half_width[v->type], k_height[v->type])) continue;
		to[0] = q[0] - v->at[0]; to[1] = q[1] - v->at[1]; l = sqrtf(to[0] * to[0] + to[1] * to[1]);
		if (l < 1.0f) continue;
		dir[0] = to[0] / l; dir[1] = to[1] / l;
		memcpy(b->carrot, q, 12);
		return 1;
	}
	return 0;
}
/* (crews) a seat of v, or of what is mounted on it, that a teammate would take: free, a gun or a passenger's it shoots from */
static int crew_seat_free(const vehicle *v)
{
	int k, s;
	for (k = 0; k < g_nv; k++)
	{
		const vehicle *w = &g_v[k];
		if (w != v && w->parent != v->object) continue;
		for (s = 0; s < w->nseats; s++) { int role = seat_role(w, s); if (w->rider[s] < 0 && (role == ROLE_GUNNER || role == ROLE_PASSENGER)) return 1; }
	}
	return 0;
}
/* (a driver) one of its side coming to a seat of v: a bot on its way to one (8 s from its start: 1), a human on foot within 3
   (3 s: 2), or - just in, a seat free - a teammate bot on foot near, not in a fight, with no vehicle of its own in mind
   (2.5 s: 3). 0 none */
static int crew_coming(int i, long tick, vehicle_bot *b, const vehicle *v)
{
	int k, near_bot = 0, human = 0, free = -1;
	for (k = 0; k < 16; k++)
	{
		unsigned char *p, *u;
		const vehicle *w;
		if (k == i || !friend_of(i, k) || !(p = player_get(k)) || !(u = object_get(*(long *)(p + 0x2c)))) continue;
		if (h2n_bots_is_bot_player(p))
		{
			if (g_vb[k].state == VS_GOING && (w = vehicle_of(g_vb[k].vehicle)) && root_of(w) == v && tick - g_vb[k].since < WAIT_TICKS) return 1;
			if (g_vb[k].state == VS_NONE && *(long *)(u + 0x14) == -1 && tick - g_vb[k].calm_since > 2 && dist_xy((const float *)(u + 0x64), v->at) < CREW_NEAR) near_bot = 1;   /* (not in a fight) */
		}
		else if (*(long *)(u + 0x14) == -1 && dist_xy((const float *)(u + 0x64), v->at) < WAIT_HUMAN)
		{
			if (free < 0) free = crew_seat_free(v);
			if (free) human = 1;
		}
	}
	if (!human) b->human_since = 0;
	else
	{
		if (!b->human_since) b->human_since = tick;
		if (tick - b->human_since < WAIT_HUMAN_TICKS) return 2;
	}
	if (near_bot && tick - b->seated < WAIT_START && (free < 0 ? crew_seat_free(v) : free)) return 3;
	return 0;
}
/* (a crew) a gunner or a passenger: out when the vehicle is nearly wrecked or lies flipped, an objective wants it, or nobody
   has driven it for 4 s (with no enemy in sight; 15 s at most); a turret standing alone, when it has had nothing to shoot for
   10 s or an enemy comes to its side. Its aim and trigger are the fight's (io->shoots: bots_control runs it, with the seat's
   gun); with nothing to shoot it looks where an enemy was last known of (10 s), else along the vehicle, sweeping */
static void crew_ride(int i, long tick, vehicle_bot *b, const vehicle *v, const vehicle *r, int role, const char *name, vehicle_io *io)
{
	int alone = v->type == VT_TURRET && v->parent == -1, k, seen = 0, who;
	float lead[3], want, turn;
	if (r->body < LEAVE_HEALTH && !r->dead) { leave(b, tick, name, 0, "it is nearly wrecked"); return; }
	if (!r->upright || game_overturned(r->object)) b->flipped++; else b->flipped = 0;
	if (b->flipped >= FLIPPED_TICKS) { leave(b, tick, name, 1, "it lies flipped"); return; }
	if (io->busy) { leave(b, tick, name, 4, "an objective wants it on foot"); return; }
	for (k = 0; k < 16; k++)
	{
		sense_target t;
		if (k == i || !bots_sense_get(i, k, tick, &t) || !t.seen) continue;
		seen = 1;
		if (alone && dist3(t.at, io->at) < TURRET_FLANK) { leave(b, tick, name, 8, "an enemy at its side"); return; }
	}
	if (!alone)
	{
		if (r->driver_seat >= 0 && r->rider[r->driver_seat] >= 0) b->driverless_since = 0;
		else if (!b->driverless_since) b->driverless_since = tick;
		else if (tick - b->driverless_since > DRIVERLESS_TICKS && (!seen || tick - b->driverless_since > 15 * 30)) { leave(b, tick, name, 6, "nobody drives it"); return; }
	}
	else
	{
		if (seen || bots_sense_lead(i, tick, 60, lead, &who) != LEAD_NONE) b->idle_since = tick;
		else if (tick - b->idle_since > TURRET_IDLE) { leave(b, tick, name, 7, "nothing to shoot"); return; }
	}
	io->shoots = 1; io->gun = role == ROLE_GUNNER ? v->weapon : -1;
	g_crew_ticks[role]++;
	if (bots_sense_lead(i, tick, 300, lead, &who) != LEAD_NONE) want = atan2f(lead[1] - io->at[1], lead[0] - io->at[0]);
	else want = atan2f(r->fwd[1], r->fwd[0]) + 0.9f * sinf(tick * 0.02f + i * 1.7f);
	turn = angle_between(angle_wrap(want), io->yaw) * 0.5f;
	if (turn > 0.12f) turn = 0.12f; else if (turn < -0.12f) turn = -0.12f;
	io->yaw = angle_wrap(io->yaw + turn);
	io->pitch += (-0.05f - io->pitch) * 0.2f;
	if (g_log >= 2 && (tick - b->seated) % 30 == 0)
		h2n_log("bots: vehicle: trace: %s in the %s (%s) at %.2f %.2f %.2f, the vehicle's speed %.2f, %s, view %.0f%s\n", name, b->vname, k_roles[role], io->at[0], io->at[1], io->at[2], r->speed,
			alone ? "standing alone" : r->driver_seat >= 0 && r->rider[r->driver_seat] >= 0 ? "driven" : "nobody driving", io->yaw * 180 / PI_F, seen ? ", an enemy in sight" : "");
}
static void riding(int i, long tick, long unit, vehicle_bot *b, const unsigned char *u, const char *name, vehicle_io *io)
{
	const vehicle *v = vehicle_of(*(long *)(u + 0x14));
	const vehicle *r;
	float fwd[2], fl, dir[2] = { 0, 0 }, throttle = 0, c, sn, want = io->yaw, carrot_d = 1e30f;
	int go = 0, k, role, seat, waiting = 0;
	io->ride = 1;
	io->gun = -1;
	if (!v) return;
	r = root_of(v);
	memcpy(io->at, v->parent == -1 ? v->at : (const float *)(u + 0x30), 12);
	seat = *(short *)(u + 0x1fc);
	role = seat_role(v, seat);
	if (role == ROLE_DRIVER && v->parent != -1) role = ROLE_RIDE;
	if (b->state != VS_RIDING && b->state != VS_LEAVING)
	{	/* (in: a seat it took, or one it was put in) */
		b->state = VS_RIDING; b->vehicle = v->object; b->type = v->type; b->seated = tick; b->driven = 0; b->role = role;
		b->has_route = 0; b->replan_at = 0; b->planless = 0; b->flipped = 0; b->slow_since = 0; b->reverse_until = 0; b->turn_round_at = 0; memset(b->tries, 0, sizeof(b->tries));
		b->wait_since = b->human_since = b->driverless_since = 0; b->idle_since = tick;
		vehicle_name(v, b->vname, sizeof(b->vname));
		memcpy(b->last_at, io->at, 12);
		g_in++; g_in_role[role]++;
		h2n_log("bots: vehicle: %s got in the %s (seat %d, %s) at %.2f %.2f %.2f, %.1f s after it went for it\n", name, b->vname, seat, k_roles[role],
			io->at[0], io->at[1], io->at[2], (tick - b->since) / 30.0f);
		if (g_log && role == ROLE_GUNNER)
		{
			unsigned char *w = object_get(v->weapon);
			h2n_log("bots: vehicle: %s's gun: %s\n", b->vname, w ? bots_fight_kind_name(*(long *)w) : "none");
		}
	}
	else if (role != b->role && b->state == VS_RIDING)
	{	/* (its seat changed under it: a boarding that took the seat it boarded - the Ghost's, the Banshee's: the driver's now) */
		h2n_log("bots: vehicle: %s took %s of the %s (%s before), %.1f s after it got on\n", name, k_roles[role], b->vname, k_roles[b->role], (tick - b->seated) / 30.0f);
		if (b->role == ROLE_BOARD) g_board_took++;
		b->role = role; b->seated = tick; b->idle_since = tick;
		b->has_route = 0; b->replan_at = 0; b->planless = 0; b->flipped = 0; b->slow_since = 0; b->reverse_until = 0; b->turn_round_at = 0; memset(b->tries, 0, sizeof(b->tries));
		b->wait_since = b->human_since = b->driverless_since = 0;
	}
	if (role == ROLE_DRIVER) g_ride_ticks++;
	{ float d = dist_xy(io->at, b->last_at); if (d < 5.0f) { b->driven += d; if (role == ROLE_DRIVER) g_driven += d; } memcpy(b->last_at, io->at, 12); }
	if (b->state == VS_LEAVING)
	{	/* X held until it is out */
		io->exit = 1;
		if (tick - b->since > 90 && (tick - b->since) % 90 == 1) h2n_log("bots: vehicle: %s still in the %s %.1f s after X (%s)\n", name, b->vname, (tick - b->since) / 30.0f, b->why);
		return;
	}
	if (role == ROLE_BOARD)
	{	/* (boarding: the game's own - the boarding move throws the rider out, then the seat is the bot's, or it is left on foot by
		   it: a Warthog's) nothing pressed meanwhile; still there after 5 s, out */
		if (tick - b->seated > BOARD_SEAT_TICKS) { g_board_out++; leave(b, tick, name, 5, "its boarding went nowhere"); }
		return;
	}
	if (role == ROLE_RIDE) { leave(b, tick, name, 5, "a seat it cannot shoot from"); return; }
	if (role != ROLE_DRIVER) { crew_ride(i, tick, b, v, r, role, name, io); return; }
	if (!drivable(v->type)) { leave(b, tick, name, 5, "it cannot fly it"); return; }   /* (a Banshee's seat, taken by boarding: its rider thrown out, it gets out) */
	/* (getting out) */
	if (v->body < LEAVE_HEALTH && !v->dead) { leave(b, tick, name, 0, "it is nearly wrecked"); return; }
	if (!v->upright || game_overturned(v->object)) b->flipped++; else b->flipped = 0;
	if (b->flipped >= FLIPPED_TICKS) { leave(b, tick, name, 1, "it lies flipped"); return; }
	if (io->busy) { leave(b, tick, name, 4, "an objective wants it on foot"); return; }
	if (b->planless >= NOWHERE_TICKS) { leave(b, tick, name, 3, "nowhere it can drive"); return; }
	fl = sqrtf(v->fwd[0] * v->fwd[0] + v->fwd[1] * v->fwd[1]);
	fwd[0] = fl > 1e-3f ? v->fwd[0] / fl : 1; fwd[1] = fl > 1e-3f ? v->fwd[1] / fl : 0;
	/* (an enemy on foot in front within reach: at it) */
	for (k = 0; k < 16 && !go; k++)
	{
		sense_target t;
		float to[2], d;
		if (k == i || !bots_sense_get(i, k, tick, &t) || t.vehicle != -1) continue;
		to[0] = t.at[0] - io->at[0]; to[1] = t.at[1] - io->at[1]; d = sqrtf(to[0] * to[0] + to[1] * to[1]);
		if (d > SPLATTER_NEAR && d < SPLATTER_RANGE && (to[0] * fwd[0] + to[1] * fwd[1]) / d > SPLATTER_CONE && fabsf(t.at[2] - io->at[2]) < 2.0f
			&& bots_nav_vehicle_clear(io->at, t.at, k_half_width[v->type], k_height[v->type]))
		{ dir[0] = to[0] / d; dir[1] = to[1] / d; go = 2; if (tick % 30 == 0) g_splats++; }
	}
	if (!go && (g_vfight & 4) && crew_aboard(i, v) && circle(i, tick, b, v, dir)) { go = 3; g_circle_ticks++; b->has_route = 0; b->replan_at = tick; }   /* (a crew aboard: round the enemy, the gun on it) */
	if (!go && (waiting = crew_coming(i, tick, b, v)) != 0)
	{	/* (a crew on its way: it waits, still - the gun, if it has one, on what it sees) */
		if (!b->wait_since)
		{
			b->wait_since = tick;
			if (g_log) h2n_log("bots: vehicle: %s waits in the %s for %s\n", name, b->vname, waiting == 1 ? "a teammate on its way to a seat" : waiting == 2 ? "a human teammate by it" : "a teammate bot near");
		}
		g_waits++;
	}
	else if (b->wait_since) b->wait_since = 0;
	if (!go && !waiting)
	{
		if (tick >= b->replan_at && g_plan_tick != tick) plan(i, tick, b, v, name);
		if (b->has_route && carrot(b, v, tick))
		{
			float to[2] = { b->carrot[0] - io->at[0], b->carrot[1] - io->at[1] }, d = sqrtf(to[0] * to[0] + to[1] * to[1]);
			if (d > 1e-3f) { dir[0] = to[0] / d; dir[1] = to[1] / d; go = 1; carrot_d = d; }
		}
	}
	if (go)
	{	/* (slower the more the vehicle has to turn: h2r drive.rs throttle) */
		float off;
		b->planless = 0;
		want = atan2f(dir[1], dir[0]);
		off = fabsf(angle_between(want, atan2f(fwd[1], fwd[0]))) / SHARP_TURN;
		throttle = 1.0f - (off > 1 ? 1 : off) * (1 - TURN_THROTTLE);
		if (v->type == VT_JEEP)
		{	/* (a player eases off into a corner, and when a wheel lifts) */
			if (v->speed > CORNER_SPEED && off * SHARP_TURN > CORNER_TURN && throttle > CORNER_THROTTLE) throttle = CORNER_THROTTLE;
			if (v->up[2] < TILT_UP) throttle *= 0.5f;
		}
	}
	else if (!waiting) b->planless++;
	/* (stuck: backs up a second, the view toward where it wants to go - the vehicle swings its nose round that way, a three
	   point turn; three times in 15 s and it gets out) */
	if (tick >= b->reverse_until && go == 1 && v->type == VT_JEEP && carrot_d < TURN_ROUND_NEAR && v->speed < 3.0f && (!b->turn_round_at || tick - b->turn_round_at > 90)
		&& fabsf(angle_between(want, atan2f(fwd[1], fwd[0]))) > TURN_ROUND)
	{	/* (its carrot behind it, near: backs round to it) */
		b->reverse_until = tick + TURN_ROUND_TICKS; b->reverse_yaw = want; b->turn_round_at = tick; b->slow_since = 0;
		g_turn_rounds++;
	}
	if (tick < b->reverse_until)
	{
		float toward = b->reverse_yaw;
		dir[0] = -cosf(toward); dir[1] = -sinf(toward); throttle = 1; want = toward;
	}
	else if (go && throttle > 0.3f && v->speed < STUCK_SPEED)
	{
		if (!b->slow_since) b->slow_since = tick;
		else if (tick - b->slow_since >= STUCK_TICKS)
		{
			int recent = 0, oldest = 0;
			for (k = 0; k < STUCK_TRIES; k++) { if (b->tries[k] && tick - b->tries[k] <= STUCK_WINDOW) recent++; if (b->tries[k] < b->tries[oldest]) oldest = k; }
			b->slow_since = 0;
			if (recent + 1 >= STUCK_TRIES) { leave(b, tick, name, 2, "stuck"); return; }
			b->tries[oldest] = tick; b->reverse_until = tick + REVERSE_TICKS; b->has_route = 0; b->replan_at = tick + REVERSE_TICKS;
			b->reverse_yaw = want;
			g_reverses++;
			if (g_log) h2n_log("bots: vehicle: %s's %s is stuck at %.2f %.2f %.2f (speed %.2f): backs up\n", name, b->vname, io->at[0], io->at[1], io->at[2], v->speed);
		}
	}
	else b->slow_since = 0;
	{	/* the view toward the way to go (a third of a radian a tick at most), level; the stick that way - or, with a gun of the
		   driver's (a Ghost's, a Scorpion's), on the enemy it sees nearest in range, at the skill's turn (the vehicle turns to
		   it, the stick still the way to go: a Ghost strafes), firing once on it */
		float turn, pitch = -0.05f, rate = 0.3f, aim_off = 10;
		int gun = k_gun_range[v->type] > 0 && tick >= b->reverse_until, foe = -1;
		if (gun)
		{
			const float *eye = bots_sense_eye(i);
			float best = k_gun_range[v->type];
			for (k = 0; k < 16; k++)
			{
				sense_target t;
				float d;
				if (k == i || !bots_sense_get(i, k, tick, &t) || (d = dist3(eye, t.chest)) > best) continue;
				best = d; foe = k;
				{
					float lead = d / 45.0f, at[3], dx, dy, dz;   /* (the bolts' flight: about 45 wu a second) */
					at[0] = t.chest[0] + t.velocity[0] * lead * 0.7f; at[1] = t.chest[1] + t.velocity[1] * lead * 0.7f; at[2] = t.chest[2];
					dx = at[0] - eye[0]; dy = at[1] - eye[1]; dz = at[2] - eye[2];
					want = atan2f(dy, dx); pitch = atan2f(dz, sqrtf(dx * dx + dy * dy));
					aim_off = 0.05f + 0.6f / (d > 1 ? d : 1);
				}
			}
			if (foe >= 0) rate = bots_sense_turn_rate();
		}
		turn = angle_between(want, io->yaw) * 0.5f;
		if (turn > rate) turn = rate; else if (turn < -rate) turn = -rate;
		io->yaw = angle_wrap(io->yaw + turn);
		turn = (pitch - io->pitch) * 0.5f;
		if (turn > rate) turn = rate; else if (turn < -rate) turn = -rate;
		io->pitch += turn;
		if (foe >= 0 && fabsf(angle_between(want, io->yaw)) < aim_off && fabsf(pitch - io->pitch) < aim_off) { io->fire = 1; if (tick % 30 == 0) g_shots++; }
	}
	c = cosf(io->yaw); sn = sinf(io->yaw);
	io->forward = (dir[0] * c + dir[1] * sn) * throttle;
	io->left = (dir[1] * c - dir[0] * sn) * throttle;
	if (g_log >= 2 && (tick - b->seated) % 30 == 0)
		h2n_log("bots: vehicle: trace: %s's %s at %.2f %.2f %.2f speed %.2f facing %.0f view %.0f%s to %.2f %.2f (crossing %d of %d) stick %.2f %.2f%s\n", name, b->vname,
			io->at[0], io->at[1], io->at[2], v->speed, atan2f(fwd[1], fwd[0]) * 180 / PI_F, io->yaw * 180 / PI_F, go == 2 ? " (at an enemy on foot)" : go == 3 ? " (circling an enemy for its crew)" : go ? "" : waiting ? " (waiting for its crew)" : " (nowhere)", b->carrot[0], b->carrot[1], b->rnext, b->nroute,
			io->forward, io->left, tick < b->reverse_until ? " backing up" : "");
}

void bots_vehicle_bot(int i, long tick, long unit, const char *name, vehicle_io *io)
{
	vehicle_bot *b;
	unsigned char *u;
	if (!g_on || i < 0 || i >= 16 || !(u = object_get(unit))) return;
	b = &g_vb[i];
	if (b->unit != unit) { long s[4], su[4]; memcpy(s, b->shun, sizeof(s)); memcpy(su, b->shun_until, sizeof(su)); memset(b, 0, sizeof(*b)); memcpy(b->shun, s, sizeof(s)); memcpy(b->shun_until, su, sizeof(su)); b->unit = unit; b->vehicle = -1; b->calm_since = tick; }
	if (bots_vehicle_riding(unit)) { riding(i, tick, unit, b, u, name, io); return; }
	if (b->state == VS_RIDING || b->state == VS_LEAVING)
	{	/* (out) */
		if (b->state == VS_RIDING && b->role == ROLE_BOARD)
		{	/* (a boarding that leaves the boarder on foot by it - a Warthog's: its rider thrown out; the vehicle free to take) */
			const vehicle *v = vehicle_of(b->vehicle);
			int thrown = v && b->board_target >= 0 && b->board_target < v->nseats && v->rider[b->board_target] != b->board_victim;
			h2n_log("bots: vehicle: %s is off the %s it boarded: %s (%.1f s on it)\n", name, b->vname, thrown ? "its rider thrown out" : "its rider still in", (tick - b->seated) / 30.0f);
			if (thrown) g_board_took++;
			b->state = VS_NONE; b->vehicle = -1;
		}
		else
		{
		if (b->state == VS_RIDING) g_out_why[5]++;
		h2n_log("bots: vehicle: %s is out of the %s%s%s (%.1f s in it, %.0f wu driven)\n", name, b->vname, b->state == VS_LEAVING ? ": " : " - put out", b->state == VS_LEAVING ? b->why : "",
			(tick - b->seated) / 30.0f, b->driven);
		g_out++;
		{
			const vehicle *v = vehicle_of(b->vehicle);
			if (b->state == VS_LEAVING && b->why && !strcmp(b->why, "it lies flipped") && v && !v->dead && drivable(v->type) && v->body >= TAKE_HEALTH)
				right_start(b, v, tick, name, "it got out of it");   /* (as a player does: turned back over, and in again) */
			else
			{
				shun(b, b->vehicle, tick, b->state == VS_LEAVING && b->why && (!strcmp(b->why, "nowhere it can drive") || !strcmp(b->why, "stuck")) ? SHUN_LONG : SHUN_TICKS);
				b->state = VS_NONE; b->vehicle = -1;
			}
		}
		}
	}
	if (!io->calm) b->calm_since = tick;
	if (b->state == VS_BOARDING) { boarding(i, tick, unit, b, u, name, io); return; }
	if ((b->state == VS_NONE || b->state == VS_GOING) && !io->busy && (tick + i) % 3 == 0 && board_pick(i, tick, b, (const float *)(u + 0x64), name)) { boarding(i, tick, unit, b, u, name, io); return; }
	if (b->state == VS_GOING) { going(i, tick, unit, b, u, name, io); return; }
	if (b->state == VS_RIGHTING) { righting(i, tick, unit, b, u, name, io); return; }
	if (!io->busy && tick - b->calm_since >= CALM_TICKS && (tick + i) % 15 == 0 && pick(i, tick, b, (const float *)(u + 0x64), name))
	{
		if (b->state == VS_RIGHTING) righting(i, tick, unit, b, u, name, io);
		else going(i, tick, unit, b, u, name, io);
	}
}

/* ---- (fighting vehicles) on foot against one ---- */
/* who drives v: the player, -1 none */
static int driver_of(const vehicle *v) { return v && v->driver_seat >= 0 ? v->rider[v->driver_seat] : -1; }
/* a vehicle coming at it (closing faster than 3, the hit within the skill's look ahead - 0.8, 1, 1.2 s - its path passing
   within its half width and 0.9), an enemy's it sees the driver of or any within 12 it hears (behind it, a teammate's): once
   coming for the skill's moment (8, 5, 3 ticks; 6 more heard), a step off its path to the side the bot is on (the other where
   that is no floor), and from heroic a jump just before the hit. Kept a moment after, not straight back into its way. Easy
   bots do not */
int bots_vehicle_dodge(int i, long tick, long unit, float step[2], int *jump)
{
	vehicle_bot *b;
	unsigned char *u;
	const float *at, *mv;
	const vehicle *bv = NULL;
	int s = bots_sense_skill(), k, best_k = -1, best_heard = 0;
	float best_t = 1e30f, bn[2] = { 0, 0 }, bp[2] = { 0, 0 }, bsp = 0;
	char text[32];
	*jump = 0;
	if (!g_on || !(g_vfight & 1) || i < 0 || i >= 16 || s < 1 || !(u = object_get(unit)) || *(long *)(u + 0x14) != -1) return 0;
	b = &g_vb[i];
	b->dodge_called = tick;
	at = (const float *)(u + 0x64); mv = (const float *)(u + 0x88);
	for (k = 0; k < g_nv; k++)
	{
		sense_target t;
		const vehicle *v = &g_v[k];
		const float *vv;
		float p[2], w[2], sp, tc, mx, my;
		int d = driver_of(v), seen, heard;
		if (v->parent != -1 || v->dead || d < 0 || d == i) continue;
		vv = (const float *)(v->obj + 0x88);
		w[0] = vv[0] - mv[0]; w[1] = vv[1] - mv[1];
		sp = sqrtf(w[0] * w[0] + w[1] * w[1]);
		if (sp < DODGE_SPEED || fabsf(v->world[2] - at[2]) > 2.0f) continue;
		p[0] = at[0] - v->world[0]; p[1] = at[1] - v->world[1];
		tc = (p[0] * w[0] + p[1] * w[1]) / (sp * sp);
		if (tc <= 0 || tc > k_dodge_ahead[s]) continue;
		mx = p[0] - w[0] * tc; my = p[1] - w[1] * tc;
		if (sqrtf(mx * mx + my * my) > k_half_width[v->type] + DODGE_MARGIN || tc >= best_t) continue;
		seen = bots_sense_get(i, d, tick, &t) && t.seen && t.vehicle != -1 && object_root(t.vehicle) == v->object;
		heard = !seen && (g_vfight & 16) && dist3(at, v->world) <= DODGE_HEAR;
		if (!seen && !heard) { b->dodge_unknown = tick; continue; }
		best_t = tc; best_k = d; best_heard = heard; bv = v; bsp = sp; bp[0] = mx; bp[1] = my; bn[0] = -w[1] / sp; bn[1] = w[0] / sp;
	}
	if (best_k < 0)
	{	/* (none coming now: the step kept a moment) */
		if (b->dodge_logged && tick - b->dodge_last <= DODGE_HOLD) { step[0] = b->dodge_step[0]; step[1] = b->dodge_step[1]; return 1; }
		return 0;
	}
	if (b->dodge_vehicle != bv->object || tick - b->dodge_last > DODGE_HOLD)
	{	/* (newly seen coming: which side - the one it is on, of the path) */
		float side = bn[0] * bp[0] + bn[1] * bp[1];
		b->dodge_vehicle = bv->object; b->dodge_first = tick; b->dodge_jumped = 0; b->dodge_logged = 0; b->dodge_heard = best_heard;
		b->dodge_side = fabsf(side) > 0.2f ? (side > 0 ? 1.0f : -1.0f) : ((hash(i, tick, 71) & 1) ? 1.0f : -1.0f);
	}
	b->dodge_last = tick;
	if (!best_heard) b->dodge_heard = 0;
	if (tick - b->dodge_first < k_dodge_react[s] + (b->dodge_heard ? DODGE_HEAR_REACT : 0)) return 0;
	for (k = 0; k < 2; k++)
	{	/* (floor that way, else the other) */
		float q[3];
		q[0] = at[0] + bn[0] * b->dodge_side; q[1] = at[1] + bn[1] * b->dodge_side; q[2] = at[2];
		if (bots_nav_floor_safe(q)) break;
		b->dodge_side = -b->dodge_side;
	}
	if (k == 2) step[0] = step[1] = 0;   /* (no floor either side: only a jump) */
	else { step[0] = bn[0] * b->dodge_side; step[1] = bn[1] * b->dodge_side; }
	if (s >= 2 && !b->dodge_jumped && best_t < DODGE_JUMP)
	{
		float q[3];
		q[0] = at[0] + step[0] * 2.0f; q[1] = at[1] + step[1] * 2.0f; q[2] = at[2];
		if (k == 2 || bots_nav_floor_safe(q)) { *jump = 1; b->dodge_jumped = 1; g_dodge_jumps++; }
	}
	b->dodge_step[0] = step[0]; b->dodge_step[1] = step[1];
	if (!b->dodge_logged)
	{
		b->dodge_logged = 1; g_dodges++; if (b->dodge_heard) g_dodges_heard++;
		h2n_log("bots: vehicle: %s dodges player %d's %s%s: %.2f s off, %.1f wu a second, %.1f wu from its path%s\n", name_of(i, text, sizeof(text)), best_k, type_name(bv->type),
			b->dodge_heard ? " (heard)" : "", best_t, bsp, sqrtf(bp[0] * bp[0] + bp[1] * bp[1]), k == 2 ? ", no floor to either side" : "");
	}
	return 1;
}
/* (lock-on) the model targets of an object's definition (def +0x38 its model; the model's +0x68 its targets, 0x1c each: +0 the
   marker's name, +4 its radius, +8 the facing angle, +0x10 its weight, +0x14 flags - bit 0 a human tracking lock takes it -,
   +0x18 the lock's reach; aim_assist_add_object_candidates, retail 0x1a5c00) of the vehicle's root and what is mounted on it:
   the lockable one nearest the aim */
int bots_vehicle_mark(long object, const float *eye, float yaw, float pitch, vehicle_mark *m)
{
	long root = object_root(object), objs[8];
	int n = 0, k, found = 0;
	float dir[3], best = 1e30f;
	dir[0] = cosf(pitch) * cosf(yaw); dir[1] = cosf(pitch) * sinf(yaw); dir[2] = sinf(pitch);
	objs[n++] = root;
	for (k = 0; k < g_nv && n < 8; k++) if (g_v[k].object != root && object_root(g_v[k].object) == root) objs[n++] = g_v[k].object;
	for (k = 0; k < n; k++)
	{
		unsigned char *o = object_get(objs[k]), *def, *model, *targets;
		long count, j;
		if (!o || !(def = tag_data(*(long *)o)) || !(model = tag_data(*(long *)(def + 0x38)))) continue;
		count = *(long *)(model + 0x68); targets = *(unsigned char **)(model + 0x6c);
		if (count <= 0 || count > 32 || !readable(targets, (size_t)count * 0x1c)) continue;
		for (j = 0; j < count; j++)
		{
			const unsigned char *tg = targets + j * 0x1c;
			unsigned char markers[2 * MARKER_SIZE];
			const float *p;
			float to[3], d, c;
			if (!(*(const unsigned *)(tg + 0x14) & 1) || game_find_markers(objs[k], *(const long *)tg, markers, 2, 0) < 1) continue;
			p = (const float *)(markers + 0x60);
			to[0] = p[0] - eye[0]; to[1] = p[1] - eye[1]; to[2] = p[2] - eye[2];
			d = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
			c = d > 1e-3f ? (to[0] * dir[0] + to[1] * dir[1] + to[2] * dir[2]) / d : 1;
			if (1 - c >= best) continue;
			best = 1 - c; found = 1;
			m->object = objs[k]; m->marker = j; m->player = *(long *)(o + 0x13c);
			memcpy(m->at, p, 12); m->radius = *(const float *)(tg + 4); m->reach = *(const float *)(tg + 0x18);
		}
	}
	return found;
}
int bots_vehicle_driven(long object)
{
	const vehicle *v = vehicle_of(object_root(object));
	return (g_vfight & 8) && v && !v->dead && driver_of(v) >= 0;
}
void bots_vehicle_died(int i, long tick, const char *name)
{
	vehicle_bot *b;
	if (!g_on || i < 0 || i >= 16) return;
	b = &g_vb[i];
	if (b->struck_tick && tick - b->struck_tick <= 6)
	{
		unsigned char *p = player_get(b->struck_by);
		int dodging = b->dodge_logged && tick - b->dodge_last <= 30, unknown = !dodging && tick - b->dodge_unknown <= 30, off = !dodging && b->dodge_called < b->struck_tick - 2;
		g_run_over++; if (dodging) g_run_over_dodging++; if (unknown) g_run_over_unknown++;
		h2n_log("bots: vehicle: %s was run over by player %d's %s (%s%s) at %.1f wu a second%s\n", name, b->struck_by, type_name(b->struck_type), p && h2n_bots_is_bot_player(p) ? "a bot" : "a human",
			b->struck_friend ? ", a teammate" : "", b->struck_speed, dodging ? ", dodging it" : unknown ? ", it neither seen nor heard" : off ? ", not looking out for one (busy)" : ", not seen coming");
	}
	b->struck_tick = 0;
}
void bots_vehicle_note_rocket(int what)
{
	if (what == 0) g_rocket_holds++; else if (what == 1) g_rocket_locked++; else g_rocket_plain++;
}
int bots_vehicle_on(void) { return g_on; }
void bots_vehicle_crew_fire(int i, int fire)
{
	if (i < 0 || i >= 16) return;
	if (fire) { g_crew_fire++; if (!g_vb[i].fire_last) g_crew_pulls++; }
	g_vb[i].fire_last = fire;
}
void bots_vehicle_install(void)
{
	g_on = h2n_env_int("H2N_BOTS_VEHICLES", 1);
	g_log = h2n_env_int("H2N_BOTS_VEHICLE_LOG", 0);
	g_vfight = h2n_env_int("H2N_BOTS_VEHICLE_FIGHT", 31);
	if (g_vfight != 31) h2n_log("bots: vehicle: fighting vehicles: %s dodging, %s boarding, %s circling for a crew, %s blast weapons at vehicles, %s dodging one heard (H2N_BOTS_VEHICLE_FIGHT %d)\n",
		g_vfight & 1 ? "" : "no", g_vfight & 2 ? "" : "no", g_vfight & 4 ? "" : "no", g_vfight & 8 ? "" : "no", g_vfight & 16 ? "" : "no", g_vfight);
	h2n_log("bots: vehicle: %s (H2N_BOTS_VEHICLES)\n", g_on ? "the bots take the Warthogs, Ghosts and Scorpions they find parked, and drive them" : "the bots leave vehicles alone");
}

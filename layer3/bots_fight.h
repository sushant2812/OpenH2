/* bots_fight.h - the bots' fight (bots, phase 4; bots_fight.c) */
#ifndef BOTS_FIGHT_H
#define BOTS_FIGHT_H

/* what the fight asks of a bot this tick */
typedef struct
{
	/* in */
	float yaw, pitch;           /* where it looks now (as the drive left it) */
	int transit;                /* on a jump, a drop, a lift or a teleporter: its feet stay on the route */
	int arms_busy;              /* the drive is going for a weapon lying about: no switch of weapons when calm */
	/* (objectives, bots_goal.c) */
	int carry;                  /* it carries a flag, a ball or a bomb: no gun in hand - eyes on an enemy close by and a blow, its feet on the route */
	int prefer;                 /* the player to fight first when it sees it (-1 none): a carrier, the juggernaut, one in the hill */
	int press;                  /* pressing on to the objective (press_at): the fight takes its feet only for an enemy within 8 (or a
	                               retreat), and its steps lean toward the objective where the straight way there is floor */
	float press_at[3];
	int zone;                   /* holding a zone: the footwork keeps within zone_r of zone_at (XY), no way in or out by route */
	float zone_at[3], zone_r;
	/* (vehicles, bots_vehicle.c) in a seat it shoots from: its aim and trigger only - no steps, jumps, grenades, blows, switches or
	   reloads (X in a seat is out). gun: the seat's own weapon (a Warthog's gun, a turret's: the vehicle's), 0 or -1 its own */
	int seated;
	long gun;
	/* out */
	int aim;                    /* the fight has its eyes: yaw and pitch set */
	int move;                   /* the fight has its feet: step (world XY, at most 1 long) instead of the route */
	float step[2];
	float fire;                 /* the right trigger, 0 .. 1 */
	float fire_left;            /* dual wielding: the left trigger (it fires the left-hand gun), 0 .. 1 */
	int drop_left;              /* dual wielding: the left-hand gun dropped (dry) */
	int jump, crouch, melee, grenade, reload, swap;
	int zoom;                   /* the weapon zoomed (its first level) */
	int hunt;                   /* an enemy went out of sight: go where it was last seen (hunt_at) */
	float hunt_at[3];
	int calm;                   /* no enemy about: the drive's own business (a weapon lying about) may go on */
	int route;                  /* the feet by the map's routes to route_to instead (step the way if there is none): 1 closing in, 2 a retreat */
	float foe_d;                /* (objectives) how far off the enemy it fights is, seen now (0: none seen) */
	float route_to[3];
	/* (aim assist) what a player's aim assist finds under its aim, as the game's search (retail 0x1a4900) works it out from the
	   weapon's cone: the enemy's biped and player, and the scores for the right and the left gun (0 none: no target sent). The
	   action carries it (+0x34) to the unit (+0x1c8): a shot bends toward it, a homing round or charged bolt follows it, the
	   sword lunges at it (a score of 1) */
	long assist_target, assist_player;
	float assist_score, assist_score2;
	long assist_marker;         /* (fighting vehicles) the target's model target (a vehicle's part a lock takes), -1 none */
} fight_io;

void bots_fight_install(void);
/* each tick, after bots_sense_tick: the game's state for the fight (a new game, the minute's log) */
void bots_fight_tick(long tick);
/* bot i's fight this tick (after bots_sense_bot and the drive): 1 when it fights (io filled in) */
int bots_fight_bot(int i, long tick, long unit, const char *name, fight_io *io);
/* bot i's unit is gone (it died): logged */
void bots_fight_died(int i, long tick, const char *name);
/* the fight is on (H2N_BOTS_FIGHT, default 1) */
int bots_fight_on(void);
/* (arms) what bot i goes for among the weapons lying in its sight (calm: no enemy about; in a fight only when its guns are
   dry): the object (-1 none) and where; how (PICK_TAKE: X held on it, the right hand or a free slot - taking it with two held
   drops the one in hand, so *first: switch weapons first, the one in hand being the better; PICK_DUAL: Y held on it, the left
   hand; PICK_WALK: walked over, its rounds taken), why (for the log) */
enum { PICK_NONE, PICK_TAKE, PICK_DUAL, PICK_WALK };
long bots_fight_pickup(int i, long tick, long unit_index, const char *name, int calm, float at[3], int *how, int *first, const char **why);
int bots_fight_wants_power(long unit_index);    /* (roaming) it carries no power weapon with rounds */
int bots_fight_is_power(long definition);       /* a sword, a shotgun, a sniper rifle or a blast weapon */
int bots_fight_pick_ok(long object);            /* a weapon lying about still has rounds worth taking */
/* (arms) bot i still knows of this weapon lying about: seen now, or remembered (a minute at most) and not seen gone from its spot */
int bots_fight_knows(int i, long object);
const char *bots_fight_kind_name(long definition);
/* (the minute's log) the drive did for the fight: 0 a tick on the fight's route, 1 a roam toward an enemy */
void bots_fight_note(int what);                 /* (2 a power weapon spawn checked) */

#endif

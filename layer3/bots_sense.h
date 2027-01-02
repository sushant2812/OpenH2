/* bots_sense.h - what the bots perceive (bots, phase 3; bots_sense.c) */
#ifndef BOTS_SENSE_H
#define BOTS_SENSE_H

/* what has a bot's attention, most pressing first */
enum { ATTEND_NONE, ATTEND_ENEMY, ATTEND_LOST, ATTEND_HURT, ATTEND_SOUND, ATTEND_TRACKER, ATTEND_KINDS };

void bots_sense_install(void);
/* each tick, before the bots' actions: every player's state; the update holds the tick's actions (the humans' fire) */
void bots_sense_tick(long tick, const unsigned char *update);
/* bot i's senses this tick, from where it looks (the yaw and pitch it asked for last) */
void bots_sense_bot(int i, long tick, long unit, float yaw, float pitch, const char *name);
/* where bot i's attention is now: its kind (ATTEND_), the point to look at (into at) and how fast it turns to it (radians a
   tick); ATTEND_NONE: its route's way */
int bots_sense_attend(int i, long tick, float at[3], float *turn);
/* bot i's eye this tick (after bots_sense_bot) */
const float *bots_sense_eye(int i);
/* a bot pulled its trigger this tick (heard, and shown on the motion tracker, as a human's shot is) */
void bots_sense_fired(int i, long tick);
/* (the sense test, H2N_BOTS_SENSE_TEST=2) the enemy bot i has noticed and sees now, and the point of it in view; -1 none */
int bots_sense_target(int i, long tick, float at[3]);
int bots_sense_test(void);
/* the nearest weapon lying in bot i's sight (within 12, or 3 anywhere about it) of a kind it does not hold: its object and
   where it lies; -1 none */
long bots_sense_weapon(int i, long tick, long unit, float at[3]);
int bots_sense_weapon_lying(long object);       /* the weapon still lies about (no one took it) */
/* (phase 4) the weapons lying about that bot i sees now (within 30 in view and in the clear, or within 3 anywhere), nearest first */
typedef struct { long object, definition; float at[3], distance; } sense_weapon;
int bots_sense_weapons_seen(int i, long tick, long unit, sense_weapon *out, int max);
/* (phase 4) a weapon lying at q would be in bot i's sight now (a remembered one not seen there is gone) */
int bots_sense_in_sight(int i, const float *q);
const char *bots_sense_attend_name(int kind);

/* (phase 4) how it last knew where an enemy was */
enum { LEAD_NONE, LEAD_SEEN, LEAD_HEARD, LEAD_FAR, LEAD_DOT, LEAD_HURT, LEAD_KINDS };
/* the freshest whereabouts of an enemy bot i knows from its senses (seen, a shot heard - within 60, the further the rougher
   -, a tracker dot, who shot it) within `within` ticks: its kind (LEAD_NONE: none), where (at) and whose (*player) */
int bots_sense_lead(int i, long tick, long within, float at[3], int *player);

/* (phase 4) what bot i knows of an enemy it fights */
typedef struct
{
	int player;                 /* its player index */
	long unit, vehicle;         /* its biped; the object it rides (-1 none) */
	int seen;                   /* seen at one of the last 3 looks */
	long since, noticed, last;  /* the tick it came into sight, the tick the bot reacted to it, the tick it was last seen */
	float point[3];             /* the part of it seen last (where it was then) */
	int part;                   /* 0 chest, 1 head, 2 legs */
	float at[3], chest[3], head[3], legs[3];   /* where it is now (its bounding centre, its parts) */
	float velocity[3];          /* world units a second (the vehicle's when it rides one) */
	float facing[3];            /* the way it faces */
	float shield, body;         /* 0 .. 1 (a shield above 1 is an overshield) */
	int crouched;
} sense_target;
/* bot i's contact with player k: 1 while it is an enemy it noticed and saw in the last half second (the sighting not
   ended); t filled in */
int bots_sense_get(int i, int k, long tick, sense_target *t);
/* the enemy bot i lost from sight most recently, within `within` ticks: its player (-1 none), where it was last seen (at) and
   the tick it was lost (*lost) */
int bots_sense_lost_spot(int i, long tick, long within, float at[3], long *lost);
/* a teammate of bot i's near the line from a to b (it would be shot): a team game only */
int bots_sense_friend_in_line(int i, const float *a, const float *b);
/* nothing the game's line test finds (the structure, its instanced geometry, vehicles, scenery, machines, crates) between a and b */
int bots_sense_clear(const float *a, const float *b);
int bots_sense_skill(void);                     /* 0 easy .. 3 legendary */
void bots_sense_set_skill(int s);               /* (the Bots page) a new one, from now on */
float bots_sense_turn_rate(void);               /* the skill's turn, radians a tick */
/* bot i's own shield and body now (0 .. 1) */
void bots_sense_vitality(int i, float *shield, float *body);

#endif

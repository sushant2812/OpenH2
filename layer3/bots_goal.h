/* bots_goal.h - the bots' objectives (bots, phase 4: the objective games; bots_goal.c) */
#ifndef BOTS_GOAL_H
#define BOTS_GOAL_H

/* the game in play (the engine's index, game engine globals +0xc14) */
enum { GAME_NONE, GAME_CTF, GAME_ODDBALL, GAME_KOTH, GAME_JUGGERNAUT, GAME_TERRITORIES, GAME_ASSAULT, GAMES };
/* what the objective asks of a bot */
enum { GOAL_NONE, GOAL_GO, GOAL_HOLD, GOAL_CARRY, GOAL_HUNT, GOAL_KINDS };

typedef struct
{
	int kind;                   /* GOAL_ (GOAL_NONE: it plays as in Slayer) */
	float at[3];                /* where: the item, the zone's middle, the carrier, where it takes what it carries */
	float radius;               /* GOAL_HOLD: it keeps within this of at (XY); 0 stands there */
	int zone;                   /* GOAL_HOLD: the fight's footwork keeps in it too (the hill, a territory, by the ball, a guard post) */
	float zone_r;               /* its size for the fight's footwork (0: radius) - the whole hill, where the drive holds about its middle */
	long take;                  /* GOAL_GO: the item to take there (X held on it; 0 none) - walked onto, our own flag goes home */
	int prefer;                 /* the player to fight first when it sees it (-1 none): a carrier, the juggernaut, one in the hill */
	int carrying;               /* it carries a flag, a ball or a bomb: no gun in hand (a blow only), no switch, nothing picked up */
	int press;                  /* going for the objective: the fight takes its feet only for an enemy close by */
	int stand;                  /* GOAL_CARRY there: it stands (a bomb arming on the plate) */
	const char *why;            /* for the log */
} bot_goal;

void bots_goal_install(void);
/* each tick, before the bots' own: the objective's state read (the items, who carries them, the hill, the territories) */
void bots_goal_tick(long tick);
/* bot i's objective this tick (before its fight): 1 when it has one (g filled in) */
int bots_goal_bot(int i, long tick, long unit, const char *name, bot_goal *g);
int bots_goal_game(void);                       /* GAME_ in play (GAME_NONE: Slayer, or objectives off) */
const char *bots_goal_game_name(int game);
const char *bots_goal_kind_name(int kind);
/* an object that is a flag, a ball or a bomb (registered with the game engine): no weapon to fight with */
int bots_goal_is_item(long object);
/* (the senses) whether players i and k are foes by the game's own rule, where it has one (-1: no say - the teams decide):
   in Juggernaut those who are not the juggernaut are allies (the engine's rule, retail 0x192670; killing one costs a point) */
int bots_goal_foes(int i, int k);
/* (the drive, the minute's log) 0 X held on an item, 1 a goal's route failed, 2 a hold spot picked */
void bots_goal_note(int what);

#endif

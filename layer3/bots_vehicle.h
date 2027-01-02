/* bots_vehicle.h - the bots' vehicles (bots, phase 5; bots_vehicle.c) */
#ifndef BOTS_VEHICLE_H
#define BOTS_VEHICLE_H
/* what the vehicles ask of a bot this tick */
typedef struct
{
	/* in */
	float yaw, pitch;           /* where it looks now */
	int calm;                   /* (on foot) the fight has no enemy for it */
	int busy;                   /* the drive has business of its own - an objective, a weapon it goes for, a jump or a lift under way:
	                               no vehicle for now (riding: an objective gets it out) */
	/* out, on foot */
	int go;                     /* it goes for a vehicle: to goal, the spot to get in from, by the map's routes (goal_k -8) */
	float goal[3];
	int at_door;                 /* by it: its feet (step, world XY, at most 1 long), its eyes (look at), X (press on the seat the
	                               game offers it: target, seat, the target's priority - 4 to 6 X held, to get in; 8 X tapped on
	                               an overturned vehicle, to turn it over) */
	float step[2], look[3];
	int boarding;               /* (fighting vehicles) the door is a boarding seat's: a vehicle coming at it still dodged */
	int press;
	long target;
	short seat, priority;
	/* out, riding: the controls are the vehicle's */
	int ride;
	float forward, left;        /* the stick, in the view's frame (the vehicle steers toward where it looks) */
	float fire;                 /* the right trigger (a driver's gun) */
	int exit;                   /* X held: out */
	float at[3];                /* where it is: the vehicle's place in the world */
	int shoots;                 /* (a gunner, a passenger) the fight has its eyes and triggers, seated (fight_io seated, gun) */
	long gun;                   /* the seat's weapon: a gunner's, the vehicle's; -1 a passenger's own */
} vehicle_io;
void bots_vehicle_install(void);
/* the bots take vehicles (H2N_BOTS_VEHICLES) */
int bots_vehicle_on(void);
/* each tick, before the bots' actions: the vehicles about the map and who rides them */
void bots_vehicle_tick(long tick);
/* the unit rides a vehicle (its +0x64 is its seat's, relative to the vehicle) */
int bots_vehicle_riding(long unit);
/* bot i this tick: riding, before the fight (which it skips); on foot, after it (io->calm its word) - io filled in */
void bots_vehicle_bot(int i, long tick, long unit, const char *name, vehicle_io *io);
/* (the log) bot i, a crew: its trigger this tick */
void bots_vehicle_crew_fire(int i, int fire);
/* the route to the vehicle failed (why): it gives up on that one */
void bots_vehicle_failed(int i, long tick, const char *name, const char *why);
/* (fighting vehicles) bot i on foot this tick: an enemy's vehicle it sees bearing down on it - the step out of its way
   (world XY, 1 long) and a jump to clear it (*jump); 0 none */
int bots_vehicle_dodge(int i, long tick, long unit, float step[2], int *jump);
/* (fighting vehicles: a lock-on weapon, the rocket launcher) the part of the vehicle `object` rides in (its root, or what is
   mounted on it) that a human tracking lock takes, nearest the aim from eye along yaw and pitch: the object it is part of,
   its model target's index (the aim target's marker), its player (who drives it, -1 none), where (its marker), its radius
   and the lock's reach (0: the weapon's). 0 none */
typedef struct { long object, marker, player; float at[3], radius, reach; } vehicle_mark;
int bots_vehicle_mark(long object, const float *eye, float yaw, float pitch, vehicle_mark *m);
/* (fighting vehicles) the object rides a vehicle (its root) a human or a bot drives - an enemy's to shoot at as a vehicle */
int bots_vehicle_driven(long object);
/* bot i's unit is gone (it died): how, if a vehicle ran it over (the log) */
void bots_vehicle_died(int i, long tick, const char *name);
/* (the log) a rocket at a vehicle: 0 the trigger held for a lock, 1 fired locked, 2 fired unlocked (the lock lost, or none) */
void bots_vehicle_note_rocket(int what);
#endif

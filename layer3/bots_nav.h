/* bots_nav.h - the bots' way about a map (bots, phase 2; bots_nav.c) */
#ifndef BOTS_NAV_H
#define BOTS_NAV_H

/* how a link between two areas is taken (h2r's nav::Kind, the file's byte), and the long drops added here at load
   (bots_nav.c nav_long_drops: off a ledge higher than h2r's drops, 1.6, onto a floor up to 10 below - no fall in a
   multiplayer game hurts) */
enum { NAV_WALK, NAV_DROP, NAV_JUMP, NAV_CROUCH_JUMP, NAV_TELEPORTER, NAV_LIFT, NAV_ELEVATOR, NAV_LONG_DROP, NAV_KINDS };

#define NAV_PATH_MAX 160         /* waypoints a route keeps */
#define NAV_CORRIDOR_MAX 640     /* links a route crosses */
#define NAV_AVOID_MAX 8          /* links a bot got stuck on, left out of its next routes to the same goal */

typedef struct { float at[3]; int kind; } nav_waypoint;

/* a route and how far along it a bot is (h2r's nav::Follower and nav::traversal::Transit) */
typedef struct
{
	nav_waypoint path[NAV_PATH_MAX];
	int count, next;
	int corridor[NAV_CORRIDOR_MAX], corridor_count;
	float length;                /* the route's length (world units) */
	float best;                  /* the best distance to the next waypoint so far... */
	long best_tick;              /* ...and when: no progress for a second, hardly moving, is stuck */
	float best_at[2];            /* (where it was then) */
	int unstick;                 /* stuck on this leg so far: 1 jumped, 2 stepped right, 3 stepped left - then plan again */
	int side_left; float side_dir[2];   /* a step aside under way: its ticks left, its way */
	int jump_wp, jump_left;      /* the jump link pressed for (its waypoint plus one) and the press's ticks left */
	long jump_tick;              /* (when it was pressed) */
	/* a link with its own entry and landing (crouch jump, teleporter, lift, elevator) under way */
	int transit;
	long t_start, t_armed, t_airborne, t_progress;
	float t_approach[2], t_last, t_best, t_z, t_top;
	int t_lined;                 /* (crouch jump) its run-up: 0 not looked at, 1 lining up behind the takeoff, 2 lined up */
	float t_prev[2]; long t_at_line;   /* (crouch jump) where it was a tick ago; when it reached the takeoff (-1 not yet) */
	int t_room, t_relined;       /* (crouch jump) floor behind the takeoff for a run-up; the times it went round to the line again */
	float t_land; int t_land_set; /* (crouch jump) how far beyond the landing to come down (bots_nav.c cj_land) */
	float last[3]; long last_tick;   /* where the bot was when last steered (a teleporter's trigger met on the way: sent on) */
	float t_drop_best; long t_drop_at;  /* (long drop) its nearest to the landing on the ledge, and when */
	long leg_tick;               /* when the leg to the next waypoint began (a jump or drop leg's time, for the log) */
} nav_follower;

/* what the follower wants this tick */
typedef struct
{
	float dir[2];                /* the way to move (world XY, unit length or zero) */
	float look[2];               /* the way to look: further along the route (zero: as dir) */
	float pace;                  /* how far the stick goes (0 .. 1) */
	int jump, crouch;
	int traversing;              /* a link's entry and landing are steering */
	int replan;                  /* the route is done or lost: plan again */
	int stuck;                   /* (replan) no progress */
	/* a traversal over this tick (for the log): 1 landed, 2 came down elsewhere (planned again from there), 3 failed */
	int transit_end, transit_kind;
	float transit_from[3], transit_to[3], transit_top;
	long transit_ticks;
} nav_steer;

/* the running multiplayer map's mesh, loaded when the map changes (0: none - no file, or not a multiplayer game) */
int bots_nav_map(void);
const char *bots_nav_map_name(void);
/* a route from `from` to `to` (feet positions) into `f`, not crossing the links in avoid[0..navoid); 0: none (why in
   *why: "off the mesh", "no route", "too long") */
int bots_nav_route(const float from[3], const float to[3], const int *avoid, int navoid, nav_follower *f, long tick, const char **why);
void bots_nav_steer(nav_follower *f, const float at[3], long tick, nav_steer *s);
/* a jump link's leg under way: pressed, its landing not reached yet (1.5 s at most) - the route keeps the feet */
int bots_nav_jumping(const nav_follower *f, long tick);
/* the corridor link the bot at `at` was going to take next (-1 none): the one it is stuck on */
int bots_nav_stuck_link(const nav_follower *f, const float at[3]);
/* a link a bot got stuck on or fell off: a lift, teleporter, elevator or long drop that fails twice (any bot), a jump,
   drop or crouch jump three times, is left out of routes on this map */
void bots_nav_link_failed(int link);
/* a bot stuck walking at `at` on its route: the spot ahead of it is left out of routes for a while (bots_nav.c BLOCK_TICKS) */
void bots_nav_blocked(const nav_follower *f, const float at[3], long tick);
/* the area a body standing at `p` is on (or the nearest within reach), -1 none */
int bots_nav_area(const float p[3]);
/* floor about level (within 0.4) under p: a step that way does not go off a ledge */
int bots_nav_floor_level(const float p[3]);
int bots_nav_floor_safe(const float p[3]);         /* (phase 4) in-map floor at about p's level */
int bots_nav_ledge_at(const float p[3]);          /* (phase 4) a ledge there (a narrow raised strip by a drop) */
int bots_nav_area_in_map(int area);
/* the map's goals - its player starts and weapon spawns on the mesh - for the visit test and roaming */
int bots_nav_goal_count(void);
const float *bots_nav_goal(int k, const char **what, int *index);
long bots_nav_goal_item(int k);                 /* (phase 4) goal k's weapon tag, a weapon spawn's (-1 none) */
/* an area in the map picked by h, its centre in out */
int bots_nav_random_point(unsigned h, float out[3]);
const char *bots_nav_kind_name(int kind);
/* the links test (H2N_BOTS_DRIVE=links): the links of the kinds in mask (bit 1 << kind) that the map's core reaches and
   that land in the map, up to max into out; their count */
int bots_nav_links_of(unsigned mask, int *out, int max);
/* link's kind; its takeoff (a traversal's entry, else the middle of its crossing) and landing (a traversal's exit, else
   the middle of the area beyond); -1 no such link */
int bots_nav_link_where(int link, float from[3], float to[3]);
/* a route over link: to its takeoff, over it and on to its landing (into goal) - whatever way would be shorter */
int bots_nav_route_link(const float from[3], int link, nav_follower *f, long tick, float goal[3], const char **why);
int bots_nav_reach_from(const float from[3]);   /* (links test) the areas a bot there has a route to now: their count, 0 off the mesh */
int bots_nav_link_reached(int link);
int bots_nav_reached(const float p[3]);          /* (phase 4, after bots_nav_reach_from) p's area is reached: 1 yes, 0 no */            /* (after bots_nav_reach_from) the link can be taken from there */
/* the traversal, jump or drop that just ended (s->transit_end) was the one over link */
int bots_nav_transit_was(int link, const nav_steer *s);
/* the route's link that the traversal, jump or drop that just ended (s->transit_end) was over; -1 none */
int bots_nav_transit_link(const nav_follower *f, const nav_steer *s);
/* the route as text for the log: its waypoints' kinds and places */
void bots_nav_route_text(const nav_follower *f, char *buf, int size);
/* (phase 5, vehicles) a route a vehicle fits from `from` (its origin) to `to`: walk links only, each crossed where a chassis
   half_width to each side and height tall goes through (h2r's vehicle portals) - the crossings, then the goal's point on
   the mesh, into out (at most max); their count, 0 none (why in *why) */
int bots_nav_route_vehicle(const float from[3], const float to[3], float half_width, float height, float (*out)[3], int max, long tick, const char **why);
/* (vehicles) the chassis' lanes from `from` to `to` stay on the floor with room overhead and no wall across: 1 clear */
int bots_nav_vehicle_clear(const float from[3], const float to[3], float half_width, float height);
/* (vehicles) p's area was reached by the last route search (right after a vehicle's failed one: where it can drive) */
int bots_nav_last_reached(const float p[3]);
/* the point on the mesh nearest p (XY) within reach, its floor at most up over p and down under it, into out: its area (-1 none) */
int bots_nav_snap(const float p[3], float reach, float up, float down, float out[3]);
/* (phase 3) segment p-q clear of the file's walls (1 with no mesh) */
int bots_nav_seg_clear(const float p[3], const float q[3]);
/* (phase 3) the long drops and crouch jumps checked once a map with blocked (the game's collision: 1 and what is in the
   way) - those blocked are left out; their count */
typedef int (*nav_blocked_fn)(const float p[3], const float q[3], char *what, int size);
int bots_nav_game_check(nav_blocked_fn blocked);

#endif

/* bots_nav.c - the bots' way about a map (bots, phase 2): each multiplayer map's navigation mesh, a route over it from
 * one point to another, and the steering that follows a route, for bots_control.c.
 *
 * The retail multiplayer maps carry no pathfinding data (the campaign's do, for the AI), so the mesh is made outside the
 * game by h2r's tool from each map's collision: `h2 bots nav <map> --data <dir>` writes <dir>/bots/<map>.<bsp>.bots
 * (h2r crates/live/bots/src/cache.rs, nav.rs). H2Classic ships the 12 retail maps' files (launcher\bots in the
 * repository, bots\ beside the exe). The game looks for a map's file in H2N_BOTS_NAV_DIR alone when it is set; else in
 * h2classic\bots (made on this PC), then in bots\ beside the exe (nav_dirs).
 *
 * The file (little-endian): "H2BT", the format (4), the generator's version, the source map's fingerprint (8 bytes), the
 * mesh's length and the mesh: "H2NV", its format (2), the areas (each its outline's vertex count, the vertices - x y z
 * floats, counter-clockwise from above - and a flag byte, bit 0 out of the map: not reached from the player starts and
 * weapon spawns without a glitch), then the links (each the area it leaves, the area it reaches, a segment a-b - where it
 * is crossed, or a traversal's entry and landing - and its kind: walk, drop, jump, crouch jump, teleporter, lift,
 * elevator). Then walls for line of sight, glass and tactical places, which phase 3 can use; not read here yet.
 *
 * Routes and their following are h2r's (nav.rs: corridor, funnel, Follower; nav/search.rs; nav/traversal.rs), in C:
 *   - the corridor: A* over the areas by their links, a link's cost its walk plus a penalty by its kind (a drop 0.5, a
 *     jump 2, a crouch jump 2.5) or a ride's time; from in the map a route never passes out of it;
 *   - the waypoints: the shortest walk through the walk links' portals (Mononen's funnel), kept CLEARANCE off wall
 *     corners; a drop or a jump is a corner of its own, a traversal an entry followed by its exact landing;
 *   - the follower: walk to each waypoint in turn, bend at corners, jump at a jump link; a second with no progress jumps,
 *     a second more plans again. A traversal walks onto its entry, then: a crouch jump jumps and crouches in the air, a
 *     teleporter is walked into, a lift (a man cannon, a grav lift) is stood on and the landing steered for.
 * Additions to h2r's mesh, at load. A walk's way back (nav_walks_back): a walk the file has one way only gets its reverse
 * (Headlong's stairs up to its upper walkway went down only - the landing's floor runs on under their foot). Long drops
 * (nav_long_drops): its drops go 1.6 down at most (a limit for falling damage), which
 * leaves some places with no way out - on Lockout the grav lift's deck, where players also spawn, has none. A fall in a
 * multiplayer game does no damage (biped_check_fatal_descent, retail 0xe3700, returns in one), so each side of an area
 * in the map with no walk across it gets a long drop onto the floor in the map under it, 1.6 to 10 down, where the
 * file's walls (every collision surface, as triangles) leave the way off the ledge and the fall clear.
 * The game's state is only read here; what a bot does is in the actions bots_control.c makes, which a film records. */
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "h2n.h"
#include "bots_nav.h"

FILE *h2n_real_fopen(const char *name, const char *mode);

#define CELL 4.0f                /* the area lookup's cell (world units) */
#define CLEARANCE 0.3f           /* a route keeps this far off a wall corner */
#define SNAP 3.0f                /* a point off the mesh goes to an area within this (XY)... */
#define SNAP_UP 0.6f             /* ...whose floor is at most this over it... */
#define SNAP_DOWN 3.0f           /* ...or this under it */
#define STEP 0.12f               /* height differences walked */
#define REACHED 0.3f             /* within this (XY) a waypoint is reached... */
#define FELL 1.2f                /* ...unless its floor is this much (plus the distance) over the bot: it fell, plan again */
#define LOOKAHEAD 0.8f           /* (h2r) within this of a corner it bends toward the next leg */
#define AHEAD 0.6f               /* (H2N_BOTS_STEER=1) on a walking leg it steers for the route this far ahead instead */
#define LOOK_AHEAD 2.0f          /* and looks at it this far ahead */
#define STUCK_TICKS 24           /* this long without getting closer: jump, step aside, then plan again */
#define CRUISE_PACE 0.94f
#define RUNUP 0.8f               /* (crouch jump) lined up this far behind the takeoff, along the jump */
#define WALK_TICKS_PER_UNIT 6.0f
#define TELEPORTER_TRANSIT_TICKS 6.0f
#define GOALS_MAX 512
#define LONG_DROP_MIN 1.6f       /* (h2r's longest drop) */
#define LONG_DROP_MAX 10.0f
#define ITEM_COLLECTION 0x69746d63u   /* 'itmc' */
#define WEAPON 0x77656170u            /* 'weap' */

typedef struct { int first, count; float c[3], n[3], d; int out; } nav_area;
typedef struct { int from, to; float a[3], b[3]; int kind; } nav_link;
typedef struct { unsigned long long a, b; } key_pair;
typedef struct { float f; int i; } heap_item;

#define FAILED_MAX 256
#define BLOCKS_MAX 64
#define BLOCK_TICKS (90 * 30)   /* a spot found blocked stays so this long (a gate opens, a vehicle drives off) */
#define BLOCK_COST 25.0f        /* what crossing near one adds to a route: a detour, not a wall - one beside a bot must not shut it in */
static struct
{
	char map[64];                /* the map last asked for ("" none) */
	int loaded;
	int nareas, nlinks, nverts, generator;
	nav_area *areas; nav_link *links; float (*verts)[3];
	int *out_first, *out_list;   /* area i's links: out_list[out_first[i] .. out_first[i + 1]) */
	int gx0, gy0, gw, gh, *cell_first, *cell_list;
	unsigned long long *corners; int ncorners;
	int shortcuts;               /* teleporters, lifts or elevators: the straight line is no lower bound */
	int *in_map, nin_map;
	float *best; int *came, *touched, ntouched;
	heap_item *heap; int nheap, heap_cap;
	float (*tris)[9]; int ntris, tx0, ty0, tw, th, *tcell_first, *tcell_list; unsigned *tseen, tseen_mark;
	int nlong, nglass;
	int up_winding;              /* (vehicles, nav_winding) a floor's triangle faces up by its winding: 1, -1 the other way, 0 not known */
	unsigned char *moving;       /* the areas an elevator link starts or ends on (no long drops off them) */
	unsigned char *ledge; int nledges;   /* (nav_ledges) the narrow raised strips */
	unsigned char *fwd, *bwd; int core;   /* the areas the core reaches, and those that reach it (nav_core) */
	unsigned *seen, seen_mark;
	unsigned char *reach; int *reach_queue;   /* (bots_nav_reach_from) */
	float goal[GOALS_MAX][3]; const char *goal_what[GOALS_MAX]; int goal_index[GOALS_MAX], ngoals;
	long goal_item[GOALS_MAX];   /* (phase 4) a weapon spawn's weapon tag (-1 none or not a weapon) */
	int failed[FAILED_MAX], failed_times[FAILED_MAX], nfailed;   /* (bots_nav_link_failed) */
	int game_checked;            /* (bots_nav_game_check) done for this map */
	struct { float at[3]; long until; int hits; } block[BLOCKS_MAX]; int nblocks;   /* (bots_nav_blocked) */
} g_nav;

static const char *const k_kind_names[NAV_KINDS] = { "walk", "drop", "jump", "crouch jump", "teleporter", "lift", "elevator", "long drop" };
const char *bots_nav_kind_name(int kind) { return kind >= 0 && kind < NAV_KINDS ? k_kind_names[kind] : "?"; }
static int traversal(int kind) { return kind == NAV_CROUCH_JUMP || kind == NAV_TELEPORTER || kind == NAV_LIFT || kind == NAV_ELEVATOR || kind == NAV_LONG_DROP; }

/* ---- vectors ---- */
static void v_copy(float *o, const float *a) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
static float dist3(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float dist_xy(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
static float cross_xy(const float *a, const float *b, const float *c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); }
static void v_mid(float *o, const float *a, const float *b) { o[0] = (a[0] + b[0]) * 0.5f; o[1] = (a[1] + b[1]) * 0.5f; o[2] = (a[2] + b[2]) * 0.5f; }
/* the point of a-b nearest p in XY (z along), t kept in [lo, hi] */
static void closest_t(float *o, const float *a, const float *b, const float *p, float lo, float hi)
{
	float ab0 = b[0] - a[0], ab1 = b[1] - a[1], ab2 = b[2] - a[2], l2 = ab0 * ab0 + ab1 * ab1, t;
	if (l2 < 1e-12f) { v_copy(o, a); return; }
	t = ((p[0] - a[0]) * ab0 + (p[1] - a[1]) * ab1) / l2;
	t = t < lo ? lo : t > hi ? hi : t;
	o[0] = a[0] + ab0 * t; o[1] = a[1] + ab1 * t; o[2] = a[2] + ab2 * t;
}
static void toward(float *dir, const float *at, const float *to)
{
	float d = dist_xy(at, to);
	if (d < 1e-6f) d = 1e-6f;
	dir[0] = (to[0] - at[0]) / d; dir[1] = (to[1] - at[1]) / d;
}

/* ---- areas ---- */
static const float *area_vert(const nav_area *p, int k) { return g_nav.verts[p->first + (k % p->count)]; }
static int area_contains_xy(const nav_area *p, const float *q)
{
	int i, j, inside = 0;
	for (i = 0, j = p->count - 1; i < p->count; j = i++)
	{
		const float *a = area_vert(p, i), *b = area_vert(p, j);
		if ((a[1] > q[1]) != (b[1] > q[1]))
		{
			float x = (b[0] - a[0]) * (q[1] - a[1]) / (b[1] - a[1]) + a[0];
			if (q[0] < x) inside = !inside;
		}
	}
	return inside;
}
static float area_z_at(const nav_area *p, const float *q)
{
	if (fabsf(p->n[2]) < 1e-6f) return p->c[2];
	return (p->d - p->n[0] * q[0] - p->n[1] * q[1]) / p->n[2];
}
static int cell_of(float v) { return (int)floorf(v / CELL); }
static int cell_index(int x, int y)
{
	x -= g_nav.gx0; y -= g_nav.gy0;
	return x < 0 || y < 0 || x >= g_nav.gw || y >= g_nav.gh ? -1 : y * g_nav.gw + x;
}
/* the highest area under p whose floor there is at most top, and that height */
static int area_below(const float *p, float top, float *z_out)
{
	int c = cell_index(cell_of(p[0]), cell_of(p[1])), k, best = -1;
	float best_z = -1e30f;
	if (c < 0) return -1;
	for (k = g_nav.cell_first[c]; k < g_nav.cell_first[c + 1]; k++)
	{
		int i = g_nav.cell_list[k];
		const nav_area *a = &g_nav.areas[i];
		float z;
		if (!area_contains_xy(a, p)) continue;
		z = area_z_at(a, p);
		if (z <= top + 1e-4f && z > best_z) { best_z = z; best = i; }
	}
	if (z_out) *z_out = best_z;
	return best;
}
/* the area a body standing at p (its origin up to `above` over the floor) is on */
static int area_locate(const float *p, float above)
{
	float z;
	int i = area_below(p, p[2] + 0.1f, &z);
	return i >= 0 && p[2] - z <= above ? i : -1;
}
/* the area nearest p (XY) within reach whose floor is at most up over p and down under it, and the point on it to walk to */
static int area_nearest(const float *p, float reach, float up, float down, float *q_out, const unsigned char *only)
{
	int x, y, best = -1;
	float best_score = 1e30f, bq[3] = { 0 };
	if (++g_nav.seen_mark == 0) { memset(g_nav.seen, 0, g_nav.nareas * sizeof(unsigned)); g_nav.seen_mark = 1; }
	for (x = cell_of(p[0] - reach); x <= cell_of(p[0] + reach); x++)
		for (y = cell_of(p[1] - reach); y <= cell_of(p[1] + reach); y++)
		{
			int c = cell_index(x, y), k;
			if (c < 0) continue;
			for (k = g_nav.cell_first[c]; k < g_nav.cell_first[c + 1]; k++)
			{
				int i = g_nav.cell_list[k], e;
				const nav_area *a = &g_nav.areas[i];
				float q[3], dxy, z, dz, score;
				if (g_nav.seen[i] == g_nav.seen_mark || (only && !only[i])) continue;
				g_nav.seen[i] = g_nav.seen_mark;
				if (area_contains_xy(a, p)) v_copy(q, p);
				else
				{
					float bd = 1e30f, in0, in1, il;
					for (e = 0; e < a->count; e++)
					{
						float o[3];
						closest_t(o, area_vert(a, e), area_vert(a, e + 1), p, 0, 1);
						if (dist_xy(o, p) < bd) { bd = dist_xy(o, p); v_copy(q, o); }
					}
					in0 = a->c[0] - q[0]; in1 = a->c[1] - q[1]; il = sqrtf(in0 * in0 + in1 * in1);
					if (il >= 1e-6f) { float s = (CLEARANCE < il ? CLEARANCE : il) / il; q[0] += in0 * s; q[1] += in1 * s; }
				}
				dxy = dist_xy(q, p);
				if (dxy > reach) continue;
				z = area_z_at(a, q);
				dz = z - p[2];
				if (dz > up || -dz > down) continue;
				score = dxy + 0.5f * fabsf(dz);
				if (score < best_score) { best_score = score; best = i; bq[0] = q[0]; bq[1] = q[1]; bq[2] = z; }
			}
		}
	if (best >= 0 && q_out) v_copy(q_out, bq);
	return best;
}
int bots_nav_floor_level(const float p[3])
{
	float q[3];
	if (!g_nav.loaded) return 1;
	q[0] = p[0]; q[1] = p[1]; q[2] = p[2] + 0.4f;
	return area_locate(q, 0.8f) >= 0;
}
/* (phase 4) in-map floor at about p's level (no more than 0.4 down): a fight's strafe keeps to it */
int bots_nav_floor_safe(const float p[3])
{
	float q[3];
	int i;
	if (!g_nav.loaded) return 1;
	q[0] = p[0]; q[1] = p[1]; q[2] = p[2] + 0.4f;
	i = area_locate(q, 0.8f);
	return i >= 0 && !g_nav.areas[i].out;
}
/* (phase 4) a ledge at about p's level (nav_ledges: a narrow raised strip by a drop): a fight's move keeps off one */
int bots_nav_ledge_at(const float p[3])
{
	float q[3];
	int i;
	if (!g_nav.loaded || !g_nav.ledge) return 0;
	q[0] = p[0]; q[1] = p[1]; q[2] = p[2] + 0.4f;
	i = area_locate(q, 0.8f);
	return i >= 0 && g_nav.ledge[i];
}
int bots_nav_area(const float p[3])
{
	int i;
	if (!g_nav.loaded) return -1;
	i = area_locate(p, 1.0f);
	return i >= 0 ? i : area_nearest(p, SNAP, SNAP_UP, SNAP_DOWN, NULL, NULL);
}
int bots_nav_area_in_map(int area) { return g_nav.loaded && area >= 0 && area < g_nav.nareas && !g_nav.areas[area].out; }

/* ---- wall corners: an end of an area's side no walk link crosses ---- */
static unsigned long long vkey(const float *v)
{
	long x = lroundf(v[0] * 1000.0f), y = lroundf(v[1] * 1000.0f), z = lroundf(v[2] * 1000.0f);
	return ((unsigned long long)((x + (1 << 20)) & 0x1fffff) << 42) | ((unsigned long long)((y + (1 << 20)) & 0x1fffff) << 21) | (unsigned long long)((z + (1 << 20)) & 0x1fffff);
}
static int cmp_u64(const void *a, const void *b) { unsigned long long x = *(const unsigned long long *)a, y = *(const unsigned long long *)b; return x < y ? -1 : x > y; }
static int cmp_pair(const void *a, const void *b)
{
	const key_pair *x = a, *y = b;
	return x->a != y->a ? (x->a < y->a ? -1 : 1) : x->b != y->b ? (x->b < y->b ? -1 : 1) : 0;
}
static key_pair make_pair(unsigned long long u, unsigned long long v) { key_pair p; if (u <= v) { p.a = u; p.b = v; } else { p.a = v; p.b = u; } return p; }
static int is_corner(const float *v)
{
	unsigned long long k = vkey(v);
	return g_nav.ncorners && bsearch(&k, g_nav.corners, g_nav.ncorners, sizeof(k), cmp_u64) != NULL;
}

/* where a route may cross link e: its segment cut to the part the area beyond lies along, each end at a wall corner or
   cut pulled in by CLEARANCE (a narrower portal shrinks to a point); a traversal's is its entry */
static void link_portal(const nav_link *e, float *pa, float *pb)
{
	const nav_area *beyond = &g_nav.areas[e->to];
	float a[3], b[3], ab[3], l2, l, n0, n1, lo = 1e30f, hi = -1e30f, t0, t1, ia, ib;
	int cut_a = 0, cut_b = 0, k;
	if (traversal(e->kind)) { v_copy(pa, e->a); v_copy(pb, e->a); return; }
	v_copy(a, e->a); v_copy(b, e->b);
	ab[0] = b[0] - a[0]; ab[1] = b[1] - a[1]; ab[2] = b[2] - a[2];
	l2 = ab[0] * ab[0] + ab[1] * ab[1];
	if (l2 >= 1e-12f)
	{
		l = sqrtf(l2); n0 = -ab[1] / l; n1 = ab[0] / l;
		for (k = 0; k < beyond->count; k++)
		{
			const float *v = area_vert(beyond, k);
			float av0 = v[0] - a[0], av1 = v[1] - a[1], t;
			if (fabsf(av0 * n0 + av1 * n1) > 0.3f) continue;
			t = (av0 * ab[0] + av1 * ab[1]) / l2;
			if (t < lo) lo = t;
			if (t > hi) hi = t;
		}
		t0 = lo > 0 ? lo : 0; t1 = hi < 1 ? hi : 1;
		if (t0 < t1)
		{
			float na[3], nb[3];
			for (k = 0; k < 3; k++) { na[k] = e->a[k] + ab[k] * t0; nb[k] = e->a[k] + ab[k] * t1; }
			cut_a = t0 > 1e-4f; cut_b = t1 < 1.0f - 1e-4f;
			v_copy(a, na); v_copy(b, nb);
		}
	}
	ab[0] = b[0] - a[0]; ab[1] = b[1] - a[1]; ab[2] = b[2] - a[2];
	l = sqrtf(ab[0] * ab[0] + ab[1] * ab[1]);
	if (l < 1e-6f) { v_copy(pa, a); v_copy(pb, b); return; }
	ia = cut_a || is_corner(a) ? CLEARANCE : 0;
	ib = cut_b || is_corner(b) ? CLEARANCE : 0;
	if (ia + ib >= l)
	{
		float s = ia / (ia + ib);
		for (k = 0; k < 3; k++) pa[k] = pb[k] = a[k] + ab[k] * s;
		return;
	}
	for (k = 0; k < 3; k++) { pa[k] = a[k] + ab[k] * (ia / l); pb[k] = b[k] - ab[k] * (ib / l); }
}

/* ---- the file ---- */
static void nav_free(void)
{
	free(g_nav.areas); free(g_nav.links); free(g_nav.verts); free(g_nav.out_first); free(g_nav.out_list);
	free(g_nav.cell_first); free(g_nav.cell_list); free(g_nav.corners); free(g_nav.in_map); free(g_nav.best);
	free(g_nav.came); free(g_nav.touched); free(g_nav.heap); free(g_nav.seen);
	free(g_nav.tris); free(g_nav.tcell_first); free(g_nav.tcell_list); free(g_nav.tseen); free(g_nav.fwd); free(g_nav.bwd); free(g_nav.moving); free(g_nav.ledge);
	free(g_nav.reach); free(g_nav.reach_queue);
	{ char map[64]; memcpy(map, g_nav.map, sizeof(map)); memset(&g_nav, 0, sizeof(g_nav)); memcpy(g_nav.map, map, sizeof(map)); }
}
static unsigned rd32(const unsigned char *b) { return b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24; }
static float rdf(const unsigned char *b) { unsigned u = rd32(b); float f; memcpy(&f, &u, 4); return f; }
/* the mesh from the file's bytes; 0 and why for a file not of this format or damaged */
static int nav_parse(const unsigned char *b, long size, const char **why)
{
	const unsigned char *m, *end;
	unsigned n, i, k, total_sides = 0;
	long navlen;
	key_pair *pairs = NULL;
	int npairs = 0;
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
	if (size < 24 || memcmp(b, "H2BT", 4)) { *why = "not a bot navigation file"; return 0; }
	if (rd32(b + 4) != 4) { *why = "another format (this game reads format 4)"; return 0; }
	g_nav.generator = (int)rd32(b + 8);
	navlen = (long)rd32(b + 20);
	if (navlen < 12 || 24 + navlen > size) { *why = "damaged (the mesh's length)"; return 0; }
	m = b + 24; end = m + navlen;
	if (memcmp(m, "H2NV", 4) || rd32(m + 4) != 2) { *why = "another mesh format (this game reads 2)"; return 0; }
	n = rd32(m + 8); m += 12;
	if (n == 0 || n > (unsigned)(navlen / 37)) { *why = "damaged (the areas' count)"; return 0; }
	g_nav.nareas = (int)n;
	g_nav.areas = calloc(n, sizeof(nav_area));
	g_nav.verts = malloc((size_t)(navlen / 12 + 1) * sizeof(float[3]));
	if (!g_nav.areas || !g_nav.verts) { *why = "out of memory"; return 0; }
	for (i = 0; i < n; i++)
	{
		nav_area *a = &g_nav.areas[i];
		unsigned c;
		float s[3] = { 0, 0, 0 }, nn[3] = { 0, 0, 0 }, l;
		if (end - m < 4) { *why = "damaged (an area)"; return 0; }
		c = rd32(m); m += 4;
		if (c < 3 || c > 1024 || (unsigned long)(end - m) < c * 12ul + 1) { *why = "damaged (an area's outline)"; return 0; }
		a->first = g_nav.nverts; a->count = (int)c;
		for (k = 0; k < c; k++, m += 12)
		{
			float *v = g_nav.verts[g_nav.nverts++];
			v[0] = rdf(m); v[1] = rdf(m + 4); v[2] = rdf(m + 8);
		}
		a->out = *m++ & 1;
		/* (h2r nav::Poly::new) the plane by Newell's method; the outline turned counter-clockwise from above */
		for (k = 0; k < c; k++)
		{
			const float *u = g_nav.verts[a->first + k], *v = g_nav.verts[a->first + (k + 1) % c];
			nn[0] += (u[1] - v[1]) * (u[2] + v[2]);
			nn[1] += (u[2] - v[2]) * (u[0] + v[0]);
			nn[2] += (u[0] - v[0]) * (u[1] + v[1]);
		}
		if (nn[2] < 0)
		{
			for (k = 0; k < c / 2; k++)
			{
				float t[3];
				v_copy(t, g_nav.verts[a->first + k]); v_copy(g_nav.verts[a->first + k], g_nav.verts[a->first + c - 1 - k]); v_copy(g_nav.verts[a->first + c - 1 - k], t);
			}
			nn[0] = -nn[0]; nn[1] = -nn[1]; nn[2] = -nn[2];
		}
		l = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
		if (l < 1e-12f) l = 1e-12f;
		for (k = 0; k < 3; k++) a->n[k] = nn[k] / l;
		for (k = 0; k < c; k++)
		{
			const float *v = g_nav.verts[a->first + k];
			s[0] += v[0]; s[1] += v[1]; s[2] += v[2];
			if (v[0] < lo[0]) lo[0] = v[0];
			if (v[1] < lo[1]) lo[1] = v[1];
			if (v[0] > hi[0]) hi[0] = v[0];
			if (v[1] > hi[1]) hi[1] = v[1];
		}
		for (k = 0; k < 3; k++) a->c[k] = s[k] / c;
		a->d = a->n[0] * a->c[0] + a->n[1] * a->c[1] + a->n[2] * a->c[2];
		total_sides += c;
	}
	if (end - m < 4) { *why = "damaged (the links' count)"; return 0; }
	n = rd32(m); m += 4;
	if ((unsigned long)(end - m) != n * 33ul) { *why = "damaged (the links)"; return 0; }
	g_nav.nlinks = (int)n;
	g_nav.links = malloc((n ? n : 1) * sizeof(nav_link));
	if (!g_nav.links) { *why = "out of memory"; return 0; }
	for (i = 0; i < n; i++, m += 33)
	{
		nav_link *e = &g_nav.links[i];
		e->from = (int)rd32(m); e->to = (int)rd32(m + 4);
		for (k = 0; k < 3; k++) { e->a[k] = rdf(m + 8 + k * 4); e->b[k] = rdf(m + 20 + k * 4); }
		e->kind = m[32];
		if (e->from < 0 || e->to < 0 || e->from >= g_nav.nareas || e->to >= g_nav.nareas || e->kind > NAV_ELEVATOR) { *why = "damaged (a link)"; return 0; }
		if (e->kind == NAV_TELEPORTER || e->kind == NAV_LIFT || e->kind == NAV_ELEVATOR) g_nav.shortcuts = 1;
	}
	/* each area's links */
	g_nav.out_first = calloc(g_nav.nareas + 1, sizeof(int));
	g_nav.out_list = malloc((n ? n : 1) * sizeof(int));
	if (!g_nav.out_first || !g_nav.out_list) { *why = "out of memory"; return 0; }
	for (i = 0; i < n; i++) g_nav.out_first[g_nav.links[i].from + 1]++;
	for (i = 0; i < (unsigned)g_nav.nareas; i++) g_nav.out_first[i + 1] += g_nav.out_first[i];
	{
		int *fill = malloc((g_nav.nareas + 1) * sizeof(int));
		if (!fill) { *why = "out of memory"; return 0; }
		memcpy(fill, g_nav.out_first, (g_nav.nareas + 1) * sizeof(int));
		for (i = 0; i < n; i++) g_nav.out_list[fill[g_nav.links[i].from]++] = (int)i;   /* (in the file's order, as h2r's) */
		free(fill);
	}
	/* the lookup by cell: each area in every cell its box covers */
	{
		int total = 0, x, y;
		int *fill;
		g_nav.gx0 = cell_of(lo[0]); g_nav.gy0 = cell_of(lo[1]);
		g_nav.gw = cell_of(hi[0]) - g_nav.gx0 + 1; g_nav.gh = cell_of(hi[1]) - g_nav.gy0 + 1;
		if (g_nav.gw <= 0 || g_nav.gh <= 0 || (long)g_nav.gw * g_nav.gh > 4000000) { *why = "damaged (the map's size)"; return 0; }
		g_nav.cell_first = calloc((size_t)g_nav.gw * g_nav.gh + 1, sizeof(int));
		if (!g_nav.cell_first) { *why = "out of memory"; return 0; }
		for (i = 0; i < (unsigned)g_nav.nareas; i++)
		{
			const nav_area *a = &g_nav.areas[i];
			float alo[2] = { 1e30f, 1e30f }, ahi[2] = { -1e30f, -1e30f };
			for (k = 0; k < (unsigned)a->count; k++)
			{
				const float *v = area_vert(a, k);
				if (v[0] < alo[0]) alo[0] = v[0];
				if (v[1] < alo[1]) alo[1] = v[1];
				if (v[0] > ahi[0]) ahi[0] = v[0];
				if (v[1] > ahi[1]) ahi[1] = v[1];
			}
			for (x = cell_of(alo[0]); x <= cell_of(ahi[0]); x++)
				for (y = cell_of(alo[1]); y <= cell_of(ahi[1]); y++) { g_nav.cell_first[cell_index(x, y) + 1]++; total++; }
		}
		for (x = 0; x < g_nav.gw * g_nav.gh; x++) g_nav.cell_first[x + 1] += g_nav.cell_first[x];
		g_nav.cell_list = malloc((total ? total : 1) * sizeof(int));
		fill = malloc(((size_t)g_nav.gw * g_nav.gh + 1) * sizeof(int));
		if (!g_nav.cell_list || !fill) { free(fill); *why = "out of memory"; return 0; }
		memcpy(fill, g_nav.cell_first, ((size_t)g_nav.gw * g_nav.gh + 1) * sizeof(int));
		for (i = 0; i < (unsigned)g_nav.nareas; i++)
		{
			const nav_area *a = &g_nav.areas[i];
			float alo[2] = { 1e30f, 1e30f }, ahi[2] = { -1e30f, -1e30f };
			for (k = 0; k < (unsigned)a->count; k++)
			{
				const float *v = area_vert(a, k);
				if (v[0] < alo[0]) alo[0] = v[0];
				if (v[1] < alo[1]) alo[1] = v[1];
				if (v[0] > ahi[0]) ahi[0] = v[0];
				if (v[1] > ahi[1]) ahi[1] = v[1];
			}
			for (x = cell_of(alo[0]); x <= cell_of(ahi[0]); x++)
				for (y = cell_of(alo[1]); y <= cell_of(ahi[1]); y++) g_nav.cell_list[fill[cell_index(x, y)]++] = (int)i;
		}
		free(fill);
	}
	/* the wall corners: the ends of every side no walk link runs along */
	pairs = malloc((n ? n : 1) * sizeof(key_pair));
	g_nav.corners = malloc((total_sides * 2 + 1) * sizeof(unsigned long long));
	if (!pairs || !g_nav.corners) { free(pairs); *why = "out of memory"; return 0; }
	for (i = 0; i < n; i++) if (g_nav.links[i].kind == NAV_WALK) pairs[npairs++] = make_pair(vkey(g_nav.links[i].a), vkey(g_nav.links[i].b));
	qsort(pairs, npairs, sizeof(key_pair), cmp_pair);
	for (i = 0; i < (unsigned)g_nav.nareas; i++)
	{
		const nav_area *a = &g_nav.areas[i];
		for (k = 0; k < (unsigned)a->count; k++)
		{
			unsigned long long u = vkey(area_vert(a, k)), v = vkey(area_vert(a, k + 1));
			key_pair p = make_pair(u, v);
			if (!npairs || !bsearch(&p, pairs, npairs, sizeof(key_pair), cmp_pair)) { g_nav.corners[g_nav.ncorners++] = u; g_nav.corners[g_nav.ncorners++] = v; }
		}
	}
	free(pairs);
	qsort(g_nav.corners, g_nav.ncorners, sizeof(unsigned long long), cmp_u64);
	{
		int w = 0, r;
		for (r = 0; r < g_nav.ncorners; r++) if (!w || g_nav.corners[w - 1] != g_nav.corners[r]) g_nav.corners[w++] = g_nav.corners[r];
		g_nav.ncorners = w;
	}
	/* the in-map areas, the search's workspace */
	g_nav.in_map = malloc(g_nav.nareas * sizeof(int));
	g_nav.best = malloc(g_nav.nareas * sizeof(float));
	g_nav.came = malloc(g_nav.nareas * sizeof(int));
	g_nav.touched = malloc(g_nav.nareas * sizeof(int));
	g_nav.seen = calloc(g_nav.nareas, sizeof(unsigned));
	g_nav.heap_cap = g_nav.nlinks + g_nav.nareas + 16;
	g_nav.heap = malloc(g_nav.heap_cap * sizeof(heap_item));
	if (!g_nav.in_map || !g_nav.best || !g_nav.came || !g_nav.touched || !g_nav.seen || !g_nav.heap) { *why = "out of memory"; return 0; }
	for (i = 0; i < (unsigned)g_nav.nareas; i++) { g_nav.best[i] = INFINITY; if (!g_nav.areas[i].out) g_nav.in_map[g_nav.nin_map++] = (int)i; }
	/* the walls (after the mesh: a count, then each triangle's three x y z), by cell, for the long drops' checks */
	m = b + 24 + navlen;
	if (size - (24 + navlen) >= 4 && (n = rd32(m)) > 0 && (unsigned long)(size - (24 + navlen) - 4) >= n * 36ul)
	{
		float tlo[2] = { 1e30f, 1e30f }, thi[2] = { -1e30f, -1e30f };
		int x, y, total = 0, *fill;
		unsigned walls = n, panes = 0, p;
		const unsigned char *g, *end = b + size;
		m += 4;
		/* (then the breakable glass - a count, each pane its index, its vertex count, its vertices: windows on Battle
		   Creek, Ivory Tower, Headlong and Zanzibar - as walls too, in fans: a drop is not through a window) */
		g = m + walls * 36ul;
		if (end - g >= 4)
		{
			const unsigned char *q = g + 4;
			unsigned count = rd32(g);
			for (p = 0; p < count && end - q >= 2 && end - q >= 2 + 12 * q[1]; p++) { if (q[1] >= 3) n += q[1] - 2; q += 2 + 12 * q[1]; }
			panes = p;
		}
		g_nav.tris = malloc(n * sizeof(float[9]));
		if (!g_nav.tris) return 1;
		for (i = 0; i < walls; i++)
			for (k = 0; k < 9; k++) g_nav.tris[i][k] = rdf(m + (i * 9 + k) * 4);
		for (p = 0, g += 4; p < panes; p++)
		{
			unsigned nv = g[1], v;
			for (v = 2; v < nv; v++, i++)
				for (k = 0; k < 3; k++)
				{
					g_nav.tris[i][k] = rdf(g + 2 + k * 4);
					g_nav.tris[i][3 + k] = rdf(g + 2 + ((v - 1) * 3 + k) * 4);
					g_nav.tris[i][6 + k] = rdf(g + 2 + (v * 3 + k) * 4);
				}
			g += 2 + 12 * nv;
		}
		for (i = 0; i < n; i++)
			for (k = 0; k < 9; k++)
			{
				float v = g_nav.tris[i][k];
				if (k % 3 < 2) { if (v < tlo[k % 3]) tlo[k % 3] = v; if (v > thi[k % 3]) thi[k % 3] = v; }
			}
		g_nav.nglass = (int)(n - walls);
		g_nav.tx0 = cell_of(tlo[0]); g_nav.ty0 = cell_of(tlo[1]);
		g_nav.tw = cell_of(thi[0]) - g_nav.tx0 + 1; g_nav.th = cell_of(thi[1]) - g_nav.ty0 + 1;
		if (g_nav.tw <= 0 || g_nav.th <= 0 || (long)g_nav.tw * g_nav.th > 4000000) { free(g_nav.tris); g_nav.tris = NULL; return 1; }
		g_nav.tcell_first = calloc((size_t)g_nav.tw * g_nav.th + 1, sizeof(int));
		g_nav.tseen = calloc(n, sizeof(unsigned));
		if (!g_nav.tcell_first || !g_nav.tseen) return 1;
#define TRI_CELLS(t, X0, X1, Y0, Y1) do { float a0 = t[0] < t[3] ? (t[0] < t[6] ? t[0] : t[6]) : (t[3] < t[6] ? t[3] : t[6]); \
		float a1 = t[0] > t[3] ? (t[0] > t[6] ? t[0] : t[6]) : (t[3] > t[6] ? t[3] : t[6]); \
		float b0 = t[1] < t[4] ? (t[1] < t[7] ? t[1] : t[7]) : (t[4] < t[7] ? t[4] : t[7]); \
		float b1 = t[1] > t[4] ? (t[1] > t[7] ? t[1] : t[7]) : (t[4] > t[7] ? t[4] : t[7]); \
		X0 = cell_of(a0) - g_nav.tx0; X1 = cell_of(a1) - g_nav.tx0; Y0 = cell_of(b0) - g_nav.ty0; Y1 = cell_of(b1) - g_nav.ty0; } while (0)
		for (i = 0; i < n; i++)
		{
			int x0, x1, y0, y1;
			TRI_CELLS(g_nav.tris[i], x0, x1, y0, y1);
			for (x = x0; x <= x1; x++) for (y = y0; y <= y1; y++) { g_nav.tcell_first[y * g_nav.tw + x + 1]++; total++; }
		}
		for (x = 0; x < g_nav.tw * g_nav.th; x++) g_nav.tcell_first[x + 1] += g_nav.tcell_first[x];
		g_nav.tcell_list = malloc((total ? total : 1) * sizeof(int));
		fill = malloc(((size_t)g_nav.tw * g_nav.th + 1) * sizeof(int));
		if (!g_nav.tcell_list || !fill) { free(fill); return 1; }
		memcpy(fill, g_nav.tcell_first, ((size_t)g_nav.tw * g_nav.th + 1) * sizeof(int));
		for (i = 0; i < n; i++)
		{
			int x0, x1, y0, y1;
			TRI_CELLS(g_nav.tris[i], x0, x1, y0, y1);
			for (x = x0; x <= x1; x++) for (y = y0; y <= y1; y++) g_nav.tcell_list[fill[y * g_nav.tw + x]++] = (int)i;
		}
#undef TRI_CELLS
		free(fill);
		g_nav.ntris = (int)n;
	}
	return 1;
}

/* ---- the long drops (see the top) ---- */
/* whether segment p-q crosses a wall triangle (Moller-Trumbore) */
static int seg_hits_tri(const float *p, const float *q, const float *t)
{
	float e1[3] = { t[3] - t[0], t[4] - t[1], t[5] - t[2] }, e2[3] = { t[6] - t[0], t[7] - t[1], t[8] - t[2] };
	float d[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] }, h[3], s[3], c[3], a, f, u, v, tt;
	h[0] = d[1] * e2[2] - d[2] * e2[1]; h[1] = d[2] * e2[0] - d[0] * e2[2]; h[2] = d[0] * e2[1] - d[1] * e2[0];
	a = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
	if (fabsf(a) < 1e-9f) return 0;
	f = 1.0f / a;
	s[0] = p[0] - t[0]; s[1] = p[1] - t[1]; s[2] = p[2] - t[2];
	u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]);
	if (u < 0 || u > 1) return 0;
	c[0] = s[1] * e1[2] - s[2] * e1[1]; c[1] = s[2] * e1[0] - s[0] * e1[2]; c[2] = s[0] * e1[1] - s[1] * e1[0];
	v = f * (d[0] * c[0] + d[1] * c[1] + d[2] * c[2]);
	if (v < 0 || u + v > 1) return 0;
	tt = f * (e2[0] * c[0] + e2[1] * c[1] + e2[2] * c[2]);
	return tt > 1e-4f && tt < 1 - 1e-4f;
}
static int seg_clear(const float *p, const float *q)
{
	int x0, x1, y0, y1, x, y, k;
	if (!g_nav.ntris) return 1;
	if (++g_nav.tseen_mark == 0) { memset(g_nav.tseen, 0, g_nav.ntris * sizeof(unsigned)); g_nav.tseen_mark = 1; }
	x0 = cell_of(p[0] < q[0] ? p[0] : q[0]) - g_nav.tx0; x1 = cell_of(p[0] > q[0] ? p[0] : q[0]) - g_nav.tx0;
	y0 = cell_of(p[1] < q[1] ? p[1] : q[1]) - g_nav.ty0; y1 = cell_of(p[1] > q[1] ? p[1] : q[1]) - g_nav.ty0;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= g_nav.tw) x1 = g_nav.tw - 1;
	if (y1 >= g_nav.th) y1 = g_nav.th - 1;
	for (x = x0; x <= x1; x++)
		for (y = y0; y <= y1; y++)
			for (k = g_nav.tcell_first[y * g_nav.tw + x]; k < g_nav.tcell_first[y * g_nav.tw + x + 1]; k++)
			{
				int i = g_nav.tcell_list[k];
				if (g_nav.tseen[i] == g_nav.tseen_mark) continue;
				g_nav.tseen[i] = g_nav.tseen_mark;
				if (seg_hits_tri(p, q, g_nav.tris[i])) return 0;
			}
	return 1;
}
/* (vehicles) the walls file has every collision surface, the ground too: a vehicle's checks count those facing down or
   across - ceilings, walls - and not the ground facing up, which rises over the mesh's flat areas on bumpy ground (up
   0.15 over Coagulation's and Burial Mounds' areas refused nearly every crossing). Which way a triangle faces is by its
   winding, learnt at load: the floor straight under each area's middle, the way most face (nav_winding) */
static float tri_up(const float *t)
{
	float e1[3] = { t[3] - t[0], t[4] - t[1], t[5] - t[2] }, e2[3] = { t[6] - t[0], t[7] - t[1], t[8] - t[2] };
	float n0 = e1[1] * e2[2] - e1[2] * e2[1], n1 = e1[2] * e2[0] - e1[0] * e2[2], n2 = e1[0] * e2[1] - e1[1] * e2[0], l = sqrtf(n0 * n0 + n1 * n1 + n2 * n2);
	return l > 1e-9f ? n2 / l : 0;
}
static void nav_winding(void)
{
	int a, up = 0, down = 0;
	g_nav.up_winding = 0;
	if (!g_nav.ntris) return;
	for (a = 0; a < g_nav.nareas; a++)
	{
		const float *c = g_nav.areas[a].c;
		int cx = cell_of(c[0]) - g_nav.tx0, cy = cell_of(c[1]) - g_nav.ty0, k, best = -1;
		float p[3] = { c[0], c[1], c[2] + 0.3f }, q[3] = { c[0], c[1], c[2] - 0.3f }, best_z = -1e30f;
		if (cx < 0 || cy < 0 || cx >= g_nav.tw || cy >= g_nav.th) continue;
		for (k = g_nav.tcell_first[cy * g_nav.tw + cx]; k < g_nav.tcell_first[cy * g_nav.tw + cx + 1]; k++)
		{
			const float *t = g_nav.tris[g_nav.tcell_list[k]];
			float z;
			if (!seg_hits_tri(p, q, t)) continue;
			z = (t[2] + t[5] + t[8]) / 3;
			if (z > best_z) { best_z = z; best = g_nav.tcell_list[k]; }
		}
		if (best >= 0) { float u = tri_up(g_nav.tris[best]); if (u > 0.3f) up++; else if (u < -0.3f) down++; }
	}
	if (up + down >= 20) g_nav.up_winding = up >= (up + down) * 9 / 10 ? 1 : down >= (up + down) * 9 / 10 ? -1 : 0;
	h2n_log("bots: nav: %s: the floor under %d areas faces up by its triangles' winding, under %d the other way - %s\n", g_nav.map, up, down,
		g_nav.up_winding ? "a vehicle's checks leave out the ground facing up" : "the winding is mixed: a vehicle's checks start higher over the floor");
}
/* segment p-q clear of the walls facing down or across (the ground facing up left out, nav_winding) */
static int seg_clear_vehicle(const float *p, const float *q)
{
	int x0, x1, y0, y1, x, y, k;
	if (!g_nav.ntris) return 1;
	if (!g_nav.up_winding) return seg_clear(p, q);
	if (++g_nav.tseen_mark == 0) { memset(g_nav.tseen, 0, g_nav.ntris * sizeof(unsigned)); g_nav.tseen_mark = 1; }
	x0 = cell_of(p[0] < q[0] ? p[0] : q[0]) - g_nav.tx0; x1 = cell_of(p[0] > q[0] ? p[0] : q[0]) - g_nav.tx0;
	y0 = cell_of(p[1] < q[1] ? p[1] : q[1]) - g_nav.ty0; y1 = cell_of(p[1] > q[1] ? p[1] : q[1]) - g_nav.ty0;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= g_nav.tw) x1 = g_nav.tw - 1;
	if (y1 >= g_nav.th) y1 = g_nav.th - 1;
	for (x = x0; x <= x1; x++)
		for (y = y0; y <= y1; y++)
			for (k = g_nav.tcell_first[y * g_nav.tw + x]; k < g_nav.tcell_first[y * g_nav.tw + x + 1]; k++)
			{
				int i = g_nav.tcell_list[k];
				if (g_nav.tseen[i] == g_nav.tseen_mark) continue;
				g_nav.tseen[i] = g_nav.tseen_mark;
				if (tri_up(g_nav.tris[i]) * g_nav.up_winding > 0.3f) continue;
				if (seg_hits_tri(p, q, g_nav.tris[i])) return 0;
			}
	return 1;
}
typedef struct { int from, to; float drop, a[3], b[3]; } long_drop;
static int cmp_long(const void *x, const void *y)
{
	const long_drop *a = x, *b = y;
	return a->from != b->from ? a->from - b->from : a->to != b->to ? a->to - b->to : (a->drop > b->drop) - (a->drop < b->drop);
}
/* each area's links, by the area they leave (in the links' order) */
static int nav_index_links(void)
{
	int i, *fill;
	free(g_nav.out_first); free(g_nav.out_list);
	g_nav.out_first = calloc(g_nav.nareas + 1, sizeof(int));
	g_nav.out_list = malloc((g_nav.nlinks ? g_nav.nlinks : 1) * sizeof(int));
	fill = malloc((g_nav.nareas + 1) * sizeof(int));
	if (!g_nav.out_first || !g_nav.out_list || !fill) { free(fill); return 0; }
	for (i = 0; i < g_nav.nlinks; i++) g_nav.out_first[g_nav.links[i].from + 1]++;
	for (i = 0; i < g_nav.nareas; i++) g_nav.out_first[i + 1] += g_nav.out_first[i];
	memcpy(fill, g_nav.out_first, (g_nav.nareas + 1) * sizeof(int));
	for (i = 0; i < g_nav.nlinks; i++) g_nav.out_list[fill[g_nav.links[i].from]++] = i;
	free(fill);
	return 1;
}
/* (not in h2r) a walk's way back. h2r's generator links an area to what lies past each side of its outline, so where one
   area's side lies over another's floor instead of along its side - Headlong's landing runs on under the foot of the two
   stairs up to its upper walkway - the walk is made one way only (down the stairs), and the walkway is cut off from the
   rest of the map. A walk is the same seam, height and room both ways, so a walk with no link at all back gets its
   reverse; not between areas out of the map, nor onto or off a lift's or an elevator's */
static void nav_walks_back(void)
{
	unsigned long long *have;
	unsigned char *ride;
	int i, n = 0, w = 0;
	nav_link *more;
	if (!g_nav.nlinks) return;
	have = malloc(g_nav.nlinks * sizeof(*have));
	ride = calloc(g_nav.nareas, 1);
	if (!have || !ride) { free(have); free(ride); return; }
	for (i = 0; i < g_nav.nlinks; i++)
	{
		const nav_link *e = &g_nav.links[i];
		have[i] = (unsigned long long)(unsigned)e->from << 32 | (unsigned)e->to;
		if (e->kind == NAV_LIFT || e->kind == NAV_ELEVATOR || e->kind == NAV_TELEPORTER) ride[e->from] = ride[e->to] = 1;
	}
	qsort(have, g_nav.nlinks, sizeof(*have), cmp_u64);
	for (i = 0; i < g_nav.nlinks; i++)
	{
		const nav_link *e = &g_nav.links[i];
		unsigned long long back = (unsigned long long)(unsigned)e->to << 32 | (unsigned)e->from;
		if (e->kind != NAV_WALK || e->from == e->to || g_nav.areas[e->from].out || g_nav.areas[e->to].out || ride[e->from] || ride[e->to]) continue;
		if (bsearch(&back, have, g_nav.nlinks, sizeof(*have), cmp_u64)) continue;
		n++;
	}
	if (n && (more = realloc(g_nav.links, (g_nav.nlinks + n) * sizeof(nav_link))))
	{
		int base = g_nav.nlinks;
		g_nav.links = more;
		for (i = 0; i < base; i++)
		{
			const nav_link *e = &g_nav.links[i];
			unsigned long long back = (unsigned long long)(unsigned)e->to << 32 | (unsigned)e->from;
			nav_link *r;
			if (e->kind != NAV_WALK || e->from == e->to || g_nav.areas[e->from].out || g_nav.areas[e->to].out || ride[e->from] || ride[e->to]) continue;
			if (bsearch(&back, have, base, sizeof(*have), cmp_u64)) continue;
			r = &g_nav.links[base + w++];
			r->from = e->to; r->to = e->from; v_copy(r->a, e->b); v_copy(r->b, e->a); r->kind = NAV_WALK;
			if (n <= 30) h2n_log("bots: nav: %s: a walk back from area %d to %d (over %.2f %.2f %.2f - %.2f %.2f %.2f)\n", g_nav.map, r->from, r->to, r->a[0], r->a[1], r->a[2], r->b[0], r->b[1], r->b[2]);
		}
		g_nav.nlinks += w;
		if (nav_index_links())
		{
			heap_item *h = realloc(g_nav.heap, (g_nav.nlinks + g_nav.nareas + 16) * sizeof(heap_item));
			if (h) { g_nav.heap = h; g_nav.heap_cap = g_nav.nlinks + g_nav.nareas + 16; }
		}
	}
	free(have); free(ride);
	h2n_log("bots: nav: %s: %d walks given their way back (h2r's file has them one way only)\n", g_nav.map, w);
}
/* (a long drop) within 2.5 of an elevator's ends, XY: its platform, partway, is where the bot comes down (Ivory Tower's) */
static void nav_lift_pads(void);
static int near_elevator(const float *p)
{
	int i;
	for (i = 0; i < g_nav.nlinks; i++)
	{
		const nav_link *e = &g_nav.links[i];
		if (e->kind == NAV_ELEVATOR && (dist_xy(e->a, p) < 2.5f || dist_xy(e->b, p) < 2.5f)) return 1;
	}
	return 0;
}
static void nav_long_drops(void)
{
	key_pair *pairs;
	long_drop *c = NULL;
	int npairs = 0, nc = 0, cap = 0, i, k;
	if (!g_nav.ntris) { h2n_log("bots: nav: %s: no walls in the file - no long drops\n", g_nav.map); return; }
	if (!(pairs = malloc((g_nav.nlinks ? g_nav.nlinks : 1) * sizeof(key_pair)))) return;
	for (i = 0; i < g_nav.nlinks; i++) if (g_nav.links[i].kind == NAV_WALK) pairs[npairs++] = make_pair(vkey(g_nav.links[i].a), vkey(g_nav.links[i].b));
	qsort(pairs, npairs, sizeof(key_pair), cmp_pair);
	{	/* (an elevator's platform moves: the bot on it is carried off before it steps over - Ivory Tower's, 19 of 32) */
		unsigned char *moving = calloc(g_nav.nareas, 1);
		for (i = 0; moving && i < g_nav.nlinks; i++)
			if (g_nav.links[i].kind == NAV_ELEVATOR) moving[g_nav.links[i].from] = moving[g_nav.links[i].to] = 1;
		g_nav.moving = moving;
	}
	for (i = 0; i < g_nav.nareas; i++)
	{
		const nav_area *ar = &g_nav.areas[i];
		if (ar->out || (g_nav.moving && g_nav.moving[i])) continue;
		for (k = 0; k < ar->count; k++)
		{
			const float *a = area_vert(ar, k), *b = area_vert(ar, k + 1);
			key_pair p = make_pair(vkey(a), vkey(b));
			float sx = b[0] - a[0], sy = b[1] - a[1], len = sqrtf(sx * sx + sy * sy), n0, n1;
			static const float k_ts[3] = { 0.25f, 0.5f, 0.75f };
			int t;
			if (len < 0.25f || (npairs && bsearch(&p, pairs, npairs, sizeof(key_pair), cmp_pair))) continue;
			n0 = sy / len; n1 = -sx / len;                  /* (outward: the outline runs counter-clockwise) */
			for (t = len > 1.2f ? 0 : 1; t < (len > 1.2f ? 3 : 2); t++)
			{
				float s[3], q[3], in[3], land[3], zj, h, p0[3], p1[3];
				int j, ok = 1, hk;
				static const float k_heights[3] = { 0.3f, 0.6f, 1.0f };
				s[0] = a[0] + sx * k_ts[t]; s[1] = a[1] + sy * k_ts[t]; s[2] = a[2] + (b[2] - a[2]) * k_ts[t];
				q[0] = s[0] + n0 * 0.5f; q[1] = s[1] + n1 * 0.5f; q[2] = s[2];
				j = area_below(q, s[2] + 0.1f, &zj);
				if (j < 0 || j == i || g_nav.areas[j].out || near_elevator(s) || near_elevator(q)) continue;
				h = s[2] - zj;
				if (h < LONG_DROP_MIN || h > LONG_DROP_MAX) continue;
				in[0] = s[0] - n0 * 0.2f; in[1] = s[1] - n1 * 0.2f; in[2] = s[2];
				if (!area_contains_xy(ar, in)) continue;
				for (hk = 0; hk < 3 && ok; hk++)
				{	/* off the ledge: no wall, no railing */
					p0[0] = in[0]; p0[1] = in[1]; p0[2] = s[2] + k_heights[hk];
					p1[0] = q[0]; p1[1] = q[1]; p1[2] = s[2] + k_heights[hk];
					ok = seg_clear(p0, p1);
				}
				if (!ok) continue;
				p0[0] = q[0]; p0[1] = q[1]; p0[2] = s[2] + 0.3f;   /* the fall */
				p1[0] = q[0]; p1[1] = q[1]; p1[2] = zj + 0.3f;
				if (!seg_clear(p0, p1)) continue;
				land[0] = s[0] + n0 * 0.8f; land[1] = s[1] + n1 * 0.8f;
				if (area_contains_xy(&g_nav.areas[j], land) && fabsf(area_z_at(&g_nav.areas[j], land) - zj) < 0.3f) land[2] = area_z_at(&g_nav.areas[j], land);
				else { land[0] = q[0]; land[1] = q[1]; land[2] = zj; }
				if (nc >= cap)
				{
					long_drop *more = realloc(c, (cap = cap ? cap * 2 : 256) * sizeof(long_drop));
					if (!more) { free(c); free(pairs); return; }
					c = more;
				}
				c[nc].from = i; c[nc].to = j; c[nc].drop = h;
				in[0] = s[0] - n0 * 0.15f; in[1] = s[1] - n1 * 0.15f;   /* (the entry, just inside the ledge) */
				v_copy(c[nc].a, in); v_copy(c[nc].b, land);
				nc++;
			}
		}
	}
	free(pairs);
	if (nc)
	{
		int w = 0, r;
		nav_link *more;
		qsort(c, nc, sizeof(long_drop), cmp_long);
		for (r = 0; r < nc; r++) if (!w || c[w - 1].from != c[r].from || c[w - 1].to != c[r].to) c[w++] = c[r];
		more = realloc(g_nav.links, (g_nav.nlinks + w) * sizeof(nav_link));
		if (more)
		{
			g_nav.links = more;
			for (r = 0; r < w; r++)
			{
				nav_link *e = &g_nav.links[g_nav.nlinks + r];
				e->from = c[r].from; e->to = c[r].to; v_copy(e->a, c[r].a); v_copy(e->b, c[r].b); e->kind = NAV_LONG_DROP;
			}
			g_nav.nlinks += w;
			g_nav.nlong = w;
			if (nav_index_links())
			{
				heap_item *h = realloc(g_nav.heap, (g_nav.nlinks + g_nav.nareas + 16) * sizeof(heap_item));
				if (h) { g_nav.heap = h; g_nav.heap_cap = g_nav.nlinks + g_nav.nareas + 16; }
			}
		}
	}
	free(c);
	h2n_log("bots: nav: %s: %d long drops added (off a ledge 1.6 to 10 down onto a floor in the map, the way clear of %d wall triangles, %d of them glass)\n", g_nav.map, g_nav.nlong, g_nav.ntris, g_nav.nglass);
}

/* (not in h2r) the part of the mesh a bot can get about in: the areas reached from the core (the player start's area
   that reaches most) and those that reach it. h2r's mesh has some areas cut off - on Burial Mounds a player start stands
   on a scrap of ground with no link in or out - so a goal on one is walked to from the nearest area the core reaches,
   and a bot on one walks first to the nearest area that reaches the core (bots_nav_route) */
static int nav_reach(int from, unsigned char *mark, const int *first, const int *list, int backward, int *queue)
{
	int head = 0, tail = 0, n = 1;
	memset(mark, 0, g_nav.nareas);
	mark[from] = 1; queue[tail++] = from;
	while (head < tail)
	{
		int i = queue[head++], k;
		for (k = first[i]; k < first[i + 1]; k++)
		{
			const nav_link *e = &g_nav.links[list[k]];
			int j = backward ? e->from : e->to;
			if (!mark[j]) { mark[j] = 1; queue[tail++] = j; n++; }
		}
	}
	return n;
}
static void nav_core(const int *starts, int nstarts)
{
	int *in_first, *in_list, *queue, *fill, i, best = -1, best_n = 0, inside = 0, reaching = 0;
	g_nav.fwd = calloc(g_nav.nareas, 1); g_nav.bwd = calloc(g_nav.nareas, 1);
	in_first = calloc(g_nav.nareas + 1, sizeof(int)); in_list = malloc((g_nav.nlinks ? g_nav.nlinks : 1) * sizeof(int));
	queue = malloc(g_nav.nareas * sizeof(int)); fill = malloc((g_nav.nareas + 1) * sizeof(int));
	if (!g_nav.fwd || !g_nav.bwd || !in_first || !in_list || !queue || !fill || !nstarts)
	{
		free(g_nav.fwd); free(g_nav.bwd); g_nav.fwd = g_nav.bwd = NULL;
		free(in_first); free(in_list); free(queue); free(fill);
		return;
	}
	for (i = 0; i < g_nav.nlinks; i++) in_first[g_nav.links[i].to + 1]++;
	for (i = 0; i < g_nav.nareas; i++) in_first[i + 1] += in_first[i];
	memcpy(fill, in_first, (g_nav.nareas + 1) * sizeof(int));
	for (i = 0; i < g_nav.nlinks; i++) in_list[fill[g_nav.links[i].to]++] = i;
	for (i = 0; i < nstarts && i < 24; i++)
	{
		int n = nav_reach(starts[i], g_nav.fwd, g_nav.out_first, g_nav.out_list, 0, queue);
		if (n > best_n) { best_n = n; best = starts[i]; }
	}
	g_nav.core = best;
	nav_reach(best, g_nav.fwd, g_nav.out_first, g_nav.out_list, 0, queue);
	nav_reach(best, g_nav.bwd, in_first, in_list, 1, queue);
	for (i = 0; i < g_nav.nareas; i++) { inside += g_nav.fwd[i] && g_nav.bwd[i]; reaching += g_nav.bwd[i]; }
	h2n_log("bots: nav: %s: the core (area %d) reaches %d areas and %d reach it; %d both ways, of %d in the map\n", g_nav.map, best, best_n,
		reaching, inside, g_nav.nin_map);
	free(in_first); free(in_list); free(queue); free(fill);
}

/* the scenario's player starts (+0x100: 0x34 bytes each, the position first) and weapon spawns (its netgame equipment,
   +0x120: 0x90 bytes each, the position at +0x40, an item collection's tag group 'itmc' at +0x58, or a weapon's 'weap')
   on the mesh in the map (game_engine_shared_rules.cpp, player_lifecycle.cpp; h2r autonav.rs, autonav/pads.rs); a goal
   on an area the core does not reach is kept when one it does is within SNAP */
/* (phase 4) the weapon a netgame equipment entry puts out: its 'weap' tag, or an item collection's ('itmc': its permutations
   block at +0, 16 bytes each - the weight, then the item's tag reference, group and tag index) likeliest weapon; -1 none */
static int nav_readable(const void *p, size_t n)
{
	MEMORY_BASIC_INFORMATION m;
	if (!p || !VirtualQuery(p, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return 0;
	return (const char *)p + n <= (const char *)m.BaseAddress + m.RegionSize;
}
static long equipment_weapon(unsigned group, long tag)
{
	unsigned char *tags = *(unsigned char **)0x4e3b44u, *data, *perm;
	long count, k, best = -1;
	float weight = -1;
	if (group == WEAPON) return tag;
	if (group != ITEM_COLLECTION || tag == -1 || !tags || !nav_readable(tags + (tag & 0xffff) * 16, 16)) return -1;
	data = *(unsigned char **)(tags + (tag & 0xffff) * 16 + 8);
	if (!nav_readable(data, 8)) return -1;
	count = *(long *)data; perm = *(unsigned char **)(data + 4);
	if (count <= 0 || count > 64 || !nav_readable(perm, (size_t)count * 16)) return -1;
	for (k = 0; k < count; k++)
		if (*(unsigned *)(perm + k * 16 + 4) == WEAPON && *(float *)(perm + k * 16) > weight) { weight = *(float *)(perm + k * 16); best = *(long *)(perm + k * 16 + 8); }
	return best;
}
/* a goal on the same spot as one already in (within 0.75, about level): the game types' player starts often share spots */
static int goal_dup(const float *p)
{
	int i;
	for (i = 0; i < g_nav.ngoals; i++)
		if (dist_xy(g_nav.goal[i], p) < 0.75f && fabsf(g_nav.goal[i][2] - p[2]) < 0.6f) return 1;
	return 0;
}
static void nav_goals(void)
{
	unsigned char *scenario = *(unsigned char **)0x4e0350u;
	long count, k;
	int skipped = 0, cut_off = 0, nstarts = 0, *start_areas, pass, same = 0;
	g_nav.ngoals = 0;
	if (!scenario) return;
	start_areas = malloc(256 * sizeof(int));
	for (pass = 0; pass < 2; pass++)
	{	/* (the first pass: the starts' areas, for the core) */
		for (k = 0, count = *(long *)(scenario + 0x100); k < count && k < 256; k++)
		{
			const unsigned char *s = *(unsigned char **)(scenario + 0x104);
			const float *p;
			int area;
			if (!s) break;
			p = (const float *)(s + k * 0x34);
			area = bots_nav_area(p);
			if (area < 0 || g_nav.areas[area].out) { if (pass) skipped++; continue; }
			if (!pass) { if (start_areas && nstarts < 256) start_areas[nstarts++] = area; continue; }
			if (g_nav.fwd && !g_nav.fwd[area] && area_nearest(p, SNAP, SNAP_UP, SNAP_DOWN, NULL, g_nav.fwd) < 0) { cut_off++; continue; }
			if (goal_dup(p)) { same++; continue; }
			if (g_nav.ngoals >= GOALS_MAX) { skipped++; continue; }
			v_copy(g_nav.goal[g_nav.ngoals], p); g_nav.goal_what[g_nav.ngoals] = "player start"; g_nav.goal_item[g_nav.ngoals] = -1; g_nav.goal_index[g_nav.ngoals++] = (int)k;
		}
		if (!pass) { nav_core(start_areas, nstarts); continue; }
		for (k = 0, count = *(long *)(scenario + 0x120); k < count && k < 256; k++)
		{
			const unsigned char *e = *(unsigned char **)(scenario + 0x124);
			const float *p;
			unsigned group;
			int area;
			if (!e) break;
			group = *(const unsigned *)(e + k * 0x90 + 0x58);
			if (group != ITEM_COLLECTION && group != WEAPON) continue;
			p = (const float *)(e + k * 0x90 + 0x40);
			area = bots_nav_area(p);
			if (area < 0 || g_nav.areas[area].out) { skipped++; continue; }
			if (g_nav.fwd && !g_nav.fwd[area] && area_nearest(p, SNAP, SNAP_UP, SNAP_DOWN, NULL, g_nav.fwd) < 0) { cut_off++; continue; }
			if (goal_dup(p)) { same++; continue; }
			if (g_nav.ngoals >= GOALS_MAX) { skipped++; continue; }
			v_copy(g_nav.goal[g_nav.ngoals], p); g_nav.goal_what[g_nav.ngoals] = "weapon spawn";
			g_nav.goal_item[g_nav.ngoals] = equipment_weapon(group, *(const long *)(e + k * 0x90 + 0x5c));
			g_nav.goal_index[g_nav.ngoals++] = (int)k;
		}
	}
	free(start_areas);
	{
		int starts = 0, i;
		for (i = 0; i < g_nav.ngoals; i++) starts += g_nav.goal_what[i][0] == 'p';
		h2n_log("bots: nav: %s: %d player starts and %d weapon spawns as goals; %d on the spot of another, %d left out off the mesh or out of the map, %d where the mesh has no way to them\n",
			g_nav.map, starts, g_nav.ngoals - starts, same, skipped, cut_off);
	}
}

/* the map file's fingerprint as h2r's tool stamps it in the file it makes (crates/live/bots/src/autonav.rs fingerprint):
   FNV-1a (64-bit) over the map's 0x800-byte cache header - another build of the map, another fingerprint. 0: no file. */
static int map_fingerprint(const char *map, unsigned long long *out)
{
	unsigned char head[0x800];
	char rel[96], path[MAX_PATH];
	FILE *f = NULL;
	size_t got = 0, i;
	unsigned long long h = 0xcbf29ce484222325ull;
	snprintf(rel, sizeof(rel), "maps\\%s.map", map);
	if (h2n_iso_active())
	{	/* (the disc an image: the file's place in it) */
		ULONGLONG offset; DWORD bytes, attr;
		if (h2n_iso_find(rel, &offset, &bytes, &attr) && (f = h2n_real_fopen(h2n_iso_path(), "rb")) && !_fseeki64(f, (__int64)offset, SEEK_SET))
			got = fread(head, 1, sizeof(head), f);
	}
	else
	{
		char xbox[128];
		snprintf(xbox, sizeof(xbox), "d:\\%s", rel);
		h2n_xbox_path(xbox, path, sizeof(path));
		if ((f = h2n_real_fopen(path, "rb"))) got = fread(head, 1, sizeof(head), f);
	}
	if (f) fclose(f);
	if (got != sizeof(head)) return 0;
	for (i = 0; i < sizeof(head); i++) { h ^= head[i]; h *= 0x100000001b3ull; }
	*out = h;
	return 1;
}
/* (a test switch) H2N_BOTS_NAV_DUMP="x y z r": the areas near there (a corner within r across, within 3 up or down) and their links */
/* (not in h2r) the ledges: narrow raised strips - under LEDGE_WIDTH across, at least LEDGE_LENGTH along, with a drop or a
   long drop off them - a curb or a wall's top beside a drop (Lockout's, along its pit and the slot between its floors).
   Routes went along them and over the slot from one to the other, and bots slipped off - a step aside, a jump short, a
   shove. Going onto one costs a route LEDGE_COST more, and its way along it twice its length: routes keep to the floor
   beside them, still onto one that is the only way */
#define LEDGE_WIDTH 0.35f
#define LEDGE_LENGTH 0.6f
#define LEDGE_COST 6.0f
static void nav_ledges(void)
{
	int i;
	float *widths = malloc(g_nav.nareas * sizeof(float) * 3);   /* (each area's width, then its long way) */
	free(g_nav.ledge);
	g_nav.ledge = calloc(g_nav.nareas, 1); g_nav.nledges = 0;
	if (!g_nav.ledge || !widths) { free(widths); return; }
	for (i = 0; i < g_nav.nareas; i++)
	{
		const nav_area *a = &g_nav.areas[i];
		float width = INFINITY, length = 0, axis0 = 1, axis1 = 0;
		int k, j;
		for (k = 0; k < a->count; k++)
		{	/* (its width: the least, over its edges, of its farthest corner from the edge's line; its length along that edge) */
			const float *u = area_vert(a, k), *v = area_vert(a, k + 1);
			float e0 = v[0] - u[0], e1 = v[1] - u[1], l = sqrtf(e0 * e0 + e1 * e1), wide = 0, lo = INFINITY, hi = -INFINITY;
			if (l < 1e-4f) continue;
			e0 /= l; e1 /= l;
			for (j = 0; j < a->count; j++)
			{
				const float *w = area_vert(a, j);
				float h = fabsf((w[0] - u[0]) * e1 - (w[1] - u[1]) * e0), t = (w[0] - u[0]) * e0 + (w[1] - u[1]) * e1;
				if (h > wide) wide = h;
				if (t < lo) lo = t;
				if (t > hi) hi = t;
			}
			if (wide < width) { width = wide; length = hi - lo; axis0 = e0; axis1 = e1; }
		}
		widths[i * 3] = length >= LEDGE_LENGTH ? width : INFINITY; widths[i * 3 + 1] = axis0; widths[i * 3 + 2] = axis1;
	}
	for (i = 0; i < g_nav.nareas; i++)
	{	/* (a strip with a drop off it, not beside floor along its length - walked onto from its ends, or jumped onto: the
		   edge of a wider floor is no ledge) */
		int k, drop = 0, beside = 0;
		if (g_nav.areas[i].out || widths[i * 3] >= LEDGE_WIDTH) continue;
		for (k = g_nav.out_first[i]; k < g_nav.out_first[i + 1]; k++)
		{
			const nav_link *e = &g_nav.links[g_nav.out_list[k]];
			if (e->kind == NAV_DROP || e->kind == NAV_LONG_DROP) drop = 1;
			else if (e->kind == NAV_WALK && widths[e->to * 3] >= LEDGE_WIDTH)
			{
				float p0 = e->b[0] - e->a[0], p1 = e->b[1] - e->a[1], l = sqrtf(p0 * p0 + p1 * p1);
				if (l >= 0.5f && fabsf(p0 * widths[i * 3 + 1] + p1 * widths[i * 3 + 2]) > 0.8f * l) beside = 1;
			}
		}
		if (drop && !beside) { g_nav.ledge[i] = 1; g_nav.nledges++; }
	}
	free(widths);
	h2n_log("bots: nav: %d ledges (narrow raised strips by a drop: routes keep to the floor beside them)\n", g_nav.nledges);
}
static void nav_dump(void)
{
	const char *v = getenv("H2N_BOTS_NAV_DUMP");
	float q[3], r;
	int i, k;
	if (!v || sscanf(v, "%f %f %f %f", &q[0], &q[1], &q[2], &r) != 4) return;
	for (i = 0; i < g_nav.nareas; i++)
	{
		const nav_area *a = &g_nav.areas[i];
		int close_by = 0;
		char text[1200];
		size_t at = 0;
		for (k = 0; k < a->count; k++)
		{
			const float *c = g_nav.verts[a->first + k];
			if ((c[0] - q[0]) * (c[0] - q[0]) + (c[1] - q[1]) * (c[1] - q[1]) < r * r && fabsf(c[2] - q[2]) < 3.0f) close_by = 1;
		}
		if (!close_by) continue;
		for (k = 0; k < a->count && at < sizeof(text) - 40; k++)
		{
			const float *c = g_nav.verts[a->first + k];
			at += snprintf(text + at, sizeof(text) - at, " (%.2f %.2f %.2f)", c[0], c[1], c[2]);
		}
		h2n_log("bots: nav: dump: area %d%s%s centre %.2f %.2f %.2f normal %.2f %.2f %.2f:%s\n", i, a->out ? " (out of the map)" : "", g_nav.ledge && g_nav.ledge[i] ? " (a ledge)" : "", a->c[0], a->c[1], a->c[2], a->n[0], a->n[1], a->n[2], text);
		for (k = g_nav.out_first[i]; k < g_nav.out_first[i + 1]; k++)
		{
			const nav_link *l = &g_nav.links[g_nav.out_list[k]];
			h2n_log("bots: nav: dump:   link %d %s to area %d: %.2f %.2f %.2f -> %.2f %.2f %.2f\n", g_nav.out_list[k], k_kind_names[l->kind], l->to, l->a[0], l->a[1], l->a[2], l->b[0], l->b[1], l->b[2]);
		}
	}
}
/* the folders a map's file is looked for in: H2N_BOTS_NAV_DIR alone when it is set; else h2classic\bots (files made on
   this PC: scripts/bots_nav_build.py, or h2r's tool by hand), then bots\ beside the exe (the files H2Classic ships:
   launcher\bots in the repository) */
static int nav_dirs(char dirs[2][MAX_PATH])
{
	const char *dir = getenv("H2N_BOTS_NAV_DIR");
	char *slash;
	if (dir && *dir) { snprintf(dirs[0], MAX_PATH, "%s", dir); return 1; }
	snprintf(dirs[0], MAX_PATH, ".\\h2classic\\bots");
	if (!GetModuleFileNameA(NULL, dirs[1], MAX_PATH - 8) || !(slash = strrchr(dirs[1], '\\'))) return 1;
	strcpy(slash + 1, "bots");
	return 2;
}
/* one folder's file for the map: 1 loaded, 0 there but not used (made from another build of the map, or damaged),
   -1 none there */
static int nav_try(const char *map, const char *path)
{
	const char *why = "";
	FILE *f;
	unsigned char *bytes = NULL;
	long size;
	if (!(f = h2n_real_fopen(path, "rb"))) return -1;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size > 0 && size < (64l << 20) && (bytes = malloc(size)) && fread(bytes, 1, size, f) == (size_t)size)
	{
		unsigned long long made_from = 0, have = 0;
		int checked = size >= 20 && map_fingerprint(map, &have);
		const char *any = getenv("H2N_BOTS_NAV_ANYMAP");
		if (size >= 20) memcpy(&made_from, bytes + 12, 8);
		if (checked && have != made_from && !(any && *any == '1'))
			h2n_log("bots: nav: %s was made from another build of %s.map (its fingerprint %016llx, this one's %016llx) - not used; make it again with h2r's tool (h2 bots nav), or set H2N_BOTS_NAV_ANYMAP=1 to use it anyway\n",
				path, map, made_from, have);
		else if (nav_parse(bytes, size, &why))
		{
			int kinds[NAV_KINDS] = { 0 }, i, out = g_nav.nareas - g_nav.nin_map;
			char list[200];
			size_t at = 0;
			for (i = 0; i < g_nav.nlinks; i++) kinds[g_nav.links[i].kind]++;
			list[0] = 0;
			for (i = 0; i < NAV_KINDS; i++) if (kinds[i]) at += snprintf(list + at, sizeof(list) - at, "%s%s %d", at ? ", " : "", k_kind_names[i], kinds[i]);
			g_nav.loaded = 1;
			h2n_log("bots: nav: %s: %d areas (%d out of the map), %d links (%s), %d wall corners; from %s (h2r generator %d; %s)\n",
				map, g_nav.nareas, out, g_nav.nlinks, list, g_nav.ncorners, path, g_nav.generator,
				!checked ? "the map file not found to check it against" : have == made_from ? "made from this map" : "made from another build of the map: H2N_BOTS_NAV_ANYMAP");
		}
		else h2n_log("bots: nav: %s can't be used: %s\n", path, why);
	}
	else h2n_log("bots: nav: %s can't be read\n", path);
	free(bytes);
	fclose(f);
	if (!g_nav.loaded) nav_free();
	return g_nav.loaded ? 1 : 0;
}
static void nav_load(const char *map)
{
	char dirs[2][MAX_PATH], path[MAX_PATH], looked[2 * MAX_PATH + 16];
	int ndirs, d, found = 0;
	nav_free();
	ndirs = nav_dirs(dirs);
	looked[0] = 0;
	for (d = 0; d < ndirs; d++)
	{
		int got;
		snprintf(path, sizeof(path), "%s\\%s.0.bots", dirs[d], map);
		got = nav_try(map, path);
		if (got == 1) break;
		if (got == 0) found = 1;
		snprintf(looked + strlen(looked), sizeof(looked) - strlen(looked), "%s%s", looked[0] ? " and " : "", path);
	}
	if (!g_nav.loaded)
	{
		if (found) h2n_log("bots: nav: no navigation file for %s that can be used (looked for %s) - the bots wander\n", map, looked);
		else h2n_log("bots: nav: no navigation file for %s (looked for %s; H2Classic ships them in bots\\ beside the exe, or make one with h2r's tool: h2 bots nav %s --data <folder>, then copy bots\\%s.0.bots to h2classic\\bots) - the bots wander\n",
			map, looked, map, map);
		return;
	}
	nav_walks_back(); nav_winding(); nav_long_drops(); nav_lift_pads(); nav_goals(); nav_ledges(); nav_dump();
}

/* the running multiplayer game's map (its scenario's file name), its mesh loaded when it changed */
int bots_nav_map(void)
{
	unsigned char *view = *(unsigned char **)0x4e6948u;
	const char *path, *name;
	if (!view || *(long *)(view + 8) != 2) return 0;
	path = (const char *)view + 8 + 0x1c;
	name = strrchr(path, '\\');
	name = name ? name + 1 : path;
	if (!*name || strlen(name) >= sizeof(g_nav.map)) return 0;
	if (strcmp(name, g_nav.map))
	{
		strcpy(g_nav.map, name);
		nav_load(name);
	}
	return g_nav.loaded;
}
const char *bots_nav_map_name(void) { return g_nav.map; }
int bots_nav_goal_count(void) { return g_nav.loaded ? g_nav.ngoals : 0; }
long bots_nav_goal_item(int k) { return g_nav.loaded && k >= 0 && k < g_nav.ngoals ? g_nav.goal_item[k] : -1; }
const float *bots_nav_goal(int k, const char **what, int *index)
{
	if (!g_nav.loaded || k < 0 || k >= g_nav.ngoals) return NULL;
	if (what) *what = g_nav.goal_what[k];
	if (index) *index = g_nav.goal_index[k];
	return g_nav.goal[k];
}
int bots_nav_random_point(unsigned h, float out[3])
{
	int i;
	if (!g_nav.loaded || !g_nav.nin_map) return -1;
	i = g_nav.in_map[h % (unsigned)g_nav.nin_map];
	{	/* (not a ledge: the next area in the map that is not one) */
		unsigned k;
		for (k = 1; k < 16 && g_nav.ledge && g_nav.ledge[i]; k++) i = g_nav.in_map[(h + k) % (unsigned)g_nav.nin_map];
	}
	v_copy(out, g_nav.areas[i].c);
	return i;
}

/* (not in h2r) the lifts, teleporters, elevators and long drops that failed twice on this map, the crouch jumps that
   failed three times: h2r marks some lifts unverified (Colossus',
   Midship's), and some of them never carry a bot - one on Colossus is a pad that lifts nothing */
/* (not in h2r) the spots bots found blocked walking - something the mesh does not have: Zanzibar's gate, a parked
   vehicle, scenery - each kept BLOCK_TICKS; a link whose crossing is within 1 of one (about level) costs BLOCK_COST more,
   doubled each time a bot is stuck there again (up to 16 times): a closed gate is found again and again, and the way round
   Zanzibar's is longer than 25 - bots kept trying it until they lost their way. A new spot beside live ones (within 3) starts
   one doubling above the most of theirs, so a gate's width builds up as one */
static long g_route_tick;
static float seg_dist_xy(const float *p, const float *a, const float *b)
{
	float u0 = b[0] - a[0], u1 = b[1] - a[1], l2 = u0 * u0 + u1 * u1, t = 0, d0, d1;
	if (l2 > 1e-8f) { t = ((p[0] - a[0]) * u0 + (p[1] - a[1]) * u1) / l2; if (t < 0) t = 0; else if (t > 1) t = 1; }
	d0 = a[0] + u0 * t - p[0]; d1 = a[1] + u1 * t - p[1];
	return sqrtf(d0 * d0 + d1 * d1);
}
static float link_blocked(const nav_link *e, long tick)
{
	int k, most = -1;
	if (e->kind != NAV_WALK) return 0;
	for (k = 0; k < g_nav.nblocks; k++)
		if (g_nav.block[k].until > tick && g_nav.block[k].hits > most && fabsf(g_nav.block[k].at[2] - e->a[2]) < 1.5f && seg_dist_xy(g_nav.block[k].at, e->a, e->b) < 1.0f) most = g_nav.block[k].hits;
	return most < 0 ? 0 : BLOCK_COST * (float)(1 << most);
}
void bots_nav_blocked(const nav_follower *f, const float at[3], long tick)
{
	const nav_waypoint *w;
	float d, spot[3];
	int k, free_k = -1, beside = -1;
	if (!g_nav.loaded || f->next >= f->count || (w = &f->path[f->next])->kind != NAV_WALK) return;
	d = dist_xy(w->at, at);
	if (d < 1e-3f) return;
	spot[0] = at[0] + (w->at[0] - at[0]) / d * 0.35f; spot[1] = at[1] + (w->at[1] - at[1]) / d * 0.35f; spot[2] = at[2];
	for (k = 0; k < g_nav.nblocks; k++)
	{
		if (g_nav.block[k].until > tick && dist_xy(g_nav.block[k].at, spot) < 0.5f && fabsf(g_nav.block[k].at[2] - spot[2]) < 1.0f)
		{
			g_nav.block[k].until = tick + BLOCK_TICKS;
			if (g_nav.block[k].hits < 4) g_nav.block[k].hits++;
			h2n_log("bots: nav: %s: stuck again at %.2f %.2f %.2f - routes by it cost %d more now\n", g_nav.map, spot[0], spot[1], spot[2], (int)(BLOCK_COST * (1 << g_nav.block[k].hits)));
			return;
		}
		if (g_nav.block[k].until > tick && g_nav.block[k].hits > beside && dist_xy(g_nav.block[k].at, spot) < 3.0f && fabsf(g_nav.block[k].at[2] - spot[2]) < 1.0f) beside = g_nav.block[k].hits;
		if (g_nav.block[k].until <= tick && free_k < 0) free_k = k;
	}
	if (free_k < 0) { if (g_nav.nblocks >= BLOCKS_MAX) return; free_k = g_nav.nblocks++; }
	v_copy(g_nav.block[free_k].at, spot); g_nav.block[free_k].until = tick + BLOCK_TICKS;
	g_nav.block[free_k].hits = beside < 0 ? 0 : beside < 4 ? beside + 1 : 4;
	h2n_log("bots: nav: %s: something in the way at %.2f %.2f %.2f that the mesh does not have (a gate, a vehicle, scenery) - routes by it cost %d more for %d s\n",
		g_nav.map, spot[0], spot[1], spot[2], (int)(BLOCK_COST * (1 << g_nav.block[free_k].hits)), BLOCK_TICKS / 30);
}
static int fails_allowed(int kind) { return kind == NAV_CROUCH_JUMP || kind == NAV_JUMP || kind == NAV_DROP ? 3 : 2; }
static int link_given_up(int link)
{
	int k;
	for (k = 0; k < g_nav.nfailed; k++) if (g_nav.failed[k] == link) return g_nav.failed_times[k] >= fails_allowed(g_nav.links[link].kind);
	return 0;
}
void bots_nav_link_failed(int link)
{
	const nav_link *e;
	int k;
	if (!g_nav.loaded || link < 0 || link >= g_nav.nlinks) return;
	e = &g_nav.links[link];
	if (e->kind == NAV_WALK) return;   /* (a walk blocked by a bot: luck) */
	for (k = 0; k < g_nav.nfailed && g_nav.failed[k] != link; k++) ;
	if (k == g_nav.nfailed) { if (k >= FAILED_MAX) return; g_nav.failed[k] = link; g_nav.failed_times[k] = 0; g_nav.nfailed++; }
	if (++g_nav.failed_times[k] == fails_allowed(e->kind))   /* (a jump can miss now and then: three) */
		h2n_log("bots: nav: %s: the %s at %.2f %.2f %.2f failed %s - no route takes it now\n", g_nav.map, k_kind_names[e->kind], e->a[0], e->a[1], e->a[2],
			fails_allowed(e->kind) == 3 ? "three times" : "twice");
}

/* ---- the corridor: A* over the areas (h2r nav/search.rs) ---- */
static float penalty(int kind) { return kind == NAV_DROP ? 0.5f : kind == NAV_JUMP ? 2.0f : kind == NAV_CROUCH_JUMP ? 2.5f : kind == NAV_LONG_DROP ? 2.0f : 0; }
static void heap_push(float f, int i)
{
	int at;
	if (g_nav.nheap >= g_nav.heap_cap)
	{
		heap_item *more = realloc(g_nav.heap, g_nav.heap_cap * 2 * sizeof(heap_item));
		if (!more) return;
		g_nav.heap = more; g_nav.heap_cap *= 2;
	}
	at = g_nav.nheap++;
	while (at > 0)
	{
		int up = (at - 1) / 2;
		if (g_nav.heap[up].f <= f) break;
		g_nav.heap[at] = g_nav.heap[up]; at = up;
	}
	g_nav.heap[at].f = f; g_nav.heap[at].i = i;
}
static heap_item heap_pop(void)
{
	heap_item top = g_nav.heap[0], last = g_nav.heap[--g_nav.nheap];
	int at = 0;
	for (;;)
	{
		int c = at * 2 + 1;
		if (c >= g_nav.nheap) break;
		if (c + 1 < g_nav.nheap && g_nav.heap[c + 1].f < g_nav.heap[c].f) c++;
		if (g_nav.heap[c].f >= last.f) break;
		g_nav.heap[at] = g_nav.heap[c]; at = c;
	}
	if (g_nav.nheap) g_nav.heap[at] = last;
	return top;
}
static float g_vhw;             /* (vehicles, below) the chassis' half width a corridor is for (0 on foot) */
static int vehicle_link_ok(int ei);
/* the links from area start to area goal into out[0..max); their count, -1 none, -2 longer than max */
static int corridor(int start, int goal, const int *avoid, int navoid, int *out, int max)
{
	const float *goal_at = g_nav.areas[goal].c;
	int confined = !g_nav.areas[start].out, i;
	if (confined && g_nav.areas[goal].out) return -1;
	for (i = 0; i < g_nav.ntouched; i++) g_nav.best[g_nav.touched[i]] = INFINITY;
	g_nav.ntouched = 0; g_nav.nheap = 0;
	g_nav.best[start] = 0; g_nav.touched[g_nav.ntouched++] = start;
	heap_push(g_nav.shortcuts ? 0 : dist3(g_nav.areas[start].c, goal_at), start);
	while (g_nav.nheap)
	{
		heap_item it = heap_pop();
		const float *here = g_nav.areas[it.i].c;
		int k;
		if (it.i == goal)
		{
			int n = 0, at = goal;
			while (at != start) { n++; at = g_nav.links[g_nav.came[at]].from; }
			if (n > max) return -2;
			for (at = goal, k = n - 1; at != start; k--) { out[k] = g_nav.came[at]; at = g_nav.links[g_nav.came[at]].from; }
			return n;
		}
		if (it.f > g_nav.best[it.i] + (g_nav.shortcuts ? 0 : dist3(here, goal_at)) + 1e-3f) continue;   /* (a stale entry) */
		for (k = g_nav.out_first[it.i]; k < g_nav.out_first[it.i + 1]; k++)
		{
			int ei = g_nav.out_list[k], j, skip = 0;
			const nav_link *e = &g_nav.links[ei];
			const float *there = g_nav.areas[e->to].c;
			float travel, g;
			for (j = 0; j < navoid; j++) if (avoid[j] == ei) skip = 1;
			if (skip || (confined && g_nav.areas[e->to].out) || link_given_up(ei)) continue;
			if (g_vhw > 0 && !vehicle_link_ok(ei)) continue;   /* (a vehicle's route: walk links it fits, bots_nav_route_vehicle) */
			if (traversal(e->kind))
			{
				float transit = e->kind == NAV_TELEPORTER ? TELEPORTER_TRANSIT_TICKS / WALK_TICKS_PER_UNIT
					: e->kind == NAV_LIFT ? (8.0f + dist3(e->a, e->b) * 2.7f * 1.25f) / WALK_TICKS_PER_UNIT
					: e->kind == NAV_ELEVATOR ? (24.0f + dist3(e->a, e->b) * 4.8f * 1.25f) / WALK_TICKS_PER_UNIT
					: dist3(e->a, e->b);
				travel = dist3(here, e->a) + transit + dist3(e->b, there);
			}
			else
			{
				float m[3];
				v_mid(m, e->a, e->b);
				travel = dist3(here, m) + dist3(m, there);
			}
			g = g_nav.best[it.i] + travel + penalty(e->kind) + link_blocked(e, g_route_tick);
			if (g_nav.ledge && g_nav.ledge[e->to]) g += travel + (g_nav.ledge[it.i] ? 0 : LEDGE_COST);   /* (nav_ledges) */
			if (g < g_nav.best[e->to])
			{
				if (g_nav.best[e->to] == INFINITY) g_nav.touched[g_nav.ntouched++] = e->to;
				g_nav.best[e->to] = g;
				g_nav.came[e->to] = ei;
				heap_push(g + (g_nav.shortcuts ? 0 : dist3(there, goal_at)), e->to);
			}
		}
	}
	return -1;
}

/* ---- the waypoints: the funnel over the corridor's portals (h2r nav.rs funnel, pull) ---- */
static float run_l[NAV_CORRIDOR_MAX][3], run_r[NAV_CORRIDOR_MAX][3], corners[NAV_CORRIDOR_MAX + 2][3];
static float tri(const float *a, const float *b, const float *c) { return -cross_xy(a, b, c); }
/* the corners of the shortest XY walk from `from` to `to` through n portals (left, right), ending with `to` */
static int pull(const float *from, const float *to, int n, float (*out)[3])
{
	int total = n + 2, k = 0, i = 1, left_i = 0, right_i = 0, apex_i;
	float apex[3], left[3], right[3];
#define PORTAL_L(j) ((j) == 0 ? from : (j) == total - 1 ? to : run_l[(j) - 1])
#define PORTAL_R(j) ((j) == 0 ? from : (j) == total - 1 ? to : run_r[(j) - 1])
	v_copy(apex, from); v_copy(left, from); v_copy(right, from);
	while (i < total)
	{
		const float *pl = PORTAL_L(i), *pr = PORTAL_R(i);
		if (tri(apex, right, pr) <= 0)
		{
			if (dist_xy(apex, right) < 1e-6f || tri(apex, left, pr) > 0) { v_copy(right, pr); right_i = i; }
			else
			{
				if (k >= NAV_CORRIDOR_MAX + 1) return -1;
				v_copy(out[k++], left);
				v_copy(apex, left); apex_i = left_i;
				v_copy(right, apex); left_i = right_i = apex_i;
				i = apex_i + 1;
				continue;
			}
		}
		if (tri(apex, left, pl) >= 0)
		{
			if (dist_xy(apex, left) < 1e-6f || tri(apex, right, pl) < 0) { v_copy(left, pl); left_i = i; }
			else
			{
				if (k >= NAV_CORRIDOR_MAX + 1) return -1;
				v_copy(out[k++], right);
				v_copy(apex, right); apex_i = right_i;
				v_copy(left, apex); left_i = right_i = apex_i;
				i = apex_i + 1;
				continue;
			}
		}
		i++;
	}
#undef PORTAL_L
#undef PORTAL_R
	v_copy(out[k++], to);
	return k;
}
static int emit(nav_follower *f, const float *at, int kind)
{
	nav_waypoint *w;
	if (f->count >= NAV_PATH_MAX) return 0;
	w = &f->path[f->count++];
	v_copy(w->at, at); w->kind = kind;
	return 1;
}
static int funnel(nav_follower *f, const float *from, const float *to)
{
	float start[3];
	int pending = NAV_WALK, nrun = 0, c, n, j;
	v_copy(start, from);
	for (c = 0; c < f->corridor_count; c++)
	{
		const nav_link *e = &g_nav.links[f->corridor[c]];
		float ea[3], eb[3], at[3];
		link_portal(e, ea, eb);
		if (e->kind == NAV_WALK)
		{
			/* left and right as seen from inside the area, looking out */
			if (cross_xy(g_nav.areas[e->from].c, e->a, e->b) > 0) { v_copy(run_l[nrun], eb); v_copy(run_r[nrun], ea); }
			else { v_copy(run_l[nrun], ea); v_copy(run_r[nrun], eb); }
			nrun++;
			continue;
		}
		/* up to the special link, aimed at its nearest point */
		closest_t(at, ea, eb, start, 0.05f, 0.95f);
		if ((n = pull(start, at, nrun, corners)) < 0) return 0;
		if (traversal(e->kind) && (pending == NAV_WALK || n > 1)) n--;
		for (j = 0; j < n; j++) if (!emit(f, corners[j], j == 0 ? pending : NAV_WALK)) return 0;
		if (traversal(e->kind))
		{	/* the entry, then its exact landing: the follower takes both before another walking waypoint */
			if (!emit(f, at, e->kind) || !emit(f, e->b, NAV_WALK)) return 0;
			pending = NAV_WALK;
			v_copy(start, e->b);
		}
		else { pending = e->kind; v_copy(start, at); }
		nrun = 0;
	}
	if ((n = pull(start, to, nrun, corners)) < 0) return 0;
	for (j = 0; j < n; j++) if (!emit(f, corners[j], j == 0 ? pending : NAV_WALK)) return 0;
	return 1;
}
static void dedup(nav_follower *f)
{
	int r, w = 0;
	for (r = 0; r < f->count; r++)
	{
		if (w && dist_xy(f->path[w - 1].at, f->path[r].at) < 1e-4f && f->path[r].kind == NAV_WALK && !traversal(f->path[w - 1].kind)) continue;
		f->path[w++] = f->path[r];
	}
	f->count = w;
}

int bots_nav_route(const float from[3], const float to[3], const int *avoid, int navoid, nav_follower *f, long tick, const char **why)
{
	int start, goal, n, k;
	float lead[3], end[3];
	int has_lead = 0, has_tail = 0;
	const char *dummy;
	if (!why) why = &dummy;
	memset(f, 0, sizeof(*f));
	g_route_tick = tick;
	if (!g_nav.loaded) { *why = "no mesh"; return 0; }
	start = area_locate(from, 1.0f);
	if (start < 0 || (g_nav.bwd && !g_nav.bwd[start]))
	{	/* off the mesh, or on an area cut off from the core: first onto the nearest area that reaches it */
		int alt = g_nav.bwd ? area_nearest(from, SNAP, SNAP_UP, SNAP_DOWN, lead, g_nav.bwd) : -1;
		if (alt >= 0) { start = alt; has_lead = 1; }
		else if (start < 0)
		{
			if ((start = area_nearest(from, SNAP, SNAP_UP, SNAP_DOWN, lead, NULL)) < 0) { *why = "the bot is off the mesh"; return 0; }
			has_lead = 1;
		}
	}
	goal = area_locate(to, 1.0f);
	if (goal >= 0 && (!g_nav.fwd || g_nav.fwd[goal])) v_copy(end, to);
	else
	{	/* off the mesh, or on an area the core does not reach: to the nearest area it does, then straight on */
		int alt = g_nav.fwd ? area_nearest(to, SNAP, SNAP_UP, SNAP_DOWN, end, g_nav.fwd) : -1;
		if (alt >= 0) { goal = alt; has_tail = dist_xy(end, to) > 0.05f || fabsf(end[2] - to[2]) > 0.3f; }
		else if (goal >= 0) v_copy(end, to);
		else if ((goal = area_nearest(to, SNAP, SNAP_UP, SNAP_DOWN, end, NULL)) < 0) { *why = "the goal is off the mesh"; return 0; }
	}
	n = corridor(start, goal, avoid, navoid, f->corridor, NAV_CORRIDOR_MAX);
	if (n == -2) { *why = "the route is too long"; return 0; }
	if (n < 0) { *why = "no route"; return 0; }
	f->corridor_count = n;
	if (has_lead)
	{	/* a start off the mesh walks onto it first (jumping when its floor is higher) */
		emit(f, lead, lead[2] - from[2] > STEP ? NAV_JUMP : NAV_WALK);
		if (!funnel(f, lead, end)) { *why = "the route is too long"; return 0; }
	}
	else if (!funnel(f, from, end)) { *why = "the route is too long"; return 0; }
	if (has_tail && !emit(f, to, NAV_WALK)) { *why = "the route is too long"; return 0; }
	dedup(f);
	for (k = 0, f->length = 0; k < f->count; k++) f->length += dist3(k ? f->path[k - 1].at : from, f->path[k].at);
	f->best = 1e30f; f->best_tick = tick; f->best_at[0] = from[0]; f->best_at[1] = from[1]; f->leg_tick = tick;
	return 1;
}

/* ---- (phase 5, vehicles) routes a vehicle fits (h2r nav.rs vehicle_portal, nav/vehicle.rs vehicle_path) ---- */
/* where a chassis half_width to each side and height tall crosses walk link e: its segment cut to the area beyond as
   link_portal cuts it, each end at a wall corner or cut kept half_width off; the room overhead (h2r's walls) clear at the
   crossing and half_width to each side. 0: it does not fit */
static int vehicle_portal(const nav_link *e, float half_width, float height, float out[3])
{
	const nav_area *beyond = &g_nav.areas[e->to];
	float a[3], b[3], ab[3], l2, l, n0, n1, lo = 1e30f, hi = -1e30f, ca, cb, at[3], cross[2];
	int cut_a = 0, cut_b = 0, k, s;
	v_copy(a, e->a); v_copy(b, e->b);
	ab[0] = b[0] - a[0]; ab[1] = b[1] - a[1]; ab[2] = b[2] - a[2];
	l2 = ab[0] * ab[0] + ab[1] * ab[1];
	if (l2 < 1e-8f) return 0;
	l = sqrtf(l2); n0 = -ab[1] / l; n1 = ab[0] / l;
	for (k = 0; k < beyond->count; k++)
	{
		const float *v = area_vert(beyond, k);
		float av0 = v[0] - a[0], av1 = v[1] - a[1], t;
		if (fabsf(av0 * n0 + av1 * n1) > 0.3f) continue;
		t = (av0 * ab[0] + av1 * ab[1]) / l2;
		if (t < lo) lo = t;
		if (t > hi) hi = t;
	}
	{
		float t0 = lo > 0 ? lo : 0, t1 = hi < 1 ? hi : 1;
		if (t0 < t1)
		{
			float na[3], nb[3];
			for (k = 0; k < 3; k++) { na[k] = e->a[k] + ab[k] * t0; nb[k] = e->a[k] + ab[k] * t1; }
			cut_a = t0 > 1e-4f; cut_b = t1 < 1.0f - 1e-4f;
			v_copy(a, na); v_copy(b, nb);
		}
	}
	ab[0] = b[0] - a[0]; ab[1] = b[1] - a[1]; ab[2] = b[2] - a[2];
	l = sqrtf(ab[0] * ab[0] + ab[1] * ab[1]);
	ca = cut_a || is_corner(a) ? half_width : 0;
	cb = cut_b || is_corner(b) ? half_width : 0;
	if (l <= ca + cb || l < 1e-4f) return 0;
	for (k = 0; k < 3; k++) at[k] = a[k] + ab[k] * ((ca + l - cb) / (2 * l));
	out[0] = at[0]; out[1] = at[1]; out[2] = -1e30f;   /* (the mark of a crossing wide enough with no room overhead) */
	cross[0] = ab[0] * half_width / l; cross[1] = ab[1] * half_width / l;
	for (s = -1; s <= 1; s++)
	{
		float p[3], q[3];
		p[0] = q[0] = at[0] + cross[0] * s; p[1] = q[1] = at[1] + cross[1] * s;
		p[2] = at[2] + (g_nav.up_winding ? 0.15f : 0.5f); q[2] = at[2] + height;
		if (!seg_clear_vehicle(p, q)) return 0;
	}
	v_copy(out, at);
	return 1;
}
static int g_vs_fit, g_vs_narrow, g_vs_room, g_vs_other;   /* (the last vehicle search) the links it met: fit, too narrow, no room overhead, not walks */
/* each link's crossing for a chassis (a vehicle's half width and height), worked out as a search first meets the link and
   kept for that chassis on that map - a slot each for up to four chassis: 0 not yet, 1 it fits, -1 not */
#define VCACHES 4
static struct { float hw, h; char map[64]; int n; float (*at)[3]; signed char *ok; long used; } g_vc[VCACHES];
static int g_vci, g_vcorr[NAV_CORRIDOR_MAX];
static long g_vc_uses;
static float g_vh;
static int vehicle_cache(float hw, float h)
{
	int k, pick = 0;
	for (k = 0; k < VCACHES; k++)
		if (g_vc[k].ok && g_vc[k].hw == hw && g_vc[k].h == h && g_vc[k].n == g_nav.nlinks && !strcmp(g_vc[k].map, g_nav.map)) { g_vc[k].used = ++g_vc_uses; return k; }
	for (k = 1; k < VCACHES; k++) if (g_vc[k].used < g_vc[pick].used) pick = k;
	{
		float (*at)[3] = realloc(g_vc[pick].at, (size_t)(g_nav.nlinks + 1) * sizeof(*g_vc[pick].at));
		signed char *ok;
		if (!at) return -1;
		g_vc[pick].at = at;
		if (!(ok = realloc(g_vc[pick].ok, (size_t)g_nav.nlinks + 1))) return -1;
		g_vc[pick].ok = ok; memset(ok, 0, (size_t)g_nav.nlinks + 1);
	}
	g_vc[pick].hw = hw; g_vc[pick].h = h; g_vc[pick].n = g_nav.nlinks; g_vc[pick].used = ++g_vc_uses;
	snprintf(g_vc[pick].map, sizeof(g_vc[pick].map), "%s", g_nav.map);
	return pick;
}
static int vehicle_link_ok(int ei)
{
	const nav_link *e = &g_nav.links[ei];
	signed char *ok = g_vc[g_vci].ok;
	if (e->kind != NAV_WALK || !ok) { g_vs_other++; return 0; }
	if (!ok[ei]) { g_vc[g_vci].at[ei][2] = 0; ok[ei] = vehicle_portal(e, g_vhw, g_vh, g_vc[g_vci].at[ei]) ? 1 : -1; }
	if (ok[ei] > 0) g_vs_fit++; else if (g_vc[g_vci].at[ei][2] == -1e30f) g_vs_room++; else g_vs_narrow++;
	return ok[ei] > 0;
}
int bots_nav_route_vehicle(const float from[3], const float to[3], float half_width, float height, float (*out)[3], int max, long tick, const char **why)
{
	int start, goal, n, k, w = 0;
	float q[3], end[3];
	const char *dummy;
	if (!why) why = &dummy;
	if (!g_nav.loaded) { *why = "no mesh"; return 0; }
	if ((start = area_nearest(from, 1.2f, 0.5f, 1.5f, q, NULL)) < 0) { *why = "the vehicle is off the mesh"; return 0; }
	if ((goal = area_nearest(to, 2.0f, 0.5f, 1.5f, end, NULL)) < 0) { *why = "the goal is off the mesh"; return 0; }
	if ((g_vci = vehicle_cache(half_width, height)) < 0) { *why = "out of memory"; return 0; }
	g_route_tick = tick; g_vhw = half_width; g_vh = height;
	g_vs_fit = g_vs_narrow = g_vs_room = g_vs_other = 0;
	n = corridor(start, goal, NULL, 0, g_vcorr, NAV_CORRIDOR_MAX);
	g_vhw = 0;
	if (n == -2) { *why = "the route is too long"; return 0; }
	if (n < 0)
	{
		static char text[200];
		snprintf(text, sizeof(text), "no way there the vehicle fits: the search reached %d areas; of the links it met %d fit, %d too narrow, %d no room overhead, %d not walks",
			g_nav.ntouched, g_vs_fit, g_vs_narrow, g_vs_room, g_vs_other);
		*why = text; return 0;
	}
	for (k = 0; k < n && w < max - 1; k++)
		if (g_vc[g_vci].ok[g_vcorr[k]] > 0) v_copy(out[w++], g_vc[g_vci].at[g_vcorr[k]]);
	if (w < max) v_copy(out[w++], end);
	return w;
}
/* (h2r vehicle/drive.rs clear) the lanes under the chassis - its middle and half_width to each side, every 0.45 from `from`
   to `to` - stay on the mesh's floor, each sample with room overhead up to height, and none crosses a wall (h2r's) low down
   or at the top: 1 clear */
int bots_nav_vehicle_clear(const float from[3], const float to[3], float half_width, float height)
{
	float dx = to[0] - from[0], dy = to[1] - from[1], len = sqrtf(dx * dx + dy * dy), side[2], q0[3];
	int steps, lane, s;
	if (!g_nav.loaded || len < 0.01f) return 1;
	if (area_nearest(from, 0.25f, 0.45f, 1.5f, q0, NULL) < 0) return 0;
	side[0] = -dy * half_width / len; side[1] = dx * half_width / len;
	steps = (int)ceilf(len / 0.45f);
	for (lane = -1; lane <= 1; lane++)
	{
		float z = q0[2], last[3] = { 0 };
		int have = 0;
		for (s = 0; s <= steps; s++)
		{
			float t = (float)s / steps, probe[3], q[3], p1[3], p2[3];
			int i;
			probe[0] = from[0] + dx * t + side[0] * lane; probe[1] = from[1] + dy * t + side[1] * lane; probe[2] = z + 0.35f;
			if ((i = area_locate(probe, 0.70f)) < 0 || g_nav.areas[i].out) return 0;
			q[0] = probe[0]; q[1] = probe[1]; q[2] = area_z_at(&g_nav.areas[i], probe);
			v_copy(p1, q); p1[2] += g_nav.up_winding ? 0.12f : 0.5f; v_copy(p2, q); p2[2] += height;
			if (!seg_clear_vehicle(p1, p2)) return 0;
			if (have)
			{
				v_copy(p1, last); p1[2] += 0.26f; v_copy(p2, q); p2[2] += 0.26f;
				if (!seg_clear_vehicle(p1, p2)) return 0;
				v_copy(p1, last); p1[2] += height; v_copy(p2, q); p2[2] += height;
				if (!seg_clear_vehicle(p1, p2)) return 0;
			}
			v_copy(last, q); have = 1; z = q[2];
		}
	}
	return 1;
}
/* (vehicles) p's area was reached by the last route search (right after a vehicle's failed: the places it can drive to) */
int bots_nav_last_reached(const float p[3])
{
	float q[3];
	int a;
	if (!g_nav.loaded || (a = area_nearest(p, 2.0f, 0.5f, 1.5f, q, NULL)) < 0) return 0;
	return g_nav.best[a] < INFINITY;
}
/* the point on the mesh nearest p (XY) within reach, its floor at most up over p and down under it: its area (-1 none) */
int bots_nav_snap(const float p[3], float reach, float up, float down, float out[3])
{
	return g_nav.loaded ? area_nearest(p, reach, up, down, out, NULL) : -1;
}

/* ---- following a route (h2r nav.rs Follower, nav/traversal.rs) ---- */
/* the route turns sharply (more than about 70 degrees) at waypoint k */
static int sharp_at(const nav_follower *f, int k)
{
	const float *a, *b, *c;
	float u0, u1, v0, v1, lu, lv;
	if (k <= 0 || k + 1 >= f->count) return 0;
	a = f->path[k - 1].at; b = f->path[k].at; c = f->path[k + 1].at;
	u0 = b[0] - a[0]; u1 = b[1] - a[1]; v0 = c[0] - b[0]; v1 = c[1] - b[1];
	lu = sqrtf(u0 * u0 + u1 * u1); lv = sqrtf(v0 * v0 + v1 * v1);
	return lu > 1e-3f && lv > 1e-3f && u0 * v0 + u1 * v1 < 0.34f * lu * lv;
}
static float follower_pace(const nav_follower *f, const float *at)
{
	const nav_waypoint *w;
	float d;
	if (f->next >= f->count) return 0;
	w = &f->path[f->next];
	d = dist_xy(w->at, at);
	/* (not in h2r) to a jump's takeoff with a sharp turn after its landing, slower: a running jump onto a narrow
	   walkway carries on over its far side (Lockout) */
	if (f->next + 1 < f->count && f->path[f->next + 1].kind == NAV_JUMP && sharp_at(f, f->next + 1) && d < 1.5f) return 0.7f;
	if (w->kind != NAV_WALK || (f->next + 1 < f->count && f->path[f->next + 1].kind != NAV_WALK)) return 1;
	/* (not h2r's) no slowing at the route's end - the drive has the next goal at once - and at a corner only when it is
	   sharp: h2r's slowing at every bend (and at the end) reads as stop and start */
	if (d < 1.0f && sharp_at(f, f->next)) return 0.75f + (CRUISE_PACE - 0.75f) * d;
	return CRUISE_PACE;
}
/* (not in h2r) the point `ahead` along the route from the bot's place on its leg, over walking legs only (it stops at a
   jump, a drop or a traversal): steering for it rounds a corner instead of turning at the waypoint */
static void route_ahead(const nav_follower *f, const float *at, float ahead, float out[2])
{
	int k = f->next;
	float cur[2], left = ahead;
	cur[0] = at[0]; cur[1] = at[1];
	if (k > 0 && f->path[k].kind == NAV_WALK)
	{	/* (the bot's place: its foot on the leg from the waypoint before) */
		const float *a = f->path[k - 1].at, *b = f->path[k].at;
		float u0 = b[0] - a[0], u1 = b[1] - a[1], l2 = u0 * u0 + u1 * u1, u;
		if (l2 > 1e-6f)
		{
			u = ((at[0] - a[0]) * u0 + (at[1] - a[1]) * u1) / l2;
			if (u < 0) u = 0; else if (u > 1) u = 1;
			cur[0] = a[0] + u0 * u; cur[1] = a[1] + u1 * u;
		}
	}
	for (;;)
	{
		const float *w = f->path[k].at;
		float d = sqrtf((w[0] - cur[0]) * (w[0] - cur[0]) + (w[1] - cur[1]) * (w[1] - cur[1]));
		if (d >= left) { out[0] = cur[0] + (w[0] - cur[0]) * left / d; out[1] = cur[1] + (w[1] - cur[1]) * left / d; return; }
		left -= d; cur[0] = w[0]; cur[1] = w[1];
		if (f->path[k].kind != NAV_WALK || k + 1 >= f->count || f->path[k + 1].kind != NAV_WALK) { out[0] = cur[0]; out[1] = cur[1]; return; }
		k++;
	}
}
static int toward_xy(float *dir, const float *at, const float *p)
{
	float d0 = p[0] - at[0], d1 = p[1] - at[1], l = sqrtf(d0 * d0 + d1 * d1);
	if (l < 0.05f) return 0;
	dir[0] = d0 / l; dir[1] = d1 / l;
	return 1;
}
/* (H2N_BOTS_STEER, a test switch) 1 (the default): on a walking leg, steer for the route AHEAD on (rounds each corner:
   96% of goals against h2r's 94% on Zanzibar, Ivory Tower, Lockout and Waterworks, and less standing); 0: h2r's bend */
static int steer_ahead(void)
{
	static int ahead = -1;
	if (ahead < 0) { const char *v = getenv("H2N_BOTS_STEER"); ahead = v && *v ? atoi(v) : 1; }
	return ahead;
}
/* (H2N_BOTS_LIFT, a test switch) how a bot rides a lift: 0 h2r's, 1 ride, 2 beam, 3 jump in and ride, 4 jump in and h2r's
   (transit_follow) */
static int lift_ride(void)
{
	static int ride = -1;
	if (ride < 0) { const char *v = getenv("H2N_BOTS_LIFT"); ride = v && *v ? atoi(v) : 0; }
	return ride;
}
/* (H2N_BOTS_CJ, a test switch; 4 the default) a crouch jump's run-up and air control: 0 h2r's (at a run, for the landing all the way),
   1 a brake in the air (over the landing and still going on: back), 2 the brake and a run-up paced to the jump's span
   (a rough line), 3 a run-up paced to land CJ_PAST beyond the landing. A bot in the air goes on as it took off - pushing
   back for 20 ticks changes nothing (Beavercreek's, traced) - and a crouch jump's flight is about 38 ticks: at a run that
   is 2.6 on, off the far side of a ledge 1 on (Beavercreek's, Burial Mounds') */
static int g_cj = -1;
static float g_cj_past = -1;
static int cj_air(void) { if (g_cj < 0) { const char *v = getenv("H2N_BOTS_CJ"); g_cj = v && *v ? atoi(v) : 4; } return g_cj; }
static float cj_past(void) { if (g_cj_past < 0) { const char *v = getenv("H2N_BOTS_CJ_PAST"); g_cj_past = v && *v ? (float)atof(v) : 0.1f; } return g_cj_past; }
/* a crouch jump's flight, ticks from off the ground to down at a landing dz above the takeoff (traced, Beavercreek's: to
   within a tick) */
static float cj_flight(float dz)
{
	if (dz > 1.25f) dz = 1.25f;
	return 21.0f + sqrtf(2.0f * (1.31f - dz) / 0.0048f);
}
/* how far beyond the landing to come down: CJ_PAST; with CJ=4, where the floor beyond goes on less than 0.6 (about
   level), the middle of what there is - a ledge's top 0.3 deep, Colossus': a bot down 0.11 beyond the landing slid off
   its far side (the mesh stops short of an edge, so the middle of its floor is on the safe side) */
static float cj_land(nav_follower *f, const nav_waypoint *entry, const float *exit)
{
	float ul, u0, u1, s, q[3];
	if (f->t_land_set) return f->t_land;
	f->t_land_set = 1; f->t_land = cj_past();
	ul = dist_xy(exit, entry->at);
	if (cj_air() < 4 || ul < 1e-3f) return f->t_land;
	u0 = (exit[0] - entry->at[0]) / ul; u1 = (exit[1] - entry->at[1]) / ul;
	for (s = 0.1f; s < 0.65f; s += 0.1f)
	{
		q[0] = exit[0] + u0 * s; q[1] = exit[1] + u1 * s; q[2] = exit[2] + 0.3f;
		if (area_locate(q, 0.6f) < 0) break;
	}
	if (s < 0.65f)
	{
		f->t_land = (s - 0.1f) * 0.5f - 0.05f;
		if (f->t_land > cj_past()) f->t_land = cj_past();
	}
	return f->t_land;
}
/* (d: from the takeoff) the run-up's pace, within 1.5 of the takeoff */
static float cj_pace(nav_follower *f, const nav_waypoint *entry, const float *exit, float d)
{
	float dz = exit[2] - entry->at[2], t, p;
	if (cj_air() < 2 || d > 1.5f) return 1.0f;
	if (cj_air() == 2) { p = 0.35f + dist_xy(exit, entry->at) * 0.5f; return p < 0.55f ? 0.55f : p > 1.0f ? 1.0f : p; }
	/* (the flight, traced: up 1.31 in about 21 ticks, crouched; down at about 0.0048 a tick per tick; on at about 1.07
	   of the ground speed, 0.0736 a tick at a full stick) */
	t = cj_flight(dz);
	p = (dist_xy(exit, entry->at) + 0.15f + cj_land(f, entry, exit)) / (t * 0.0736f * 1.07f);
	return p < 0.3f ? 0.3f : p > 1.0f ? 1.0f : p;
}
/* (H2N_BOTS_DROPJUMP, a test switch: 1 the default) a long drop's walk-off stopped at the edge jumps */
static int g_drop_jump = -1;
static int drop_jump(void) { if (g_drop_jump < 0) { const char *v = getenv("H2N_BOTS_DROPJUMP"); g_drop_jump = v && *v ? atoi(v) : 1; } return g_drop_jump; }
/* a traversal's entry and landing; 1 with the steering while it is under way, 0 landed */
static int transit_follow(nav_follower *f, const nav_waypoint *entry, const float *exit, const float *at, long tick, nav_steer *s)
{
	float d = dist_xy(at, entry->at), close_by = entry->kind == NAV_CROUCH_JUMP ? 0.23f : entry->kind == NAV_LONG_DROP ? 0.2f : 0.15f;
	int landed, just_teleported;
	long elapsed;
	float last_z;
	if (!f->transit)
	{
		f->transit = 1; f->t_start = tick; f->t_armed = -1; f->t_airborne = -1;
		f->t_approach[0] = f->t_approach[1] = 0; f->t_last = d; f->t_best = d; f->t_progress = tick; f->t_z = at[2]; f->t_top = at[2];
		f->t_prev[0] = at[0]; f->t_prev[1] = at[1]; f->t_at_line = -1; f->t_land_set = 0;
	}
	if (at[2] > f->t_top) f->t_top = at[2];
	last_z = f->t_z; f->t_z = at[2];
	memset(s, 0, sizeof(*s));
	s->traversing = 1; s->pace = 1;
	/* (a crouch jump: h2r wants within 0.3 of the landing; one that lands up there a step on - 1 past it, Burial
	   Mounds' - is as good) */
	if (entry->kind == NAV_CROUCH_JUMP) landed = f->t_airborne >= 0 && tick - f->t_airborne >= 4 && fabsf(at[2] - last_z) < 0.01f && fabsf(at[2] - exit[2]) < 0.3f && dist_xy(at, exit) < 1.5f;
	else if (entry->kind == NAV_LONG_DROP) landed = at[2] < entry->at[2] - 1.0f && dist_xy(at, exit) < 2.0f && fabsf(at[2] - exit[2]) < 0.45f;
	else landed = dist_xy(at, exit) < 0.55f && fabsf(at[2] - exit[2]) < 0.45f;
	if (landed && ((f->t_armed >= 0 && f->t_armed != tick) || ((entry->kind == NAV_TELEPORTER || entry->kind == NAV_LONG_DROP) && tick != f->t_start))) return 0;   /* (a drop: down at the landing even if it went over short of the entry) */
	just_teleported = entry->kind == NAV_TELEPORTER && f->t_last < 0.6f && d > 2.0f;
	f->t_last = d;
	if (entry->kind == NAV_TELEPORTER && dist_xy(at, exit) < 0.55f && at[2] > exit[2] + 0.45f && at[2] <= exit[2] + 3.6f && (just_teleported || f->t_armed >= 0))
	{	/* (come out over the receiver: falling onto it) */
		if (f->t_armed < 0) f->t_armed = tick;
		s->replan = tick - f->t_armed >= 60;
		return 1;
	}
	if (just_teleported) { s->replan = 1; return 1; }   /* (another receiver) */
	if (f->t_armed < 0)
	{
		float target[3], dt;
		int ready = d <= close_by;
		v_copy(target, entry->at);
		/* (a long drop is walked off from the ground at its takeoff, not from the air over it: come up by a jump that lands
		   past the takeoff, one armed in the air - Lockout's - went on in the drop's stall test, jumped at a run from a way
		   back and came down past the landing, in the pit. The time it takes still counts: with the time in the air left
		   out, the approach's own jump at a blocked takeoff - Foundation's middle - kept a bot at it for 29 s) */
		if (entry->kind == NAV_LONG_DROP && (at[2] - last_z > 0.03f || at[2] - last_z < -0.035f || at[2] > entry->at[2] + 0.3f)) ready = 0;
		if (entry->kind == NAV_CROUCH_JUMP)
		{	/* (not in h2r) a run-up: lined up behind the takeoff, then straight through it toward the landing - a jump from
			   an approach at an angle carries the bot off sideways (Zanzibar's, 5 of 5) */
			float ul = dist_xy(exit, entry->at), u0 = 0, u1 = 0, along, side;
			if (ul > 1e-3f) { u0 = (exit[0] - entry->at[0]) / ul; u1 = (exit[1] - entry->at[1]) / ul; }
			along = (at[0] - entry->at[0]) * u0 + (at[1] - entry->at[1]) * u1;
			side = fabsf((at[0] - entry->at[0]) * u1 - (at[1] - entry->at[1]) * u0);
			if (!f->t_lined)
			{	/* (room behind the takeoff, floor about level: else from where it comes, as h2r) */
				float q[3];
				q[0] = entry->at[0] - u0 * RUNUP; q[1] = entry->at[1] - u1 * RUNUP; q[2] = entry->at[2] + 0.3f;
				f->t_room = area_locate(q, 0.6f) >= 0;
				f->t_lined = f->t_room ? 1 : 2;
			}
			if (f->t_lined == 1 && (along < -RUNUP + 0.25f && side < 0.2f)
				&& (at[0] - f->t_prev[0]) * u0 + (at[1] - f->t_prev[1]) * u1 > -0.005f)   /* (not still going on past it, away: off a step at a run, Waterworks') */
			{
				f->t_lined = 2; f->t_best = 1e30f; f->t_progress = tick;
			}
			if (f->t_lined == 1)
			{	/* (on the way round to the line: going by the takeoff is no time to jump - away from the landing, Beavercreek's;
				   slowing to the line, so as to stop there and not run on past it) */
				float dl;
				target[0] = entry->at[0] - u0 * RUNUP; target[1] = entry->at[1] - u1 * RUNUP;
				ready = 0;
				dl = dist_xy(at, target);
				if (dl < 0.6f) s->pace = 0.3f + 0.7f * dl / 0.6f;
			}
			else
			{	/* (through it; at the takeoff, jumps once going its way at about the run-up's pace, not sideways - from an
				   approach at an angle with no room to line up, Midship's, the sideways way carries it off the ledge; a bot
				   in the air goes on much as it took off - or after half a second going its way. Going the wrong way - out
				   of a drop, Cyclotron's, Waterworks' - it goes round to the line again, twice at most) */
				float v0 = at[0] - f->t_prev[0], v1 = at[1] - f->t_prev[1], v_side = fabsf(v0 * u1 - v1 * u0), v_along = v0 * u0 + v1 * u1;
				float plan = cj_pace(f, entry, exit, 0) * 0.0736f;
				target[0] = entry->at[0] + u0 * 0.5f; target[1] = entry->at[1] + u1 * 0.5f;
				if (ready || (along > -0.05f && side < 0.35f))
				{
					if (f->t_at_line < 0) f->t_at_line = tick;
					ready = (v_side < 0.02f && v_along > plan * 0.6f) || (tick - f->t_at_line >= 15 && v_along > 0.01f);
					/* (up against the step's face at the takeoff, held there: a crouch jump from a stand goes 1.3 up, and the push
					   on toward the landing takes it over - Beavercreek's 0.8 steps up onto the bases' tops, with no room for a run-up) */
					if (!ready && tick - f->t_at_line >= 10 && along > -0.2f && fabsf(v_along) < 0.004f && v_side < 0.01f && exit[2] - entry->at[2] < 1.1f) ready = 1;
					if (!ready && tick - f->t_at_line >= 15 && f->t_room && f->t_relined < 2)
					{
						f->t_lined = 1; f->t_relined++; f->t_at_line = -1; f->t_best = 1e30f; f->t_progress = tick;
						target[0] = entry->at[0] - u0 * RUNUP; target[1] = entry->at[1] - u1 * RUNUP;
					}
				}
			}
		}
		f->t_prev[0] = at[0]; f->t_prev[1] = at[1];
		/* (a crouch jump goes from the ground at the takeoff: not in the air on the way there - a jump's leg comes down at
		   Ascension's, 0.06 to 0.08 a tick, and an armed bot in the air counts as jumped and falls off the edge, crouched;
		   walking up a slope is on the ground - Burial Mounds', 0.017 a tick, 0.33 over the takeoff) */
		if (ready && entry->kind == NAV_CROUCH_JUMP && (at[2] - last_z < -0.035f || at[2] - last_z > 0.04f || fabsf(at[2] - entry->at[2]) > 0.45f)) ready = 0;
		if (!ready)
		{
			dt = dist_xy(at, target);
			if (dt < f->t_best - 0.035f) { f->t_best = dt; f->t_progress = tick; }
			if (tick - f->t_progress > (entry->kind == NAV_CROUCH_JUMP ? 75 : 45)) { s->replan = 1; s->stuck = 1; return 1; }   /* (a run-up at a slow pace turns round slowly) */
			/* (not in h2r: blocked - a lip at the pad, Midship's lift; not on a crouch jump's run-up, where a slow pace turning
			   round is no block - and a jump there is a jump short of the takeoff, Cyclotron's) */
			s->jump = entry->kind != NAV_CROUCH_JUMP && tick - f->t_progress >= 20 && tick - f->t_progress < 23;
			toward(f->t_approach, at, target);
			s->dir[0] = f->t_approach[0]; s->dir[1] = f->t_approach[1];
			if (entry->kind == NAV_CROUCH_JUMP && f->t_lined == 2) s->pace = cj_pace(f, entry, exit, d);
			return 1;
		}
		f->t_armed = tick;
	}
	elapsed = tick - f->t_armed;
	switch (entry->kind)
	{
	case NAV_TELEPORTER:	/* walk into the trigger, not out of its far side */
		if (elapsed < 8) { s->dir[0] = f->t_approach[0]; s->dir[1] = f->t_approach[1]; }
		if (dist_xy(at, entry->at) > 2.0f) s->replan = 1;
		else if (elapsed >= 30) s->replan = s->stuck = 1;
		break;
	case NAV_LIFT:		/* stand on the pad, then (in the air, or carried) steer for the landing */
		if (at[2] > entry->at[2] + 1.0f && f->t_airborne < 0) f->t_airborne = tick;
		if (f->t_airborne < 0 ? elapsed >= 60 : elapsed >= 240) s->replan = s->stuck = 1;   /* (never carried: a lift that does not work) */
		/* (not in h2r) carried, then down and still on the mesh, anywhere: a lift can throw a bot well past its landing
		   (Colossus': 6 on and 3 higher) - on from there, not stuck */
		if (f->t_airborne >= 0 && tick - f->t_airborne >= 10 && fabsf(at[2] - last_z) < 0.005f && area_locate(at, 0.15f) >= 0)
		{	/* (down: on the landing's floor, near it - landed (Foundation's put a bot 1.5-2 to its side); elsewhere higher
			   than the pad, carried - on from there; back near the pad's height, out of the beam - failed) */
			if (fabsf(at[2] - exit[2]) < 0.5f && dist_xy(at, exit) < 3.0f) return 0;
			s->replan = 1; s->stuck = at[2] < entry->at[2] + 1.0f;
		}
		{
			int rising = at[2] - last_z > 0.003f;
			switch (lift_ride())
			{
			case 1:	/* ride: no steering while the beam lifts it; for the landing when up level with it, or no longer rising */
				if (at[2] >= exit[2] - 0.2f || (f->t_airborne >= 0 && !rising)) toward(s->dir, at, exit);
				else if (d > 0.5f && at[2] - entry->at[2] < 0.35f) toward(s->dir, at, exit);
				break;
			case 2:	/* beam: held over the pad while it rises, for the landing when nearly level with it or no longer rising */
				if (at[2] >= exit[2] - 0.4f || (f->t_airborne >= 0 && !rising)) toward(s->dir, at, exit);
				else if (d > 0.15f) toward(s->dir, at, entry->at);
				break;
			case 3:	/* jump in, then ride: the jump's own height on top of the beam's (Midship's tops out 1 short of its deck) */
				s->jump = elapsed < 3 && f->t_airborne < 0;
				if (at[2] >= exit[2] - 0.2f || (f->t_airborne >= 0 && !rising)) toward(s->dir, at, exit);
				break;
			case 4:	/* jump in, then h2r's */
				s->jump = elapsed < 3 && f->t_airborne < 0;
				if (fabsf(at[2] - entry->at[2]) > 0.35f || d > 0.5f) toward(s->dir, at, exit);
				break;
			default:	/* h2r: on the pad until lifted, then for the landing */
				if (fabsf(at[2] - entry->at[2]) > 0.35f || d > 0.5f) toward(s->dir, at, exit);
				break;
			}
		}
		break;
	case NAV_ELEVATOR:	/* the platform carries the rider: steer off when level with the landing */
		if (elapsed >= 360) s->replan = s->stuck = 1;
		if (fabsf(at[2] - exit[2]) < 0.55f) toward(s->dir, at, exit);
		break;
	case NAV_LONG_DROP:	/* walk off the ledge for the landing - slowly, so it comes down near it: off at a run it carries on 1.5
			   past, over the far side of a walkway (Lockout's, into the pit) */
		toward(s->dir, at, exit);
		if (at[2] > entry->at[2] - 0.3f) s->pace = 0.45f;
		if (drop_jump() && at[2] > entry->at[2] - 0.3f)
		{	/* (not in h2r, H2N_BOTS_DROPJUMP) not going on at the edge for 12 ticks: a low railing the walls do not have -
			   jumped, at a run (Foundation's, Zanzibar's: 50 of 54 long drops that failed never went over) */
			float de = dist_xy(at, exit);
			if (f->t_drop_at < f->t_armed || de < f->t_drop_best - 0.03f) { f->t_drop_best = de; f->t_drop_at = tick; }   /* (first: this drop's) */
			else if (tick - f->t_drop_at >= 12) { s->pace = 1; s->jump = (tick - f->t_drop_at) % 20 < 2; }
		}
		if (elapsed >= 60 && at[2] > entry->at[2] - 0.5f) s->replan = s->stuck = 1;   /* (still on the ledge) */
		else if (elapsed >= 150) s->replan = 1;                                         /* (came down elsewhere) */
		break;
	case NAV_CROUCH_JUMP:	/* jump, crouch in the air */
		toward(s->dir, at, exit);
		if (at[2] > entry->at[2] + 0.07f && f->t_airborne < 0) f->t_airborne = tick;
		if (f->t_airborne < 0) s->pace = cj_pace(f, entry, exit, 0);
		else if (cj_air() == 1 || cj_air() == 2)
		{	/* (over the landing, still going on: back) */
			float ul = dist_xy(exit, entry->at), u0 = 0, u1 = 0, along, v;
			if (ul > 1e-3f) { u0 = (exit[0] - entry->at[0]) / ul; u1 = (exit[1] - entry->at[1]) / ul; }
			along = (at[0] - entry->at[0]) * u0 + (at[1] - entry->at[1]) * u1;
			v = (at[0] - f->t_prev[0]) * u0 + (at[1] - f->t_prev[1]) * u1;
			if (along > ul - 0.1f && v > 0.01f) { s->dir[0] = -u0; s->dir[1] = -u1; }
		}
		else if (cj_air() >= 3)
		{	/* (in the air: the stick at the speed that comes down CJ_PAST beyond the landing as the flight ends - in the air
			   the stick moves a bot slowly, about 0.0012 a tick per tick, toward the speed it asks: at a full stick the
			   run-up's pace was lost, 0.035 to 0.06 a tick, Beavercreek's) */
			float ul = dist_xy(exit, entry->at), u0 = 0, u1 = 0, left, w0, w1, l;
			if (ul > 1e-3f) { u0 = (exit[0] - entry->at[0]) / ul; u1 = (exit[1] - entry->at[1]) / ul; }
			left = cj_flight(exit[2] - entry->at[2]) - (float)(tick - f->t_airborne);
			if (left < 2.0f) left = 2.0f;
			w0 = (exit[0] + u0 * cj_land(f, entry, exit) - at[0]) / left; w1 = (exit[1] + u1 * cj_land(f, entry, exit) - at[1]) / left;
			l = sqrtf(w0 * w0 + w1 * w1);
			if (l > 1e-4f) { s->dir[0] = w0 / l; s->dir[1] = w1 / l; s->pace = l / 0.072f; if (s->pace > 1) s->pace = 1; }
			else s->pace = 0;
		}
		f->t_prev[0] = at[0]; f->t_prev[1] = at[1];
		s->jump = elapsed < 6 && f->t_airborne < 0;
		s->crouch = f->t_airborne >= 0 && tick - f->t_airborne >= 2;
		if (elapsed >= 60) s->replan = s->stuck = 1;   /* (h2r 45: the flight alone is 35 to 39) */
		if (f->t_airborne >= 0 && tick - f->t_airborne >= 8 && fabsf(at[2] - last_z) < 0.005f && at[2] < exit[2] - 0.3f) s->replan = s->stuck = 1;   /* (came down short) */
		break;
	}
	return 1;
}
/* (not in h2r) a waypoint gone past - within a unit of it, beyond it along its leg - counts as reached: turning back for
   it after an overshoot (a running jump's landing) can take the bot off a narrow walkway */
static int passed(const nav_follower *f, const float *at, float d)
{
	const float *w = f->path[f->next].at, *prev;
	float u0, u1;
	if (d > 1.0f || f->next == 0) return 0;
	prev = f->path[f->next - 1].at;
	u0 = w[0] - prev[0]; u1 = w[1] - prev[1];
	return u0 * u0 + u1 * u1 > 1e-4f && (at[0] - w[0]) * u0 + (at[1] - w[1]) * u1 > 0 && fabsf(at[2] - w[2]) < 0.6f;
}
/* a traversal's end, for the drive's log */
static void transit_over(const nav_follower *f, const nav_waypoint *w, const float *at, long tick, nav_steer *s, int how)
{
	s->transit_end = how; s->transit_kind = w->kind;
	v_copy(s->transit_from, w->at); v_copy(s->transit_to, f->path[f->next + 1].at);
	s->transit_top = f->t_top - w->at[2]; s->transit_ticks = tick - f->t_start;
	(void)at;
}
/* a jump or drop leg's end, for the drive's log (walking legs are not logged) */
static void leg_over(const nav_follower *f, const nav_waypoint *w, long tick, nav_steer *s, int how)
{
	if ((w->kind != NAV_JUMP && w->kind != NAV_DROP) || f->next == 0) return;
	s->transit_end = how; s->transit_kind = w->kind;
	v_copy(s->transit_from, f->path[f->next - 1].at); v_copy(s->transit_to, w->at);
	s->transit_top = 0; s->transit_ticks = tick - f->leg_tick;
}
int bots_nav_jumping(const nav_follower *f, long tick)
{
	return f->jump_wp > 0 && f->jump_wp == f->next + 1 && f->next < f->count && f->path[f->next].kind == NAV_JUMP && tick - f->jump_tick < 45;
}
void bots_nav_steer(nav_follower *f, const float at[3], long tick, nav_steer *s)
{
	const nav_waypoint *w;
	float d, dir[2];
	memset(s, 0, sizeof(*s));
	/* (not in h2r) more than 2 on in a tick, not on a teleporter's traversal: a teleporter's trigger, bigger than its entry,
	   met on the way to it - Headlong's sends a bot on to the top before its waypoint, and the bot walked back for the
	   waypoint, off the top. Plan from where it is */
	if (!f->transit && f->last_tick && tick - f->last_tick <= 2 && dist3(at, f->last) > 2.0f)
	{
		v_copy(f->last, at); f->last_tick = tick;
		s->replan = 1;
		return;
	}
	v_copy(f->last, at); f->last_tick = tick;
	while (f->next < f->count)
	{
		w = &f->path[f->next];
		if (traversal(w->kind))
		{
			if (f->next + 1 >= f->count) { s->replan = 1; return; }
			if (transit_follow(f, w, f->path[f->next + 1].at, at, tick, s))
			{
				if (s->replan) transit_over(f, w, at, tick, s, s->stuck ? 3 : 2);
				return;
			}
			transit_over(f, w, at, tick, s, 1);
			f->transit = 0;
			f->next += 2;
		}
		else
		{
			d = dist_xy(w->at, at);
			if (w->at[2] - at[2] > FELL + d) { leg_over(f, w, tick, s, 3); s->replan = 1; return; }   /* (below it: fell off) */
			if (d > REACHED && !passed(f, at, d)) break;
			leg_over(f, w, tick, s, 1);
			f->next++;
		}
		f->best = 1e30f; f->best_tick = tick; f->unstick = 0; f->side_left = 0; f->best_at[0] = at[0]; f->best_at[1] = at[1]; f->leg_tick = tick;
	}
	if (f->next >= f->count) { s->replan = 1; return; }   /* (the route's end) */
	w = &f->path[f->next];
	d = dist_xy(w->at, at);
	if (d < f->best - 0.02f || dist_xy(f->best_at, at) > 0.6f)
	{	/* closer, or moving (not closer: coming back from an overshoot, going round) - not stuck */
		f->best = d; f->best_tick = tick; f->best_at[0] = at[0]; f->best_at[1] = at[1];
	}
	if (f->side_left > 0)
	{	/* (a step aside: round something the mesh does not have - scenery, a vehicle, another player) */
		f->side_left--;
		s->dir[0] = f->side_dir[0]; s->dir[1] = f->side_dir[1];
		s->look[0] = (w->at[0] - at[0]) / (d > 1e-6f ? d : 1e-6f); s->look[1] = (w->at[1] - at[1]) / (d > 1e-6f ? d : 1e-6f);
		s->pace = 1;
		if (!f->side_left) { f->best = d; f->best_tick = tick; f->best_at[0] = at[0]; f->best_at[1] = at[1]; }
		return;
	}
	if (tick - f->best_tick >= STUCK_TICKS)
	{	/* (not in h2r, which jumps then plans again) a jump, a step to the right, one to the left, then a new plan */
		f->best_tick = tick;
		switch (++f->unstick)
		{
		case 1: s->jump = 1; break;
		case 2: case 3:
		{
			float l0 = (w->at[0] - at[0]) / (d > 1e-6f ? d : 1e-6f), l1 = (w->at[1] - at[1]) / (d > 1e-6f ? d : 1e-6f), sign = f->unstick == 2 ? 1.0f : -1.0f;
			float side[2], q[3];
			side[0] = l1 * sign; side[1] = -l0 * sign;          /* (right, then left) */
			q[0] = at[0] + side[0] * 0.7f; q[1] = at[1] + side[1] * 0.7f; q[2] = at[2] + 0.3f;
			if (area_locate(q, 0.6f) >= 0)                      /* (floor there, about level: not off a ledge) */
			{
				f->side_dir[0] = side[0]; f->side_dir[1] = side[1];
				f->side_left = f->unstick == 2 ? 15 : 30;        /* (the left step goes back past where it started) */
			}
			break;
		}
		default: leg_over(f, w, tick, s, 3); s->replan = s->stuck = 1; return;
		}
	}
	/* a jump link: one press, near the landing (h2r) or as it leaves the takeoff (the waypoint before); h2r holds it
	   while near, which jumps again on landing short of the waypoint */
	if (w->kind == NAV_JUMP && f->jump_wp != f->next + 1 && (d < 1.0f || (f->next > 0 && dist_xy(f->path[f->next - 1].at, at) < 0.5f)))
	{
		f->jump_wp = f->next + 1;
		f->jump_left = 3;
		f->jump_tick = tick;
	}
	if (f->jump_left > 0 && f->jump_wp == f->next + 1) { s->jump = 1; f->jump_left--; }
	dir[0] = (w->at[0] - at[0]) / (d > 1e-6f ? d : 1e-6f);
	dir[1] = (w->at[1] - at[1]) / (d > 1e-6f ? d : 1e-6f);
	/* (not h2r's bend within LOOKAHEAD of a corner, which kinks where the waypoint changes) a walking leg: for the point
	   AHEAD along the route - a curve round each corner, inside it by less than the corner's clearance; a jump or a
	   drop's leg goes straight for its landing */
	if (w->kind == NAV_WALK && steer_ahead())
	{
		float p[2];
		route_ahead(f, at, AHEAD, p);
		if (!toward_xy(dir, at, p)) { dir[0] = (w->at[0] - at[0]) / (d > 1e-6f ? d : 1e-6f); dir[1] = (w->at[1] - at[1]) / (d > 1e-6f ? d : 1e-6f); }
	}
	else if (f->next + 1 < f->count && w->kind == NAV_WALK && f->path[f->next + 1].kind == NAV_WALK && d < LOOKAHEAD)
	{	/* (h2r's) nearing a corner with more walk after it: bend toward the next leg (never into a jump or a drop) */
		const float *n = f->path[f->next + 1].at;
		float dn = dist_xy(n, at), t = 0.5f * (1.0f - d / LOOKAHEAD), b0, b1, bl;
		if (dn < 1e-6f) dn = 1e-6f;
		b0 = dir[0] * (1 - t) + (n[0] - at[0]) / dn * t;
		b1 = dir[1] * (1 - t) + (n[1] - at[1]) / dn * t;
		bl = sqrtf(b0 * b0 + b1 * b1);
		if (bl > 1e-3f) { dir[0] = b0 / bl; dir[1] = b1 / bl; }
	}
	s->dir[0] = dir[0]; s->dir[1] = dir[1];
	/* where to look: further along (the eyes lead the feet into a turn) */
	{
		float p[2];
		route_ahead(f, at, LOOK_AHEAD, p);
		if (!toward_xy(s->look, at, p)) { s->look[0] = dir[0]; s->look[1] = dir[1]; }
	}
	s->pace = follower_pace(f, at);
}
/* ---- the links test: each jump, crouch jump, lift, teleporter, elevator and long drop taken on purpose ---- */
int bots_nav_links_of(unsigned mask, int *out, int max)
{
	int k, n = 0;
	if (!g_nav.loaded) return 0;
	for (k = 0; k < g_nav.nlinks && n < max; k++)
	{
		const nav_link *e = &g_nav.links[k];
		if (!(mask & (1u << e->kind)) || g_nav.areas[e->from].out || g_nav.areas[e->to].out || link_given_up(k)) continue;
		if (g_nav.fwd && (!g_nav.fwd[e->from] || !g_nav.bwd[e->to])) continue;   /* (off the core's way: no test of the link) */
		out[n++] = k;
	}
	return n;
}
int bots_nav_link_where(int link, float from[3], float to[3])
{
	const nav_link *e;
	if (!g_nav.loaded || link < 0 || link >= g_nav.nlinks) return -1;
	e = &g_nav.links[link];
	if (traversal(e->kind)) { v_copy(from, e->a); v_copy(to, e->b); }
	else { float pa[3], pb[3]; link_portal(e, pa, pb); v_mid(from, pa, pb); v_copy(to, g_nav.areas[e->to].c); }
	return e->kind;
}
/* the area a route from `from` starts on, as bots_nav_route goes: off the mesh, or on an area cut off from the core, the
   nearest area that reaches the core, lead the point on it (has_lead); -1 off the mesh beyond reach of any area */
static int route_start(const float from[3], float lead[3], int *has_lead)
{
	int start = area_locate(from, 1.0f);
	*has_lead = 0;
	if (start < 0 || (g_nav.bwd && !g_nav.bwd[start]))
	{
		int alt = g_nav.bwd ? area_nearest(from, SNAP, SNAP_UP, SNAP_DOWN, lead, g_nav.bwd) : -1;
		if (alt >= 0) { start = alt; *has_lead = 1; }
		else if (start < 0)
		{
			if ((start = area_nearest(from, SNAP, SNAP_UP, SNAP_DOWN, lead, NULL)) < 0) return -1;
			*has_lead = 1;
		}
	}
	return start;
}
/* (links test) the areas a bot at `from` has a route to now, as corridor() goes: no link given up, none from an area in the
   map into one out of it; their count, 0 off the mesh. A link given up for good (three failures) can shut off a part of the
   map - Beavercreek's bases' tops, behind their crouch jumps - and the links up there are then no bot's to try */
int bots_nav_reach_from(const float from[3])
{
	float lead[3];
	int has_lead, start, head = 0, tail = 0, confined;
	if (!g_nav.loaded) return 0;
	if (!g_nav.reach) { g_nav.reach = malloc(g_nav.nareas); g_nav.reach_queue = malloc(g_nav.nareas * sizeof(int)); }
	if (!g_nav.reach || !g_nav.reach_queue) return 0;
	memset(g_nav.reach, 0, g_nav.nareas);
	if ((start = route_start(from, lead, &has_lead)) < 0) return 0;
	confined = !g_nav.areas[start].out;
	g_nav.reach[start] = 1; g_nav.reach_queue[tail++] = start;
	while (head < tail)
	{
		int i = g_nav.reach_queue[head++], k;
		for (k = g_nav.out_first[i]; k < g_nav.out_first[i + 1]; k++)
		{
			int ei = g_nav.out_list[k], j = g_nav.links[ei].to;
			if (g_nav.reach[j] || (confined && g_nav.areas[j].out) || link_given_up(ei)) continue;
			g_nav.reach[j] = 1; g_nav.reach_queue[tail++] = j;
		}
	}
	return tail;
}
/* (after bots_nav_reach_from) the link can be taken from there: its start is reached, and it is not given up */
int bots_nav_link_reached(int link)
{
	return g_nav.loaded && g_nav.reach && link >= 0 && link < g_nav.nlinks && g_nav.reach[g_nav.links[link].from] && !link_given_up(link);
}
/* (after bots_nav_reach_from) p's area is reached */
int bots_nav_reached(const float p[3])
{
	int a = bots_nav_area(p);
	return g_nav.loaded && g_nav.reach && a >= 0 && a < g_nav.nareas && g_nav.reach[a];
}
int bots_nav_route_link(const float from[3], int link, nav_follower *f, long tick, float goal[3], const char **why)
{
	const nav_link *e;
	float lead[3], to[3];
	int start, n, k, has_lead = 0;
	const char *dummy;
	if (!why) why = &dummy;
	memset(f, 0, sizeof(*f));
	g_route_tick = tick;
	if (!g_nav.loaded || link < 0 || link >= g_nav.nlinks) { *why = "no such link"; return 0; }
	e = &g_nav.links[link];
	if ((start = route_start(from, lead, &has_lead)) < 0) { *why = "the bot is off the mesh"; return 0; }
	n = start == e->from ? 0 : corridor(start, e->from, NULL, 0, f->corridor, NAV_CORRIDOR_MAX - 1);
	if (n == -2) { *why = "the route is too long"; return 0; }
	if (n < 0) { *why = "no route to it"; return 0; }
	f->corridor[n++] = link; f->corridor_count = n;
	if (traversal(e->kind)) v_copy(to, e->b); else v_copy(to, g_nav.areas[e->to].c);
	if (has_lead)
	{
		emit(f, lead, lead[2] - from[2] > STEP ? NAV_JUMP : NAV_WALK);
		if (!funnel(f, lead, to)) { *why = "the route is too long"; return 0; }
	}
	else if (!funnel(f, from, to)) { *why = "the route is too long"; return 0; }
	if (traversal(e->kind) && (f->count == 0 || f->path[f->count - 1].kind != NAV_WALK || dist_xy(f->path[f->count - 1].at, to) > 1e-3f)) emit(f, to, NAV_WALK);
	dedup(f);
	for (k = 0, f->length = 0; k < f->count; k++) f->length += dist3(k ? f->path[k - 1].at : from, f->path[k].at);
	f->best = 1e30f; f->best_tick = tick; f->best_at[0] = from[0]; f->best_at[1] = from[1]; f->leg_tick = tick;
	v_copy(goal, to);
	return 1;
}
int bots_nav_transit_was(int link, const nav_steer *s)
{
	const nav_link *e;
	float pa[3], pb[3];
	if (!g_nav.loaded || link < 0 || link >= g_nav.nlinks || !s->transit_end) return 0;
	e = &g_nav.links[link];
	if (s->transit_kind != e->kind) return 0;
	if (traversal(e->kind)) return dist_xy(s->transit_from, e->a) < 0.6f && fabsf(s->transit_from[2] - e->a[2]) < 0.6f;
	link_portal(e, pa, pb);
	return seg_dist_xy(s->transit_from, pa, pb) < 0.6f && fabsf(s->transit_from[2] - pa[2]) < 1.0f;
}
int bots_nav_transit_link(const nav_follower *f, const nav_steer *s)
{
	int k;
	if (!g_nav.loaded || !s->transit_end) return -1;
	for (k = 0; k < f->corridor_count; k++) if (bots_nav_transit_was(f->corridor[k], s)) return f->corridor[k];
	return -1;
}

/* (not in h2r) the jumps and crouch jumps that take off on a lift's pad (within 1.2 of its middle, about level) are
   given up at once: the lift takes the bot up before it jumps - six on Colossus' middle lift, a bot thrown up and
   down there for 19 s. So are the long drops that land on one (within 0.8): the beam catches the bot on the way down
   and holds it, or carries it back up - Foundation's, onto both its lifts, failed every time */
static void nav_lift_pads(void)
{
	int k, j, n = 0, drops = 0;
	for (k = 0; k < g_nav.nlinks && g_nav.nfailed < FAILED_MAX; k++)
	{
		const nav_link *e = &g_nav.links[k];
		float at[3], pa[3], pb[3], reach = 1.2f;
		if (e->kind == NAV_LONG_DROP) { v_copy(at, e->b); reach = 0.8f; }
		else if (e->kind != NAV_JUMP && e->kind != NAV_CROUCH_JUMP) continue;
		else if (traversal(e->kind)) v_copy(at, e->a); else { link_portal(e, pa, pb); v_mid(at, pa, pb); }
		for (j = 0; j < g_nav.nlinks; j++)
		{
			const nav_link *l = &g_nav.links[j];
			if (l->kind == NAV_LIFT && dist_xy(l->a, at) < reach && fabsf(l->a[2] - at[2]) < 0.6f) break;
		}
		if (j == g_nav.nlinks) continue;
		g_nav.failed[g_nav.nfailed] = k; g_nav.failed_times[g_nav.nfailed] = fails_allowed(e->kind); g_nav.nfailed++;
		if (e->kind == NAV_LONG_DROP) drops++; else n++;
	}
	if (n) h2n_log("bots: nav: %s: %d jump(s) and crouch jump(s) off a lift's pad left out (the lift takes a bot up first)\n", g_nav.map, n);
	if (drops) h2n_log("bots: nav: %s: %d long drop(s) onto a lift's pad left out (its beam catches a bot on the way down)\n", g_nav.map, drops);
}

/* (phase 3) the long drops and crouch jumps past the game's own collision, once a map: what h2r's file lacks - scenery,
   machines, crates, the structure's instanced geometry - held a bot partway down a drop or short of a crouch jump's
   takeoff until it gave up after two or three tries (Foundation's, Cyclotron's, Zanzibar's); those with such a thing in
   the way are left out at once. A long drop: off the ledge at three heights, and the fall 0.5 out; a crouch jump: its
   run-up, 1.5 behind the takeoff, at two heights. A test switch (H2N_BOTS_NAV_GAMECHECK=1, bots_sense.c): it left out
   about two links that land for each one that fails */
int bots_nav_seg_clear(const float p[3], const float q[3]) { return !g_nav.loaded || seg_clear(p, q); }
int bots_nav_game_check(nav_blocked_fn blocked)
{
	int k, n = 0, tried = 0, shown = 0;
	char what[96];
	char part[48];
	if (!g_nav.loaded || g_nav.game_checked || !blocked) return 0;
	part[0] = 0;
	g_nav.game_checked = 1;
	for (k = 0; k < g_nav.nlinks && g_nav.nfailed < FAILED_MAX; k++)
	{
		const nav_link *e = &g_nav.links[k];
		float u[2], l, p0[3], p1[3], q[3];
		int hk, bad = 0;
		static const float k_heights[3] = { 0.3f, 0.6f, 1.0f };
		if ((e->kind != NAV_LONG_DROP && e->kind != NAV_CROUCH_JUMP) || link_given_up(k)) continue;
		u[0] = e->b[0] - e->a[0]; u[1] = e->b[1] - e->a[1]; l = sqrtf(u[0] * u[0] + u[1] * u[1]);
		if (l < 1e-3f) continue;
		u[0] /= l; u[1] /= l;
		tried++;
		if (e->kind == NAV_LONG_DROP)
		{	/* (the entry is 0.15 inside the ledge) */
			q[0] = e->a[0] + u[0] * 0.65f; q[1] = e->a[1] + u[1] * 0.65f; q[2] = e->a[2];
			for (hk = 0; hk < 3; hk++)
			{	/* (every height tried, for the log: which of them something is in the way at) */
				char here[96];
				p0[0] = e->a[0]; p0[1] = e->a[1]; p0[2] = e->a[2] + k_heights[hk];
				p1[0] = q[0]; p1[1] = q[1]; p1[2] = q[2] + k_heights[hk];
				if (blocked(p0, p1, here, sizeof(here)))
				{
					if (!bad) { memcpy(what, here, sizeof(what)); snprintf(part, sizeof(part), "off the ledge (at"); }
					snprintf(part + strlen(part), sizeof(part) - strlen(part), " +%.1f", k_heights[hk]);
					bad = 1;
				}
			}
			if (bad) snprintf(part + strlen(part), sizeof(part) - strlen(part), ")");
			/* (the fall: a bot walks off slowly and comes down about there - not the straight line to the landing, which
			   runs under the real fall's arc and met crates the fall goes over: 8 of Zanzibar's drops that land) */
			if (!bad) { p0[0] = q[0]; p0[1] = q[1]; p0[2] = e->a[2] + 0.3f; p1[0] = q[0]; p1[1] = q[1]; p1[2] = e->b[2] + 0.3f; if ((bad = blocked(p0, p1, what, sizeof(what)))) snprintf(part, sizeof(part), "on the way down"); }
		}
		else
			for (hk = 0; hk < 2 && !bad; hk++)
			{
				p0[0] = e->a[0] - u[0] * 1.5f; p0[1] = e->a[1] - u[1] * 1.5f; p0[2] = e->a[2] + k_heights[hk];
				p1[0] = e->a[0]; p1[1] = e->a[1]; p1[2] = e->a[2] + k_heights[hk];
				if ((bad = blocked(p0, p1, what, sizeof(what)))) snprintf(part, sizeof(part), "in the run-up (at +%.1f)", k_heights[hk]);
			}
		if (!bad) continue;
		g_nav.failed[g_nav.nfailed] = k; g_nav.failed_times[g_nav.nfailed] = fails_allowed(e->kind); g_nav.nfailed++;
		n++;
		if (shown++ < 40)
			h2n_log("bots: nav: %s: the %s %d at %.2f %.2f %.2f has %s in the way %s (the game's collision, not in the file) - left out\n", g_nav.map, k_kind_names[e->kind], k,
				e->a[0], e->a[1], e->a[2], what, part);
	}
	h2n_log("bots: nav: %s: %d long drops and crouch jumps checked against the game's collision: %d left out (something in the way the file lacks)\n", g_nav.map, tried, n);
	return n;
}

void bots_nav_route_text(const nav_follower *f, char *buf, int size)
{
	int k, at;
	at = snprintf(buf, size, "%d waypoints, %.1f wu:", f->count, f->length);
	for (k = 0; k < f->count && at < size - 40; k++)
		at += snprintf(buf + at, size - at, " %s%s %.1f %.1f %.1f", k ? "; " : "", k_kind_names[f->path[k].kind], f->path[k].at[0], f->path[k].at[1], f->path[k].at[2]);
	if (k < f->count && at < size - 4) snprintf(buf + at, size - at, " ...");
}
int bots_nav_stuck_link(const nav_follower *f, const float at[3])
{
	int area, k;
	if (f->next < f->count && traversal(f->path[f->next].kind))
	{	/* (on a traversal's way: its link, the corridor's of its kind nearest its entry - the bot may not be on its area) */
		const nav_waypoint *w = &f->path[f->next];
		int best = -1;
		float best_d = 1.0f;
		for (k = 0; k < f->corridor_count; k++)
		{
			const nav_link *e = &g_nav.links[f->corridor[k]];
			float d = dist3(e->a, w->at);
			if (e->kind == w->kind && d < best_d) { best_d = d; best = f->corridor[k]; }
		}
		if (best >= 0) return best;
	}
	if ((area = bots_nav_area(at)) < 0) return -1;
	for (k = 0; k < f->corridor_count; k++) if (g_nav.links[f->corridor[k]].from == area) return f->corridor[k];
	return -1;
}

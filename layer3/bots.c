/* bots.c - computer players in local multiplayer games: the bots in the game (phase 0: a bot joins, spawns and respawns).
 *
 * A bot is a player of a split screen multiplayer game whose machine is none of the console's: each bot is the one player
 * of a pretend machine of its own, so the game gives it no view, no HUD and no controller, and counts it in the scores,
 * the respawns and the game's rules as any other player (the design: OpenCE's port/linux/game/bots.c, Halo 2's game
 * options as the retail code reads them).
 *
 * Where the bots come in: a split screen game starts from the offline squad session, whose game start
 * (network_session_start_game, retail 0x6ec80) builds the game options from the session - the machines, the players -
 * checks them (session_options_are_valid, retail 0x138180) and calls main_change_map (retail 0x18e8b0). That call goes
 * through bots_change_map here: in a multiplayer game of this console alone it copies the options, adds the bots and
 * starts the map with the copy, which the game keeps (game_add_from_options, retail 0x137e40, makes each player from it).
 * A copy the game's own check refuses is not used: the game starts without bots, and the log says so.
 *
 * H2N_BOTS=<1..15> (0: none, the default) asks for them; game
 * version 1.0 only. The log has the bots added at each start and, while a game runs, each player's spawns and deaths
 * ("bots: tick T: player P (Bot 1) spawned") and a line every 10 seconds of who is in the game.
 *
 * Phase 1 (bots_control.c): each bot's controls each tick - move, look, jump, crouch, fire, melee, grenade, reload, switch
 * weapons - written as the player action the game applies.
 *
 * Automated tests: H2N_AUTOSTART=mp:<map> (pcopts.c) starts a local multiplayer game on that map from the main menu, and
 * the bots are added to its options here (h2n_bots_options); H2N_BOTS_KILL=<seconds> kills a bot every so many seconds,
 * each in turn, to see them respawn.
 *
 * Films (input.c): a multiplayer film keeps the options its game started with, bots and all, and the bots' actions in each
 * tick's state. So the calls below are redirected whether or not H2N_BOTS asks for bots, and they go by the bots the
 * running game's options list (bots_listed), not by how many this run added: a film with bots plays back with bots=0.
 *
 * The game options (s_session_options, 0x1118 bytes; network_session_records.h):
 *   +0x000 the game's type (1 campaign, 2 multiplayer, 3 the main menu)   +0x004 the simulation (1 local)
 *   +0x268 the machines' mask   +0x26c 16 machines' addresses, 6 bytes each
 *   +0x2cc the local machine is valid   +0x2cd the local machine's address
 *   +0x2d4 16 players of 0xe4 bytes: +0 active, +1 left the game, +2 the user on its machine (0..3), +4 its controller,
 *          +8 its machine's address, +0xe its identifier (12 bytes, unique, not zero), +0x1c its configuration (the name
 *          first, 16 wide characters)
 * The players while the game runs (retail 0x4e8c24, a data array; record pool layout in data_array.h: the size at +0x24,
 * the high water at +0x38, the data at +0x44, the bitmap at +0x48), each 0x21c bytes: +2 flags, +0x14 its machine's
 * address, +0x2c its unit (-1 when it has none), +0x44 its name (16 wide characters). */
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "h2n.h"

int h2n_env_int(const char *name, int otherwise);

#define BOTS_MAXIMUM 15
#define OPTIONS_SIZE 0x1118
#define OPT_TYPE 0x000
#define OPT_MACHINE_MASK 0x268
#define OPT_MACHINES 0x26c
#define OPT_LOCAL_VALID 0x2cc
#define OPT_LOCAL_MACHINE 0x2cd
#define OPT_PLAYERS 0x2d4
#define OPT_PLAYER_SIZE 0xe4
#define PLAYER_MACHINE 0x08
#define PLAYER_ID 0x0e
#define PLAYER_NAME 0x1c
#define PLAYER_TEAM (0x1c + 0x7c)         /* its configuration's team (s_player_settings_block +0x7c; the player's +0xc0 in the game) */
#define OPT_VARIANT_FLAGS (0x134 + 0x48)  /* the game variant's flags: bit 0 teams (s_game_variant +0x48) */

extern char game_session_start[] __asm__("?network_session_start_game@@YI_NPAVc_network_game_session@@_N@Z");
extern char game_change_map[] __asm__("?main_change_map@@YG_NPBUs_session_options@@@Z");
extern unsigned char __attribute__((stdcall)) game_options_valid(const unsigned char *options) __asm__("?session_options_are_valid@@YG_NPBUs_session_options@@@Z");
typedef unsigned char (__attribute__((stdcall)) *change_map_fn)(const unsigned char *options);
/* a player is connected (its flag at +2 bit 0, which spawning and the game's rules go by) while its machine is ready:
   players_update_connections (retail 0x14d2a0) asks simulation_machine_is_ready (retail 0x686e0) each tick, and that
   knows this machine and the network's peers only - a bot's pretend machine would never be ready, the bots never
   spawn and the game soon ends as if they had all quit */
extern char game_update_connections[] __asm__("?players_update_connections@@YIXXZ");
extern unsigned char __attribute__((fastcall)) game_machine_ready(const unsigned char *address) __asm__("?simulation_machine_is_ready@@YI_NPBUs_machine_address@@@Z");
/* a game of a session (split screen from the squad lobby) keeps its machines and players in step with the session's
   members, which have no bots: each tick update (simulation_world_fill_tick_update, retail 0x69260) can carry the
   session's machine list, which simulation_apply_tick_update (retail 0x683a0) hands to players_set_machines (retail
   0x14c630) - every player whose machine is not in it leaves the game - and the session watcher's "left" (0) and
   "removed" (2) player updates for the players the session does not have (simulation_watcher_collect_player_updates,
   retail 0x83610). Those three calls go through bots.c: the bots' machines are added to the list, a bot's leave or
   removal is left out. */
extern char game_apply_tick_update[] __asm__("?simulation_apply_tick_update@@YGXPAE@Z");
extern void __attribute__((fastcall)) game_set_machines(DWORD mask, const unsigned char *addresses) __asm__("?players_set_machines@@YIXKPBUs_machine_address@@@Z");
extern unsigned char __attribute__((fastcall)) game_player_leave(const unsigned char *identity) __asm__("?simulation_player_leave_if_present@@YI_NPBUs_simulation_player_identity@@@Z");
extern unsigned char __attribute__((fastcall)) game_player_remove(const unsigned char *identity) __asm__("?simulation_player_remove_if_left@@YI_NPBUs_simulation_player_identity@@@Z");
/* (the respawn test) an object killed by the globals' default damage, as a kill volume kills (damage.cpp, retail 0xdbfb0) */
extern void __attribute__((fastcall)) game_kill(long object, const void *owner, unsigned char a, unsigned char b, unsigned char c) __asm__("?damage_apply_default_kill@@YIXJPBUs_damage_owner@@_N11@Z");

static int g_wanted = -1;                          /* H2N_BOTS */
static int g_ready;                                /* the game's calls found: bots can join (1.0 only) */
static long g_kill_every;                          /* H2N_BOTS_KILL (seconds) as ticks: 0 none */
static unsigned char g_options[OPTIONS_SIZE];      /* (the copy the game started with: it keeps reading it while loading) */

/* a bot's pretend machine: a locally administered address no network card has */
static void bot_machine(unsigned char address[6], int bot) { address[0] = 0x02; address[1] = 'B'; address[2] = 'O'; address[3] = 'T'; address[4] = 0; address[5] = (unsigned char)(bot + 1); }
static int is_bot_machine(const unsigned char *address) { return address[0] == 0x02 && address[1] == 'B' && address[2] == 'O' && address[3] == 'T'; }
/* a bot's 12-byte identifier, as bots_add makes it */
static void bot_key(unsigned char key[12], int bot) { int k; for (k = 0; k < 12; k++) key[k] = (unsigned char)(0xb0 ^ (k * 37) ^ (bot + 1)); }
static int is_bot_key(const unsigned char *key)
{
	unsigned char want[12];
	int bot = (key[0] ^ 0xb0) - 1;
	if (bot < 0 || bot >= BOTS_MAXIMUM) return 0;
	bot_key(want, bot);
	return !memcmp(key, want, 12);
}

/* the bots added to a copy of the options: 0 if this game takes none */
static int bots_add(unsigned char *o, int wanted)
{
	unsigned mask = *(unsigned *)(o + OPT_MACHINE_MASK);
	unsigned char *first = NULL;
	int players = 0, machines = 0, added = 0, i, teams, team, on_team[2] = { 0, 0 };
	unsigned used = 0;
	if (*(long *)(o + OPT_TYPE) != 2 || !o[OPT_LOCAL_VALID]) return 0;
	for (i = 0; i < 16; i++) if (mask & (1u << i)) machines++;
	for (i = 0; i < 16; i++)
	{
		unsigned char *p = o + OPT_PLAYERS + i * OPT_PLAYER_SIZE;
		if (!p[0]) continue;
		players++;
		if (memcmp(p + PLAYER_MACHINE, o + OPT_LOCAL_MACHINE, 6)) { h2n_log("bots: none - player %d is on another machine (a system link or Live game)\n", i); return 0; }
		if (!first) first = p;
	}
	if (!first || machines != 1) { h2n_log("bots: none - %d player(s) on %d machine(s): not a game of this console alone\n", players, machines); return 0; }
	teams = (o[OPT_VARIANT_FLAGS] & 1) != 0;
	for (i = 0; i < 16; i++)
	{
		unsigned char *p = o + OPT_PLAYERS + i * OPT_PLAYER_SIZE;
		signed char team = (signed char)p[PLAYER_TEAM];
		if (!p[0]) continue;
		if (team >= 0 && team < 16) { used |= 1u << team; if (team < 2) on_team[(int)team]++; }
		h2n_log("bots: player %d is on team %d (%s game)\n", i, team, teams ? "a team" : "a free for all");
	}
	for (i = 0; i < 16 && added < wanted && players < 16; i++)
	{
		unsigned char *p = o + OPT_PLAYERS + i * OPT_PLAYER_SIZE, address[6];
		wchar_t name[16];
		int m;
		if (p[0]) continue;
		for (m = 0; m < 16 && (mask & (1u << m)); m++) {}
		if (m == 16) break;
		bot_machine(address, added);
		mask |= 1u << m;
		memcpy(o + OPT_MACHINES + m * 6, address, 6);
		memcpy(p, first, OPT_PLAYER_SIZE);                 /* (a signed in player's record: its configuration is one the game takes) */
		p[1] = 0;                                           /* (in the game) */
		*(short *)(p + 2) = 0;                              /* (its machine's first user) */
		memcpy(p + PLAYER_MACHINE, address, 6);
		bot_key(p + PLAYER_ID, added);                        /* (unique, not zero) */
		memset(name, 0, sizeof(name));
		_snwprintf(name, 15, L"Bot %d", added + 1);
		memcpy(p + PLAYER_NAME, name, sizeof(name));
		/* its team: the players still in play are counted by team, also in a free for all (game_engine_count_teams_still_in_play,
		   retail 0x158c00), so a bot on its copied player's team would be no side of its own and the round would end at once
		   with one side left (game_engine_check_round_survivors, retail 0x15ba20): in a free for all a team no one has, in a
		   team game the first two teams evened out */
		if (teams) team = on_team[1] < on_team[0] ? 1 : 0;
		else for (team = 0; team < 15 && (used & (1u << team)); team++) {}
		p[PLAYER_TEAM] = (unsigned char)team;
		used |= 1u << team;
		if (team < 2) on_team[team]++;
		players++;
		added++;
	}
	*(unsigned *)(o + OPT_MACHINE_MASK) = mask;
	return added;
}

/* network_session_start_game's call of main_change_map */
static unsigned char __attribute__((stdcall)) bots_change_map(const unsigned char *options)
{
	if (options) h2n_log("bots: a game starts from the session: type %ld (2 multiplayer), simulation %d, network %d, machines %#x\n",
		*(const long *)(options + OPT_TYPE), options[4], options[5], *(const unsigned *)(options + OPT_MACHINE_MASK));
	if (options && g_wanted > 0)
	{
		int added;
		memcpy(g_options, options, OPTIONS_SIZE);
		added = bots_add(g_options, g_wanted);
		if (added > 0 && game_options_valid(g_options))
		{
			h2n_log("bots: %d bot(s) added to the game (the options' check takes them): %s\n", added, (const char *)g_options + 0x1c);
			return ((change_map_fn)(void *)game_change_map)(g_options);
		}
		if (added > 0) h2n_log("bots: WARNING: the game's check of its options refused the %d bot(s) - started without them\n", added);
	}
	return ((change_map_fn)(void *)game_change_map)(options);
}

/* players_update_connections' call of simulation_machine_is_ready: a bot's machine is always ready */
static unsigned char __attribute__((fastcall)) bots_machine_ready(const unsigned char *address)
{
	if (address && is_bot_machine(address)) return 1;
	return game_machine_ready(address);
}

/* the bots' machines in the options the running multiplayer game started with (the game globals g_4e6948 keep a copy at
   +8: the game's type there at +8, its players at +8 +0x2d4): how many; 0 when the game is not multiplayer */
static int bots_listed(unsigned char machines[16][6])
{
	unsigned char *view = *(unsigned char **)0x4e6948u, *o;
	int i, n = 0;
	if (!view || *(long *)(view + 8) != 2) return 0;
	o = view + 8;
	for (i = 0; i < 16; i++)
	{
		const unsigned char *p = o + OPT_PLAYERS + i * OPT_PLAYER_SIZE;
		if (!p[0] || !is_bot_machine(p + PLAYER_MACHINE)) continue;
		if (machines) memcpy(machines[n], p + PLAYER_MACHINE, 6);
		n++;
	}
	return n;
}
/* a multiplayer game with bots running */
static int bots_in_game(void) { return bots_listed(NULL) > 0; }
/* simulation_apply_tick_update's call of players_set_machines: the bots' machines kept in the list */
static void __attribute__((fastcall)) bots_set_machines(DWORD mask, const unsigned char *addresses)
{
	static unsigned char list[16 * 6];
	static int said;
	unsigned char bots[16][6];
	int b, m, added = 0, count = addresses ? bots_listed(bots) : 0;
	if (!count) { game_set_machines(mask, addresses); return; }
	memcpy(list, addresses, sizeof(list));
	for (b = 0; b < count; b++)
	{
		const unsigned char *address = bots[b];
		for (m = 0; m < 16 && !((mask & (1u << m)) && !memcmp(list + m * 6, address, 6)); m++) {}
		if (m < 16) continue;                                     /* (already there) */
		for (m = 0; m < 16 && (mask & (1u << m)); m++) {}
		if (m == 16) break;
		memcpy(list + m * 6, address, 6);
		mask |= 1u << m;
		added++;
	}
	if (added && said++ < 10) h2n_log("bots: the session's machine list changed: the %d bot machine(s) kept in it (machines %#lx)\n", added, (unsigned long)mask);
	game_set_machines(mask, list);
}
/* simulation_apply_tick_update's calls for the session's "left" and "removed" players: none for a bot */
static unsigned char __attribute__((fastcall)) bots_player_leave(const unsigned char *identity)
{
	static int said;
	if (identity && bots_in_game() && is_bot_key(identity + 4))
	{
		if (said++ < 20) h2n_log("bots: the session says player %ld (a bot, not one of its members) left - left out\n", *(const long *)identity);
		return 0;
	}
	return game_player_leave(identity);
}
static unsigned char __attribute__((fastcall)) bots_player_remove(const unsigned char *identity)
{
	if (identity && bots_in_game() && is_bot_key(identity + 4)) return 0;
	return game_player_remove(identity);
}

/* (pcopts.c, H2N_AUTOSTART=mp:<map>) the bots added to options the autostart built, in place: the number added, 0 when
   none (none asked for, or the game's own check refuses them: then the options are as they were) */
int __cdecl h2n_bots_options(unsigned char *options)
{
	static unsigned char was[OPTIONS_SIZE];
	int added;
	if (g_wanted <= 0 || !options) return 0;
	memcpy(was, options, OPTIONS_SIZE);
	added = bots_add(options, g_wanted);
	if (added > 0 && !game_options_valid(options))
	{
		h2n_log("bots: WARNING: the game's check of its options refused the %d bot(s) - started without them\n", added);
		memcpy(options, was, OPTIONS_SIZE);
		return 0;
	}
	if (added > 0) h2n_log("bots: %d bot(s) added to the autostarted game (the options' check takes them): %s\n", added, (const char *)options + 0x1c);
	return added;
}

static int redirect(BYTE *from, unsigned span, void *callee, void *to)
{
	BYTE *at;
	DWORD was;
	int found = 0;
	VirtualProtect(from, span, PAGE_EXECUTE_READWRITE, &was);
	for (at = from; at + 5 <= from + span; at++)
		if (at[0] == 0xE8 && at + 5 + *(long *)(at + 1) == (BYTE *)callee) { *(long *)(at + 1) = (long)((BYTE *)to - (at + 5)); found = 1; break; }
	VirtualProtect(from, span, was, &was);
	FlushInstructionCache(GetCurrentProcess(), from, span);
	return found;
}

void h2n_bots_install(void)
{
	g_wanted = h2n_env_int("H2N_BOTS", 0);
	if (g_wanted < 0) g_wanted = 0;
	if (g_wanted > BOTS_MAXIMUM) g_wanted = BOTS_MAXIMUM;
	g_kill_every = h2n_env_int("H2N_BOTS_KILL", 0) * 30L;
	if (h2n_v15) { if (g_wanted) h2n_log("bots: H2N_BOTS is for game version 1.0 only\n"); g_wanted = 0; return; }
	if (!redirect((BYTE *)game_session_start, 0x400, game_change_map, (void *)bots_change_map))
	{ h2n_log("bots: WARNING: main_change_map's call not found in network_session_start_game - no bots\n"); g_wanted = 0; return; }
	if (!redirect((BYTE *)game_update_connections, 0x200, (void *)game_machine_ready, (void *)bots_machine_ready))
	{ h2n_log("bots: WARNING: simulation_machine_is_ready's call not found in players_update_connections - no bots\n"); g_wanted = 0; return; }
	g_ready = 1;
	if (!redirect((BYTE *)game_apply_tick_update, 0x300, (void *)game_set_machines, (void *)bots_set_machines) ||
		!redirect((BYTE *)game_apply_tick_update, 0x300, (void *)game_player_leave, (void *)bots_player_leave) ||
		!redirect((BYTE *)game_apply_tick_update, 0x300, (void *)game_player_remove, (void *)bots_player_remove))
		h2n_log("bots: WARNING: a call not found in simulation_apply_tick_update - bots may leave a session's game\n");
	if (g_wanted) h2n_log("bots: %d bot(s) will join each split screen multiplayer game (H2N_BOTS)\n", g_wanted);
	else h2n_log("bots: none join new games (H2N_BOTS / settings.ini bots=0); a film's bots still play\n");
	{ void h2n_bots_control_install(void); h2n_bots_control_install(); }   /* (bots_control.c) their controls each tick */
}

/* (pcopts.c, the Bots page of a split screen custom game) how many bots join each new game: -1 when bots cannot be had
   (game version 1.5, or the game's calls not found); and a new number, taken from the next game */
int __cdecl h2n_bots_wanted(void) { return g_ready ? g_wanted : -1; }
void __cdecl h2n_bots_set_wanted(int n)
{
	if (!g_ready) return;
	if (n < 0) n = 0;
	if (n > BOTS_MAXIMUM) n = BOTS_MAXIMUM;
	if (n != g_wanted) h2n_log("bots: %d bot(s) will join each new split screen multiplayer game (the Bots page)\n", n);
	g_wanted = n;
}

/* (bots_control.c) a multiplayer game with bots is running; a player (its datum in the players' array) is a bot; a call
   redirected */
int h2n_bots_running(void) { return bots_in_game(); }
int h2n_bots_is_bot_player(const unsigned char *player) { return player && is_bot_machine(player + 0x14); }
int h2n_bots_redirect(BYTE *from, unsigned span, void *callee, void *to) { return redirect(from, span, callee, to); }

/* ---- (each tick) who is in the game: the spawns and deaths, and a line every 10 seconds ---- */
static void player_name(const unsigned char *player, char *out, int size)
{
	const wchar_t *w = (const wchar_t *)(player + 0x44);
	int i;
	for (i = 0; i < 16 && i < size - 1 && w[i]; i++) out[i] = w[i] < 128 ? (char)w[i] : '?';
	out[i] = 0;
}
void __cdecl h2n_bots_tick(void)
{
	static long last_unit[16];
	static int seen[16], left[16], last_tick = -1;
	unsigned char *pool, *data, *player;
	DWORD *bitmap, time;
	long high, size, i, tick;
	char name[17];
	if (!bots_in_game()) return;
	pool = *(unsigned char **)0x4e8c24u;
	time = *(DWORD *)0x510C54u;
	if (!pool || !time) return;
	tick = *(long *)(time + 8);
	size = *(long *)(pool + 0x24); high = *(long *)(pool + 0x38);
	data = *(unsigned char **)(pool + 0x44); bitmap = *(DWORD **)(pool + 0x48);
	if (!data || !bitmap || high > 16) return;
	if (tick < last_tick) { memset(seen, 0, sizeof(seen)); memset(left, 0, sizeof(left)); }  /* (a new game) */
	last_tick = tick;
	for (i = 0; i < 16; i++)
	{
		long unit;
		if (i >= high || !(bitmap[i >> 5] & (1u << (i & 31)))) { if (seen[i]) { h2n_log("bots: tick %ld: player %ld left the game\n", tick, i); seen[i] = 0; } continue; }
		player = data + size * i;
		unit = *(long *)(player + 0x2c);
		player_name(player, name, sizeof(name));
		if (seen[i] && !left[i] && (*(unsigned short *)(player + 2) & 2)) { h2n_log("bots: tick %ld: player %ld (%s) left the game (its flag; machine taken away?)\n", tick, i, name); left[i] = 1; }
		if (!seen[i]) { left[i] = 0; h2n_log("bots: tick %ld: player %ld (%s%s) in the game, team %d\n", tick, i, name, is_bot_machine(player + 0x14) ? ", a bot" : "", (int)(signed char)player[0xc0]); seen[i] = 1; last_unit[i] = -1; }
		if (unit != last_unit[i])
		{
			if (unit != -1 && last_unit[i] == -1) h2n_log("bots: tick %ld: player %ld (%s) spawned\n", tick, i, name);
			else if (unit == -1) h2n_log("bots: tick %ld: player %ld (%s) has no unit (died)\n", tick, i, name);
			last_unit[i] = unit;
		}
	}
	{
		/* (a trace, while phase 0 is checked) the game's end: the options' finish flag and countdown (g_4e6948 +0x1128,
		   +0x112c), the multiplayer round state (g_4e9ae8 +0x6c, +0x6e, the round countdown +0xc00, +0xc04, +0xc08);
		   a line when any changes */
		static long was[8] = { -99, -99, -99, -99, -99, -99, -99, -99 };
		unsigned char *view = *(unsigned char **)0x4e6948u, *mp = *(unsigned char **)0x4e9ae8u;
		long now[8];
		memset(now, 0, sizeof(now));
		if (view) { now[0] = view[0x1128]; now[1] = *(long *)(view + 0x112c); now[2] = view[0x1120]; }
		if (mp) { now[3] = *(short *)(mp + 0x6c); now[4] = *(unsigned short *)(mp + 0x6e); now[5] = *(long *)(mp + 0xc00); now[6] = *(long *)(mp + 0xc04); now[7] = mp[0xc08]; }
		if (memcmp(now, was, sizeof(now)) && (now[0] != was[0] || now[2] != was[2] || now[3] != was[3] || now[4] != was[4] || now[6] != was[6] || now[7] != was[7] || tick % 30 == 0))
			h2n_log("bots: tick %ld: game finishing %ld (ticks left %ld) flag1120 %ld; round state %ld round %ld countdown %ld c04 %ld c08 %ld\n",
				tick, now[0], now[1], now[2], now[3], now[4], now[5], now[6], now[7]);
		memcpy(was, now, sizeof(was));
	}
	if (g_kill_every > 0 && tick > 0 && tick % g_kill_every == 0)  /* (a test of the respawns: a bot killed every H2N_BOTS_KILL seconds, each in turn) */
	{
		static long next;
		long k;
		for (k = 0; k < 16; k++)
		{
			long p = (next + k) % 16, unit;
			if (p >= high || !(bitmap[p >> 5] & (1u << (p & 31))) || !is_bot_machine(data + size * p + 0x14)) continue;
			if ((unit = *(long *)(data + size * p + 0x2c)) == -1) continue;
			player_name(data + size * p, name, sizeof(name));
			h2n_log("bots: tick %ld: test: killing player %ld (%s), unit %#lx (H2N_BOTS_KILL)\n", tick, p, name, unit);
			game_kill(unit, NULL, 0, 0, 0);
			next = p + 1;
			break;
		}
	}
	if (tick % 300 == 0)
	{
		int in = 0, bots = 0, at = 0;
		char where[400];
		unsigned char *objects = *(unsigned char **)0x4e0300u, *odata = objects ? *(unsigned char **)(objects + 0x44) : NULL;
		where[0] = 0;
		for (i = 0; i < high && i < 16; i++)
		{
			long unit;
			const unsigned char *object;
			if (!(bitmap[i >> 5] & (1u << (i & 31)))) continue;
			in++;
			if (is_bot_machine(data + size * i + 0x14)) bots++;
			/* (where each player is: a replay's lines match its recording's when the players and bots played back the same) */
			unit = *(long *)(data + size * i + 0x2c);
			object = unit != -1 && odata ? *(unsigned char **)(odata + (unit & 0xffff) * 12 + 8) : NULL;
			if (object && at < (int)sizeof(where) - 48)
			{
				const float *p = (const float *)(object + 0x64);
				at += snprintf(where + at, sizeof(where) - at, "; player %ld at %.3f %.3f %.3f", i, p[0], p[1], p[2]);
			}
		}
		h2n_log("bots: tick %ld: %d player(s) in the game, %d of them bots%s\n", tick, in, bots, where);
	}
}

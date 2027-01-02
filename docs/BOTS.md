# Bots

Computer players in split screen multiplayer games. Each bot is a player on a pretend machine of its own, given
controller input every tick as a human player is.

- Phase 0 (joining) and phase 1 (controls) are in `layer3/bots.c` and `layer3/bots_control.c`.
- Phase 2 (navigation) is in `layer3/bots_nav.c`.
- Phase 3 (perception: seeing, hearing, the motion tracker, weapons lying about) is in `layer3/bots_sense.c`.
- Phase 4 (fighting: aiming, firing, blows, grenades, moving in a fight, hunting) is in `layer3/bots_fight.c`.
- The objective games (Capture the Flag, Oddball, King of the Hill, Territories, Assault, Juggernaut) are in
  `layer3/bots_goal.c`.
- Phase 5 (vehicles: getting in and out, driving, a driver's gun, turning a vehicle back over, a teammate's gun or
  passenger's seat, turrets, and fighting vehicles: dodging, boarding, the rocket's lock, circling for a crew) is in
  `layer3/bots_vehicle.c`, and the routes a vehicle fits are in `layer3/bots_nav.c`.

## Playing with bots

- **To start:** run `launcher\bots_test.cmd [count] [skill]`, then start Split Screen and a game on any of the 12 maps.
  Left out, the count and skill are the ones last chosen on the Bots page (below), kept in `settings.ini` as `bots=N`
  (0-15) and `bots_skill=easy|normal|heroic|legendary`. `H2N_BOTS` and `H2N_BOTS_SKILL` win over `settings.ini` at start.
- **The Bots item:** the lobby's Game Setup (Split Screen: Custom Game Setup) has a fifth item, **Bots...**, under Quick
  Options. Its right side reads "BOTS:" with the count and skill chosen ("5 Bots, Heroic" or "None"). It opens the Bots
  page, the game's own options screen with two rows: **Number of Bots** (None, 1 Bot to 15 Bots) and **Bot Skill** (Easy,
  Normal, Heroic, Legendary). A choice is written to `settings.ini` and taken by the next game; a game already under way
  keeps the bots it has. B goes back to Custom Game Setup. The item is there only in a split screen custom game (not
  System Link or Live, where bots are not added) and only on 1.0 (the bots' hooks are not on 1.5). The two rows are not
  in PC Options.
- **How the item is hooked** (`layer3/pcopts.c`, the section before "at start"; no decomp changes): vtable slots of
  `c_squad_settings_screen` (v18 adds a record with id 10 to its list at +0x610 and takes the list's item handler at
  list+0x408; v3 writes the right side's texts: (6,3) the name, (6,2) the description, (6,4) the value, and bitmap
  (8,4) the Slayer figure), `c_squad_setting_list` (v20 writes "Bots..." on the item) and
  `c_variant_category_options_screen` (get_load_proc and v18, for the Bots page: category `BOTS`, the rows OPT_BOTS and
  OPT_BOTSKILL, its header (6,0), (6,3), (6,2)). The page is opened as the game opens a session's variant category
  (channel 3, window 4), so screens replace each other: a choice re-opens the page, B re-opens Custom Game Setup.
  `bots.c` h2n_bots_wanted / h2n_bots_set_wanted and `bots_sense.c` bots_sense_set_skill take the choice.
- **Without a navigation file** for the map, the bots wander as in phase 1.
- **What a bot does:** it goes from goal to goal (a player start, a weapon spawn or any area of the map) without
  stopping. Its view leads its feet into turns.
- **Getting unstuck:** a stuck bot jumps, then steps right, then left, then plans again.
- **Links that keep failing:** a lift, teleporter, elevator or long drop that fails twice on a map is given up for that
  map; a jump, drop or crouch jump after three fails. A bot that falls off a jump or drop goes another way to the same
  goal. Jumps and crouch jumps that take off on a lift's pad are given up at load: the lift takes the bot up first.
  So are long drops that land on one: its beam catches the bot on the way down.
- **Blocked spots:** a spot where a bot gets stuck walking, with no other player next to it, costs routes 25 more for 90
  seconds. It is something the mesh does not have, such as Zanzibar's gate, a vehicle or scenery. The cost doubles each
  time a bot is stuck there again, up to 400, and a new spot within 3 units of live ones starts one doubling above
  them, so a whole closed gate soon costs more than the way round. Routes go round it when they can, and through it when
  there is no other way, so a spot next to a bot never shuts it in.
- **Crouch jumps:** the bot lines up behind the takeoff and runs up at a pace worked out from the jump. It takes off
  only from the ground, going the jump's way at about that pace (else it goes round to the line again), and steers in
  the air to come down on the landing: beyond it where the floor goes on, in the middle of a shallow ledge's top. A bot
  in the air keeps most of the speed it took off with (the stick changes it by about 0.0012 a tick per tick), and a
  crouch jump's flight is about 38 ticks, so one at a run carries a bot about 2.6 units, off a narrow ledge's far side.
  Held against the step's face at the takeoff with no room for a run-up (Beavercreek's steps onto the bases' tops), it
  crouch jumps from a stand: that goes 1.3 up.
- **Long drops:** the bot walks off the edge slowly, so as to come down near the landing. Stopped at the edge (a low
  railing the mesh's walls do not have), it jumps it. It starts the drop only from the ground at the takeoff: a bot
  that comes up by a jump and lands past the takeoff walks back to it first.
- **Ledges:** a strip of the mesh under 0.35 units across and at least 0.6 long, with a drop off it and no floor beside
  it along its length, is a ledge: a curb or the top of a low wall beside a drop (Lockout has 49, along its middle pit
  and the slot between its floors). Going onto one costs a route 6 more, and its way along it twice its length, so
  routes keep to the floor beside them, and onto one only when it is the way. Roaming picks no goal on one.
- **Passing:** a bot walking into another player steps to its right to pass, only where there is floor to its right
  and ahead; on a narrow way (a bridge) it keeps in line.
- **Teleporters:** a teleporter's trigger is bigger than its entry point. A bot sent on before it gets there (more than
  2 units in a tick) plans again from where it came out.
- **Off the mesh:** a bot that has been more than 3 units from any area for 3 seconds (a fall into a corner the mesh
  does not have) wanders, as without a mesh, for up to 20 seconds, until a route is found again.

## What a bot perceives (phase 3)

Nothing here reads what a player could not know: each sense is the one a player has, with a player's limits.

- **Sight.** A bot sees an enemy when a line from its eye reaches the enemy's chest, head or legs, through the game's own
  line test (`collision_trace_line`) with what stops an explosion's damage: the structure, its instanced geometry,
  vehicles, scenery, machines and crates. The enemy must also be in view and in reach:
  - the view is 40 degrees off where the bot looks (the corner of Halo 2's 70 degree, 4:3 view);
  - the reach is 25, 35, 45 or 55 units by skill in the middle 15 degrees, falling to 0.4 of that at the view's edge;
    0.75 of it for a crouched enemy; an enemy in active camouflage only close up (1.5 to 3 units, twice that moving)
    unless it fires or its shield is down;
  - anyone within 3 units is noticed wherever the bot looks.
- **Reaction.** A bot turns to an enemy it sees after its skill's reaction time (OpenCE's: 0.75, 0.45, 0.30 or 0.18 s,
  times 0.85 to 1.35, never the same twice), half that for one it saw a moment ago, heard or had on its tracker there. It
  turns at most 8, 13, 20 or 30 degrees a tick by skill.
- **Hearing.** An enemy's shot within 30 units turns the bot's eyes that way for half a second, after its reaction time.
- **The motion tracker** (when the game variant has it on): the enemies within its range (8 units) moving faster than
  its threshold (0.94 units a second; not crouched) or firing, as the HUD's. A dot has no height and no name, rounded to
  half a unit; a new one gets a glance, read once each reaction time.
- **Hurt.** When its shield or body falls with no enemy in sight, the bot turns to who shot it: the enemy that fired last
  with a line to it, as a player turns to the HUD's damage arrow.
- **Memory.** Each bot keeps, for each player, when it came into sight, when it was last seen, when it was noticed and
  where. It keeps looking where an enemy went out of sight for 1.5 seconds. Each spawn starts its memory again.
- **Where it looks.** Its attention, most pressing first: an enemy it noticed and sees, where one went, who shot it, a
  shot heard, a tracker dot, else along its route. It keeps walking its route whatever it looks at; on a jump, a crouch
  jump or a traversal its eyes stay on the way.
- **Teams.** In a team game only the other team's players are enemies.
- **Weapons lying about.** A bot that holds one weapon and sees a weapon of another kind lying within 12 units goes for
  it, stands on it half a second holding X, and takes it. The game offers a local player the weapon in reach as the
  action's interaction target (`player_interaction_consider_weapon`) and no one does that for a bot, so the bot's action
  names the weapon itself. A weapon it failed to take is left for 30 seconds.

## How a bot fights (phase 4)

A bot fights the enemy it has noticed (phase 3): the nearest in sight, kept while it stays about unless another comes
much nearer. The rules and their numbers by skill are OpenCE's (Halo 1 bots tuned in bot games against players); how
each weapon is used is read from the weapon's own tag, as h2r reads it.

- **Its weapon's kind:** from the tag: the trigger (held down, once a pull, charged, none), the zoom levels, the pellets
  a shot, the projectile's speed and the aim assist's reach. A blade (the energy sword), a scatter gun (the shotgun), a
  spray gun (SMG, plasma rifle, needler, plasma pistol), a precise gun (magnum, battle rifle, carbine), a sniper rifle
  (sniper and beam rifles) or a blast weapon (rocket launcher, fuel rod, brute shot). Each has the distances it is good
  at (the shotgun within 4 units, the battle rifle 5 to 28, the sniper rifle 12 to 60) and one it keeps.
- **Aim:** it turns to the part of the enemy it sees at the skill's speed. On a new target its aim starts off by the
  skill's error (easy 12 degrees, normal 7, heroic 4, legendary 2.2) and settles while the enemy stays in sight (to a
  third in 1.4 s on easy, 0.35 s on legendary), with a tremble. Past 10 units some error always stays (none on
  legendary). It leads a moving enemy by the projectile's flight (easy a third of the way, legendary all of it). With a
  precise gun or a sniper rifle it aims at the head of an enemy whose shields are down (normal and up); with a blast
  weapon, at the feet. On easy its aim trails the enemy by 6 ticks.
- **Fire:** once its aim is within the enemy's size at that distance (times the skill's cone), the enemy in sight and in
  its weapon's reach, no teammate in the line, and never a blast weapon within 3.5 units. A held trigger fires in bursts
  with pauses (easy 6 ticks and 14 off, legendary 16 and 4); a trigger pulled once a shot is tapped at the weapon's pace
  (a battle rifle burst each 0.37 s). The sword is swung within 2 units, or further when the aim assist's score is full
  (the game then lunges at the enemy, as a player's sword does). A sniper rifle is zoomed past 6 units, a precise
  gun past 15 from heroic; a hit knocks the zoom out and it zooms again after the skill's moment.
- **The plasma pistol:** in a fight against an enemy with shields up (more than 0.4) and within 18 units, by skill (easy
  a quarter of its fights, normal over half, heroic 8 in 10, legendary 9 in 10), it holds the trigger until the charge
  is full (0.6 s) and lets go with its aim on the enemy. The bolt follows the enemy, as a player's does, and takes its
  shields. Easy lets go too soon a third of the time and normal 1 in 10: a plain bolt. After a charged bolt, holding one
  gun and with a battle rifle, magnum, carbine, SMG or shotgun with rounds holstered, it takes that out for the kill
  (the noob combo: easy 1 in 5, normal about half, heroic 85%, legendary 95%). It starts no charge while the gun is
  venting (it overheats after a charged bolt) or its battery is nearly spent. It keeps a charge held while it hunts an
  enemy just gone out of sight, up to 3 s once full. Otherwise it fires a plain bolt a press. With a precise gun out and
  the pistol holstered, at a new fight's start (the enemy 4 to 16 units off, its shields up, by the charge chance above)
  it takes the pistol out to open with a charged bolt, a second after its last switch (a switch just before does not
  hold it back). With the pistol in hand and a precise gun holstered, in a fight it means to charge in, it keeps the
  pistol out rather than switching to the precise gun for the distance.
- **Aim assist:** each tick it sends the aim assist's target, as a player's control does: the enemy in sight and a score
  from the weapon's cone and reach (the tag's angle and range, scaled by the zoom; full out to half of each, nothing at
  the edge). A player gets the same from the game. The game uses it for the sword's lunge and for the charged plasma
  bolt's tracking (34 of 42 charged bolts took the shields with it, 29 of 55 without). The bullet magnetism it gives a
  player's shots made no measured difference to the bots' (the same fights with and without on Midship and Headlong).
  `H2N_BOTS_AIM_ASSIST=0` sends none.
- **Blows:** within 1.1 units, after the skill's moment (easy 0.6 to 1.5 s, legendary 0.1 to 0.3), then a cooldown.
  Heroic and up strike at that range only an enemy whose back is turned or whose shields are low, and otherwise only
  point blank.
- **Grenades:** at an enemy 6 to 18 units off, at the skill's rate (easy rarely, but often when about to die; heroic and
  up more at first contact), lofted on the arc that lands at its feet (ahead of it from heroic, where there is floor
  ahead), from the grenade's speed (10 units a second) and the world's gravity (4.17). Only when the game's line test
  finds the arc clear (no railing, wall or ceiling in the way). The bot stands to throw (a grenade carries the thrower's
  speed): the aim is set, the throw made once its feet have about stopped, and the aim held while it leaves the hand.
- **Prenades:** an enemy that went out of sight 1/3 to 3 seconds ago, 5 to 18 units off, may get a grenade where it went,
  once a sighting, by skill (easy 1 in 20, normal 1 in 4, heroic 45%, legendary 60%). The bot aims at where the enemy
  would be at the pace it was going (0.8 s on, at most 3.5 units), else at where it was last seen, else 1.5 units short
  of either; each point only where the arc is clear and, but for the last seen spot, the floor is there. Only what the
  bot saw counts: not where the enemy really is. None with a loaded left gun or while charging the plasma pistol.
- **Moving:** it strafes to a side for the skill's while (easy 1.5 to 3 s, legendary short jiggles), closes in or backs
  off to its weapon's distance, halts now and then (not on easy), jumps and crouches at the skill's rhythm. Losing
  (normal and up: low on shields and health against its enemy) it backs away for 2 to 7 seconds; heroic and up run in
  to finish a beaten enemy, and every level steps in close for a blow. It keeps to in-map floor of the mesh: a strafe,
  a jump or a retreat that would take it off a ledge, or from the floor onto one of the narrow raised strips by a drop
  that routes keep off (the ledges, below), goes the other way. It jumps only with floor both the way it steps and the
  way it is already going (the air hardly steers a jump), as far as the jump carries it. On a jump, a lift or a teleporter its feet stay
  on the route (it still aims and fires), from the press until it lands; it does not hunt or go for a weapon then.
  A strafe looks ahead: where the way is not floor, or something is in it at the knee within 0.7 units (a wall, a
  crate, a vehicle), it turns 30, 60 or 90 degrees toward or away from the enemy (the way that keeps its weapon's
  distance first), so it slides along a wall or goes round a corner; only when none of those is clear does it go the
  other way. A bot that wants to move and hardly does for 2/3 of a second (against a rail, another player) strafes
  the other way.
- **Routed moves:** a bot closing in goes by the map's routes instead of straight when its enemy is on another level
  (more than 1.2 units above or below), when the straight way is not floor or is walled at the knee (checked every half
  unit up to 8 units), or when it is stuck. It looks again every 3 seconds, and goes straight again as soon as the
  straight way is clear on the same level. A retreat goes by route to a spot away from the enemy (OpenCE's retreat): of
  the map's goals and a dozen points, 5 to 35 units off and not toward the enemy, the one furthest from it for the least
  way, one out of its sight preferred. At the spot it strafes. It still aims and fires on the way. A bot stands still
  to throw a grenade, even on a route.
- **After:** an enemy gone out of sight is hunted: the bot goes where it was last seen. With no enemy about it reloads
  a magazine a third full or less, and takes out its better weapon. An empty weapon with rounds to load is reloaded in a
  fight; a dry one, or one much worse at that distance, is switched for the other.
- **Weapons it goes for** (h2r's weapon plan): among the weapons it sees lying about, with no enemy about:
  - a power weapon (the sword, the shotgun, a sniper rifle, a rocket launcher, the fuel rod, the brute shot) within 25
    units, when it has none with rounds;
  - a plasma pistol to go with its precise gun (the noob combo's pair) within 15, in place of a gun worth no more than
    a precise gun that is not a power weapon, or into a free slot; by skill (easy about 1 in 7, normal under half, heroic
    7 in 10, legendary 85%), and only one with a third of its battery or more. While it knows of such a pistol it takes
    no second gun into its left hand;
  - a second gun for its left hand within 12 (see dual wielding);
  - rounds for a gun it holds, by walking over one of the same kind;
  - a gun for its free slot, or one clearly better than its worse gun.

  With its guns dry it goes for any weapon within 30, even in a fight. A better weapon counts as 3 units nearer for each
  point of worth. A weapon with less than a fifth of its rounds (a battery four fifths used) is left. Taking a weapon
  with two held drops the one in hand, so when that is the better one the bot switches first. Without a power weapon,
  about a third of its roams go to check where the map puts one out (the map's weapon spawns, read from the scenario: a
  player knows the map), not the same spawn twice in a minute.
- **Weapons it remembers:** a bot remembers up to 10 weapons it has seen lying about: where each lay and its rounds
  then. One now out of sight it still goes for when its guns are dry, for a power weapon, or for the combo's pistol
  (it counts 4 units further: its way is unseen, and it may be gone). It forgets one a minute after it last saw it, or
  as soon as it has the spot in sight and the weapon is not there: it finds out another took it as a player does, by
  looking, and until then keeps going for it. It remembers across its deaths, not into a new game.
- **Dual wielding:** holding an SMG or a magnum, it takes another SMG, a magnum, a plasma rifle or a plasma pistol into
  its left hand; holding a needler, another needler (h2r's pairs; the game's dual-wield flag in the weapon's tag). It
  does so by holding Y on it, as a player does, by skill (easy about a third of the time, legendary most). It switches
  to a holstered SMG first for this, at half that chance, but never puts away a power weapon to do it. It leaves a gun
  of a kind it holds while its own reserve is not full: walking onto it takes its rounds instead. Dual wielding, it
  fires the left gun with the left trigger on the same aim, at the left gun's own pace. It throws no grenades, and
  strikes no blows unless the left gun is about dry: both drop the left gun. A dry left gun it drops with Y. The game
  reloads the left gun and shares one reserve between two guns of a kind.
- **Roaming toward enemies:** its senses keep the latest clue to where an enemy is: seen, a shot heard (out to 60
  units, the spot rougher the further off: a tenth of the distance beyond 30), a tracker dot (at the bot's own level),
  or who shot it. Two roams in three (OpenCE's chance) go toward a clue from the last 30 seconds that is more than 6
  units off. The bot goes to the map goal nearest it (give or take 3 units, so not always the same one), or to the spot
  itself when no goal is within 8 units. Legendary prefers goals above the clue. OpenCE's bots go to where the enemy
  really is; these go only on what a player could know.

## Objective games (phase 4)

In Capture the Flag, Oddball, King of the Hill, Territories, Assault and Juggernaut a bot plays the game's objective
(`layer3/bots_goal.c`). The plans are h2r's. What a bot knows is what the game shows every player: the flags, the ball,
the bombs and who carries them (the HUD's markers), the hill, the territories and who holds them, and where its
teammates are. Of the enemies it knows only what its senses tell it. Where the game keeps all this was traced by h2r;
the addresses are at the top of `bots_goal.c`.

- **Roles (CTF, Assault):** by the team's players in index order. One alone attacks; of two, the higher index defends;
  from three, a third defend (the highest indexes). Every bot works out the same roles without a word between them.
- **Capture the Flag:**
  - carrying the enemy flag, it runs home by route to its own flag's return point (its spawn when there is none). It
    cannot shoot with the flag in hand: it looks at an enemy within 5 units and strikes one within reach;
  - an enemy with its flag: defenders hunt the carrier, and attackers do when it is nearer than the flag they are going
    for;
  - its flag lying away from home: defenders walk onto it to return it, and attackers within 25 units;
  - a teammate with the enemy flag: the others escort it, standing between it and the nearest enemy they know of; a
    defender among them guards home;
  - otherwise attackers go for the enemy flag and defenders guard their own within 4 units.
- **Oddball:** carrying the ball, it keeps away from the enemies it knows of (a spot 5 to 30 units off, the furthest from
  them, picked again every 3 seconds). A loose ball: the nearest two of a team go for it and the rest cover it within 6.
  An enemy carrier is hunted; a teammate carrying it is screened 3.5 units out toward the threat. Between balls it waits
  by a ball spawn.
- **King of the Hill:** out of the hill, it goes in: to its middle, or where that is no floor a route reaches, to the
  point nearest it that is (of points half a unit apart inside the corners, with a route from where any bot stands).
  A bot plays a hill no route reaches as Slayer until the next look, 10 seconds on. In it (as the game counts it,
  inside its corners, or a second ago) it holds about the middle, within 0.4 to 0.65 of the hill's size by the bot's
  caution, going from spot to spot, and its fight's footwork keeps inside the whole hill. An enemy it sees in the hill is fought first.
- **Territories:** every bot of a team ranks the pairs of teammate and site the same way (one of its sites with an enemy
  in it, or one it is taking, first; then one not its team's; then its own; nearer first) and gives each site one bot,
  two where an enemy stands in it. In its site it holds within 1.5 units of the marker.
- **Assault:** carrying the bomb, it takes it to the enemy plate, steps onto it (the arming zone is 0.5 units round the
  plate's marker, `ctf_compute_goal_bounds` at retail 0x243c00) and stands there while the bomb arms. The team that
  defends (one bomb) guards its plate and hunts the carrier. A teammate carrying the bomb is escorted, a loose one taken,
  and a planted bomb's blast (6 units) kept clear of.
- **Juggernaut:** the juggernaut is hunted (its marker shows where it is) and fought first when seen. The game treats
  those who are not the juggernaut as allies (retail 0x192670; killing one costs a point), and so do the bots' senses.
  The juggernaut plays as in Slayer.
- **How the objective drives a bot:** it is the bot's goal in place of a roam. Going for an item or a zone, or hunting
  a carrier, the bot's fight takes its feet only for an enemy within 8 units or a retreat, and then its steps lean
  toward the objective where the straight way there is floor; otherwise it keeps to its route and fires on the move.
  Holding a zone (the hill, a territory, a guard post, the ball's cover, an escort's place), it goes from spot to spot
  inside it with a pause at each. Its fight's steps keep in the zone (past half its size a step loses the part that
  leads out), it takes no way in or out by route, backs off inside the zone and does not jump.
- **The item in hand:** no switch (a switch drops it), reload, grenade or pickup. It takes an item by holding X on it,
  as a player does (the game offers objective items at priority 7), but not while it fights an enemy it sees within 10
  units: it could not shoot with the item in hand. A flag, a ball or a bomb is no weapon to the bots' weapon choice.
- **When the way fails:** a goal off the mesh or in the air (a carrier falling, or on a lift) keeps the bot's last goal.
  Three failed ways to one spot and the bot plays as in Slayer for 10 seconds.
- **Slayer is as it was:** outside the objective games none of this runs. The bots42 build replays bots41's Slayer games
  exactly (every death the same, on Lockout, Midship and Beaver Creek).

## Vehicles (phase 5)

A bot takes a Warthog, a Ghost or a Scorpion it finds parked, drives it about the map and fires a driver's gun. It
also mans the gun or rides in the passenger's seat of a teammate's Warthog, and mans a turret standing alone
(`layer3/bots_vehicle.c`). On foot it dodges vehicles, boards an enemy's, and fires blast weapons and the rocket's lock
at them (fighting vehicles, below). The design is h2r's (`crates/live/bots/src/vehicle`); getting in, getting out and turning a
vehicle over are the game's own, as for a player. `H2N_BOTS_VEHICLES=0` turns it off. With it off, and on the maps with
no vehicles, the bots play exactly as bots43 (below).

- **Which seat:** on foot, with no enemy about for 1.5 seconds and nothing else to do (no objective, no weapon it is
  going for, no jump or lift under way), a bot looks at every free seat of the vehicles it sees within the skill's
  reach (12, 20, 28 or 35 units, height counting three times) and takes the nearest by a count:
  - the driver's seat of a ground vehicle (a Warthog, a Ghost or a Scorpion; no Banshee), parked (slower than 0.5 units
    a second), upright and in good shape (40% of its body or more): its distance;
  - the gun or the passenger's seat of a Warthog a teammate drives, or that a teammate bot is going to drive, slower
    than 1.5 units a second: the gun counts as 0.6 of its distance, the passenger's seat as 1.3 of it;
  - a turret standing alone within 12 units, with an enemy its senses told it of within 35 units of the turret in the
    last 10 seconds: 1.5 of its distance.

  A seat must have no enemy aboard the vehicle, no other bot going for it, and no human on foot nearer it. Guns and
  passengers' seats are for normal skill and up (as h2r's: easy bots don't crew). The seats are told apart by the
  game's seat flags: the driver's (bit 2), a gunner's (bit 3), a passenger's that lets its rider fire (bit 5). Boarding
  seats (bit 11: an enemy's way onto a vehicle, four on a Warthog, two on its gun, two on a Ghost) are only for boarding
  (below). A
  vehicle it gave up on or got out of it leaves alone for 10 seconds, or a minute when it had nowhere to drive
  or got stuck.
- **Getting in:** the bot walks by route to the spot by the driver's entry marker that the seat takes a player from
  (h2r's stand point: 0.72 of the seat's reach out along the marker, then 0.42 the second try). There it looks at the
  marker and holds X on the seat the game itself offers it there (`unit_get_enterable_seat`, retail 0xc8ef0, the same
  search the game makes for a local player), at the game's priority (4 to 6). It gives up when an enemy comes, another
  player gets in first, or after 12 seconds. For a gun or a passenger's seat, once it is within 5 units of the spot it
  gets in even with an enemy about (a player would), and it gives up when the Warthog drives off or its driver is gone.
- **Driving:** a route the vehicle fits (below), with a carrot down it: the furthest of the next six crossings within 8
  units whose lanes are clear for the chassis. The driver looks at the carrot and pushes the stick that way. The vehicle
  steers toward the view, as a player's does. It goes slower the more it has to turn. A Warthog also eases off into a
  sharp turn at speed, and when it tips past 30 degrees, because it rolls over on Burial Mounds' bumps otherwise. It
  backs round to a carrot behind it (a three-point turn) instead of circling for it. Where to: two times in three toward
  what its senses last told of an enemy (a new route every 5 seconds), else a goal about the map.
- **Running enemies over:** an enemy on foot within 45 degrees of its nose, 3 to 15 units off, with the lanes clear:
  it drives at it. A wider chase (h2r's) circled dodging enemies into walls and rolled the Warthogs on Zanzibar.
- **A driver's gun:** in a Ghost or a Scorpion it aims at the nearest enemy it sees in range (40 and 60 units), at the
  skill's turning speed and leading it, and fires once on target. The vehicle turns to the aim while the stick keeps
  the way to go, so a Ghost strafes.
- **Stuck:** slower than 0.4 units a second with the stick on for 1.5 seconds, it backs up for a second with its view
  the way it wants to go, which swings the nose round. Stuck three times in 15 seconds, it gets out.
- **Getting out:** X held, as a player does. It gets out when the vehicle is nearly wrecked (20% of its body), lies
  flipped for a second, has had nowhere to drive for 4 seconds, or an objective wants the bot on foot. It also gets
  out of a seat it cannot fire from.
- **A crew (gunner or passenger):** the fight runs as on foot but seated: its eyes and triggers only, no steps,
  jumps, grenades, blows, switches or reloads (X in a seat is the way out; a vehicle's guns have no magazine). A
  gunner fires the seat's gun, the Warthog's chaingun or Gauss cannon or the turret's, out to 40 units. A passenger
  fires its own gun at the gun's reach on foot. With no enemy in sight it looks where its senses last told of one
  (10 seconds), else along the vehicle, sweeping slowly. A Warthog's gunner sees past its own Warthog, and a teammate
  riding the same vehicle is not in its line of fire. A crew gets out when the vehicle is nearly wrecked, lies
  flipped, or nobody has driven it for 4 seconds (15 seconds with an enemy in sight). A turret's gunner gets out when
  it has had nothing to shoot for 10 seconds, or an enemy comes within 1.8 units of it.
- **Waiting for a crew:** a driver still parked waits, the stick let go, while a teammate bot is on its way to a seat
  of its vehicle (8 seconds at most from the teammate's start), while a human teammate stands on foot within 3 units
  with a seat free (3 seconds), and for 2.5 seconds after getting in when a teammate bot not in a fight is on foot
  within 15 units. So a human who hops on the gun of a bot's Warthog gets driven, and a bot walks over to the gun of a
  human's Warthog when the human waits for it.
- **Turning one over:** after getting out of a flipped vehicle, or on finding an empty overturned one, the bot walks
  up beside it and taps X once the game offers it the flip. The game offers the flip when the vehicle is overturned,
  no one is in it, and the bot's bounding sphere is within 0.2 units of the vehicle's
  (`player_interaction_consider_vehicle`, retail 0x151430). The tap is X down for one tick, with the vehicle as the target at the
  game's priority, 8: the game's latches (`player_action_update_latches`, 0x14f6f0) make that the press
  `player_interaction_flip_vehicle` (0x151c10) takes. Once the vehicle is upright it gets in again.
- **In objective games** a bot with an objective takes no vehicle, and gets out of one when the objective wants it. So
  only Juggernaut's hunters drive or man a turret.
- **What it knows:** only what a player could know. It takes a vehicle it sees, finds an enemy aboard as a player
  would (the rider shows), and drives at what its senses told it.

**The routes a vehicle fits** (`bots_nav_route_vehicle` in `bots_nav.c`, h2r's `vehicle_portal`). These are the foot
mesh's routes over walk links only (no drops, jumps or lifts). Each link is crossed where the chassis goes through:
its segment is cut to the area beyond, and each end at a wall corner or cut is kept half the vehicle's width off. The
room overhead is checked up to its height (a Warthog 0.85 half width and 1.4 high; a Ghost 0.85 and 0.85; a Scorpion
1.25 and 1.4), at the crossing and at each side. The lanes to a carrot (`bots_nav_vehicle_clear`) run along the
middle and each side, every 0.45 units, and must stay on the floor with room overhead and no wall in between. Each
chassis' crossings are worked out once a map, as a search first meets each link.

The file's walls are every collision surface, the ground included, so the room check first found the ground
"overhead" and on Coagulation and Burial Mounds no route fitted at all. At load the floor's winding is worked out: which
way the triangles under the areas face up by their winding (about 99% one way on every map: Coagulation 3,536 against
5, Burial Mounds 3,316 against 19). The vehicle checks leave out triangles facing up, the floor they drive on.

### Fighting vehicles

From normal skill up (easy bots do none of this). `H2N_BOTS_VEHICLE_FIGHT` turns each part off (below).

- **Dodging one:** a vehicle is coming at a bot on foot when it closes faster than 3 units a second, would reach the
  bot within the skill's look ahead (0.8, 1 or 1.2 seconds), and its path passes within its half width and 0.9 units
  of the bot. The vehicle counts when the bot sees its driver, an enemy, or when it is within 12 units, heard: its
  engine, behind the bot or a teammate's. After the skill's moment (8, 5 or 3 ticks, and 6 more for one heard), the bot
  steps off the path to the side it is on, or to the other side where its side has no floor. It keeps the step 8 ticks
  after, so it does not walk straight back into the path. From heroic it also jumps just before the hit. A bot boarding
  a vehicle dodges too: the seats are beside the path.
- **Blast weapons at a vehicle:** an enemy riding a driven vehicle is shot at with a blast weapon at a mark on the
  vehicle, not at the rider. The marks are the ones the game's own aim assist locks on to (the model's targets that a
  human's tracking lock takes, `aim_assist_add_object_candidates`, retail 0x1a5c00), on the vehicle or a gun mounted on
  it, the one nearest the aim. A bot with an enemy vehicle 5 to 30 units off switches to a blast weapon it holds, and
  keeps one with ammunition in hand while the vehicle is there.
- **The rocket's lock:** with the rocket launcher, the bot sends the mark as its aim assist's target (as the game's
  assist does for a player), and once the assist's score is full two ticks running it holds the trigger: the launcher
  searches, locks in half a second, and the bot lets go once locked, firing the homing rocket. It lets go unlocked
  when the launcher loses the lock or has not locked in 2 seconds. The score is full within about 2.5 degrees and 22.5
  units (the launcher's assist: 5 degrees, 45 units).
- **Boarding:** an enemy in a vehicle's seat, seen, with a boarding seat for it free (the game's seat flag bit 11;
  seat +0x3e the seat it boards), the vehicle no faster than the seat takes a boarder (+0xa4, 3.5 units a second on a
  Warthog or a Ghost) and 1.5, and the seat's entry marker within the skill's reach (3, 4.5 or 6 units) and 2 up or
  down: the bot goes for the nearest (a driver's 3 units nearer than another rider's). It walks to the spot by the
  marker the seat takes a boarder from (out along the marker, a little ahead where the vehicle goes), looks at the
  marker and holds X on the seat the game offers it, at the game's priority, as getting in. The game does the rest:
  on a Ghost or a Banshee the boarder throws the driver out and takes its seat; on a Warthog the rider is thrown out
  and the boarder is left on foot. A bot gives up after 4 seconds, when the rider gets out, another gets on first, or
  the vehicle gets away, and it gets off a boarding seat that has taken it nowhere after 5 seconds. Seats that board
  only with an enemy aboard (bit 14: two on a Warthog, two on a Ghost) took a bot nowhere and are left alone.
  A vehicle a bot was put out of is left alone 10 seconds, so two bots do not trade one Ghost back and forth. A bot
  that takes a Banshee's seat this way gets out (it does not fly): the rider is thrown out and the Banshee left free.
- **Circling for a gunner:** a driver with a teammate on its gun or in its passenger's seat, and an enemy it sees
  within 35 units (else one its senses told of in the last 2 seconds), drives round the enemy about 14 units off
  (5 units in or out a step at a time), so the gun has a shot, instead of at it. It goes on round the way it is going
  and turns back when the next point round is off the floor or walled.
- **What it knows:** only what a player could know: a driver it sees, an engine it hears close, a rider seen in the
  seat it boards.

With none of the vehicles on a map driven (Lockout, Midship, Beaver Creek, Ascension, Colossus, Cyclotron), the bots
play exactly as bots45.

## Building

- **The layer lists:** the bots' seven files (`bots.c`, `bots_control.c`, `bots_nav.c`, `bots_sense.c`, `bots_fight.c`,
  `bots_goal.c`, `bots_vehicle.c`) are in the layer lists of `tools/build3.sh`, `tools/clang/build_port.sh` (the
  build with no SDK) and `tools/clang/build_clangmix4.sh`. A build without them does not link: `main.c`, `interp.c`,
  `input.c`, `timing.c` and `pcopts.c` call them. `scripts/build_bots.sh` is `h2c-build/build_wt.sh` with them (the
  SDK build of a worktree).
- **Another checkout's layer:** `build_port.sh` builds the layer in `LAYER3`, with `PORT_OUT`, `PORT_LAYERBUILD` and
  `PORT_MAPDIR` for folders of its own (its tools and lists stay the main checkout's `tools/clang`):

      wsl.exe bash -lc 'BUILD_ID=bots48 LAYER3=/mnt/g/RecompProjects/bots-wt/layer3 PORT_OUT=/mnt/g/RecompProjects/h2c-build/out_botsport PORT_LAYERBUILD=/mnt/g/RecompProjects/h2c-build/layerbuild_botsport PORT_MAPDIR=/mnt/g/RecompProjects/bots-wt/tools/clang sh /mnt/g/RecompProjects/bots-wt/tools/clang/build_port.sh list47 bots48'

- **Clang's code:** two game functions the bots called are `__forceinline` in the decompilation, and clang's code
  keeps no copy of them that the layer can link to (vc71's did): `biped_eye_point` (`bots_sense.c` calls
  `biped_get_aim_origin`, the game's own wrapper of it, with the same arguments) and `list_item_add` (`pcopts.c` takes
  the list's record itself). `tools/clang/layer_hooks.py` checks the bots' call searches with the rest (bots join,
  bots ready, bots kept, bots actions, and the multiplayer film's map): in both builds each finds its call inside the
  function it patches (the searches patch the first call found).
- **The clang build plays as the vc71 one** (2027-01-01, `bots48` from `build_port.sh list47` against `bots47`, 4 to 7
  bots, 3 minutes each): the same deaths and scores in 17 of 18 games - the 6 maps without vehicles, the 6 objective
  games on Headlong and team games on the 6 vehicle maps. Colossus parts after about tick 4,000; the same layer built on
  vc71 plays it as `bots47` does, so the difference is clang's code of the game (the kind of late difference accepted
  for list47's films), not the bots. The Bots item, its page and a game started from it, and PC Options, were checked in
  the menus as well.

## Navigation files

- **The tool:** the mesh comes from h2r's tool. `h2.exe bots nav <map> --data <folder>` writes
  `<folder>/bots/<map>.0.bots`.
- **Shipped:** H2Classic ships the 12 retail maps' files in `launcher/bots/` (in a release, `bots\` beside the exe), with
  a `README.txt` of what is in them and the tool they came from. They hold each map's walkable areas and links and its
  collision surfaces as triangles, made from the maps of the 1.0 disc (the XBE H2Classic checks), so every player's
  maps carry the same fingerprints.
- **Where the game looks** (`nav_dirs`): `H2N_BOTS_NAV_DIR` alone when it is set; else `.\h2classic\bots` below its
  working folder (files made on this PC), then `bots\` beside the exe (the shipped ones). A file there that cannot be
  used (made from another build of the map, or damaged) is logged and the next folder is tried. With none, the log says
  where it looked and the bots wander.
- **Making them:** `python scripts/bots_nav_build.py` makes or copies all 12 files into the launcher's `h2classic\bots`
  (or `--out <folder>`: `--out launcher\bots` in the repository makes the shipped copy again) and writes the
  `README.txt` with the tool's version. It was checked with h2r ecd07e234d and its `h2.exe` of 2026-12-21 (file format
  4, generator 8).
- **Fingerprint check:** each file carries the fingerprint of the map it was made from (FNV-1a 64 over the map's
  0x800-byte cache header, h2r `crates/live/bots/src/autonav.rs`). A file made from another build of the map is not
  used, unless `H2N_BOTS_NAV_ANYMAP=1`.
- **What `bots_nav.c` reads:** areas, links (walk, drop, jump, crouch jump, teleporter, lift, elevator), walls and
  breakable glass.
- **What it adds at load:**
  - a walk's way back: h2r's generator links an area to what lies past each side of its outline, so where one area's
    side lies over another's floor instead of along its side, the walk is made one way only. On Headlong the landing
    below the upper walkway runs on under the foot of the two stairs up (areas 516 and 512 under 549 and 550), so the
    stairs went down only and the walkway was cut off. A walk is the same seam, height and room both ways, so each walk
    with no link back gets its reverse (not in areas out of the map, nor onto or off a lift, an elevator or a
    teleporter). The log tells how many each map has;
  - long drops (1.6 to 10 down onto a floor in the map, the way checked against the walls and glass; none off an
    elevator). Halo 2 multiplayer has no fall damage, and without these drops Lockout's lift deck is an island;
  - the goals: player starts and weapon spawns on the mesh, one per spot;
  - the floor's winding (vehicles): which way the triangles under the areas face up, logged as
    `the floor under N areas faces up by its triangles' winding, under M the other way`.

## Test switches

| Variable | Values |
|---|---|
| `H2N_BOTS_DRIVE` | `roam` (the default), `visit` (every goal in turn, logged), `cover` (every goal once, shared out among the bots; the game stops when all are tried), `links` (every jump and traversal once, shared out, nearest first; the game stops when all are tried), `wander`, `test`, `stand` |
| `H2N_BOTS_LINKS` | (links) the kinds tried, a comma list such as `crouch,lift` (a kind's first word); `all` adds drops. Default: all but walks and drops |
| `H2N_BOTS_LINKS_ONLY` | (links) only these link numbers, a comma list (from the log), to try failures again |
| `H2N_BOTS_NAV_TRACE` | 1: logs each route, and where each bot is every second; 2: also every tick of a traversal, jump or crouch |
| `H2N_BOTS_CJ` | crouch jumps: 4 (the default) a run-up paced to the jump, steering in the air, the landing aimed from the floor beyond it; 3 the same aimed `CJ_PAST` beyond the landing; 0 h2r's (at a run); 1 a brake in the air; 2 a brake and a rough paced run-up |
| `H2N_BOTS_DROPJUMP` | 1 (the default): a long drop's walk-off stopped at the edge jumps; 0: it does not |
| `H2N_BOTS_CJ_PAST` | (CJ 3, 4) how far beyond the landing to aim, 0.1 when left out |
| `H2N_BOTS_STEER` | 1 (the default): steer for the route 0.6 ahead; 0: h2r's bend near corners |
| `H2N_BOTS_FEET` | 1 (the default): the stick eases toward the way to go, as h2r's; 0: off |
| `H2N_BOTS_LIFT` | 0 (the default) to 4: ways of riding a lift. They measured the same. |
| `H2N_BOTS_SKILL` | `easy`, `normal` (the default), `heroic`, `legendary` (or 0-3): sight's reach, reaction time, turning speed |
| `H2N_BOTS_SENSE` | 1 (the default): the senses above; 0: none, the bots look along their routes as in phase 2 |
| `H2N_BOTS_SENSE_LOG` | 1: each sighting noticed and lost in the log, with the eye and the point seen (for `bots_sense_check.py`) |
| `H2N_BOTS_SENSE_TEST` | 1: the log above, and at each map's start the game's line test checked against h2r's walls on 400 lines over the mesh; 2: that, and the bots fire bursts at whom they notice, so hurt and hearing get tried (a test shooter, not phase 4), and each bot that picks up a second weapon switches weapons once, checked |
| `H2N_BOTS_PROBE` | `x0 y0 x1 y1 top bottom step`, several split by `;`, or `grid x0 y0 x1 y1 top bottom step`: at the map's start, rays straight down through the game's collision (the structure, its instanced geometry, scenery, machines, crates) every step along each line, each hit logged as `bots: probe:` with its height and what it is - the floor as the game has it, to set against the mesh |
| `H2N_BOTS_NAV_GAMECHECK` | 1: at each map's start, long drops and crouch jumps with something of the game's in the way (scenery, a crate, a machine) are left out. Off by default: it left out about two links that land for each one that fails |
| `H2N_BOTS_FIGHT` | 1 (the default): the fight above; 0: none, the bots see and do nothing about it (phase 3) |
| `H2N_BOTS_FIGHT_LOG` | 1: each fight's start and end, each bot death and each grenade's landing in the log |
| `H2N_BOTS_AIM_ASSIST` | 1 (the default): the aim assist's target sent with each bot's action (above); 0: none |
| `H2N_BOTS_TEST_PLASMA` | 1: the plasma pistol counts as a power weapon, so the bots go for it whatever they hold (to test its charge) |
| `H2N_BOTS_FALLLOG` | 1: when a bot falls fast (more than 6 units a second down), its last 90 ticks in the log: where it was, its speed, its stick, its area, what held its feet (fight, route, jump), its goal and waypoint |
| `H2N_BOTS_NAV_DUMP` | `x y z r`: at the map's load, each area within r of the point (and 3 up or down) in the log, with its corners, whether it is a ledge, and its links |
| `H2N_BOTS_OBJECTIVES` | 1 (the default): the objective games played (above); 0: each played as Slayer (the game's state still read and logged) |
| `H2N_BOTS_GOAL_LOG` | 1: each bot's objective in the log as it changes (also with `H2N_BOTS_FIGHT_LOG=1`) |
| `H2N_BOTS_VEHICLES` | 1 (the default): the bots take vehicles (above); 0: they leave them alone |
| `H2N_BOTS_VEHICLE_FIGHT` | fighting vehicles (above), the parts added: 1 dodging a vehicle, 2 boarding, 4 circling for a crew, 8 blast weapons and the rocket's lock at a vehicle, 16 dodging one heard. 31 (the default) all; 0 none |
| `H2N_BOTS_VEHICLE_LOG` | 1: each vehicle's seats (what each is to a bot, its flags, the gun's kind), each vehicle gone for, each seat, each route, each failed plan, each wait for a crew and each time stuck in the log; 2: also a trace of each driver and each crew every second (where, speed, facing, view, carrot, stick; a crew's seat, whether it is driven, an enemy in sight) |
| `H2N_AUTOTEAMS` | 1: the autostart's game is a team game (the variant's team flag) |
| `H2N_AUTOVARIANT` | the autostart's game: 0 Slayer (the default), 1 Oddball, 2 Juggernaut, 3 King of the Hill, 4 Capture the Flag, 5 Assault, 6 Territories (the last three team games) |

## The log

Each bot's lift, teleporter, elevator, crouch jump, jump, drop and long drop is logged with how it ended:
`bots: nav: Bot N traversal <kind> from <x y z> to <x y z>: landed|came down elsewhere|FAILED after <s> s (at ..., top ...)`.
The other `bots: nav:` lines report:

- each goal reached or failed and why;
- each link given up;
- each spot found blocked.

`bots: sense:` lines give the skill and the motion tracker's range at the start, and each minute the line tests (how
many, and their cost a tick), the sightings and those noticed with the reaction time, the times hurt, the shots heard,
the tracker dots and how long the bots looked at each kind of thing. With `H2N_BOTS_SENSE_LOG=1` each sighting noticed
and lost is logged too. `bots: arms:` lines give each weapon picked up and (the sense test) each switch.

`bots: fight:` lines give each kind of weapon the first time a bot holds one (what its tag says and the kind it makes),
the grenade's speed and gravity, and each minute the fights, trigger pulls, hits, enemies down, blows, grenades (and how
near where they were thrown they went off), reloads, switches, zooms, hunts, retreats, jumps and crouches, the routed
moves (ways in and retreats by route, and the ticks on them), the roams toward an enemy, the times stuck, the dual wields
(left trigger pulls, the ticks firing the left gun, left guns dropped), the power weapons taken and the power weapon
spawns checked, the plasma pistol's charges (charged bolts, those that took the shields, those let go too soon, the
noob combo switches), the prenades (and those not thrown for a blocked arc), the ticks with an aim assist target, the
sword lunges, the weapons gone for from memory and the remembered ones found gone, the noob combo's pairs taken up and
the pistols taken out or kept out to open, the ticks of a strafe turned round something, the bots' deaths and the game's scores. With `H2N_BOTS_FIGHT_LOG=1`: each fight's start and end, each death (hurt or not, falling,
in a fight), each grenade, each routed move and why, each weapon a bot goes for and why (`bots: arms:`; one out of sight with how long ago it saw it), each remembered weapon forgotten and why, each dual wield
begun and over with both guns' rounds (and every 5 seconds while it lasts), each plasma pistol charge let go (how long
it was held, the trigger's state, the enemy's shields, the aim assist's score, a noob combo), each pistol taken out or
kept out to open, each noob combo pair taken up, each charged bolt that took the shields, each prenade, and each left gun gone with the bot's inputs
over the 10 ticks before. With `H2N_BOTS_NAV_TRACE=1` each roam toward an enemy is logged
too, with its clue.

`bots: vehicle:` lines give each map's vehicles (kind, place, seats, height over the mesh), each vehicle a bot goes for,
gets in, gives up on (and why), gets out of (and why, with the time in it and the distance driven), each one it goes to
turn over and whether it did, and each minute the vehicles gone for, got in, given up and got out of (by reason), the
seconds and distance driven, the routes planned and failed, the times backed up stuck, the three-point turns, the
seconds driving at an enemy on foot and firing a driver's gun, the vehicles turned over, the seats got into by kind
(driver, gun, passenger), the seconds on a gun, as a passenger and waiting for a crew, and a crew's trigger pulls. The
reasons to get out include a crew's: nobody driving, nothing to shoot, an enemy at its side. Fighting vehicles adds each
dodge (how far off the hit, how fast, how near the path, heard or seen), each bot run over (by whom, how fast, and
whether it was dodging, did not know of it, or was busy), each boarding and how it ended, and each minute the dodges,
run-overs, boardings, rockets held for a lock (locked and not) and seconds circling; `bots: fight:` lines add each
locked rocket fired and each hold let go. With
`H2N_BOTS_VEHICLE_LOG=1` each vehicle's seats, each route, failed plan and wait too; with 2 a trace of each driver and
each crew every second.

`bots: goal:` lines (the objective games) give at the start the game, the map, teams or not, the items and the spots
(flag spawns and returns, bomb plates and spawns, ball spawns, territories, the hill); each item taken up or let go and
by whom; each move of the hill; and each minute the bot-seconds going, holding, carrying and hunting and with no
objective, the items taken up and let go, the ticks X was held on one, the ways that failed, the hold spots picked, the
share of the time the hill had a bot in it, the territories held and the bombs' state. With `H2N_BOTS_GOAL_LOG=1` (or
the fight log) each bot's objective as it changes.

## The navigation test

`python scripts/bots_nav_all.py --exe <exe> --name <name> [--cover | --links [kinds]] [--variants "..."]` runs all 12
maps, 3 games at a time, each in a home folder of its own and holding the game lock.

- **The summary** (`launcher/autotest/<name>_summary.txt`) gives per map:
  - the goals tried and reached, and each failure;
  - the share of the time the bots stood still;
  - each kind of traversal, landed against tried.
- `--cover` tries every goal once with 8 bots.
- `--links [kinds]` takes every jump, crouch jump, lift, teleporter, elevator and long drop once with 8 bots, each on
  purpose (the route goes over that link whatever way is shorter). The summary gives per map each kind landed against
  tried, and each link that did not land with its number, for `H2N_BOTS_LINKS_ONLY`. Links that the map's core does
  not reach, or that land out of the map, are left out. Each bot takes the nearest link it has a route to; a link that
  no bot has a route to (the way to it given up, such as Waterworks' links behind its crouch jumps that fail) is
  counted as "never got to it" at the end, logged as `(none)`.
- `--variants "a:ENV=1 b:ENV=2"` runs each map under each setting, side by side.
- One map: `python scripts/bots_run.py --name <name> --map lockout --bots 4 --drive visit --stop 4500 --set H2N_BOTS_NAV_TRACE=1`.

Results on the 12 maps (2026-12-31, nav files from h2r generator 8):

| Test | Result |
|---|---|
| `--cover` (bots23) | 1,402 of 1,423 goals reached (99%); every map 93% or more |
| `--links` (bots21) | 1,254 of 1,464 links landed (86%), every link tried on every map |
| by kind | crouch jump 169/194, jump 462/524, long drop 606/721, lift 9/17, teleporter 7/7, elevator 1/1 |
| crouch jumps, h2r's way (`H2N_BOTS_CJ=0`) | 107 of 200 (54%) |

## The senses test

`python scripts/bots_nav_all.py --exe <exe> --name <name> --sense` runs all 12 maps, 4 bots roaming each for 3 minutes
with `H2N_BOTS_SENSE_TEST=2`, 3 games at a time. `scripts/bots_sense_check.py` then checks every sighting from the logs
against h2r's own walls, without the game:

- **through a wall:** the line from the eye to the point seen crosses one of the .bots file's wall triangles, however it
  is nudged 3 cm (a line through the very edge two triangles share is a graze);
- **out of view:** more than 40 degrees off the bot's aim and not within 3 units;
- **out of reach:** beyond 69 units (legendary's 55 and the watched one's extra);
- **a teammate:** in a team game, one of the bot's own team noticed (`--set H2N_AUTOTEAMS=1`).

The summary also has the reaction times, the parts seen, the minute lines and the line test's agreement with h2r's walls
at the map's start. `python scripts/bots_sense_check.py <run folder> ...` checks runs of any kind made with the log on.

**Results** (bots30, normal skill, all 12 maps, 2026-12-31):

- **Sightings:** 1,518 noticed, reaction 0.27 s (the median; normal is 0.45 s, less when already on guard). None out of
  view, none out of reach, none through glass.
- **Through walls:** 3 sightings crossed h2r's walls, 2 on Foundation and 1 on Zanzibar. Each line goes through a slab
  or a sliver that h2r's file has and the game's own line test lets sight through: likely invisible surfaces (the
  player clip over stairs and ledges), which block a player's feet but not bullets or sight.
- **Line test against h2r's walls at the start:** 70% to 100% of 400 lines agree per map. The game's structure blocks
  nothing h2r's walls do not; where they differ, the structure's instanced geometry makes up the difference (which
  sight uses).
- **Cost:** at most 0.013 ms a tick for every line test of 4 bots.
- **Weapons:** 63 weapons picked up and 62 switches, none failed.

## The fight test

`python scripts/bots_nav_all.py --exe <exe> --name <name> --fight` runs all 12 maps, 4 bots roaming and fighting each
for 3 minutes with every fight and sighting logged, 3 games at a time (`--variants` runs it under several settings, such
as each skill). `scripts/bots_fight_check.py` sums the logs up per map: the minute counts, the scores, the bots' deaths
(and those not hurt a moment before, falling: a fall off a ledge), the kinds of weapon held, the fights' lengths and
the grenades' landings; and checks every sighting as the senses test does.

**Results** (bots36, 2027-01-01):

- **All 12 maps, normal skill:** 701 fights (the median 1.7 s), about 2,450 trigger pulls, 119 enemies down right after
  a bot's shots, 103 blows, 149 grenades, 156 reloads, 75 weapon switches, 364 hunts. The game's scores add up to 93
  kills in 36 bot-minutes. One bot fell to its death, not in a fight (Lockout's pit, as in phase 2).
- **Weapons held:** every kind: spray guns, precise guns, scatter guns, sniper rifles, blast weapons and the sword.
- **Grenades:** on normal the median grenade first strikes 0.1 units from where it was thrown (153 of 199 within 1.5);
  frag grenades then bounce and roll, and go off 1.8 units from it (the median). Heroic 0.2, legendary 0.7 (they lead
  the enemy).
- **Skills** (Midship and Lockout): kills by all 4 bots in 3 minutes rise from easy (8 and 12) to normal (15 and 15),
  heroic (19 and 17) and legendary (19 and 18); grenades from 5 (easy) to 69 (legendary); only heroic and up run in.
- **Teams** (Lockout, Midship, Zanzibar): every fight was with the other team; no teammate noticed.
- **Falls in a fight:** 4 on Ascension and 1 on Lockout before strafes, jumps and retreats were kept to in-map floor
  (with room for a jump's 2 units); none since.
- **The same every time:** a run with the same build and settings gives the same numbers.

**Routed moves and roaming toward enemies** (bots37, all 12 maps, normal skill, 2027-01-01), against bots36 above:

- 700 fights (701), 137 kills by the game's scores (93), 153 enemies down right after a bot's shots (119), 167 blows
  (103), 123 bot deaths (102). The same one fall (Lockout's pit, not in a fight).
- About 630 closings-in went by route: 398 because the straight way was no floor or walled, 227 because the enemy was
  on another level, 2 stuck. 37 retreats went by route. Bots were on a fight's route about 7% of the time. 3 of these
  routes failed (the bot fell back to straight steps).
- 175 roams went toward an enemy, from what the bots saw, heard or were shot from.
- Grenades: 91 of 127 followed went off within 3 units of where they were thrown (85 of 147 before).

**Weapon choice and dual wielding** (bots38, all 12 maps, normal skill, 2027-01-01), against bots37 above:

- 728 fights (700), 139 kills by the game's scores (137), 164 enemies down right after a bot's shots (153), 2,878 hits
  (2,714), 128 bot deaths (123). The same one fall (Lockout's pit, not in a fight).
- 73 power weapons taken and 108 power weapon spawns checked. Fights begun with a power weapon rose from 93 to 242 (of
  about 1,100): 95 with a sniper rifle, 89 with a shotgun, 33 with a rocket launcher or fuel rod, 25 with the sword.
  Blows fell to 67 (167): a shotgun or the sword kills close up without one, a sniper or a rocket keeps its distance,
  and a bot dual wielding strikes none.
- 53 dual wields, 513 pulls of the left trigger, 63 seconds of the left gun firing. Of the 29 left guns lost, 25 went
  because the bot took a power weapon with X (as a player's would) and 4 were dropped dry with Y. No bot kept a dry
  left gun.
- Weapons gone for, by reason: 261 trips toward a power weapon, 150 for a second gun, 77 for a free slot, 65 for a
  better gun, 21 for rounds. A fight ends a trip; the bot goes back for the weapon after it. Beaver Creek's rocket
  launcher, on top of the middle, was gone for 10 times by two bots and never reached in the 2 minutes: every trip was
  cut short by a fight.
- **Dropping the left gun:** Y down drops it, as a player's Y press does; so do a blow and the grenade throw request.
  The action's flag 7, which the game passes on to its own drop (the unit's request 0x13), never did (a test of each
  way on Lockout, 15 to 20 tries each).

**The plasma pistol's charge, prenades and aim assist** (bots39, 2027-01-01), against bots38 above:

- All 12 maps, normal skill: 731 fights (728), 161 enemies down right after a bot's shots (164), 2,793 hits (2,878), 68
  blows (67), 129 bot deaths (128), the same one fall. 157 grenades (138), 25 of them prenades; 27 more prenades were
  not thrown, the arc blocked. 110 of 154 grenades followed went off within 3 units of where they were thrown (104 of
  134). 4 sword lunges. No bot charged a plasma pistol: none held one (see the known limits).
- The plasma pistol test (`H2N_BOTS_TEST_PLASMA=1`, the 10 maps with one): 38 charges, 29 charged bolts, 23 of which
  took the enemy's shields, 4 let go too soon, 5 noob combo switches. Every full charge was let go on the enemy.
- **The trigger's pull:** a charged trigger goes by how far the trigger is pulled, not by the fire button. The game
  gives the action's pull at +0x14 to the unit's first weapon (the right hand) and +0x18 to the left (0x1505f0). The
  bots had them the other way round, so until bots39 a bot could not fire a plasma pistol in its right hand at all.
  The other triggers go by the buttons and did not change.
- **Venting:** after a charged bolt the pistol vents for about 1.4 s, and no trigger works until it stops. A charge
  started then began late and was cut short, so none is started while it vents.

**15 bots** (bots39, a full 16-player game, normal skill, 2027-01-01): free-for-all on Coagulation, Waterworks,
Headlong and Lockout, team games (8 against 8) on Lockout and Headlong, and a game started through the menus (Split
Screen, Midship). All 15 joined, spawned and scored each time, and every run ended cleanly.

- The game's update took 0.5 to 0.9 ms a tick (0.25 to 0.32 with 4 bots): under 3% of a tick. The senses made about
  65 line tests a tick (6 with 4 bots), 0.03 ms.
- 1,454 fights, 384 enemies down after a bot's shots, 249 bot deaths in the four free-for-all games. No bot died within
  3 s of spawning; 8 of Lockout's 143 deaths came within 5 s. A bot lived 11 s on Lockout (median) and 20 to 28 s on
  the larger maps.
- Falls: 2 of Lockout's 143 deaths in the free-for-all and 3 of its 36 in the team game, into the middle pit (fixed
  in bots40, below).

**Lockout's pit falls** (bots40, 2027-01-01). About once a game with 4 bots, and 2 or 3 times with 15, a bot fell into
Lockout's middle pit. The fall log (`H2N_BOTS_FALLLOG=1`) and the mesh dump (`H2N_BOTS_NAV_DUMP`) found four causes:

- **A fight took the feet mid-jump.** A plain jump link is not a traversal, so a fight that began on it took the stick
  a few ticks after the press. The jump came down short, on the slot between the floors. Now the route keeps the feet
  from the press until the landing, and no hunt or weapon trip starts then.
- **Stepping aside on the bridge.** A bot walking into a teammate stepped right with no look at the floor, off the
  1.2-wide bridge. It now steps aside only onto floor.
- **A long drop begun in the air.** A jump up onto the ledge landed past the long drop's takeoff; the drop began while
  the bot was in the air, its stall test ran during the flight, and it jumped at a run from a way back, over the
  landing and into the slot. A long drop now begins only from the ground.
- **Walking the curbs.** Routes went along the 0.2-wide curbs and wall tops beside the pit and over the slot from one
  curb to the other, and bots slid off. These are now ledges that routes keep off (above).

On the way, the long drops that land on a lift's pad were found to fail every time (Foundation's 16: the beam catches
the bot), and are now left out at load. Results, against bots39:

- Lockout, fall deaths: 4 bots 0 of 21 (1 of 24), 15 bots free-for-all 0 of 129 (2 of 143), 15 bots teams 0 of 50 (3
  of 36).
- All 12 maps, 4 bots: no falls (1); 733 fights (731), 173 enemies down after a bot's shots (161), 2,845 hits (2,793),
  91 blows (68), 140 grenades (157), 136 bot deaths (129).
- The goals test (`--cover`, 8 bots): 1,392 of 1,409 goals reached, 99% (bots39 the same on the 11 maps it finished:
  1,207 of 1,225 against 1,219 of 1,234). Lockout 75 of 75 (72), Foundation 96 of 96.
- Routes take fewer jumps and more long drops on Lockout (4 bots: 4 jumps and 28 long drops, against 8 and 19). A jump
  on Zanzibar at (6.49, 16.44) that was always hit or miss failed each time in one run: bots came to it still falling
  from a long drop that fails above it.

**Weapon memory, the noob combo's pair, strafes round things** (bots41, 2027-01-01), against bots40 above:

- All 12 maps, 4 bots, normal skill: 767 fights (733), 184 enemies down after a bot's shots (173), 2,962 hits
  (2,845), 110 blows (91), 147 grenades (140), 146 bot deaths (136), 2 times stuck (6). 148 trips went for a weapon
  from memory, and 384 remembered weapons were found gone (another had taken them). Strafes turned round something
  for 309 s. One fall (none): a bot shot beside Lockout's sniper rifle spawn (see the known limits).
- 8 bots, heroic, 5 minutes on Lockout, Midship and Colossus, with and without the plasma pistol test: no falls in
  the six games. An earlier bots41 build had 3 on Lockout: a strafe onto a curb and a fight's jump along its speed
  (now kept off ledges, and checked the way it is already going), and a push at a long drop's edge. The next had 2 on
  Lockout in the plasma test, one of them the curb route (the known limits). Three bots took up the pair. One took the
  pistol out to open (8.3 units, shields full), charged, let go at 4.8 units and took its magnum out; another kept
  the pistol out to open. In the plasma test: 49 charges, 42 charged bolts (27 took the shields), 19 noob combo
  switches. Without the test the pair is rare: the bot needs a precise gun and a pistol close together, and 8 heroic
  bots live about 30 seconds each.
- **The combo's pistol, first tries:** each plasma pistol got its own roll, so one went into the left hand (a plain
  bolt). A bot with the pair took a second SMG into its left hand, and its precise gun could not come out. A bot's
  weapon goal went back and forth between the combo's pistol and a plasma rifle for its left hand as the fight
  switched its gun. The opener never fired: the switches' wait after a switch just before held it back until the
  enemy's shields were down. Each of these is fixed (above).
- **Drops that fail:** of 6,645 plain drops tried in all the test logs, 96 failed. Every drop's landing floor begins
  within 0.3 units of its edge, so none is too long to walk off. The failures are a few links with other causes
  (the known limits).
- **The same every time:** a Lockout and a Midship game, recorded as films and played from the theatre: every position
  line, spawn, death and score the same.

## The objective test

`H2N_AUTOVARIANT` picks the autostart's game, and `scripts/bots_goal_check.py` sums a run's `bots: goal:` lines: the
game, the scores, the bot-seconds spent going, holding, carrying and hunting, the items taken up and let go, the ways
that failed, the deaths and the share of each minute the bots held the hill.

```
python scripts/bots_nav_all.py --exe <exe> --name obj --fight --stop 5400 --variants "ball:H2N_AUTOVARIANT=1 jugg:H2N_AUTOVARIANT=2 koth:H2N_AUTOVARIANT=3 ctf:H2N_AUTOVARIANT=4 assault:H2N_AUTOVARIANT=5 terr:H2N_AUTOVARIANT=6"
python scripts/bots_goal_check.py launcher/autotest/obj_* --out obj_summary.txt
```

The autostart's game has its signed-in player (Halo0001) standing idle where it spawned, on team 0, so a team game of
4 bots is three against two. In CTF, Assault and Territories each player's score is its team's.

**Results** (bots42, 2027-01-01), 4 bots, normal skill, 3 minutes a game:

- **With the objective and without (Lockout, bots42b):** with `H2N_BOTS_OBJECTIVES=0` the bots played every game as
  Slayer and none scored but Juggernaut (4, 4, -1, -1: hunters shot each other). Playing the objective: Oddball 41, 27,
  20 and 13; King of the Hill 14, 9, 7 and 5; CTF 2 captures; Assault 2 bombs armed; Territories 196 to 20; Juggernaut
  6, 3, 2 and 0.
- **All 12 maps, every game (bots42d; King of the Hill bots42j; Cyclotron's CTF and Juggernaut bots42e):** scores
  (the team games: team 0 against team 1; the others: the best bot):

  | Map | CTF | Assault | Oddball | King of the Hill (the hill held each minute) | Territories | Juggernaut |
  |---|---|---|---|---|---|---|
  | Lockout | 1 - 1 | 2 - 0 | 35 | 21 (52/45%) | 201 - 11 | 14 |
  | Midship | 1 - 0 | 3 - 0 | 43 | 58 (78/81%) | 177 - 137 | 5 |
  | Headlong | 1 - 1 | 0 - 0 | 28 | 15 (62/0%) | 100 - 95 | 8 |
  | Foundation | 1 - 0 | 1 - 0 | 32 | 40 (88/52%) | 115 - 93 | 5 |
  | Cyclotron | 2 - 0 | 1 - 1 | 38 | 18 (39/60%) | 147 - 111 | 7 |
  | Ascension | 0 - 0 | 1 - 0 | 37 | 40 (77/84%) | 220 - 97 | 4 |
  | Zanzibar | 0 - 0 | 0 - 1 | 64 | 27 (46/59%) | 0 - 139 | 3 |
  | Beaver Creek | 0 - 0 | 0 - 1 | 74 | 26 (62/44%) | 42 - 27 | 10 |
  | Burial Mounds | 0 - 0 | 0 - 0 | 40 | 32 (69/80%) | 185 - 60 | 7 |
  | Coagulation | 0 - 0 | 0 - 0 | 34 | 25 (67/35%) | 91 - 0 | 5 |
  | Colossus | 0 - 0 | 0 - 0 | 58 | 59 (64/88%) | 89 - 152 | 3 |
  | Waterworks | 0 - 0 | 0 - 0 | 53 | 26 (49/34%) | 104 - 91 | 8 |

  Every game was played on every map, and Oddball, King of the Hill, Territories and Juggernaut scored on all of them.
  CTF: 8 captures on 5 maps. On the other 7 a carrier cannot shoot and the way home is longer: their carriers held a
  flag 6 to 99 seconds in the three minutes and lost it each time. Assault: 11 bombs armed on 7 maps. Ways that
  failed: 0 to 2 a game.
- **King of the Hill's hills off the floor:** in bots42d no bot stood in Zanzibar's first hill (middle 14.33, -11.72,
  2.09) or Headlong's second (1.40, -23.10, 7.87) for a minute: their middle is off the mesh, so a bot had no way
  there. Foundation's two side hills, Burial Mounds' first and Coagulation's fourth have the same. Going to the floor
  nearest the middle (bots42e) took Zanzibar's from 0% to 37% of its minute. From one bot's place a route reached none
  of Headlong's (bots42g), so every bot's place is tried (bots42i). No bot's place reaches any of Headlong's second
  hill: trying route after route held it 9% of the minute with 48 failed ways, and bots42j played it as Slayer (0%;
  a bot that spawns up there holds it, 79% in one bots42g game). The walkway it is on was cut off: see the next
  results.
- **Slayer is as it was:** bots42j against bots41 on Lockout, Midship and Beaver Creek: every death the same.

**Headlong's upper walkway, a walk's way back** (bots43, 2027-01-01). Headlong's upper walkway (7.8 up, the second
hill's place, six player starts and a weapon spawn) could not be reached from the rest of the map: 57 of its 1,637 areas
were cut off from the core. A 45-degree slope at its edge (about 3.9, -23.0) looked like the missing way up, but the
game's own floor (`H2N_BOTS_PROBE`) showed that slope ending 1.1 above the floor below: a way down only, as h2r's mesh
has it. The way up is a ramp from the street (1.4, -12.4, 5.4) to a landing at 6.6 and two stairs from it to the
walkway, all in the mesh; but the landing's floor runs on under the stairs' foot, so h2r made the walks down the stairs
and none up. Each walk with no way back now gets one at load (above). Every map has some: Lockout 2, Coagulation 3,
Ascension 5, Cyclotron 5, Waterworks 7, Colossus 18, Burial Mounds 20, Headlong 37, Midship 46, Zanzibar 60, Beaver Creek
90, Foundation 152. Against bots42:

- Headlong's core reaches all 1,637 areas both ways (1,580). The goals test reached all seven goals on the walkway
  (bots42: the six it tried failed), Headlong 177 of 179 (175 of 181).
- The goals test, all 12 maps: 1,394 of 1,406 goals reached, 99% (bots42's 10 maps that finished: 1,213 of 1,229, 99%);
  63 ways that failed against 76, 205 times stuck against 226.
- The fight test, all 12 maps (Slayer): 772 fights (767), 189 enemies down after a bot's shots (184), 143 bot deaths
  (146), the same one fall. Ascension, Beaver Creek, Coagulation, Lockout and Waterworks played the same games. 8 times
  stuck (2): bots pressed against an enemy 0.4 units off, not on a walk back.
- King of the Hill on Headlong, 5 bots (the hill order that has the second hill): the second hill held 37% of its
  minute, no way failed.

## The vehicle test

The vehicle maps in a plain Slayer game (the autostart's) with the driver's trace:

```
python scripts/bots_nav_all.py --exe <exe> --name veh --fight --maps coagulation,headlong,waterworks,zanzibar,burial_mounds --bots 4 --stop 5400 --set H2N_BOTS_VEHICLE_LOG=2
```

**Results** (bots44, 2027-01-01), 4 bots, normal skill, a 3-minute game (driven, speed and the gun: its first two
minutes' logs):

| Map | Vehicles | Went for one, got in | Driven | Speed (median, 90th %) | Crawling | Driver's gun | Got out: wrecked, flipped | Turned over |
|---|---|---|---|---|---|---|---|---|
| Coagulation | 2 Warthogs, 2 Ghosts, 2 Banshees | 2, 2 | 55 s, 224 wu | 4.5, 5.2 | 6% | 15 s | 1, 0 | - |
| Headlong | 2 Warthogs, 2 Ghosts, 1 Banshee | 6, 6 | 152 s, 433 wu | 3.3, 5.1 | 19% | 38 s | 2, 3 | 3 of 4 |
| Waterworks | 2 Warthogs, 4 Ghosts, 2 Banshees | 9, 6 | 98 s, 335 wu | 3.5, 5.1 | 13% | 14 s | 2, 1 | 0 of 1 |
| Zanzibar | 2 Warthogs, 2 Ghosts | 6, 3 | 162 s, 535 wu | 3.2, 6.0 | 16% | - | 1, 0 | - |
| Burial Mounds | 1 Warthog, 1 Ghost | 5, 4 | 98 s, 340 wu | 3.5, 5.2 | 14% | 18 s | 1, 2 | 1 of 2 |

Speed is in world units a second, from the trace. Crawling is the share of the trace under 1 unit a second. Across
the whole games no bot got out stuck or for having nowhere to drive. The bots took 20 three-point turns and backed up
11 times when stuck. The flips left are mostly Ghosts hitting curbs (4 of 6).

How it got there (the same five maps):

- **bots44a:** getting in worked on every map through the game's own seat offer. But on Coagulation and Burial Mounds
  every vehicle route failed, and the bots got out at once.
- **bots44b, c:** the failures were "no room overhead": the ground, which is in the walls. The floor's winding (above)
  fixed it, and routes were found on every map.
- **bots44e, f:** a carrot 8 units on (h2r's 4 left the Warthogs weaving), a 0.6 throttle in turns (h2r's 0.35 left
  them crawling), backing up with the view the way to go, and the driver's gun.
- **bots44f:** 9 of the 17 get-outs were for a flipped vehicle.
- **bots44h:** turning vehicles over. 3 of 4 tries worked, in 0.5 to 4.7 seconds, and the bots got back in. The first
  try (bots44g) tapped X with the press's own bit, which the game's latches clear.
- **bots44i, j:** the narrower chase, the corner guard and the three-point turn. No Warthog flipped on Burial Mounds,
  and no bot got out stuck.

**As it was without vehicles:** bots44 against bots43, every death and score the same, in Slayer on Lockout, Midship,
Beaver Creek, Ascension, Colossus, Cyclotron and Foundation (no vehicles to take; Ascension's Banshee and Foundation's
turrets are left alone), and in Slayer on Zanzibar with `H2N_BOTS_VEHICLES=0`. On Headlong, Oddball, King of the
Hill, CTF, Assault and Territories played the same games. Juggernaut differed, because its hunters drove.

### Crews: the team test

Gunners and passengers need teammates, so the crew test is a team game (the autostart's with `H2N_AUTOTEAMS=1`):
7 bots and the idle player, 4 against 4, on the vehicle maps and Foundation (its two turrets):

```
python scripts/bots_nav_all.py --exe <exe> --name crew --fight --maps coagulation,headlong,waterworks,zanzibar,burial_mounds,foundation --bots 7 --stop 5400 --set H2N_AUTOTEAMS=1 H2N_BOTS_VEHICLE_LOG=2
```

**Results** (bots45, 2027-01-01), normal skill, a 3-minute game (the first two minutes' logs, but the hits are the
whole game's):

| Map | Went for a seat, got in | Driver, gun, passenger | Seconds on a gun, as a passenger | Driver waiting | A crew's trigger pulls | Hits: gunners, passengers |
|---|---|---|---|---|---|---|
| Coagulation | 9, 2 | 2, 0, 0 | - | - | - | - |
| Headlong | 9, 9 | 6, 2, 1 | 60, 34 | 8 s | 79 | 96, 70 |
| Waterworks | 16, 4 | 4, 0, 0 | - (a turret later: 17 pulls) | 3 s | - | 11, - |
| Zanzibar | 17, 12 | 8, 3, 1 | 46, 19 | 7 s | 12 | 3, 0 |
| Burial Mounds | 6, 6 | 2, 3, 1 | 91, 31 | 3 s | 23 | 9, 0 |
| Foundation | 3, 2 | 0, 2, 0 | 19, - | - | 23 | 19, - |

A hit is a tick the target's shields or body went down after the crew's shot, so an automatic gun's burst can count
several. Zanzibar's gunners mostly had the Gauss cannon: a shot each 0.8 seconds, so few pulls. On Coagulation the
bases are far apart and each Warthog's driver had no teammate near to crew it. Waterworks' turret is on a platform
the routes reach slowly (one bot gave up after 12 seconds; another got on later). The passengers' misses on Burial
Mounds were with a spray gun at 25 units, past its reach. In free-for-all (the vehicle test above) there are no crews,
but the turrets were manned on Headlong and Waterworks (26 and 41 seconds, 17 and 34 pulls).

How it got there:

- **bots45a:** bots got in, but no crew fired. The gunners' enemies were 22 to 28 units off, past a spray gun's reach
  on foot. The Warthog's gun's second seat and a Ghost's "gun" were boarding seats taken for gunners' seats, and a
  passenger was taken for a turret's gunner.
- **bots45b:** a vehicle's gun fires out to 40 units, boarding seats are left alone, and a rider of the same vehicle
  is out of the line of fire. The crews fired.
- **bots45c:** within 5 units of its seat a bot gets in even with an enemy come. Before, an enemy in sight turned it
  back from a turret at its foot.
- **bots45d:** the driver waits 2.5 seconds, not 1, for a teammate bot near. A bot looks for a seat only after 1.5
  seconds of calm, so the Warthog had often left first. Gunners went from 2 to 3 on both Burial Mounds and Zanzibar.

**As it was without crews:** bots45 against bots44, every death and score the same, in Slayer on Lockout, Midship,
Beaver Creek, Ascension, Colossus and Cyclotron, and on Zanzibar with `H2N_BOTS_VEHICLES=0`. Foundation differs (its
turrets are manned now). On Headlong, Oddball, King of the Hill, CTF, Assault and Territories played the same games;
Juggernaut differed, because a hunter manned a turret. The vehicle maps in free-for-all all differ: a rider's own
vehicle no longer blocks its sight, and a driver's shots are heard as a player's are. Their numbers are bots44's
(Headlong 438 units driven against 433, Zanzibar 535 against 535).

### Fighting vehicles: the tests

The vehicle test above in free-for-all with 7 bots, and the crew test (4 against 4):

```
python scripts/bots_nav_all.py --exe <exe> --name vf --fight --maps coagulation,headlong,waterworks,zanzibar,burial_mounds --bots 7 --stop 5400 --set H2N_BOTS_VEHICLE_LOG=1
```

**Results** (bots46, 2027-01-01), normal skill, a 3-minute game each (circling: the first two minutes' logs):

| Map | Game | Dodges (of one heard) | Run over | Boardings tried, got on, took the seat or threw its rider out | Rockets held for a lock, fired locked | Circling for a crew |
|---|---|---|---|---|---|---|
| Coagulation | free-for-all | 8 (2) | 0 | 11, 5, 4 | - | - |
| Headlong | free-for-all | 2 (1) | 0 | 2, 1, 1 | 1, 1 | - |
| Waterworks | free-for-all | 6 (1) | 0 | 5, 2, 2 | - | - |
| Zanzibar | free-for-all | 14 (2) | 1 | 12, 7, 7 | - | - |
| Burial Mounds | free-for-all | 2 (0) | 0 | 3, 1, 0 | 1, 1 | - |
| Coagulation | 4 v 4 | 7 (4) | 0 | 2, 1, 1 | 4, 1 | - |
| Headlong | 4 v 4 | 5 (3) | 0 | 4, 3, 2 | 3, 3 | 4 s |
| Waterworks | 4 v 4 | 9 (1) | 2 | 5, 2, 1 | 6, 4 | - |
| Zanzibar | 4 v 4 | 3 (1) | 0 | 3, 0, 0 | - | 27 s |
| Burial Mounds | 4 v 4 | 3 (3) | 0 | 1, 0, 0 | 1, 1 | 6 s |

Foundation (turrets only) had none of it.

- **Run over:** in the five free-for-all games with dodging off (`H2N_BOTS_VEHICLE_FIGHT=14`), 4 bots were run over
  (8 in two sets of five games). With the dodge of a driver seen only, 3; with an engine heard too, 3; with boarding
  bots dodging too (bots46), 1. The few left were mostly bots dodging and hit anyway (a Warthog at 7 units a second) or
  a vehicle barely over 3 units a second. The numbers are small: bots seldom drive at one another.
- **Boarding:** the ones that did not get on gave up because the vehicle got away (4), the rider got out first (4),
  the game offered no seat (3, the vehicle turning away) or the seat took it nowhere (1).
- **The rocket's lock:** every lock took 0.53 seconds, at 5 to 17 units. Five holds were let go at once, the
  launcher still idle 3 ticks after the press (the game had no target for it yet, so the press fired a plain rocket).

How it got there (the same maps):

- **bots46a:** on Zanzibar two bots traded one Ghost 17 times a minute: each thrown-out driver boarded straight back.
  Boarding seats that want an enemy aboard (bit 14) took the bots nowhere on Waterworks and Burial Mounds.
- **bots46b:** a vehicle a bot was put out of is left alone 10 seconds, and bit-14 seats are left out. Zanzibar's
  boardings went from 21 to 5.
- **bots46c:** most run-overs had had no dodge: the vehicle came from behind, unseen, or the bot was boarding. An
  engine heard within 12 units now counts, and 3 units a second is fast enough to dodge (the slowest run-over was 3.3).
- **bots46d:** in bots46c every run-over the dodge missed came while boarding the vehicle that hit it, so a boarding bot dodges too.

**As it was without vehicles fought:** bots46 against bots45, every death and score the same, in Slayer on Lockout,
Midship, Beaver Creek, Ascension, Colossus and Cyclotron, and on Headlong in Oddball, Juggernaut, King of the Hill,
CTF, Assault and Territories.

The idle player is idle only while no one touches the controls: a test window takes the focus when it starts, and then
takes a real controller's or keyboard's input. In one run player 0 moved about, shot and flew a Banshee that way.

## Known limits

- **Midship:** h2r's landings for its two lower lifts are higher than the lifts carry a bot (they top out about 1 unit
  short of the deck). The bots give these lifts up and go round.
- **Colossus:** the lift pad at (-10.3, 20.1) lifts nothing; it is given up. Six crouch jumps take off on the middle
  lift's pad; they are given up at load.
- **Waterworks:** two crouch jumps (at -58.1 31.2 and -3.9 -17.1) have their takeoff marked 0.85 above the floor
  there, so the step is 1.6, beyond a crouch jump. Two more on the upper row (at -33.5 -5.5 and -28.5 -5.5) take off
  from a sloped perch that a bot slides off before it can line up. All four are given up after three fails.
- **Long drops that fail:** a third of Cyclotron's long drops, Foundation's two off its middle at (±7.4, 0, -0.6) and
  four of Zanzibar's hold a bot against something partway down, and each is given up after two fails. On Foundation it
  is not something in the way: the game's own collision (the structure, its instanced geometry and every object) finds
  nothing there. (Most of Foundation's other failing drops landed on a lift's pad, whose beam caught the bot on the way
  down; since bots40 those are left out at load.) Checking all long
  drops and crouch jumps with the game's collision (`H2N_BOTS_NAV_GAMECHECK=1`) finds crates, machines and scenery on
  other maps, but of 20 links it left out on 6 maps 13 had landed (crates get pushed aside, machines move): 83% of links
  landed with it and without it.
- **Lockout's pit:** its north curb (from (-4.6, -3.7) to (0.2, -4.0), 0.3 units wide and 0.4 high) is not a ledge,
  because a wider floor meets it at a slant. A sliver of floor beside it has no link in h2r's mesh. So a route from the
  bridge to the floor north of it jumps onto the curb and drops off it, and three bots in the test logs went over the
  far side into the pit that way. A bot shot at the edge beside the sniper rifle's spawn is sometimes thrown off it at
  4 units a second (no jump, the stick the other way) and falls past the walkway. This is the one fall in the 12-map
  run (the same game each time). A drop at (-2.3, 0.9, -10.0) holds a bot above it (10 of 11 tries) and is given up
  after three fails.
- **The fight's limits (phase 4):** a plasma pistol in a bot's left hand fires plain bolts. A bot takes a plasma pistol into its right hand only to pair it with a precise gun, or when
  its guns are dry.
- **Sight through see-through surfaces:** the game's line test lets sight through some surfaces that h2r's walls have,
  as it lets an explosion's damage through: Beaver Creek's thin plate over the base (a bot standing on it was seen from
  below, 2.7 units off).
- **Moving geometry:** the mesh comes from the map's fixed geometry only. Doors, gates and vehicles are found by
  getting stuck on them.
- **Objective games:** a carrier never drops the flag, the ball or the bomb to shoot (a player can), so on big maps
  it is often killed on the way home. With "flag at home to score" on, a carrier waits at home with the flag instead
  of helping get its own back. Games of more than two teams and menu-started objective games have not been tested (the
  autostart makes two teams). A bot playing the objective takes no vehicle, so a carrier never drives the flag home.
- **Vehicles (phase 5):** the bots do not fly a Banshee (one taken by boarding they get out of) and do not get out
  to fight. A bot boards only from the ground beside the vehicle (it does not jump onto one), not through the seats
  that want an enemy aboard, and only a vehicle going no faster than its seat takes a boarder. A driver circles for its
  crew only with an enemy seen near; otherwise it drives as it does alone. Easy bots do not dodge, board or hold the
  rocket for a lock. A bot takes a gun or a passenger's seat only while the Warthog is almost
  still, so a human driver has to stop for it, and a human standing by a vehicle keeps the bots off all its seats.
  Ghosts still flip on curbs now and then (the bots turn them back over). The routes come from the foot mesh, so
  scenery and crates the mesh does not have are found by getting stuck on them.
- **Cyclotron:** a test run there now and then stops in the game's own sound code (`looping_sound_feed_voice` reads a
  null pointer: 4 runs so far, the same place each time, with bots of many builds). It is not the bots' code; run it
  again.
- **Films:** films replay the bots' recorded actions, so replays do not depend on the bots' code. They replay on the
  PC that recorded them.

## What is left (2027-01-01)

In the order suggested:

1. **Untested paths** (cheap, automated): objective games started from the menus (the tests start them with
   `H2N_AUTOVARIANT`), and games of more than two teams (the autostart makes two).
2. **Gameplay gaps** (see "Known limits" above):
   - a carrier of the flag, the ball or the bomb never drops it to shoot, so on big maps a CTF carrier is often killed
     on the way home. This is the weakest part of CTF: do it first of these;
   - a bot playing the objective takes no vehicle, so no carrier drives the flag home;
   - bots do not get out of a vehicle to fight, and board only from the ground beside it;
   - a bot takes a Warthog's gun only while it is almost still: a human driver has to stop for it.
3. **Flying the Banshee:** the last of phase 5, and the biggest piece left. A bot that boards a Banshee gets out. The
   navigation mesh is the ground's only, so flight needs its own ways through the air, a height to keep and places to
   land.
4. **The navigation files' faults** (see "Known limits"): Midship's lower lifts, Waterworks' four crouch jumps, the long
   drops that hold a bot on Cyclotron, Foundation and Zanzibar, and Lockout's north curb. The bots give these up and go
   round; a fall into Lockout's pit is still possible now and then.
5. **Decisions for the project:**
   - the README's Legal section names `launcher/bots/` as the one exception to "no game data" (the files hold the
     maps' collision geometry): its wording;
   - the fight's rules and numbers by skill come from OpenCE's bots, which are AGPL-3.0 (H2Classic is GPL-3.0-or-later
     with an additional permission for the Xbox SDK): whether `bots_fight.c` counts as derived from OpenCE's code.
6. **Housekeeping:**
   - a release needs the `bots\` folder beside the exe (`launcher/bots/`); nothing in the repository packages
     releases;
   - the build scripts outside the repository (`h2c-build/build_wt.sh`, `build_v10.sh`, `build_clangmix4.sh`, which
     `clangmix15/link.sh` runs) do not list the bots' files, so they no longer link main; the repository's
     `tools/build3.sh`, `tools/clang/build_port.sh` and `tools/clang/build_clangmix4.sh` do;
   - the `bots-wt` worktree (branch `bots-phase0`, all of it in main) can be removed.

Not planned: bots in System Link or co-op games. They join split screen games only, and the Bots item is on split
screen's Custom Game Setup only.

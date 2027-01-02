The bots' navigation files, one for each multiplayer map, made by h2r's tool (h2.exe bots nav <map> --data
<folder>) from the maps of the Halo 2 disc (game version 1.0); scripts/bots_nav_build.py makes them again.

What is in them: the map's walkable areas and the ways between them (walks, drops, jumps, crouch jumps, lifts,
teleporters), and the map's collision surfaces as triangles (the bots' walls and line of sight).

Where the game looks for a map's file (layer3/bots_nav.c): H2N_BOTS_NAV_DIR when it is set; else h2classic\bots,
then bots\ beside the exe (the copy H2Classic ships: launcher\bots in the repository). Each file carries the
fingerprint of the map file it was made from; a file made from another build of the map is not used (the bots
wander), unless H2N_BOTS_NAV_ANYMAP=1.

tool: h2r ecd07e234d 2026-12-19, h2.exe of 2026-12-21 (file format 4, generator 8)

ascension      format 4, generator 8, map fingerprint 350efbb5c734ac23 (copied)
beavercreek    format 4, generator 8, map fingerprint 8f86889e13e9e948 (copied)
burial_mounds  format 4, generator 8, map fingerprint e1ef0d81f9d9e8a9 (copied)
coagulation    format 4, generator 8, map fingerprint bee76d7eb4237cd8 (copied)
colossus       format 4, generator 8, map fingerprint c9ce515ac3621acf (copied)
cyclotron      format 4, generator 8, map fingerprint 5b5db84ac3ba6108 (copied)
foundation     format 4, generator 8, map fingerprint 99ccbfbd5dda888d (copied)
headlong       format 4, generator 8, map fingerprint 6189b869532e6e88 (copied)
lockout        format 4, generator 8, map fingerprint 59e5f96538d988a8 (copied)
midship        format 4, generator 8, map fingerprint 3c6c35c9c2787899 (copied)
waterworks     format 4, generator 8, map fingerprint ad0da406e7960e67 (copied)
zanzibar       format 4, generator 8, map fingerprint bdef38023003b306 (copied)

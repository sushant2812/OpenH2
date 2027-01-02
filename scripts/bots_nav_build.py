"""bots_nav_build.py - the bots' navigation files (bots, phase 2): one <map>.0.bots per multiplayer map, made by h2r's own
tool from the disc's maps, put where the game looks for them.

python scripts/bots_nav_build.py [--maps-dir "<disc>\\maps"] [--out <folder>] [--h2 <h2r's h2.exe>] [--maps a,b] [--force]

The game (layer3/bots_nav.c) reads H2N_BOTS_NAV_DIR when it is set; else .\\h2classic\\bots below its working folder (the
launcher's h2classic\\bots, the default --out here), then bots\\ beside the exe: H2Classic ships the 12 files there
(launcher\\bots in the repository; --out <repository>\\launcher\\bots makes that copy again). Each file is stamped with the fingerprint of the map it was made from (FNV-1a
over the map's 0x800-byte cache header, h2r crates/live/bots/src/autonav.rs); a file whose stamp matches the map is up to
date and is kept unless --force. A file already made elsewhere (--from, h2c-build/botsnav_data/bots by default) with the
right stamp is copied instead of made again: h2r's tool takes 17-40 s a map.

The tool: `h2.exe bots nav <map> --data <folder>` writes <folder>/bots/<map>.0.bots (and .vis and .spots, which the game
does not read). Made and checked with h2r ecd07e234d (2026-12-19), its h2.exe of 2026-12-21: file format 4, generator 8.
A README.txt in --out records the tool and map each file came from."""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time

MAPS = ["ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron", "foundation", "headlong",
        "lockout", "midship", "waterworks", "zanzibar"]
H2 = r"G:\RecompProjects\h2r\target\release\h2.exe"
H2R = r"G:\RecompProjects\h2r"
MAPS_DIR = r"G:\RecompProjects\Maps\xbox maps\maps"
OUT = r"G:\RecompProjects\Halo-2-Classic\launcher\h2classic\bots"
FROM = r"G:\RecompProjects\h2c-build\botsnav_data\bots"


def map_fingerprint(path):
    """h2r's fingerprint of a map file: FNV-1a 64 over its cache header"""
    with open(path, "rb") as f:
        head = f.read(0x800)
    if len(head) < 0x800 or head[:4] != b"daeh":
        return None
    h = 0xCBF29CE484222325
    for b in head:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def file_stamp(path):
    """a .bots file's (format, generator, fingerprint), or None"""
    try:
        with open(path, "rb") as f:
            head = f.read(20)
    except OSError:
        return None
    if len(head) < 20 or head[:4] != b"H2BT":
        return None
    return struct.unpack("<IIQ", head[4:20])


def h2r_version(h2):
    try:
        rev = subprocess.run(["git", "-C", H2R, "log", "-1", "--format=%h %cd", "--date=short"], capture_output=True, text=True).stdout.strip()
    except OSError:
        rev = ""
    built = time.strftime("%Y-%m-%d", time.localtime(os.path.getmtime(h2))) if os.path.exists(h2) else "?"
    return "h2r %s, h2.exe of %s" % (rev or "(repo not found)", built)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--maps-dir", default=MAPS_DIR)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--h2", default=H2)
    ap.add_argument("--from", dest="source", default=FROM, help="a folder of files already made, copied when their stamp is right")
    ap.add_argument("--maps", default=",".join(MAPS))
    ap.add_argument("--force", action="store_true", help="make every file again with the tool")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    version = h2r_version(args.h2)
    notes, bad = [], 0
    for m in args.maps.split(","):
        src = os.path.join(args.maps_dir, m + ".map")
        dst = os.path.join(args.out, m + ".0.bots")
        if not os.path.exists(src):
            print("%-14s NO MAP (%s)" % (m, src)); bad += 1
            continue
        want = map_fingerprint(src)
        have = file_stamp(dst)
        if have and have[2] == want and not args.force:
            print("%-14s up to date (generator %d)" % (m, have[1])); notes.append((m, have, "kept"))
            continue
        old = file_stamp(os.path.join(args.source, m + ".0.bots")) if args.source else None
        if old and old[2] == want and not args.force:
            shutil.copyfile(os.path.join(args.source, m + ".0.bots"), dst)
            print("%-14s copied from %s (generator %d)" % (m, args.source, old[1])); notes.append((m, old, "copied"))
            continue
        if not os.path.exists(args.h2):
            print("%-14s NO TOOL to make it (%s)" % (m, args.h2)); bad += 1
            continue
        with tempfile.TemporaryDirectory() as tmp:
            t0 = time.time()
            r = subprocess.run([args.h2, "bots", "nav", src, "--data", tmp], capture_output=True, text=True)
            made = os.path.join(tmp, "bots", m + ".0.bots")
            stamp = file_stamp(made)
            if r.returncode or not stamp or stamp[2] != want:
                print("%-14s FAILED (exit %d): %s" % (m, r.returncode, (r.stderr or r.stdout).strip().splitlines()[-1:] or "")); bad += 1
                continue
            shutil.copyfile(made, dst)
            print("%-14s made in %.0f s (generator %d)" % (m, time.time() - t0, stamp[1])); notes.append((m, stamp, "made"))
    with open(os.path.join(args.out, "README.txt"), "w") as f:
        f.write("The bots' navigation files, one for each multiplayer map, made by h2r's tool (h2.exe bots nav <map> --data\n"
                "<folder>) from the maps of the Halo 2 disc (game version 1.0); scripts/bots_nav_build.py makes them again.\n\n"
                "What is in them: the map's walkable areas and the ways between them (walks, drops, jumps, crouch jumps, lifts,\n"
                "teleporters), and the map's collision surfaces as triangles (the bots' walls and line of sight).\n\n"
                "Where the game looks for a map's file (layer3/bots_nav.c): H2N_BOTS_NAV_DIR when it is set; else h2classic\\bots,\n"
                "then bots\\ beside the exe (the copy H2Classic ships: launcher\\bots in the repository). Each file carries the\n"
                "fingerprint of the map file it was made from; a file made from another build of the map is not used (the bots\n"
                "wander), unless H2N_BOTS_NAV_ANYMAP=1.\n\n")
        f.write("tool: %s (file format 4, generator 8)\n\n" % version)
        for m, (fmt, gen, fp), how in notes:
            f.write("%-14s format %d, generator %d, map fingerprint %016x (%s)\n" % (m, fmt, gen, fp, how))
    print("%d of %d ready in %s" % (len(notes), len(args.maps.split(",")), args.out))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

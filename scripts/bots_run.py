"""bots_run.py (run as: python h2c-build/gamelock.py python scripts/bots_run.py ...)

bots_run.py [--map lockout] [--bots 3] [--kill 10] [--stop 1800] [--exe H2C_bots1_test.exe]

One automated bots run: the game started in a home folder of its own (launcher/autotest/bots_home: its own log,
settings, profile and saves; the discs and HUD art linked), the menus signed in by scripted presses, a local
multiplayer game started on the map with N bots (H2N_AUTOSTART=mp:<map>, H2N_BOTS), a bot killed every K seconds
(H2N_BOTS_KILL), stopped at level tick S (30 a second). Then the log's "bots:" lines are read into a verdict.

Navigation (phase 2): the bots read each map's mesh from --navdir (H2N_BOTS_NAV_DIR; made by h2r's `h2 bots nav`).
--drive visit sends every bot to every player start and weapon spawn in turn; the verdict counts the goals reached
and lists each one failed and why. --kill 0 for it (a kill fails the goal the bot was on).
Run it through h2c-build/gamelock.py; it refuses to start while any game process is up."""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import time

LAUNCHER = r"G:\RecompProjects\Halo-2-Classic\launcher"
NAVDIR = r"G:\RecompProjects\h2c-build\botsnav_data\bots"
GAME = os.path.join(LAUNCHER, "h2classic")
HOME = os.path.join(LAUNCHER, "autotest", "bots_home")

BASE_ENV = {
    "H2N_DISPLAY": "windowed", "H2N_WINDOW_SIZE": "1280x720",
    "H2N_FIXEDSTEP": "1", "H2N_HZ": "60", "H2N_VSYNC": "on", "H2N_UNLOCK": "1", "H2N_FPSLIMIT": "0", "H2N_FPS": "0",
    "H2N_SKIPINTRO": "1", "H2N_SKIPATTRACT": "1", "H2N_AUTOSEED": "1",
    "H2N_SECONDS": "900", "H2N_TEXSTREAM": "1", "H2N_TEXTHREAD": "0",
    "H2N_KEYS": "start@f900,a@f1300,a@f1700", "H2N_STOPFRAME": "40000",
}


SESSION_ROUTE = "down@f2100,down@f2250,a@f2400,start@f2700,a@f4000"   # main menu: Split Screen; profile screen: Start; lobby: Start Game (5 s countdown)
# two players (H2N_TESTPADS=2, port 2's presses as 2:name): on the profile screen player 2 joins (A), takes the next
# profile (A) and goes on (A) to the lobby; then both move about a little in the game (@t: level ticks, which count
# from a film's start - with --film; the lobby's countdown ends near frame 7700)
SESSION_ROUTE2 = ("down@f2100,down@f2250,a@f2400,2:a@f2700,2:a@f3000,2:a@f3300,a@f4000,"
                  "forward@t60*90,2:forward@t60*120,2:lookleft@t100*40,lookright@t120*30,2:rt@t200*40,a@t250,2:straferight@t260*60")


def game_running():
    out = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout.lower()
    names = [line.split(",")[0].strip('"') for line in out.splitlines() if line]
    return [n for n in names if n.startswith(("h2c", "halo2", "h2classic"))]


def make_home():
    """the run's own folder (bots_home, or bots_home<N> with --home N), as determinism.py --parallel makes its mirrors"""
    game = os.path.join(HOME, "h2classic")
    os.makedirs(os.path.join(game, "N"), exist_ok=True)
    links = [(os.path.join(HOME, "Roms"), os.path.join(LAUNCHER, "Roms"))]
    links += [(os.path.join(game, d), os.path.join(GAME, d)) for d in ("hud_dump", "hud_hires") if os.path.isdir(os.path.join(GAME, d))]
    for link, target in links:
        if not os.path.exists(link):
            subprocess.run(["cmd", "/c", "mklink", "/J", link, target], capture_output=True, check=True)
    for d in ("Z", "G", "U"):
        if not os.path.isdir(os.path.join(game, d)) and os.path.isdir(os.path.join(GAME, d)):
            shutil.copytree(os.path.join(GAME, d), os.path.join(game, d))
    for f in ("launcher.json", "shaders.bin", "settings.ini"):
        if not os.path.exists(os.path.join(game, f)) and os.path.exists(os.path.join(GAME, f)):
            shutil.copy(os.path.join(GAME, f), os.path.join(game, f))
    # the files a run writes that change the next run's menus (the main menu opens on the item last chosen): put back
    # each run from a snapshot of the user's own (made once), so the menu route's presses land where they did
    snap = os.path.join(HOME, "snapshot")
    kept = [os.path.join("Z", "preferences.dat"), os.path.join("N", "savegame0.bin"), os.path.join("N", "savegame1.bin")]
    if not os.path.isdir(snap):
        for f in kept:
            if os.path.exists(os.path.join(GAME, f)):
                os.makedirs(os.path.dirname(os.path.join(snap, f)), exist_ok=True)
                shutil.copy(os.path.join(GAME, f), os.path.join(snap, f))
    for f in kept:
        if os.path.exists(os.path.join(snap, f)):
            shutil.copy(os.path.join(snap, f), os.path.join(game, f))
        elif os.path.exists(os.path.join(game, f)):
            os.remove(os.path.join(game, f))


def verdict(log, bots):
    lines = [l.rstrip() for l in open(log, errors="replace") if "bots:" in l or "autotest:" in l or "*** " in l]
    shown = [l for l in lines if not re.search(r"bots: nav: Bot \d+ reached|bots: nav: Bot \d+ traversal .*: landed|bots: nav: links: Bot \d+: .*: landed after|bots: nav: trace: |bots: tick \d+: \d+ player\(s\) in the game", l)] if len(lines) > 60 else lines
    for l in shown:
        print("  " + l[:220])
    if len(shown) < len(lines):
        print("  (%d goal-reached and summary lines not shown: %s)" % (len(lines) - len(shown), log))
    text = "\n".join(lines)
    names = ["Bot %d" % (i + 1) for i in range(bots)]
    joined = [n for n in names if re.search(r"\(%s, a bot\) in the game" % n, text)]
    spawned = [n for n in names if re.search(r"\(%s\) spawned" % n, text)]
    killed = re.findall(r"test: killing player \d+ \((Bot \d+)\)", text)
    respawned = []
    for n in set(killed):
        after = text[text.find("killing player") :]
        if re.search(r"\(%s\) has no unit \(died\)[\s\S]*\(%s\) spawned" % (n, n), after):
            respawned.append(n)
    left = re.findall(r"player (\d+) left the game", text)
    print()
    print("verdict:")
    print("  bots added:     %s" % ("yes" if "bot(s) added" in text else "NO"))
    print("  in the game:    %d of %d %s" % (len(joined), bots, joined))
    print("  spawned:        %d of %d %s" % (len(spawned), bots, spawned))
    print("  killed (test):  %d %s" % (len(killed), killed))
    print("  respawned:      %d of %d killed %s" % (len(respawned), len(set(killed)), sorted(respawned)))
    print("  left the game:  %s" % (left or "none"))
    drive = re.findall(r"bots: drive: (Bot \d+) ([a-z ]+): (.*) - (ok|FAIL|skipped.*)$", text, re.M)
    if drive:
        by = {}
        for bot, what, detail, result in drive:
            by.setdefault(what, []).append(result.split(" ")[0])
        print("  controls (test drive), per control: ok / FAIL / skipped")
        for what, results in by.items():
            print("    %-16s %d / %d / %d" % (what, results.count("ok"), results.count("FAIL"), results.count("skipped")))
    mesh = re.search(r"bots: nav: (\S+): (\d+) areas .*", text)
    nomesh = re.search(r"bots: nav: no navigation file for (\S+)", text)
    if mesh or nomesh:
        print("  nav mesh:       %s" % (mesh.group(0)[len("bots: nav: "):][:160] if mesh else "NONE for " + nomesh.group(1)))
    goals = re.search(r"bots: nav: \S+: (\d+) player starts and (\d+) weapon spawns", text)
    reached = re.findall(r"bots: nav: (Bot \d+) reached (player start|weapon spawn|a point) ?(\d*) .* in ([\d.]+) s", text)
    failed = re.findall(r"bots: nav: (Bot \d+) FAILED (player start|weapon spawn|a point) ?(\d*) \(([^)]*)\) after ([\d.]+) s: (.*)$", text, re.M)
    if goals or reached or failed:
        if goals:
            print("  goals:          %s player starts, %s weapon spawns" % goals.groups())
        total = len(reached) + len(failed)
        print("  goals tried:    %d, reached %d (%.0f%%), failed %d" % (total, len(reached), 100.0 * len(reached) / max(total, 1), len(failed)))
        if reached:
            times = sorted(float(r[3]) for r in reached)
            print("  time to reach:  median %.1f s, slowest %.1f s" % (times[len(times) // 2], times[-1]))
        per = {}
        for bot, what, index, at, secs, why in failed:
            per.setdefault((what, index), []).append((bot, why.split(" (")[0]))
        for (what, index), who in sorted(per.items()):
            ok = sum(1 for r in reached if r[1] == what and r[2] == index)
            print("    FAILED %s %s (%d of %d tries): %s" % (what, index, len(who), len(who) + ok, "; ".join("%s %s" % w for w in who)[:180]))
    trav = re.findall(r"bots: nav: Bot \d+ traversal (.+?) from .*: (landed|came down elsewhere|FAILED) after", text)
    if trav:
        kinds = sorted(set(k for k, _ in trav))
        print("  traversals:     " + ", ".join("%s %d/%d landed%s" % (k, sum(1 for t in trav if t == (k, "landed")), sum(1 for t in trav if t[0] == k),
              " (%d elsewhere)" % sum(1 for t in trav if t == (k, "came down elsewhere")) if (k, "came down elsewhere") in trav else "") for k in kinds))
    given = re.findall(r"bots: nav: \S+: the (.+?) at ([-\d. ]+) failed (?:twice|three times)", text)
    for k, at in given:
        print("    given up: the %s at %s" % (k, at))
    links = re.findall(r"bots: nav: links: (Bot \d+|\(none\)): (.+?) (\d+) from ([-\d. ]+) to ([-\d. ]+): (landed|came down elsewhere|FAILED|never got to it|route over, no traversal seen) after ([\d.]+) s(.*?)(?: \(at [-\d. ]+\))?$", text, re.M)
    listed = re.search(r"bots: nav: links: (\d+) links to try on \S+: (.*)", text)
    if listed or links:
        results = ["landed", "came down elsewhere", "FAILED", "never got to it", "route over, no traversal seen"]
        if listed:
            print("  links:          %s to try (%s)" % listed.groups())
        print("  links tried:    %d%s" % (len(links), "; every one tried" if "links: every link tried" in text else "; NOT all tried"))
        for k in sorted(set(l[1] for l in links)):
            mine = [l for l in links if l[1] == k]
            n = {r: sum(1 for l in mine if l[5] == r) for r in results}
            print("    %-14s %d/%d landed, %d elsewhere, %d failed, %d never got to it, %d unseen" % (k, n["landed"], len(mine), n["came down elsewhere"], n["FAILED"], n["never got to it"], n["route over, no traversal seen"]))
        for bot, k, index, a, b, result, secs, why in links:
            if result != "landed":
                print("    %s %s %s from %s to %s (%s%s)" % ("FAILED" if result == "FAILED" else result, k, index, a, b, bot, why))
    still = standing(text)
    if still:
        print("  standing:       %.1f%% of %d bot-seconds" % still)


def standing(text):
    """the share of bot-seconds standing (moved < 0.5 in a second of the trace, or no trace: idle) - how stop-start it is"""
    last, still, total = {}, 0, 0
    for t, b, x, y in re.findall(r"trace: tick (\d+): (Bot \d+) at (-?[\d.]+) (-?[\d.]+) ", text):
        t = int(t)
        if t % 30:
            continue
        if b in last:
            t0, x0, y0 = last[b]
            gap = (t - t0) // 30
            if 1 <= gap <= 5:   # (a longer gap is a death and the respawn)
                total += gap
                still += gap - 1 + (((float(x) - x0) ** 2 + (float(y) - y0) ** 2) ** 0.5 < 0.5)
        last[b] = (t, float(x), float(y))
    return (100.0 * still / total, total) if total else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default="lockout")
    ap.add_argument("--bots", type=int, default=3)
    ap.add_argument("--kill", type=int, default=10)
    ap.add_argument("--set", nargs="*", default=[], help="more settings for the run, NAME=value (H2N_RECORD=..., H2N_REPLAY=...)")
    ap.add_argument("--drive", default="roam", help="the bots' controls: roam (routes over the nav mesh), visit (every start and weapon spawn in turn, checked), cover (every goal once, shared out; stops when done), links (every jump and traversal once, shared out; stops when done), wander, test (each control in turn, checked), stand")
    ap.add_argument("--navdir", default=NAVDIR, help="the folder of the maps' navigation files (<map>.0.bots; H2N_BOTS_NAV_DIR)")
    ap.add_argument("--stop", type=int, default=1800)
    ap.add_argument("--shot-every", type=int, default=300)
    ap.add_argument("--exe", default="H2C_bots1_test.exe")
    ap.add_argument("--name", default="bots")
    ap.add_argument("--timeout", type=int, default=420)
    ap.add_argument("--session", action="store_true", help="start the game the way a player does: Split Screen, Start on the profile screen, A on Start Game (the lobby's map and game type); stops at frame 9000")
    ap.add_argument("--menu", default=None, help="no autostart: these presses after signing in (name@fN,...), to start a game through the menus")
    ap.add_argument("--stopframe", type=int, default=6000, help="with --menu: stop at this frame (60 a second)")
    ap.add_argument("--shot-frames", type=int, default=0, help="with --menu: a picture every this many frames")
    ap.add_argument("--players", type=int, default=1, help="with --session: 2 = a second player joins on port 2 (H2N_TESTPADS=2) and both move a little")
    ap.add_argument("--film", default=None, help="record each game as a film into this folder (H2N_FILMS=1, H2N_FILMS_DIR); without it films are off")
    ap.add_argument("--home", type=int, default=1, help="the run's home folder: 1 bots_home, N bots_home<N> (runs alongside each other: scripts/bots_nav_all.py --parallel)")
    ap.add_argument("--no-check", action="store_true", help="start even with a game up (bots_nav_all.py --parallel checks once, holding the game lock, and starts its runs alongside)")
    ap.add_argument("--theatre", default=None, help="play this film from the main menu's theatre (H2N_THEATRE_PLAY; no autostart, no bots of the run's own); the run stops after it")
    args = ap.parse_args()
    if args.session:
        args.menu = args.menu or (SESSION_ROUTE2 if args.players == 2 else SESSION_ROUTE)
        if args.players == 2:
            args.set = ["H2N_TESTPADS=2"] + args.set
        args.stopframe = 9000 if args.stopframe == 6000 else args.stopframe
        args.shot_frames = args.shot_frames or 600
    global HOME
    if args.home > 1:
        HOME = os.path.join(LAUNCHER, "autotest", "bots_home%d" % args.home)
    up = [] if args.no_check else game_running()
    if up:
        sys.exit("a game is running (%s): not starting" % ", ".join(up))
    make_home()
    out = os.path.join(LAUNCHER, "autotest", args.name)
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(HOME, "h2classic_tick_*.bmp")) + glob.glob(os.path.join(HOME, "h2classic_frame_*.bmp")) + glob.glob(os.path.join(out, "*.bmp")):
        os.remove(f)
    env = dict(os.environ)
    env.update(BASE_ENV)
    env.update({"H2N_AUTOSTART": "mp:" + args.map, "H2N_BOTS": str(args.bots), "H2N_BOTS_KILL": str(args.kill), "H2N_BOTS_DRIVE": args.drive,
                "H2N_STOPTICK": str(args.stop), "H2N_SHOT_TICKS": str(args.shot_every), "H2N_BOTS_NAV_DIR": args.navdir})
    # films: never the user's own launcher\recordings\recent (a film's start prunes the folder to its last 20)
    env.update({"H2N_FILMS": "0", "H2N_FILMS_DIR": os.path.join(LAUNCHER, "autotest", "bots_films")})
    if args.film:
        os.makedirs(args.film, exist_ok=True)
        env.update({"H2N_FILMS": "1", "H2N_FILMS_DIR": os.path.abspath(args.film)})
    if args.theatre:
        del env["H2N_AUTOSTART"]
        env.update({"H2N_FILMS": "1", "H2N_THEATRE_PLAY": os.path.abspath(args.theatre), "H2N_BOTS": "0", "H2N_BOTS_KILL": "0", "H2N_STOPTICK": "0"})
    for pair in args.set:
        k, _, v = pair.partition("=")
        env[k] = v
    if args.menu:
        del env["H2N_AUTOSTART"]
        env.update({"H2N_KEYS": BASE_ENV["H2N_KEYS"] + "," + args.menu, "H2N_STOPTICK": "0", "H2N_STOPFRAME": str(args.stopframe),
                    "H2N_SHOT_EVERY": str(args.shot_frames)})
    print("run: %s in %s: map %s, %d bot(s), a kill every %d s, stop at tick %d" % (args.exe, HOME, args.map, args.bots, args.kill, args.stop), flush=True)
    t0 = time.time()
    p = subprocess.Popen([os.path.join(LAUNCHER, args.exe)], cwd=HOME, env=env)
    try:
        p.wait(timeout=args.timeout)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait(timeout=60)
        print("timed out; stopped it")
    print("took %.0f s, exit code %s" % (time.time() - t0, p.returncode))
    for f in glob.glob(os.path.join(HOME, "h2classic_tick_*.bmp")) + glob.glob(os.path.join(HOME, "h2classic_frame_*.bmp")):
        shutil.move(f, os.path.join(out, os.path.basename(f)))
    log = os.path.join(out, "log.txt")
    shutil.copy(os.path.join(HOME, "h2classic_log.txt"), log)
    print("log and pictures: %s" % out)
    verdict(log, args.bots)


if __name__ == "__main__":
    main()

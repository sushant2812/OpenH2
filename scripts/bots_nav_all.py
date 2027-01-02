"""bots_nav_all.py - the navigation test (bots, phase 2) on every multiplayer map, one bots_run.py --drive visit run each.

python scripts/bots_nav_all.py --exe H2C_bots3_test.exe --name nav4 [--maps lockout,midship] [--bots 4] [--stop 4500]
    [--parallel 3] [--cover | --links [kinds]] [--variants "lift0:H2N_BOTS_LIFT=0 lift1:H2N_BOTS_LIFT=1"]

Each bot goes to every player start and weapon spawn in turn; the summary has, per map, the goals tried and reached and
each one failed, the share of the time the bots stood, and each kind of traversal (lift, jump, ...) landed and tried,
and is written to launcher/autotest/<name>_summary.txt.
--cover: the whole test - the bots (8 unless --bots) share every goal out, each tried once, and each game stops when its
bots are through (or at --stop, 20 minutes unless given).
--links [kinds]: the links test - the bots (8 unless --bots) share out every jump, crouch jump, lift, teleporter,
elevator and long drop (H2N_BOTS_LINKS: kinds, a comma list, "all" with drops), nearest first, each taken once on purpose.
--variants "label:NAME=value[,NAME=value] ...": each map once under each, side by side (an A/B test: runs
<name>_<label>_<map>).
--sense: the senses test (phase 3) - the bots (4 unless --bots) roam for --stop (3 minutes unless given) with
H2N_BOTS_SENSE_TEST=2 (each sighting logged, the line test checked against h2r's walls at the start, the bots firing at whom
they notice so hurt and hearing get tried), and bots_sense_check.py checks every sighting against h2r's walls.
--fight: the fight test (phase 4) - the bots (4 unless --bots) roam and fight for --stop (3 minutes unless given), each
fight and sighting logged (H2N_BOTS_FIGHT_LOG=1, H2N_BOTS_SENSE_LOG=1); bots_fight_check.py sums up what they did and checks
the sightings as --sense does.
--parallel N (3, the default; the user's choice, 2026-12-31): the whole batch holds h2c-build/gamelock.py's lock (other
agents' games wait), starts only when no game is up, and keeps N runs going alongside each other, each in a home folder
of its own (bots_run.py --home k). --parallel 1: one run at a time, each through the lock."""
import argparse
import os
import re
import subprocess
import sys
import time

MAPS = ["ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron", "foundation", "headlong",
        "lockout", "midship", "waterworks", "zanzibar"]
NAMES = {"beavercreek": "Battle Creek", "burial_mounds": "Burial Mounds", "cyclotron": "Ivory Tower"}
HERE = os.path.dirname(os.path.abspath(__file__))
GAMELOCK = r"G:\RecompProjects\h2c-build\gamelock.py"
AUTOTEST = r"G:\RecompProjects\Halo-2-Classic\launcher\autotest"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default="H2C_bots3_test.exe")
    ap.add_argument("--name", default="nav")
    ap.add_argument("--maps", default=",".join(MAPS))
    ap.add_argument("--bots", type=int, default=0)
    ap.add_argument("--stop", type=int, default=0)
    ap.add_argument("--cover", action="store_true")
    ap.add_argument("--links", nargs="?", const="default", default=None)
    ap.add_argument("--sense", action="store_true")
    ap.add_argument("--fight", action="store_true")
    ap.add_argument("--variants", default="")
    ap.add_argument("--set", nargs="*", default=["H2N_BOTS_NAV_TRACE=1"])
    ap.add_argument("--parallel", type=int, default=3)
    ap.add_argument("--locked", action="store_true", help="(the batch's own re-run under the game lock)")
    args = ap.parse_args()
    args_name[0] = args.name
    if args.parallel > 1 and not args.locked:
        sys.exit(subprocess.run([sys.executable, GAMELOCK, sys.executable, os.path.abspath(__file__)] + sys.argv[1:] + ["--locked"]).returncode)
    if args.parallel > 1:
        sys.path.insert(0, HERE)
        from bots_run import game_running
        up = game_running()
        if up:
            sys.exit("a game is running (%s): not starting" % ", ".join(up))
    bots = args.bots or (8 if args.cover or args.links else 4)
    stop = args.stop or (36000 if args.cover or args.links else 5400 if args.sense or args.fight else 4500)
    drive = "links" if args.links else "cover" if args.cover else "roam" if args.sense or args.fight else "visit"
    if args.fight:
        if args.set == ["H2N_BOTS_NAV_TRACE=1"]:
            args.set = []
        args.set = args.set + [v for v in ("H2N_BOTS_FIGHT_LOG=1", "H2N_BOTS_SENSE_LOG=1") if v not in args.set]
    if args.sense:
        if args.set == ["H2N_BOTS_NAV_TRACE=1"]:
            args.set = []
        if not any(v.startswith("H2N_BOTS_SENSE_TEST=") for v in args.set):
            args.set = args.set + ["H2N_BOTS_SENSE_TEST=2"]
    if args.links and args.links != "default":
        args.set = args.set + ["H2N_BOTS_LINKS=" + args.links]
    variants = [(v.split(":", 1)[0], v.split(":", 1)[1].split(",") if ":" in v else []) for v in args.variants.split()] or [("", [])]
    jobs = [(m, label, env) for m in args.maps.split(",") for label, env in variants]
    outs = {}

    def job_name(m, label):
        return "%s_%s_%s" % (args.name, label, m) if label else "%s_%s" % (args.name, m)

    def command(m, label, env, home):
        cmd = [sys.executable, os.path.join(HERE, "bots_run.py"), "--exe", args.exe, "--name", job_name(m, label),
               "--map", m, "--bots", str(bots), "--kill", "0", "--drive", drive, "--stop", str(stop), "--shot-every", "900",
               "--timeout", str(stop // 30 * 2 + 300)]   # (three big maps at once run at about a third of real time)
        if args.parallel > 1:
            cmd += ["--home", str(home), "--no-check"]
        else:
            cmd = [sys.executable, GAMELOCK] + cmd
        if args.set or env:
            cmd += ["--set"] + args.set + env
        return cmd

    running, queue, free = {}, list(jobs), list(range(1, max(args.parallel, 1) + 1))
    while queue or running:
        while queue and free:
            (m, label, env), home = queue.pop(0), free.pop(0)
            print("== %s%s (home %d)" % (m, " " + label if label else "", home), flush=True)
            log = open(os.path.join(AUTOTEST, "%s_run.txt" % job_name(m, label)), "w")
            running[(m, label)] = (subprocess.Popen(command(m, label, env, home), stdout=log, stderr=subprocess.STDOUT, text=True), home, log)
            time.sleep(5)   # (staggered: each start reads the same discs and builds its home)
        for (m, label), (p, home, log) in list(running.items()):
            if p.poll() is not None:
                log.close()
                outs[(m, label)] = open(os.path.join(AUTOTEST, "%s_run.txt" % job_name(m, label)), errors="replace").read()
                free.append(home)
                del running[(m, label)]
        time.sleep(2)
    rows, details, extras = [], [], []
    for m, label, env in jobs:
        out = outs.get((m, label), "")
        m = "%s %s" % (m, label) if label else m
        tried = re.search(r"goals tried:\s+(\d+), reached (\d+) \((\d+)%\), failed (\d+)", out)
        goals = re.search(r"goals:\s+(\d+) player starts, (\d+) weapon spawns", out)
        mesh = re.search(r"nav mesh:\s+(.*)", out)
        times = re.search(r"time to reach:\s+median ([\d.]+) s, slowest ([\d.]+) s", out)
        failed = re.findall(r"^\s+(FAILED .*|given up: .*)$", out, re.M)
        trav = re.search(r"traversals:\s+(.*)", out)
        still = re.search(r"standing:\s+([\d.]+)%", out)
        extras.append((m, still.group(1) if still else "-", trav.group(1) if trav else ""))
        if tried:
            row = (m, int(goals.group(1)) if goals else 0, int(goals.group(2)) if goals else 0, int(tried.group(1)), int(tried.group(2)),
                   int(tried.group(3)), times.group(1) if times else "-", times.group(2) if times else "-")
        else:
            row = (m, 0, 0, 0, 0, 0, "-", "-")
            failed = ["no result: " + (mesh.group(1) if mesh else out.strip().splitlines()[-1] if out.strip() else "no output")]
        rows.append(row)
        details.append((m, failed))
        print("   %d tried, %d reached (%d%%)%s" % (row[3], row[4], row[5], "; " + failed[0][:120] if failed else ""), flush=True)
    if args.links:
        links_summary(jobs, outs, variants)
        return
    if args.fight:
        sys.path.insert(0, HERE)
        import bots_fight_check
        import bots_sense_check
        logs = [os.path.join(AUTOTEST, job_name(m, label), "log.txt") for m, label, env in jobs]
        logs = [p for p in logs if os.path.exists(p)]
        results = [bots_fight_check.check_log(p) for p in logs]
        sense = bots_sense_check.summary([bots_sense_check.check_log(p, bots_sense_check.NAVDIR) for p in logs])
        text = bots_fight_check.summary(results, sense)
        print()
        print(text)
        with open(os.path.join(AUTOTEST, "%s_summary.txt" % args.name), "w") as f:
            f.write(text + "\n")
        return
    if args.sense:
        sys.path.insert(0, HERE)
        import bots_sense_check
        results = []
        for m, label, env in jobs:
            log = os.path.join(AUTOTEST, job_name(m, label), "log.txt")
            if os.path.exists(log):
                r = bots_sense_check.check_log(log, bots_sense_check.NAVDIR)
                if label:
                    r["map"] += " " + label
                results.append(r)
        text = bots_sense_check.summary(results)
        print()
        print(text)
        with open(os.path.join(AUTOTEST, "%s_summary.txt" % args.name), "w") as f:
            f.write(text + "\n")
        return
    lines = ["%-20s %7s %7s %6s %8s %5s %9s %9s" % ("map", "starts", "weapons", "tried", "reached", "%", "median s", "slowest s")]
    for r in rows:
        lines.append("%-20s %7d %7d %6d %8d %4d%% %9s %9s" % r)
    for label, env in variants:
        mine = [r for r in rows if not label or r[0].endswith(" " + label)]
        tried = sum(r[3] for r in mine)
        reached = sum(r[4] for r in mine)
        goals = sum(r[1] + r[2] for r in mine)
        lines.append("%-20s %7s %7s %6d %8d %4d%%%s" % (("all " + label).strip(), "", "", tried, reached, int(round(100.0 * reached / max(tried, 1))),
                     "   (%d of %d goals tried)" % (tried, goals) if args.cover else ""))
    lines.append("")
    lines.append("%-20s %9s  %s" % ("map", "standing", "traversals (landed / tried)"))
    for m, still, trav in extras:
        lines.append("%-20s %8s%%  %s" % (m, still, trav))
    lines.append("")
    for m, failed in details:
        for f in failed:
            lines.append("%s: %s" % (m, f))
    text = "\n".join(lines)
    print()
    print(text)
    with open(os.path.join(AUTOTEST, "%s_summary.txt" % args.name), "w") as f:
        f.write(text + "\n")


def links_summary(jobs, outs, variants):
    """the links test's summary: per map (and variant) each kind landed of tried, then each link that did not land"""
    lines, fails, totals = [], [], {}
    lines.append("%-24s %6s %7s  %s" % ("map", "tried", "landed", "per kind: landed/tried (elsewhere, failed, never got to it)"))
    for m, label, env in jobs:
        out = outs.get((m, label), "")
        name = "%s %s" % (m, label) if label else m
        kinds = re.findall(r"^    (\S+(?: \S+)?)\s+(\d+)/(\d+) landed, (\d+) elsewhere, (\d+) failed, (\d+) never got to it, (\d+) unseen", out, re.M)
        tried = sum(int(k[2]) for k in kinds)
        landed = sum(int(k[1]) for k in kinds)
        done = "every one tried" in out
        t = totals.setdefault(label, [0, 0, {}])
        t[0] += tried; t[1] += landed
        for k in kinds:
            c = t[2].setdefault(k[0], [0, 0])
            c[0] += int(k[1]); c[1] += int(k[2])
        lines.append("%-24s %6d %6d%s  %s" % (name, tried, landed, " " if done else "*", ", ".join("%s %s/%s (%s, %s, %s)" % (k[0], k[1], k[2], k[3], k[4], k[5]) for k in kinds)))
        for f in re.findall(r"^    ((?:FAILED|came down elsewhere|never got to it|route over, no traversal seen) .*)$", out, re.M):
            fails.append("%s: %s" % (name, f))
    for label, env in variants:
        t = totals.get(label, [0, 0, {}])
        lines.append("%-24s %6d %6d   %d%% landed; %s" % (("all " + label).strip(), t[0], t[1], int(round(100.0 * t[1] / max(t[0], 1))),
                     ", ".join("%s %d/%d" % (k, c[0], c[1]) for k, c in sorted(t[2].items()))))
    lines.append("(* not every link tried before the stop)")
    lines.append("")
    lines += fails
    text = "\n".join(lines)
    print()
    print(text)
    with open(os.path.join(AUTOTEST, "%s_summary.txt" % args_name[0]), "w") as f:
        f.write(text + "\n")


args_name = [""]

if __name__ == "__main__":
    main()

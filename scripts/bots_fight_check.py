"""bots_fight_check.py - the fight test's summary (bots, phase 4): what the bots did in their fights, from the logs.

python scripts/bots_fight_check.py <run folder or log.txt> ... [--out file]

From each log's "bots: fight:" lines: the minute counts (fights, trigger pulls, hits, enemies down after a bot's shots,
blows, grenades, reloads, weapon switches, zooms, hunts, retreats, runs in, jumps, crouches; routed moves, roams toward an
enemy, times stuck), the game's scores at the last
minute, each bot death (hurt a moment before, or not - a fall, its own grenade - and falling fast), each weapon the bots
held (read from its tag: its kind), and each fight's length. The sightings are checked as bots_sense_check.py checks them
(walls, view, reach, teammates)."""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bots_sense_check  # noqa: E402

MINUTE = re.compile(r"bots: fight: tick (\d+): the last minute: (.*?); bots died: (\d+) hurt a moment before, (\d+) not; scores: (.*)")
COUNT = re.compile(r"(\d+) ([a-z' ]+?)(?: \(\d+ ticks firing\))?(?:[,;]|$)")
WEAPON = re.compile(r"bots: fight: weapon (\w+): .* - a (.+?)(?:, dual-wieldable.*)?$")
DIED = re.compile(r"bots: fight: (.+?) died at (\S+) (\S+) (\S+): (hurt a moment before|not hurt in the last 3 s)(, falling fast)?")
NADES = re.compile(r"grenades followed: (\d+), (\d+) went off within 3 wu of where thrown \(([\d.]+) wu on average\)(?:, (\d+) not thrown)?")
OVER = re.compile(r"bots: fight: (.+?)'s fight with player \d+ over \((.+?)\) after ([\d.]+) s: (\d+) trigger pulls, (\d+) hits")
KEYS = ["fights", "trigger pulls", "hits", "enemies down after its shots", "blows", "grenades", "reloads", "weapon switches",
        "zooms", "hunts", "retreats", "runs in", "jumps", "crouches", "ways in by route", "retreats by route",
        "ticks on a fight's route", "roams toward an enemy", "times stuck", "dual wields", "left trigger pulls",
        "ticks firing the left gun", "left guns dropped", "power weapons taken", "power weapon spawns checked",
        "plasma pistol charges", "charged bolts", "charged bolts that took the shields", "let go too soon", "noob combo switches", "prenades",
        "prenades not thrown for a blocked arc", "ticks with an aim assist target", "sword lunges",
        "weapons gone for from memory", "remembered weapons found gone", "noob combo pairs taken up", "plasma pistols out to open",
        "ticks of a strafe turned round something"]


def check_log(path):
    r = {"map": os.path.basename(os.path.dirname(path)), "counts": dict.fromkeys(KEYS, 0), "minutes": 0, "scores": "",
         "died_shot": 0, "died_other": 0, "nades": 0, "nades_near": 0, "nades_off": 0.0, "nades_blocked": 0, "falls": 0, "weapons": {}, "lengths": [], "deaths": []}
    m = re.match(r".*?_(.+)$", r["map"])
    if m:
        r["map"] = m.group(1)
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if "bots: fight:" not in line:
                continue
            mm = MINUTE.search(line)
            if mm:
                r["minutes"] += 1
                for n, key in COUNT.findall(mm.group(2)):
                    key = key.strip()
                    if key in r["counts"]:
                        r["counts"][key] += int(n)
                nn = NADES.search(mm.group(2))
                if nn:
                    r["nades"] += int(nn.group(1))
                    r["nades_near"] += int(nn.group(2))
                    r["nades_off"] += float(nn.group(3)) * int(nn.group(1))
                    r["nades_blocked"] += int(nn.group(4) or 0)
                r["died_shot"] += int(mm.group(3))
                r["died_other"] += int(mm.group(4))
                r["scores"] = mm.group(5).strip()
                continue
            mm = WEAPON.search(line)
            if mm:
                r["weapons"][mm.group(1)] = mm.group(2).strip()
                continue
            mm = DIED.search(line)
            if mm:
                if mm.group(6):
                    r["falls"] += 1
                if mm.group(5) != "hurt a moment before":
                    r["deaths"].append("%s at %s %s %s%s" % (mm.group(1), mm.group(2), mm.group(3), mm.group(4), " (falling fast)" if mm.group(6) else ""))
                continue
            mm = OVER.search(line)
            if mm:
                r["lengths"].append(float(mm.group(3)))
    return r


def summary(results, sense=None):
    lines = ["%-14s %4s %6s %6s %5s %6s %5s %5s %6s %6s %5s %5s  %s" % ("map", "fights", "pulls", "hits", "downs", "blows",
             "nades", "reloads", "switch", "hunts", "died", "falls", "scores")]
    total = dict.fromkeys(KEYS, 0)
    died = falls = 0
    for r in results:
        c = r["counts"]
        for k in KEYS:
            total[k] += c[k]
        died += r["died_shot"] + r["died_other"]
        falls += r["falls"]
        lines.append("%-14s %6d %6d %6d %5d %6d %5d %7d %6d %6d %5d %5d  %s" % (r["map"], c["fights"], c["trigger pulls"], c["hits"],
                     c["enemies down after its shots"], c["blows"], c["grenades"], c["reloads"], c["weapon switches"], c["hunts"],
                     r["died_shot"] + r["died_other"], r["falls"], r["scores"] or "-"))
    lines.append("%-14s %6d %6d %6d %5d %6d %5d %7d %6d %6d %5d %5d" % ("all", total["fights"], total["trigger pulls"], total["hits"],
                 total["enemies down after its shots"], total["blows"], total["grenades"], total["reloads"], total["weapon switches"],
                 total["hunts"], died, falls))
    lines.append("(a minute's counts summed; hits: its target's shields or health fell within half a second of its shot; downs: "
                 "its target died within a second of its shot; died: bot deaths; falls: of those, falling fast)")
    lines.append("")
    kinds = {}
    for r in results:
        for d, k in r["weapons"].items():
            kinds.setdefault(k, set()).add(d)
    lines.append("weapons held, by kind: " + ", ".join("%s %d" % (k, len(v)) for k, v in sorted(kinds.items())))
    lengths = sorted(x for r in results for x in r["lengths"])
    if lengths:
        lines.append("fights: %d, median %.1f s, longest %.1f s" % (len(lengths), lengths[len(lengths) // 2], lengths[-1]))
    moves = ", ".join("%s %d" % (k, total[k]) for k in ("zooms", "retreats", "runs in", "jumps", "crouches"))
    lines.append("moves: " + moves)
    lines.append("arms: %d dual wields (%d left trigger pulls, %.0f s firing the left gun, %d left guns dropped); %d power weapons taken, %d power weapon spawns checked" % (
        total["dual wields"], total["left trigger pulls"], total["ticks firing the left gun"] / 30.0, total["left guns dropped"],
        total["power weapons taken"], total["power weapon spawns checked"]))
    lines.append("plasma pistol: %d charges, %d charged bolts (%d took the shields), %d let go too soon, %d noob combo switches; prenades: %d thrown, %d not (the arc blocked); aim assist: %.0f s with a target, %d sword lunges" % (
        total["plasma pistol charges"], total["charged bolts"], total["charged bolts that took the shields"], total["let go too soon"], total["noob combo switches"], total["prenades"],
        total["prenades not thrown for a blocked arc"], total["ticks with an aim assist target"] / 30.0, total["sword lunges"]))
    lines.append("memory: %d weapons gone for from memory, %d remembered weapons found gone; noob combo: %d pairs taken up, %d plasma pistols out to open; strafes: %.0f s turned round something" % (
        total["weapons gone for from memory"], total["remembered weapons found gone"], total["noob combo pairs taken up"], total["plasma pistols out to open"],
        total["ticks of a strafe turned round something"] / 30.0))
    lines.append("routes: %d ways in by route, %d retreats by route, %.0f s on a fight's route; %d roams toward an enemy; %d times stuck" % (
        total["ways in by route"], total["retreats by route"], total["ticks on a fight's route"] / 30.0, total["roams toward an enemy"], total["times stuck"]))
    nades = sum(r["nades"] for r in results)
    if nades:
        lines.append("grenades followed: %d, %d went off within 3 wu of where thrown (%.1f wu off on average); %d not thrown, the arc blocked" % (
            nades, sum(r["nades_near"] for r in results), sum(r["nades_off"] for r in results) / nades, sum(r["nades_blocked"] for r in results)))
    for r in results:
        if r["deaths"]:
            lines.append("%s: bots that died not hurt a moment before: %s" % (r["map"], "; ".join(r["deaths"][:8])))
    if sense:
        lines.append("")
        lines.append(sense)
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("runs", nargs="+")
    ap.add_argument("--out")
    args = ap.parse_args()
    logs = [os.path.join(p, "log.txt") if os.path.isdir(p) else p for p in args.runs]
    results = [check_log(p) for p in logs if os.path.exists(p)]
    sense = bots_sense_check.summary([bots_sense_check.check_log(p, bots_sense_check.NAVDIR) for p in logs if os.path.exists(p)])
    text = summary(results, sense)
    print(text)
    if args.out:
        with open(args.out, "w") as f:
            f.write(text + "\n")


if __name__ == "__main__":
    main()

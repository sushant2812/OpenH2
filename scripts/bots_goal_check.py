"""bots_goal_check.py - the objective games' results from bots_nav_all.py --fight runs (bots, phase 4: objectives).

python scripts/bots_goal_check.py launcher/autotest/obj42b_* [--out FILE]

Each run's game (the "bots: goal:" state line), the players' scores at the last minute's fight log (the game's own score:
captures, hill or ball seconds, territories, plants, juggernaut kills) summed by team, what the bots' goals were
(bot-seconds going, holding, carrying, hunting, none), the items taken up and let go, ways to an objective that failed,
the hill's share with a bot in it (King of the Hill) and the bots' deaths and falls.
"""
import argparse
import os
import re
import sys


def parse(path):
    log = os.path.join(path, "log.txt")
    if not os.path.exists(log):
        return None
    txt = open(log, errors="replace").read()
    players = {}
    for m in re.finditer(r"bots: tick 0: player (\d+) \(([^,)]+)(, a bot)?\) in the game, team (\d+)", txt):
        players[m.group(2)] = (int(m.group(1)), m.group(3) is not None, int(m.group(4)))
    game = re.search(r"bots: goal: tick \d+: (.+?) on (\S+) \((teams|free for all)\)", txt)
    scores = re.findall(r"scores: (.*)", txt)
    sc = {}
    if scores:
        for part in scores[-1].split(","):
            m = re.match(r"\s*(.+?) (-?\d+)\s*$", part)
            if m:
                sc[m.group(1)] = int(m.group(2))
    minutes = re.findall(r"bots: goal: tick (\d+): the last minute \(([^)]*)\): bot-seconds going ([\d.]+), holding ([\d.]+), carrying ([\d.]+), "
                         r"hunting ([\d.]+), none ([\d.]+); (\d+) items taken up by bots, (\d+) let go; (\d+) ticks X held on an item, "
                         r"(\d+) ways there failed, (\d+) hold spots(.*)", txt)
    goal = [0.0] * 5
    taken = lost = fails = 0
    hill = []
    for m in minutes:
        for k in range(5):
            goal[k] += float(m[2 + k])
        taken += int(m[7]); lost += int(m[8]); fails += int(m[10])
        h = re.search(r"the hill had a bot in it (\d+)%", m[12])
        if h:
            hill.append(int(h.group(1)))
    teams = {}
    for name, v in sc.items():
        if name in players:
            t = players[name][2]
            teams.setdefault(t, []).append(v)
    return {
        "run": os.path.basename(path.rstrip("/\\")),
        "game": game.group(1) if game else "?",
        "teams": game.group(3) == "teams" if game else False,
        "scores": sc,
        "team_scores": {t: (sum(v), max(v)) for t, v in sorted(teams.items())},
        "bot_scores": sorted((v for n, v in sc.items() if n in players and players[n][1]), reverse=True),
        "goal": goal,
        "taken": len(re.findall(r"taken up by player \d+ \(a bot", txt)),
        "let_go": len(re.findall(r"let go by player", txt)),
        "fails": len(re.findall(r"FAILED the objective's spot", txt)),
        "hill": hill,
        "deaths": len(re.findall(r"bots: fight: .* died at", txt)),
        "falls": len(re.findall(r"bots: fall: .* falls fast", txt)),
        "minutes": len(minutes),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dirs", nargs="+")
    ap.add_argument("--out")
    a = ap.parse_args()
    rows = [r for r in (parse(d) for d in a.dirs if os.path.isdir(d)) if r]
    out = []
    for r in rows:
        if r["teams"]:
            sc = "teams " + ", ".join("%d: %d (top %d)" % (t, s, mx) for t, (s, mx) in r["team_scores"].items())
        else:
            sc = "bots " + " ".join(str(v) for v in r["bot_scores"])
        g = r["goal"]
        line = "%-24s %-17s %-34s goals s: go %4.0f hold %4.0f carry %4.0f hunt %4.0f none %4.0f | taken %2d let go %2d | failed ways %2d | died %2d falls %d" % (
            r["run"], r["game"], sc, g[0], g[1], g[2], g[3], g[4], r["taken"], r["let_go"], r["fails"], r["deaths"], r["falls"])
        if r["hill"]:
            line += " | hill held %s%%" % "/".join(str(h) for h in r["hill"])
        out.append(line)
    text = "\n".join(out)
    print(text)
    if a.out:
        open(a.out, "w").write(text + "\n")


if __name__ == "__main__":
    sys.exit(main())

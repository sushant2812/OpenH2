"""bots_sense_check.py - the bots' senses checked from their logs (bots, phase 3), against h2r's own walls.

python scripts/bots_sense_check.py <run folder or log.txt> [...] [--navdir DIR] [--out FILE]

Each "bots: sense: ... noticed ..." line (H2N_BOTS_SENSE_LOG=1 or H2N_BOTS_SENSE_TEST) gives the bot's eye and the point
of the other player it saw. Each is checked here without the game:
  - through a wall: the line from the eye to the point crosses one of the map's wall triangles in h2r's .bots file (the
    map's structure and instanced geometry) however it is nudged 3 cm (a line through a shared edge is a graze) - a bot
    saw through a wall, or through a surface the game's own line test lets sight through (an invisible player clip, a
    two-sided plate: the game's collision flags, not in the file); or one of its glass panes (reported apart)
  - out of view: more than 40 degrees off its aim and not close by (3 wu)
  - out of reach: further than legendary's sight and the watched one's extra (55 x 1.25)
  - a teammate: in a team game, one of the bot's own team noticed (the senses go by enemies only)
and the reaction times, the parts seen, the line test's check against the walls at the map's start ("bots: sense: test:"),
the links the game's collision left out, and the minute lines' counts are gathered, per map."""
import argparse
import math
import os
import re
import struct
import sys

NAVDIR = r"G:\RecompProjects\h2c-build\botsnav_data\bots"
CELL = 2.0
NOTICED = re.compile(r"bots: sense: (.+?) noticed (.+?): ([\d.]+) wu, (\d+) degrees off its aim, its (\w+), after ([\d.]+) s(.*?) \(eye (\S+) (\S+) (\S+), seen (\S+) (\S+) (\S+)\)")


def load_walls(path):
    b = open(path, "rb").read()
    navlen = struct.unpack_from("<I", b, 20)[0]
    o = 24 + navlen
    n = struct.unpack_from("<I", b, o)[0]
    walls = [struct.unpack_from("<9f", b, o + 4 + 36 * i) for i in range(n)]
    o += 4 + 36 * n
    glass = []
    if o + 4 <= len(b):
        panes = struct.unpack_from("<I", b, o)[0]
        o += 4
        for _ in range(panes):
            if o + 2 > len(b):
                break
            nv = b[o + 1]
            o += 2
            pts = [struct.unpack_from("<3f", b, o + 12 * k) for k in range(nv)]
            o += 12 * nv
            for k in range(1, nv - 1):
                glass.append(pts[0] + pts[k] + pts[k + 1])
    return walls, glass


class Grid:
    def __init__(self, tris):
        self.tris = tris
        self.cells = {}
        for i, t in enumerate(tris):
            xs, ys = t[0::3], t[1::3]
            for cx in range(int(math.floor(min(xs) / CELL)), int(math.floor(max(xs) / CELL)) + 1):
                for cy in range(int(math.floor(min(ys) / CELL)), int(math.floor(max(ys) / CELL)) + 1):
                    self.cells.setdefault((cx, cy), []).append(i)

    def hits(self, p, q):
        """the triangles segment p-q crosses (strictly inside it)"""
        seen, out = set(), []
        x0, x1 = sorted((p[0], q[0]))
        y0, y1 = sorted((p[1], q[1]))
        dx, dy = q[0] - p[0], q[1] - p[1]
        length = math.hypot(dx, dy)
        for cx in range(int(math.floor(x0 / CELL)), int(math.floor(x1 / CELL)) + 1):
            for cy in range(int(math.floor(y0 / CELL)), int(math.floor(y1 / CELL)) + 1):
                if length > 1e-6:
                    mx, my = (cx + 0.5) * CELL - p[0], (cy + 0.5) * CELL - p[1]
                    if abs(mx * dy - my * dx) / length > CELL * 0.75:
                        continue
                for i in self.cells.get((cx, cy), ()):
                    if i in seen:
                        continue
                    seen.add(i)
                    if crosses(p, q, self.tris[i]):
                        out.append(i)
        return out


def blocked(grid, p, q):
    """the line crosses the walls however it is nudged 3 cm up, down or to either side: a line through the very edge or
    corner two triangles share (a ridge, a pillar's corner) is a graze, which the game's line test may call clear"""
    if not grid.hits(p, q):
        return False
    dx, dy = q[0] - p[0], q[1] - p[1]
    length = math.hypot(dx, dy) or 1.0
    sx, sy = -dy / length * 0.03, dx / length * 0.03
    for ox, oy, oz in ((0, 0, 0.03), (0, 0, -0.03), (sx, sy, 0), (-sx, -sy, 0)):
        if not grid.hits((p[0] + ox, p[1] + oy, p[2] + oz), (q[0] + ox, q[1] + oy, q[2] + oz)):
            return False
    return True


def crosses(p, q, t):
    e1 = (t[3] - t[0], t[4] - t[1], t[5] - t[2])
    e2 = (t[6] - t[0], t[7] - t[1], t[8] - t[2])
    d = (q[0] - p[0], q[1] - p[1], q[2] - p[2])
    h = (d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0])
    a = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2]
    if abs(a) < 1e-9:
        return False
    f = 1.0 / a
    s = (p[0] - t[0], p[1] - t[1], p[2] - t[2])
    u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2])
    if u < 0 or u > 1:
        return False
    c = (s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0])
    v = f * (d[0] * c[0] + d[1] * c[1] + d[2] * c[2])
    if v < 0 or u + v > 1:
        return False
    tt = f * (e2[0] * c[0] + e2[1] * c[1] + e2[2] * c[2])
    return 0.02 < tt < 0.98   # (not grazing the ends: an eye or a chest beside a wall)


def check_log(path, navdir):
    text = open(path, errors="replace").read()
    m = re.search(r"bots: nav: (\S+): \d+ areas", text)
    r = {"log": path, "map": m.group(1) if m else "?", "noticed": 0, "wall": [], "glass": [], "view": [], "reach": [], "reactions": [],
         "parts": {}, "selftest": "", "navcheck": "", "minutes": [], "hurt": len(re.findall(r"bots: sense: .* was hurt", text)),
         "lost": len(re.findall(r"bots: sense: .* lost sight of", text))}
    t = re.search(r"bots: sense: test: \S+: (\d+) lines over the mesh: (\d+) clear and (\d+) blocked both .*?\(([\d.]+)% agree\), (\d+) blocked by the game's only, (\d+) by h2r's only; (\d+) more blocked for sight", text)
    if t:
        r["selftest"] = "%s%% agree (%s lines; game only %s, h2r only %s; %s more for sight)" % (t.group(4), t.group(1), t.group(5), t.group(6), t.group(7))
    n = re.search(r"bots: nav: \S+: (\d+) long drops and crouch jumps checked against the game's collision: (\d+) left out", text)
    if n:
        r["navcheck"] = "%s of %s left out" % (n.group(2), n.group(1))
    r["navcheck_each"] = re.findall(r"bots: nav: \S+: the (.+? \d+ at .+?) has (.+?) in the way", text)
    for mm in re.finditer(r"bots: sense: tick \d+: the last minute: (.*)", text):
        r["minutes"].append(mm.group(1))
    teams = {mm.group(1): int(mm.group(2)) for mm in re.finditer(r"bots: tick \d+: player \d+ \((.+?)(?:, a bot)?\) in the game, team (-?\d+)", text)}
    team_game = "(a team game)" in text
    r["teammate"] = []
    walls = glass = None
    bots = os.path.join(navdir, "%s.0.bots" % r["map"])
    if os.path.exists(bots):
        w, g = load_walls(bots)
        walls, glass = Grid(w), Grid(g) if g else None
    for mm in NOTICED.finditer(text):
        who, other, d, ang, part, react, extra = mm.group(1), mm.group(2), float(mm.group(3)), int(mm.group(4)), mm.group(5), float(mm.group(6)), mm.group(7)
        eye = tuple(float(mm.group(k)) for k in (8, 9, 10))
        seen = tuple(float(mm.group(k)) for k in (11, 12, 13))
        r["noticed"] += 1
        r["reactions"].append(react)
        r["parts"][part] = r["parts"].get(part, 0) + 1
        what = "%s saw %s at %.1f wu (eye %.2f %.2f %.2f, seen %.2f %.2f %.2f)" % (who, other, d, eye[0], eye[1], eye[2], seen[0], seen[1], seen[2])
        if walls and blocked(walls, eye, seen):
            r["wall"].append(what)
        elif glass and blocked(glass, eye, seen):
            r["glass"].append(what)
        if team_game and who in teams and other in teams and teams[who] == teams[other]:
            r["teammate"].append(what)
        if ang > 40 and "close by" not in extra:
            r["view"].append("%s, %d degrees off its aim" % (what, ang))
        if d > 55 * 1.25:
            r["reach"].append(what)
    return r


def summary(results):
    lines = ["%-14s %8s %6s %6s %6s %6s %9s %9s  %s" % ("map", "noticed", "wall", "glass", "view", "reach", "react s", "lost", "line test vs h2r's walls; links left out by the game's collision")]
    tot = [0, 0, 0, 0, 0, []]
    for r in results:
        rs = sorted(r["reactions"])
        med = rs[len(rs) // 2] if rs else 0
        lines.append("%-14s %8d %6d %6d %6d %6d %9.2f %9d  %s; %s" % (r["map"], r["noticed"], len(r["wall"]), len(r["glass"]), len(r["view"]), len(r["reach"]), med, r["lost"],
                     r["selftest"] or "no line test", r["navcheck"] or "no link check"))
        tot[0] += r["noticed"]; tot[1] += len(r["wall"]); tot[2] += len(r["glass"]); tot[3] += len(r["view"]); tot[4] += len(r["reach"]); tot[5] += r["reactions"]
    rs = sorted(tot[5])
    lines.append("%-14s %8d %6d %6d %6d %6d %9.2f" % ("all", tot[0], tot[1], tot[2], tot[3], tot[4], rs[len(rs) // 2] if rs else 0))
    lines.append("(wall: seen through one of h2r's wall triangles; glass: through a glass pane; view: over 40 degrees off its aim, not close by; reach: beyond 69 wu; react: the median)")
    for r in results:
        parts = ", ".join("%s %d" % kv for kv in sorted(r["parts"].items()))
        lines.append("")
        lines.append("%s: parts seen: %s; hurt %d" % (r["map"], parts or "-", r["hurt"]))
        for m in r["minutes"]:
            lines.append("  minute: " + m)
        if r.get("teammate") is not None and "(a team game)" in open(r["log"], errors="replace").read():
            lines.append("  a team game: %d sightings of a teammate noticed" % len(r["teammate"]))
        for kind in ("wall", "glass", "view", "reach", "teammate"):
            for w in r[kind][:8]:
                lines.append("  %s: %s" % (kind.upper(), w))
        for w in r["navcheck_each"][:12]:
            lines.append("  left out: %s (%s)" % w)
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("runs", nargs="+")
    ap.add_argument("--navdir", default=NAVDIR)
    ap.add_argument("--out", default=None)
    args = ap.parse_args()
    results = []
    for run in args.runs:
        path = os.path.join(run, "log.txt") if os.path.isdir(run) else run
        if os.path.exists(path):
            results.append(check_log(path, args.navdir))
        else:
            print("no log: %s" % path, file=sys.stderr)
    text = summary(results)
    print(text)
    if args.out:
        with open(args.out, "w") as f:
            f.write(text + "\n")


if __name__ == "__main__":
    main()

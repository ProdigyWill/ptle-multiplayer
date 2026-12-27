"""Checks a level file before the game sees it, and draws it from above.

    python -I check.py ../../levels/files/puscas-climb.level [map.svg]

Each jump from a piece to the next in the file (leaving out the deadly and the aside ones)
is held against what Harry was measured to do. It's a first look : a wall in the way or a
hazard isn't seen here. The route test in the game (suite.sh, route1-<name> to route4-<name>)
has the last word.
"""
import math
import os
import sys

FLAT_JUMP = 14.0    # A held running jump, on the flat.
JUMP_RISE = 6.3     # Its height.
STEP_UP   = 1.2     # He steps onto an edge this much higher than the jump.
GRAB_RISE = 12.5    # Up to here (the highest tried) he grabs the edge and climbs.
MARGIN    = 1.5     # Kept in hand : nobody jumps at the very edge.

# The double jump, at its best : jump again as late as can be, and grab the edge at the end.
# How far for each rise, measured on the flat (test moves) and worked out for the others.
DOUBLE_RISE = 16.4
DOUBLE_JUMP = [(-10.0, 35.0), (0.0, 31.0), (4.0, 29.0), (6.0, 28.0), (8.0, 27.0), (10.0, 25.5), (12.0, 23.5), (14.0, 22.0), (DOUBLE_RISE, 14.0)]
HARD        = 0.8   # Of that : more takes good timing.

# The skills everyone has in a custom level (Multiplayer findings.md : Harry's hands, items and skills).
DASH_MORE   = 13.0  # The Heroic Dash takes a double jump that much further : 44 instead of 31, on the flat.
STRIKE_RISE = 20.0  # The Rising Strike, with the edge grabbed. It goes 13 across at half of that...
STRIKE_FAR  = 13.0
STRIKE_NEAR = 6.0   # ...and at least this far at the top (not measured closer).
HERE      = os.path.dirname(os.path.abspath(__file__))


def catalogue():
    models = {}
    for line in open(os.path.join(HERE, "catalogue.txt"), encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        crc, name, box, tested = [part.strip() for part in line.split("|")][:4]
        models[int(crc, 16)] = (name, [float(v) for v in box.split()], tested)
    return models


def read(path):
    level = {"models": {}, "pieces": [], "checkpoints": [], "falls": [], "name": os.path.basename(path), "fall": -20.0}
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        key, rest = words[0], words[1:]
        if key == "name":
            level["name"] = " ".join(rest)
        elif key == "model":
            level["models"][rest[0]] = int(rest[1], 16)
        elif key == "fall":
            level["fall"] = float(rest[0])
        elif key in ("start", "finish"):
            level[key] = [float(v) for v in rest]
        elif key == "checkpoint":
            level["checkpoints"].append([float(v) for v in rest[:4]])
            level["falls"].append(float(rest[rest.index("fall") + 1]) if "fall" in rest else level["fall"])
        elif key == "piece":
            words = rest[5:]   # What comes after its place. (A model's short name can be one of these words.)
            piece = {"line": number, "model": rest[0], "at": [float(v) for v in rest[1:4]], "turn": float(rest[4]),
                     "move": None, "circle": None, "upright": "wheel" in words, "spin": 0.0, "deadly": any(word in words for word in ("deadly", "hurts", "freezes")), "aside": "aside" in words, "tilt": "tilt" in words}
            if "move" in words:
                piece["move"] = [float(v) for v in words[words.index("move") + 1:][:4]]
            for word in ("orbit", "wheel"):
                if word in words:
                    piece["circle"] = float(words[words.index(word) + 1])
            if "spin" in words:
                piece["spin"] = float(words[words.index("spin") + 1])
            level["pieces"].append(piece)
    return level


def places(piece, box):
    """The box's corners and top where the piece can be : along its way, round its circle, all round if it spins."""
    x0, y0, z0, x1, y1, z1 = box
    turns = range(0, 360, 30) if piece["spin"] else [piece["turn"]]
    move = piece["move"] or [0.0, 0.0, 0.0, 0.0]
    for step in range(9 if piece["move"] or piece["circle"] else 1):
        x, y, z = [a + d * step / 8.0 for a, d in zip(piece["at"], move)]
        if piece["circle"]:
            out, aside = piece["circle"] * math.cos(step * math.pi / 4), piece["circle"] * math.sin(step * math.pi / 4)
            way = math.radians(piece["turn"])
            x, y, z = (x + out * math.cos(way), y + out * math.sin(way), z + aside) if piece["upright"] else (x + out, y + aside, z)
        for turn in turns:
            c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
            yield [(x + px * c - py * s, y + px * s + py * c) for px, py in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], z + z1


def gap(a, b):
    """Between two convex outlines : 0 when they overlap."""
    def inside(p, poly):
        signs = [(q[0] - o[0]) * (p[1] - o[1]) - (q[1] - o[1]) * (p[0] - o[0]) for o, q in zip(poly, poly[1:] + poly[:1])]
        return all(v >= 0 for v in signs) or all(v <= 0 for v in signs)

    def to_edge(p, o, q):
        dx, dy = q[0] - o[0], q[1] - o[1]
        t = max(0.0, min(1.0, ((p[0] - o[0]) * dx + (p[1] - o[1]) * dy) / (dx * dx + dy * dy)))
        return math.hypot(p[0] - o[0] - t * dx, p[1] - o[1] - t * dy)

    if any(inside(p, b) for p in a) or any(inside(p, a) for p in b):
        return 0.0
    return min(to_edge(p, o, q) for one, two in ((a, b), (b, a)) for p in one for o, q in zip(two, two[1:] + two[:1]))


def double_jump(rise):
    """How far a double jump goes, to something that much higher."""
    if rise <= DOUBLE_JUMP[0][0]:
        return DOUBLE_JUMP[0][1]
    for (low, far), (high, near) in zip(DOUBLE_JUMP, DOUBLE_JUMP[1:]):
        if rise <= high:
            return far + (near - far) * (rise - low) / (high - low)
    return 0.0


def verdict(distance, rise):
    text, bad = one_jump(distance, rise)
    if bad < 2:
        return text, bad
    reach = double_jump(rise)
    if distance > reach:
        return with_skills(distance, rise)
    share = distance / reach
    return "double jump, %d%% of the furthest%s" % (share * 100, " : hard" if share > HARD else ""), 1 if share > HARD else 0


def with_skills(distance, rise):
    if rise > STRIKE_RISE:
        return "TOO HIGH", 2
    dash = double_jump(rise) + DASH_MORE if rise <= DOUBLE_RISE else 0.0
    strike = STRIKE_FAR if rise <= STRIKE_RISE / 2 else STRIKE_NEAR + (STRIKE_FAR - STRIKE_NEAR) * (STRIKE_RISE - rise) / (STRIKE_RISE / 2)
    if distance <= strike:
        return "Rising Strike", 1
    if distance <= dash:
        return "Heroic Dash, %d%% of the furthest" % (distance / dash * 100), 1
    return "TOO FAR (%.1f at most)" % max(dash, strike), 2


def one_jump(distance, rise):
    if rise > GRAB_RISE:
        return "TOO HIGH", 2
    reach = FLAT_JUMP if rise <= 0 else FLAT_JUMP * (0.5 + 0.5 * math.sqrt(max(0.0, 1.0 - rise / JUMP_RISE)))
    if rise > JUMP_RISE + STEP_UP:
        reach = FLAT_JUMP * 0.5   # At the top of the jump, at the edge he grabs.
    if distance > reach:
        return "TOO FAR (%.1f at most)" % reach, 2
    if distance > reach - MARGIN:
        return "tight", 1
    return ("climb" if rise > JUMP_RISE + STEP_UP else "ok"), 0


def check(level, models):
    wrong = 0
    boxes = []
    for piece in level["pieces"]:
        crc = level["models"].get(piece["model"])
        if crc is None:
            print("line %d : no model called %s" % (piece["line"], piece["model"]))
            return None, 1
        if crc not in models:
            print("line %d : %s (%08X) isn't in catalogue.txt : its size isn't known" % (piece["line"], piece["model"], crc))
            return None, 1
        name, box, tested = models[crc]
        if tested == "hidden":
            print("line %d : WRONG : %s doesn't draw" % (piece["line"], name))
            wrong += 1
        elif tested == "-" and not piece["deadly"]:
            print("line %d : %s hasn't been stood on yet : try it in the game" % (piece["line"], name))
        boxes.append(list(places(piece, box)))

    route = [i for i, p in enumerate(level["pieces"]) if not p["deadly"] and not p["aside"]]
    for i, j in zip(route, route[1:]):
        tries = [(verdict(gap(a, b), zb - za), gap(a, b), zb - za) for a, za in boxes[i] for b, zb in boxes[j]]
        (text, bad), distance, rise = min(tries, key=lambda t: (t[0][1], t[1]))
        wrong += bad == 2
        print("%2d %-8s to %2d %-8s gap %5.1f  rise %5.1f  %s%s" % (i + 1, level["pieces"][i]["model"], j + 1, level["pieces"][j]["model"],
              distance, rise, "WRONG : " if bad == 2 else "", text))

    falls = [level["fall"]] + level["falls"] + [(level["falls"] or [level["fall"]])[-1]]
    for (label, flag), fall in zip([("start", level.get("start"))] + [("checkpoint %d" % (n + 1), f) for n, f in enumerate(level["checkpoints"])] + [("finish", level.get("finish"))], falls):
        if not flag:
            print("no %s" % label)
            wrong += label == "start"
            continue
        under = [top for i in route for outline, top in boxes[i] if within(flag, outline)]
        close = [top for top in under if -1.0 <= flag[2] - top <= 3.0]
        if not close:
            print("%s : WRONG : no piece right under it" % label)
            wrong += 1
        if flag[2] <= fall:
            print("%s : WRONG : below the fall height" % label)
            wrong += 1
    return boxes, wrong


def within(flag, poly):
    signs = [(q[0] - o[0]) * (flag[1] - o[1]) - (q[1] - o[1]) * (flag[0] - o[0]) for o, q in zip(poly, poly[1:] + poly[:1])]
    return all(v >= 0 for v in signs) or all(v <= 0 for v in signs)


def draw(level, boxes, path):
    points = [p for places_ in boxes for outline, _ in places_ for p in outline]
    left, right = min(p[0] for p in points) - 12, max(p[0] for p in points) + 12
    low, high = min(p[1] for p in points) - 12, max(p[1] for p in points) + 12
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="%.1f %.1f %.1f %.1f" width="1100" font-family="Segoe UI" font-size="4">' % (left, -high, right - left, high - low),
           '<rect x="%.1f" y="%.1f" width="100%%" height="100%%" fill="#f6f3ea"/>' % (left, -high)]
    for i, (piece, places_) in enumerate(zip(level["pieces"], boxes)):
        color = "#c0392b" if piece["deadly"] else "#3b7dd8" if piece["move"] or piece["circle"] or piece["spin"] else "#8a7a55"
        for n, (outline, _) in enumerate(places_):
            out.append('<polygon points="%s" fill="%s" fill-opacity="%s" stroke="%s" stroke-width="0.4"/>' % (
                " ".join("%.1f,%.1f" % (x, -y) for x, y in outline), color, 0.55 if n == 0 else 0.06, color))
        x, y = piece["at"][:2]
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle">%d %s, %.0f</text>' % (x, -y + 1, i + 1, piece["model"], places_[0][1]))
    for label, flag, color in [("start", level.get("start"), "#111")] + [("flag %d" % (n + 1), f, "#c0392b") for n, f in enumerate(level["checkpoints"])] + [("finish", level.get("finish"), "#1e8449")]:
        if flag:
            out.append('<circle cx="%.1f" cy="%.1f" r="1.6" fill="%s"/><text x="%.1f" y="%.1f" fill="%s" font-weight="bold">%s</text>' % (flag[0], -flag[1], color, flag[0] + 2.5, -flag[1] - 3, color, label))
    out.append("</svg>")
    open(path, "w", encoding="utf-8").write("\n".join(out))


def main():
    level = read(sys.argv[1])
    boxes, wrong = check(level, catalogue())
    if boxes and len(sys.argv) > 2:
        draw(level, boxes, sys.argv[2])
    print("%s : %s" % (level["name"], "%d wrong" % wrong if wrong else "ok"))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())

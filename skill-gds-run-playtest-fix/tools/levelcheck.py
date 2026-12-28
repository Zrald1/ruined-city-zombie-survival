#!/usr/bin/env python3
"""levelcheck.py - headless checks + overview image for levels stored as data.

Run it from your scratch area (never inside game/). Standard library only.

  side     2D side-view ASCII grid: floating-geometry (support) check, physics-simulated
           reachability from the controller constants, per-screen rhythm table, flatness.
  topdown  top-down / 3D-grid ASCII plan: rooms and doors, keys -> locks, reachability,
           corridor-only and same-size-room warnings (--board for mazes and puzzle boards).
  track    racing track as control points: closed loop, self-overlap, width,
           turn radii vs speed, section lengths in seconds, turn variety.
  timeline wave/encounter list (shmups, wave arenas, tower defense): waves active, spawns and new
           kinds per time window you choose; overlap, breather and variety warnings.

side, topdown and track write an overview PNG (--png). Open it with read_file and look at it.

Grid legend (side and topdown; override with flags):
  #  solid           =  one-way platform (stand on top, jump up through)
  H  ladder          |  support that does not collide (pillar, chain, bracket, girder)
  ^  hazard (spikes) ~  deadly liquid / pit fill (topdown: impassable water)
  S  spring / bounce pad (side)     D  open door (topdown: room separator)
  P  start   X  exit   C  checkpoint   o  pickup   k  key   L  lock (needs k)
  any other letter = entity (enemy etc.), counted as a threat; '.' or ' ' = empty.

Examples:
  python3 levelcheck.py side game/levels/stage1.txt --tile 16 --run 140 --jump 330 \
      --gravity 900 --player-h 2 --view 30x17 --png out/stage1.png
  python3 levelcheck.py topdown game/levels/hall.txt --keys k:L,B:G --png out/hall.png
  python3 levelcheck.py track game/levels/course.txt --speed 40 --grip 18 --png out/track.png
  python3 levelcheck.py timeline game/levels/waves.txt --length <seconds> --window <seconds>  (lines: start_s duration_s kind count [from])
"""

import argparse
import math
import struct
import sys
import zlib
from collections import deque
from collections.abc import Callable, Iterable, Sequence

# ---------------------------------------------------------------- PNG writer


class Canvas:
    def __init__(self, w: int, h: int, bg: tuple[int, int, int] = (18, 20, 28)) -> None:
        self.w, self.h = w, h
        self.px = bytearray(bytes(bg) * (w * h))

    def rect(
        self, x: float, y: float, w: float, h: float, c: tuple[int, int, int]
    ) -> None:
        x0, y0 = max(0, int(x)), max(0, int(y))
        x1, y1 = min(self.w, int(x + w)), min(self.h, int(y + h))
        row = bytes(c) * max(0, x1 - x0)
        for yy in range(y0, y1):
            i = (yy * self.w + x0) * 3
            self.px[i : i + len(row)] = row

    def dot(self, x: float, y: float, r: int, c: tuple[int, int, int]) -> None:
        self.rect(x - r, y - r, 2 * r + 1, 2 * r + 1, c)

    def line(
        self,
        x0: float,
        y0: float,
        x1: float,
        y1: float,
        c: tuple[int, int, int],
        r: int = 0,
    ) -> None:
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        for i in range(n + 1):
            t = i / n
            self.dot(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r, c)

    def save(self, path: str) -> None:
        raw = b"".join(
            b"\x00" + bytes(self.px[y * self.w * 3 : (y + 1) * self.w * 3])
            for y in range(self.h)
        )

        def chunk(t: bytes, d: bytes) -> bytes:
            return (
                struct.pack(">I", len(d))
                + t
                + d
                + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
            )

        with open(path, "wb") as f:
            f.write(
                b"\x89PNG\r\n\x1a\n"
                + chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6))
                + chunk(b"IEND", b"")
            )


COL = {
    "solid": (120, 128, 150),
    "oneway": (90, 170, 220),
    "ladder": (200, 160, 80),
    "support": (80, 84, 100),
    "hazard": (230, 60, 60),
    "liquid": (60, 90, 200),
    "spring": (240, 200, 40),
    "door": (170, 110, 60),
    "lock": (230, 140, 30),
    "key": (255, 230, 90),
    "start": (60, 230, 90),
    "exit": (240, 240, 255),
    "check": (90, 255, 200),
    "pickup": (255, 210, 120),
    "enemy": (255, 80, 200),
    "floor": (44, 48, 60),
    "path": (60, 255, 120),
    "float": (255, 40, 40),
    "screen": (60, 64, 80),
    "unreach": (110, 40, 40),
}

# ---------------------------------------------------------------- grid helpers


def load_grid(path: str) -> list[str]:
    rows = []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith(";"):  # comment lines start with ';'
            continue
        rows.append(line)
    while rows and not rows[-1].strip():
        rows.pop()
    w = max(len(r) for r in rows)
    return [r.ljust(w, ".") for r in rows]


def find(grid: Sequence[str], chars: str) -> list[tuple[int, int]]:
    return [
        (x, y) for y, row in enumerate(grid) for x, ch in enumerate(row) if ch in chars
    ]


def components(
    cells: set[tuple[int, int]],
    neighbours: Callable[[tuple[int, int]], Iterable[tuple[int, int]]],
) -> list[list[tuple[int, int]]]:
    seen, comps = set(), []
    for c in cells:
        if c in seen:
            continue
        comp, q = [], deque([c])
        seen.add(c)
        while q:
            cur = q.popleft()
            comp.append(cur)
            for n in neighbours(cur):
                if n in cells and n not in seen:
                    seen.add(n)
                    q.append(n)
        comps.append(comp)
    return comps


def n4(c: tuple[int, int]) -> tuple[tuple[int, int], ...]:
    x, y = c
    return ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1))


# ---------------------------------------------------------------- side mode


def side(a):
    g = load_grid(a.file)
    H, W = len(g), len(g[0])
    solid, oneway, ladder, support = (
        set(a.solid),
        set(a.oneway),
        set(a.ladder),
        set(a.support),
    )
    hazard = set(a.hazard)

    def at(x: int, y: int) -> str:
        return (
            g[y][x]
            if 0 <= x < W and 0 <= y < H
            else ("#" if a.walls and 0 <= y < H else ".")
        )

    def blocks(x: int, y: int) -> bool:  # collides from every side
        return at(x, y) in solid

    def top_surface(x: int, y: int) -> bool:  # can be stood on from above
        return (
            at(x, y) in solid
            or at(x, y) in oneway
            or (at(x, y) in ladder and at(x, y - 1) not in ladder)
        )

    problems = []
    # ---- support: every structural piece must connect to the ground (bottom row) or declared anchors
    struct_cells = set(find(g, a.solid + a.oneway + a.ladder + a.support))
    anchors = {(x, H - 1) for x in range(W)}
    if a.ceiling:
        anchors |= {(x, 0) for x in range(W)}
    if a.walls:
        anchors |= {(0, y) for y in range(H)} | {(W - 1, y) for y in range(H)}
    floating = []
    for comp in components(struct_cells, n4):
        if not any(c in anchors for c in comp):
            xs, ys = [c[0] for c in comp], [c[1] for c in comp]
            floating.append((min(xs), min(ys), max(xs), max(ys), len(comp)))
    if floating:
        problems.append(
            f"support: {len(floating)} floating piece(s) not connected to ground/anchors "
            "(add walls/pillars/brackets '|' under or behind them, or justify them in the fiction):"
        )
        for f in floating[:12]:
            problems.append(f"   cols {f[0]}-{f[2]} rows {f[1]}-{f[3]} ({f[4]} cells)")

    # ---- reachability by simulating the real controller (in tile units)
    ph = a.player_h
    pw = 0.8
    run = a.run / a.tile * a.margin
    jv = a.jump / a.tile * a.margin
    grav = a.gravity / a.tile
    fall_cap = (a.glide_fall / a.tile) if a.glide_fall else 1e9
    spring_v = (a.spring / a.tile * a.margin) if a.spring else jv * 1.6
    dash = a.dash / a.tile if a.dash else 0.0

    def free(x: int, y: int) -> bool:  # player standing with feet in cell (x,y)
        return all(not blocks(x, y - i) for i in range(ph))

    def standable(x: int, y: int) -> bool:
        if not (0 <= x < W and 0 <= y < H) or not free(x, y) or at(x, y) in hazard:
            return False
        return top_surface(x, y + 1) or at(x, y) in ladder

    stand = {(x, y) for y in range(H) for x in range(W) if standable(x, y)}

    def box_hits(
        px: float, py: float
    ) -> bool:  # px centre, py feet (tile units, y down)
        x0, x1 = int(math.floor(px - pw / 2)), int(math.floor(px + pw / 2 - 1e-6))
        y0, y1 = int(math.floor(py - ph + 1e-6)), int(math.floor(py - 1e-6))
        for yy in range(y0, y1 + 1):
            for xx in range(x0, x1 + 1):
                if blocks(xx, yy):
                    return True
        return False

    def grounded(px: float, py: float) -> bool:
        if abs(py - round(py)) > 1e-6:
            return False
        fy = int(round(py))
        return any(
            top_surface(fx, fy)
            for fx in (
                int(math.floor(px - pw / 2)),
                int(math.floor(px + pw / 2 - 1e-6)),
            )
        )

    def simulate(
        sx: int,
        sy: int,
        vx: float,
        vy: float,
        dash_dir: int = 0,
        double: bool = False,
    ) -> tuple[int, int] | None:
        """Fly one trajectory from standing cell (sx, sy); return the standable cell it lands on, or None."""
        px, py = sx + 0.5, sy + 1.0  # centre x, feet y (tile units, y grows downward)
        dt = 1 / 30
        used_dash, used_double, dash_left, airborne = False, False, 0.0, vy < 0
        for _ in range(240):
            if not airborne and grounded(px, py):
                vy = 0.0
            else:
                airborne = True
            if dash_left > 0:
                step_x, step_y = dash_dir * run * 3 * dt, 0.0
                dash_left -= abs(step_x)
            else:
                if airborne:
                    vy = min(vy + grav * dt, fall_cap if vy > 0 else 1e9)
                step_x, step_y = vx * dt, vy * dt
                if airborne and vy >= 0 and dash_dir and not used_dash:
                    used_dash, dash_left = True, dash
                if airborne and vy >= 0 and double and not used_double:
                    used_double, vy = True, -jv
            nx = px + step_x
            if box_hits(nx, py):
                nx, vx = px, 0.0
            ny = py + step_y
            if step_y < 0 and box_hits(nx, ny):
                ny, vy = py, 0.0
            if step_y > 0:
                # land on the first top surface the feet cross on the way down
                for fy in range(int(math.floor(py)) + 1, int(math.floor(ny)) + 1):
                    cols = (
                        int(math.floor(nx - pw / 2)),
                        int(math.floor(nx + pw / 2 - 1e-6)),
                    )
                    hit = [
                        fx
                        for fx in cols
                        if top_surface(fx, fy) and not blocks(fx, fy - 1)
                    ]
                    if hit:
                        for cand in (int(math.floor(nx)),) + tuple(hit):
                            if (cand, fy - 1) in stand:
                                return (cand, fy - 1)
                        return None
            px, py = nx, ny
            if py > H + 2:
                return None
            cell = (int(math.floor(px)), int(math.floor(py - 0.01)))
            if at(*cell) in hazard:
                return None
            if airborne and at(*cell) in ladder and cell in stand:
                return cell
        return None

    # edges[cell] = {destination: (cost, move)}; cost prefers simple moves when picking the demo route
    edges = {}
    for x, y in stand:
        out = {}

        def add(
            dest: tuple[int, int] | None,
            cost: float,
            move: tuple[str, int] | tuple[str, int, float],
        ) -> None:
            if dest and dest != (x, y) and (dest not in out or out[dest][0] > cost):
                out[dest] = (cost, move)

        for dx in (-1, 1):
            if (x + dx, y) in stand:
                add((x + dx, y), 0.25, ("walk", dx))
        if at(x, y) in ladder:
            for dy in (-1, 1):
                if (x, y + dy) in stand:
                    add((x, y + dy), 0.5, ("climb", dy))
        if at(x, y + 1) in ladder and (x, y + 1) in stand:
            add((x, y + 1), 0.5, ("climb", 1))
        on_spring = at(x, y + 1) in a.spring_char
        v0 = spring_v if on_spring else jv
        for d in (-1, 1):
            for f in (1.0, 0.5):
                add(
                    simulate(x, y, d * run * f, -v0),
                    2 if f == 1.0 else 4,
                    ("jump", d, f),
                )
                if dash:
                    add(
                        simulate(x, y, d * run * f, -v0, dash_dir=d),
                        4 if f == 1.0 else 6,
                        ("dash-jump", d, f),
                    )
                if a.double_jump:
                    add(
                        simulate(x, y, d * run * f, -v0, double=True),
                        4 if f == 1.0 else 6,
                        ("double-jump", d, f),
                    )
            if (x + d, y) not in stand:  # off a ledge: running, or stepping off slowly
                add(simulate(x, y, d * run, 0.0), 1, ("run-off", d, 1.0))
                add(simulate(x, y, d * run * 0.4, 0.0), 3, ("step-off", d, 0.4))
        add(simulate(x, y, 0.0, -v0), 3, ("jump", 0, 0.0))
        edges[(x, y)] = out

    jh = (a.jump * a.margin) ** 2 / (2 * a.gravity) / a.tile
    jd = 2 * (a.jump * a.margin) / a.gravity * a.run * a.margin / a.tile
    starts = find(g, "P")
    exits = find(g, "X")
    if not starts or not exits:
        problems.append("reach: grid needs one P (start) and at least one X (exit)")
        path, seen = [], set()
    else:
        s = starts[0]
        s = (
            s
            if s in stand
            else next(((s[0], yy) for yy in range(s[1], H) if (s[0], yy) in stand), s)
        )
        prev = {s: None}
        q = deque([s])
        while q:
            c = q.popleft()
            for n in edges.get(c, ()):
                if n not in prev:
                    prev[n] = c
                    q.append(n)
        seen = set(prev)

        def near(cell: tuple[int, int]) -> list[tuple[int, int]]:
            return [
                c
                for c in seen
                if abs(c[0] - cell[0]) <= 1 and abs(c[1] - cell[1]) <= ph
            ]

        path = []
        ex = exits[0]
        hit = near(ex)
        if not hit:
            problems.append(
                f"reach: exit X at col {ex[0]} row {ex[1]} is NOT reachable from P with "
                f"{int(a.margin * 100)}% of the jump/run metrics. Loosen gaps/steps or add a route."
            )
        else:
            c = min(hit, key=lambda h: abs(h[0] - ex[0]) + abs(h[1] - ex[1]))
            while c:
                path.append(c)
                c = prev[c]
            path.reverse()

        def in_air_reach(
            cell: tuple[int, int],
        ) -> bool:  # pickups may hang on a jump arc above a reachable floor
            return any(
                abs(c[0] - cell[0]) <= jd / 2 + 1 and 0 <= c[1] - cell[1] <= jh + 1
                for c in seen
            )

        for ch, name in (("C", "checkpoint"), ("k", "key"), ("o", "pickup")):
            miss = [
                c
                for c in find(g, ch)
                if not near(c) and not (ch == "o" and in_air_reach(c))
            ]
            if miss:
                problems.append(
                    f"reach: {len(miss)} {name}(s) unreachable, e.g. col {miss[0][0]} row {miss[0][1]}"
                )
        # back-reachability of the start from the exit is only needed for backtracking levels; skip.

    # ---- demo route skeleton: cheapest moves from P to X, written as position-triggered actions
    if a.route and starts and exits and path:
        import heapq

        s0, goal = path[0], path[-1]
        dist, prv = {s0: 0}, {s0: None}
        pq = [(0, s0)]
        while pq:
            dcur, c = heapq.heappop(pq)
            if c == goal:
                break
            if dcur > dist[c]:
                continue
            for n, (cost, move) in edges.get(c, {}).items():
                if n not in dist or dcur + cost < dist[n]:
                    dist[n], prv[n] = dcur + cost, (c, move)
                    heapq.heappush(pq, (dcur + cost, n))
        steps, c = [], goal
        while prv.get(c):
            pc, move = prv[c]
            steps.append((pc, c, move))
            c = pc
        steps.reverse()
        lines = [
            "; demo route from levelcheck: 'x y action -> landing x y' in level pixels (cell centre x, feet y).",
            "; Trigger each action when the player reaches x (hold the move direction between actions).",
            "; f<1 means release the direction partway (about that fraction of full air speed).",
        ]
        t = a.tile
        i = 0
        while i < len(steps):
            pc, c, move = steps[i]
            if move[0] == "walk":
                j = i
                while j + 1 < len(steps) and steps[j + 1][2] == move:
                    j += 1
                end = steps[j][1]
                lines.append(
                    f"{pc[0] * t + t / 2:.0f} {(pc[1] + 1) * t:.0f} run {'right' if move[1] > 0 else 'left'} "
                    f"-> {end[0] * t + t / 2:.0f} {(end[1] + 1) * t:.0f}"
                )
                i = j + 1
                continue
            dirn = {1: "right", -1: "left", 0: "up"}.get(move[1], "")
            extra = f" f={move[2]}" if len(move) > 2 and 0 < move[2] < 1 else ""
            lines.append(
                f"{pc[0] * t + t / 2:.0f} {(pc[1] + 1) * t:.0f} {move[0]} {dirn}{extra} "
                f"-> {c[0] * t + t / 2:.0f} {(c[1] + 1) * t:.0f}"
            )
            i += 1
        with open(a.route, "w") as fh:
            fh.write("\n".join(lines) + "\n")
        hard = sum(1 for st in steps if st[2][0] != "walk")
        print(
            f"wrote {a.route}: {len(lines) - 3} route actions ({hard} jumps/drops/climbs)"
        )

    # ---- rhythm table per screen (view width in tiles)
    vw, vh = a.view
    print(
        f"grid {W}x{H} tiles = {W / vw:.1f} x {H / vh:.1f} screens; standable cells {len(stand)}"
    )
    print(
        f"metrics @ {int(a.margin * 100)}%: jump height {jh:.1f} tiles, flat jump distance {jd:.1f} tiles"
    )
    threats = set(
        ch
        for ch in "".join(g)
        if ch.isalpha()
        and ch not in "PXCHDLkoS" + a.solid + a.oneway + a.ladder + a.support + a.hazard
    )
    print(
        "screen | path rows (min-max) | tiers | threats | hazards | pickups | new glyphs"
    )
    single_run, max_single = 0, 0
    seen_glyphs = set()
    flat_run, max_flat = 0, 0
    for sx0 in range(0, W, vw):
        cols = range(sx0, min(W, sx0 + vw))
        prow = [p[1] for p in path if p[0] in cols]
        sub = [g[y][x] for y in range(H) for x in cols]
        nthreat = sum(1 for ch in sub if ch in threats)
        nhaz = sum(1 for ch in sub if ch in hazard)
        npick = sum(1 for ch in sub if ch in "o")
        glyphs = set(ch for ch in sub if ch not in ". ")
        new = sorted(glyphs - seen_glyphs)
        seen_glyphs |= glyphs
        rng = (max(prow) - min(prow)) if prow else 0
        # tiers: reachable standing heights per column (1 = one single line, 2+ = upper/lower routes, open space)
        per_col = [
            sum(1 for y in range(H) if (x, y) in seen and at(x, y) not in ladder)
            for x in cols
        ]
        per_col = [c for c in per_col if c]
        tiers = sum(per_col) / len(per_col) if per_col else 0
        single_run = single_run + 1 if per_col and tiers < 1.3 else 0
        max_single = max(max_single, single_run)
        flat_run = flat_run + 1 if prow and rng <= 1 else 0
        max_flat = max(max_flat, flat_run)
        pr = f"{min(prow)}-{max(prow)}" if prow else "-"
        print(
            f"{sx0 // vw + 1:6d} | {pr:>19} | {tiers:5.1f} | {nthreat:7d} | {nhaz:7d} | {npick:7d} | {''.join(new)}"
        )
        if nthreat > a.max_threats:
            problems.append(
                f"density: screen {sx0 // vw + 1} has {nthreat} threats (> {a.max_threats}); "
                "spread them out and leave a quiet stretch after each encounter"
            )
    if max_single >= 2:
        problems.append(
            f"shape: {max_single} consecutive screens offer a single line to stand on (tiers < 1.3); add "
            "open space with an upper or lower route (a catwalk, a building interior with floors, a ledge "
            "run) that splits and rejoins"
        )
    if max_flat >= 2:
        problems.append(
            f"shape: the critical path stays at one height for {max_flat} consecutive screens; "
            "let the architecture rise and fall (stairs, rooftops, drops, interiors)"
        )
    if path:
        jumps = sum(
            1
            for p, q in zip(path, path[1:])
            if abs(p[0] - q[0]) > 1 or abs(p[1] - q[1]) > 1
        )
        print(
            f"critical path: {len(path)} cells, {jumps} jumps/drops, height range rows "
            f"{min(p[1] for p in path)}-{max(p[1] for p in path)}"
        )

    # ---- overview image
    if a.png:
        s = a.scale
        cv = Canvas(W * s, H * s)
        for sx0 in range(0, W, vw):
            cv.rect(sx0 * s, 0, 1, H * s, COL["screen"])
        for y in range(H):
            for x in range(W):
                ch = g[y][x]
                c = (
                    COL["solid"]
                    if ch in solid
                    else COL["oneway"]
                    if ch in oneway
                    else COL["ladder"]
                    if ch in ladder
                    else COL["support"]
                    if ch in support
                    else COL["hazard"]
                    if ch == "^"
                    else COL["liquid"]
                    if ch == "~"
                    else COL["spring"]
                    if ch in a.spring_char
                    else COL["start"]
                    if ch == "P"
                    else COL["exit"]
                    if ch == "X"
                    else COL["check"]
                    if ch == "C"
                    else COL["pickup"]
                    if ch == "o"
                    else COL["key"]
                    if ch == "k"
                    else COL["door"]
                    if ch == "D"
                    else COL["enemy"]
                    if ch in threats
                    else None
                )
                if c:
                    cv.rect(x * s, y * s, s, s, c)
        for f in floating:
            x0, y0, x1, y1 = f[0] * s, f[1] * s, (f[2] + 1) * s, (f[3] + 1) * s
            for ax, ay, bx, by in (
                (x0, y0, x1, y0),
                (x0, y1, x1, y1),
                (x0, y0, x0, y1),
                (x1, y0, x1, y1),
            ):
                cv.line(ax, ay, bx, by, COL["float"])
        for p, q in zip(path, path[1:]):
            cv.line(
                p[0] * s + s / 2,
                p[1] * s + s / 2,
                q[0] * s + s / 2,
                q[1] * s + s / 2,
                COL["path"],
            )
        cv.save(a.png)
        print(
            f"wrote {a.png} (green = critical path, red boxes = floating geometry, grey lines = screen edges)"
        )
    report(problems)


# ---------------------------------------------------------------- topdown mode


def topdown(a: argparse.Namespace) -> None:
    g = load_grid(a.file)
    H, W = len(g), len(g[0])
    wall, water, doors = set(a.solid), set(a.water), set(a.doors)
    pairs = dict(p.split(":") for p in a.keys.split(",") if ":" in p)
    locks = set(pairs.values())
    problems = []

    def h(x: int, y: int) -> int:
        ch = g[y][x]
        return int(ch) if a.heights and ch.isdigit() else 0

    def passable(x: int, y: int) -> bool:
        return (
            0 <= x < W and 0 <= y < H and g[y][x] not in wall and g[y][x] not in water
        )

    floor = {(x, y) for y in range(H) for x in range(W) if passable(x, y)}
    # rooms = floor regions separated by doors and locks
    roomcells = {c for c in floor if g[c[1]][c[0]] not in doors | locks}
    rooms = components(roomcells, n4)
    rooms.sort(key=lambda r: min(r))
    print(
        f"grid {W}x{H}; {len(rooms)} room(s) separated by doors {''.join(sorted(doors | locks))}"
    )
    print("room | cells | bbox w x h | shape")
    areas = []
    for i, r in enumerate(rooms):
        xs, ys = [c[0] for c in r], [c[1] for c in r]
        bw, bh = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
        shape = (
            "corridor"
            if min(bw, bh) <= 2
            else ("long hall" if max(bw, bh) / min(bw, bh) > 4 else "room")
        )
        areas.append(len(r))
        print(f"{i + 1:4d} | {len(r):5d} | {bw:3d} x {bh:<3d} | {shape}")
    big = [x for x in areas if x >= 12]
    if a.board:
        pass  # puzzle boards and mazes: corridors are the design; judged by the route below
    elif len(big) < a.min_rooms:
        problems.append(
            f"layout: only {len(big)} real room(s) (>= 12 cells); a stage should be a few rooms of "
            "different size and purpose joined by doors, not one hall"
        )
    if not a.board and len(big) >= 3 and max(big) < 1.6 * min(big):
        problems.append(
            "layout: rooms are all about the same size; vary scale (a small antechamber, a big hall)"
        )
    real = [r for r in rooms if len(r) >= 12]
    fill = [
        len(r)
        / (
            (max(c[0] for c in r) - min(c[0] for c in r) + 1)
            * (max(c[1] for c in r) - min(c[1] for c in r) + 1)
        )
        for r in real
    ]
    if not a.board and len(real) >= 3 and all(f > 0.95 for f in fill):
        problems.append(
            "layout: every room is a plain rectangle; vary the shapes (L-shapes, alcoves, notches, "
            "a round or octagonal hall, pillars or water inside)"
        )
    # entities spread evenly over the floor read as generated: Clark-Evans ratio (1 = random, >1.2 = even spread)
    ents = [
        c
        for c in find(g, "".join(sorted(set(ch for ch in "".join(g) if ch.isalpha()))))
        if g[c[1]][c[0]] not in doors | locks | set(pairs) | wall | water | set("PXCo")
    ]
    if len(ents) >= 8 and roomcells:
        nn = [
            min(math.hypot(e[0] - f[0], e[1] - f[1]) for f in ents if f != e)
            for e in ents
        ]
        expected = 0.5 / math.sqrt(len(ents) / len(roomcells))
        ratio = (sum(nn) / len(nn)) / expected
        print(
            f"entity spacing (Clark-Evans): {ratio:.2f}  (about 1 = random, below 0.8 = grouped, above 1.2 = even spread)"
        )
        if ratio > 1.2:
            problems.append(
                "layout: enemies/props are spread evenly over the floor; group them into encounters with "
                "empty floor between groups"
            )
    if not a.board and rooms and max(areas) > 0.8 * len(roomcells) and len(rooms) > 1:
        problems.append(
            "layout: one region holds >80% of the floor; split it with walls/doors into spaces"
        )

    # reachability with keys (keys are not consumed)
    starts, exits = find(g, "P"), find(g, "X")
    if not starts or not exits:
        problems.append("reach: needs P and X")
        seen = set()
    else:
        held = frozenset()
        seen = set()
        while True:
            seen = set([starts[0]])
            q = deque([starts[0]])
            while q:
                c = q.popleft()
                for n in n4(c):
                    if n in floor and n not in seen:
                        ch = g[n[1]][n[0]]
                        if ch in locks and not any(pairs[k] == ch for k in held):
                            continue
                        if a.heights and h(*n) - h(*c) > a.step:
                            continue
                        seen.add(n)
                        q.append(n)
            got = (
                frozenset(g[c[1]][c[0]] for c in seen if g[c[1]][c[0]] in pairs) | held
            )
            if got == held:
                break
            held = got
        for ex in exits:
            if ex not in seen:
                problems.append(
                    f"reach: exit X at col {ex[0]} row {ex[1]} unreachable (keys found: {''.join(sorted(held)) or 'none'})"
                )
        lost = [r for r in rooms if not any(c in seen for c in r)]
        if lost:
            problems.append(
                f"reach: {len(lost)} room(s) can never be entered (sealed or missing key)"
            )
        for ch, name in (("C", "checkpoint"), ("o", "pickup")):
            miss = [c for c in find(g, ch) if c not in seen]
            if miss:
                problems.append(f"reach: {len(miss)} {name}(s) unreachable")
    # ---- demo route: start -> (keys as needed) -> exit, as turning-point waypoints
    route = []
    if starts and exits and exits[0] in seen:

        def bfs(src, targets, keys):
            prev, q = {src: None}, deque([src])
            while q:
                c = q.popleft()
                if c in targets:
                    out = []
                    while c:
                        out.append(c)
                        c = prev[c]
                    return out[::-1]
                for n in n4(c):
                    if n in floor and n not in prev:
                        ch = g[n[1]][n[0]]
                        if ch in locks and not any(pairs[k] == ch for k in keys):
                            continue
                        if a.heights and h(*n) - h(*c) > a.step:
                            continue
                        prev[n] = c
                        q.append(n)
            return None

        pos, keys, full = starts[0], set(), [starts[0]]
        for _ in range(12):
            p_exit = bfs(pos, {exits[0]}, keys)
            if p_exit:
                full += p_exit[1:]
                break
            kcells = {c for c in find(g, "".join(pairs)) if g[c[1]][c[0]] not in keys}
            p_key = bfs(pos, kcells, keys)
            if not p_key:
                break
            full += p_key[1:]
            pos = p_key[-1]
            keys.add(g[pos[1]][pos[0]])
        route = (
            [full[0]]
            + [
                full[i]
                for i in range(1, len(full) - 1)
                if (full[i][0] - full[i - 1][0], full[i][1] - full[i - 1][1])
                != (full[i + 1][0] - full[i][0], full[i + 1][1] - full[i][1])
            ]
            + [full[-1]]
        )
        room_of = {c: i + 1 for i, r in enumerate(rooms) for c in r}
        seq = []
        for c in full:
            r = room_of.get(c)
            if r and (not seq or seq[-1] != r):
                seq.append(r)
        print(f"route: {len(full)} cells through rooms {seq}")
        turns = len(route) - 2
        dead = sum(1 for c in floor if sum(1 for n in n4(c) if n in floor) == 1)
        straight = abs(full[-1][0] - full[0][0]) + abs(full[-1][1] - full[0][1])
        print(
            f"route turns {turns}, dead ends {dead}, route length {len(full)} vs straight-line {straight} cells"
        )
        if a.board and (turns < 6 or len(full) < 1.5 * max(1, straight)):
            problems.append(
                "board: the solution barely winds (few turns, close to a straight line); make the route "
                "snake through the board with a few tempting dead ends"
            )
        if a.route:
            t = a.tile
            with open(a.route, "w") as fh:
                fh.write(
                    "; demo route waypoints from levelcheck (cell centres; x y in level units = cell * tile).\n"
                )
                fh.write(
                    "; Steer toward each waypoint in turn through the real input path; 'pick' marks a key.\n"
                )
                for c in route:
                    tag = " pick" if g[c[1]][c[0]] in pairs else ""
                    fh.write(f"{c[0] * t + t / 2:.0f} {c[1] * t + t / 2:.0f}{tag}\n")
            print(f"wrote {a.route}: {len(route)} waypoints")
    if a.png:
        s = a.scale
        cv = Canvas(W * s, H * s)
        for y in range(H):
            for x in range(W):
                ch = g[y][x]
                c = (
                    COL["solid"]
                    if ch in wall
                    else COL["liquid"]
                    if ch in water
                    else COL["door"]
                    if ch in doors
                    else COL["lock"]
                    if ch in locks
                    else COL["key"]
                    if ch in pairs
                    else COL["start"]
                    if ch == "P"
                    else COL["exit"]
                    if ch == "X"
                    else COL["check"]
                    if ch == "C"
                    else COL["pickup"]
                    if ch == "o"
                    else COL["hazard"]
                    if ch == "^"
                    else COL["enemy"]
                    if ch.isalpha()
                    else (COL["floor"] if (x, y) in seen else COL["unreach"])
                )
                if a.heights and ch.isdigit():
                    v = 40 + 20 * int(ch)
                    c = (v, v, v + 10) if (x, y) in seen else COL["unreach"]
                cv.rect(x * s, y * s, s, s, c)
        for p0, p1 in zip(route, route[1:]):
            cv.line(
                p0[0] * s + s / 2,
                p0[1] * s + s / 2,
                p1[0] * s + s / 2,
                p1[1] * s + s / 2,
                COL["path"],
            )
        cv.save(a.png)
        print(f"wrote {a.png} (green = demo route, dark red floor = unreachable)")
    report(problems)


# ---------------------------------------------------------------- track mode


def track(a):
    pts = []
    for line in open(a.file):
        line = line.split(";")[0].strip()
        if not line:
            continue
        parts = line.split()
        nums = []
        for p in parts:
            try:
                nums.append(float(p))
            except ValueError:
                break
        tag = " ".join(parts[len(nums) :]) or "-"
        if len(nums) == 3:
            pts.append((nums[0], 0.0, nums[1], nums[2], tag))
        elif len(nums) >= 4:
            pts.append((nums[0], nums[1], nums[2], nums[3], tag))
    problems = []
    n = len(pts)
    if n < 4:
        report(
            [
                "track: need at least 4 control points 'x z width [section]' or 'x y z width [section]'"
            ]
        )
        return

    def cr(p0: float, p1: float, p2: float, p3: float, t: float) -> float:
        return 0.5 * (
            (2 * p1)
            + (-p0 + p2) * t
            + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
            + (-p0 + 3 * p1 - 3 * p2 + p3) * t**3
        )

    samp = []
    for i in range(n):
        P = [pts[(i + k - 1) % n] for k in range(4)]
        for j in range(12):
            t = j / 12
            samp.append(
                tuple(cr(*(p[c] for p in P), t) for c in range(4)) + (pts[i][4],)
            )
    m = len(samp)
    seg = [
        math.hypot(samp[(i + 1) % m][0] - samp[i][0], samp[(i + 1) % m][2] - samp[i][2])
        for i in range(m)
    ]
    length = sum(seg)
    # curvature radius at each sample
    radii = []
    for i in range(m):
        a0, b0, c0 = samp[i - 1], samp[i], samp[(i + 1) % m]
        ax, az, bx, bz, cx, cz = a0[0], a0[2], b0[0], b0[2], c0[0], c0[2]
        area2 = (bx - ax) * (cz - az) - (bz - az) * (cx - ax)
        d = (
            math.hypot(bx - ax, bz - az)
            * math.hypot(cx - bx, cz - bz)
            * math.hypot(cx - ax, cz - az)
        )
        radii.append(d / (2 * area2) if abs(area2) > 1e-9 else float("inf"))
    # overlap: non-neighbouring samples closer than the sum of half widths
    worst = None
    step = max(1, m // 400)
    for i in range(0, m, step):
        for j in range(i + 24, m, step):
            if (i - j) % m < 24 or (j - i) % m < 24:
                continue
            dd = math.hypot(samp[i][0] - samp[j][0], samp[i][2] - samp[j][2])
            need = (samp[i][3] + samp[j][3]) / 2 + a.clearance
            if dd < need and abs(samp[i][1] - samp[j][1]) < a.clearance + 4:
                if worst is None or dd - need < worst[0]:
                    worst = (dd - need, i, j)
    if worst:
        i, j = worst[1], worst[2]
        problems.append(
            f"track: the course overlaps itself near ({samp[i][0]:.0f},{samp[i][2]:.0f}) and "
            f"({samp[j][0]:.0f},{samp[j][2]:.0f}); move control points apart or add elevation"
        )
    vmax = math.sqrt(a.grip * min(abs(r) for r in radii))
    lap = length / (a.speed * a.pace)
    print(
        f"{n} control points, length {length:.0f} m, lap ~{lap:.1f} s at {a.speed * a.pace:.0f} m/s average"
    )
    print(
        f"tightest radius {min(abs(r) for r in radii):.1f} m -> max cornering speed {vmax:.0f} m/s at grip {a.grip}"
    )
    kinds = {"straight": 0, "sweeper": 0, "tight": 0, "hairpin": 0}
    order = list(kinds)

    def kind(r: float) -> int:
        ar = abs(r)
        return (
            0
            if ar > 8 * a.speed
            else 1
            if ar > 2 * a.speed
            else 2
            if ar > a.speed / 2
            else 3
        )

    raw = [kind(r) for r in radii]
    # smooth: each sample takes the most common class in a window, so wobbles do not count as corners
    cls = [
        max(set(win), key=win.count)
        for win in ([raw[(i + k) % m] for k in range(-3, 4)] for i in range(m))
    ]
    turns_l = turns_r = 0
    for i in range(m):
        if cls[i] != cls[i - 1]:
            kinds[order[cls[i]]] += 1
            if cls[i]:
                if radii[i] > 0:
                    turns_l += 1
                else:
                    turns_r += 1
    print(
        "corners: "
        + ", ".join(f"{k} {v}" for k, v in kinds.items())
        + f"; left {turns_l} / right {turns_r}"
    )
    if sum(1 for k in ("sweeper", "tight", "hairpin") if kinds[k]) < 2:
        problems.append(
            "track: corners are all one kind; mix fast sweepers with a tight turn or hairpin"
        )
    if kinds["straight"] == 0:
        problems.append(
            "track: no straight at all; give at least one straight to show speed and overtakes"
        )
    secs = {}
    for i in range(m):
        secs.setdefault(samp[i][4], 0.0)
        secs[samp[i][4]] += seg[i]
    print("section | length m | seconds at pace | min width")
    for k, v in secs.items():
        wmin = min(s[3] for s in samp if s[4] == k)
        print(f"{k:>12} | {v:8.0f} | {v / (a.speed * a.pace):6.1f} | {wmin:.0f}")
    hi = [s[1] for s in samp]
    if max(hi) - min(hi) > 0.5:
        print(f"elevation range {min(hi):.0f}..{max(hi):.0f} m")
    if a.png:
        xs, zs = [s[0] for s in samp], [s[2] for s in samp]
        pad = max(s[3] for s in samp) + 10
        sc = a.png_size / max(max(xs) - min(xs) + 2 * pad, max(zs) - min(zs) + 2 * pad)
        Wp = int((max(xs) - min(xs) + 2 * pad) * sc) + 1
        Hp = int((max(zs) - min(zs) + 2 * pad) * sc) + 1
        cv = Canvas(Wp, Hp, (24, 60, 40))
        tags = list(secs)
        palette = [
            (200, 200, 210),
            (230, 170, 90),
            (120, 180, 240),
            (220, 110, 160),
            (150, 220, 120),
        ]

        def P(
            s: tuple[float, float, float, float, str],
        ) -> tuple[float, float]:
            return ((s[0] - min(xs) + pad) * sc, (s[2] - min(zs) + pad) * sc)

        for i in range(m):
            x, y = P(samp[i])
            cv.dot(
                x,
                y,
                max(1, int(samp[i][3] * sc / 2)),
                palette[tags.index(samp[i][4]) % len(palette)],
            )
        for i in range(m):
            x0, y0 = P(samp[i])
            x1, y1 = P(samp[(i + 1) % m])
            cv.line(x0, y0, x1, y1, (40, 40, 40))
        x, y = P(samp[0])
        cv.dot(x, y, 4, (60, 255, 120))
        if worst:
            for k in (worst[1], worst[2]):
                x, y = P(samp[k])
                cv.dot(x, y, 5, (255, 40, 40))
        cv.save(a.png)
        print(
            f"wrote {a.png} (sections coloured in order {tags}; green = start, red = overlap)"
        )
    report(problems)


def timeline(a: argparse.Namespace) -> None:
    """Wave/encounter timelines (shmups, wave arenas, tower defense): density and rhythm per time window you choose."""
    waves = []
    for line in open(a.file):
        line = line.split(";")[0].strip()
        if not line:
            continue
        parts = line.split()
        try:
            t0, dur, kind, count = (
                float(parts[0]),
                float(parts[1]),
                parts[2],
                int(parts[3]),
            )
        except (ValueError, IndexError):
            report(
                [
                    f"timeline: cannot read line '{line}' (want: start_s duration_s kind count [from] [note])"
                ]
            )
            return
        waves.append((t0, t0 + dur, kind, count, " ".join(parts[4:])))
    waves.sort()
    problems = []
    print("window   | waves active | enemies spawned | new kinds")
    seen = set()
    t, w = 0.0, a.window
    while t < a.length:
        act = [x for x in waves if x[0] < t + w and x[1] > t]
        spawn = sum(x[3] for x in waves if t <= x[0] < t + w)
        new = sorted(set(x[2] for x in act) - seen)
        seen |= set(x[2] for x in act)
        print(f"{t:4.1f}-{t + w:4.1f} | {len(act):12d} | {spawn:15d} | {' '.join(new)}")
        if len(act) > a.max_overlap:
            problems.append(
                f"density: {len(act)} waves overlap in {t:.1f}-{t + w:.1f} s; one readable pattern at a time"
            )
        t += w
    for x, y in zip(waves, waves[1:]):
        if y[0] - x[1] < a.quiet and x[3] >= a.big:
            problems.append(
                f"rhythm: no breather after '{x[2]}' (ends {x[1]:.1f} s, next starts {y[0]:.1f} s); leave about {a.quiet} s"
            )
    kinds = [x[2] for x in waves]
    if len(set(kinds)) < min(3, len(kinds)):
        problems.append(
            "variety: fewer than three wave kinds; vary formation, entry side and bullet pattern"
        )
    report(problems)


def report(problems: Sequence[str]) -> None:
    if problems:
        print("\nPROBLEMS:")
        for p in problems:
            print(" - " + p)
        sys.exit(1)
    print("\nOK: no problems found (still look at the PNG)")


def main() -> None:
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    sub = p.add_subparsers(dest="mode", required=True)
    s = sub.add_parser("side")
    s.add_argument("file")
    s.add_argument(
        "--tile", type=float, default=16, help="pixels (or units) per grid cell"
    )
    s.add_argument("--run", type=float, required=True, help="run speed, px/s")
    s.add_argument(
        "--jump",
        type=float,
        required=True,
        help="jump take-off velocity, px/s (positive)",
    )
    s.add_argument("--gravity", type=float, required=True, help="gravity, px/s^2")
    s.add_argument("--player-h", type=int, default=2, help="player height in cells")
    s.add_argument(
        "--dash", type=float, default=0, help="air dash distance, px (0 = none)"
    )
    s.add_argument("--double-jump", action="store_true")
    s.add_argument(
        "--glide-fall", type=float, default=0, help="max fall speed while gliding, px/s"
    )
    s.add_argument(
        "--spring", type=float, default=0, help="spring launch velocity, px/s"
    )
    s.add_argument(
        "--margin",
        type=float,
        default=0.85,
        help="fraction of jump/run used, so nothing needs a perfect jump",
    )
    s.add_argument(
        "--view",
        type=lambda v: tuple(int(t) for t in v.split("x")),
        default=(30, 17),
        help="camera view in cells, WxH",
    )
    s.add_argument("--max-threats", type=int, default=4)
    s.add_argument(
        "--ceiling",
        action="store_true",
        help="top row counts as an anchor (interiors, caves)",
    )
    s.add_argument(
        "--walls", action="store_true", help="left/right edges are solid anchors"
    )
    s.add_argument("--solid", default="#")
    s.add_argument("--oneway", default="=")
    s.add_argument("--ladder", default="H")
    s.add_argument("--support", default="|")
    s.add_argument("--hazard", default="^~")
    s.add_argument("--spring-char", default="S")
    s.add_argument("--scale", type=int, default=6)
    s.add_argument("--png")
    s.add_argument(
        "--route",
        help="write a demo-route skeleton (position-triggered actions) to this file",
    )
    t = sub.add_parser("topdown")
    t.add_argument("file")
    t.add_argument("--solid", default="#")
    t.add_argument("--water", default="~")
    t.add_argument("--doors", default="D")
    t.add_argument(
        "--keys", default="k:L", help="key:lock pairs, e.g. k:L,B:G (B lights/opens G)"
    )
    t.add_argument(
        "--heights", action="store_true", help="digits 0-9 are floor heights (3D grids)"
    )
    t.add_argument(
        "--step",
        type=int,
        default=1,
        help="max climb between neighbouring cells with --heights",
    )
    t.add_argument("--min-rooms", type=int, default=2)
    t.add_argument(
        "--board",
        action="store_true",
        help="puzzle board / maze: skip room-layout warnings, judge how the solution route winds",
    )
    t.add_argument("--scale", type=int, default=8)
    t.add_argument("--png")
    t.add_argument(
        "--tile",
        type=float,
        default=1,
        help="level units per cell, for --route coordinates",
    )
    t.add_argument("--route", help="write demo-route waypoints to this file")
    r = sub.add_parser("track")
    r.add_argument("file")
    r.add_argument("--speed", type=float, required=True, help="top speed, m/s")
    r.add_argument(
        "--pace",
        type=float,
        default=0.8,
        help="average speed as a fraction of top speed",
    )
    r.add_argument(
        "--grip", type=float, default=15, help="max lateral acceleration, m/s^2"
    )
    r.add_argument(
        "--clearance",
        type=float,
        default=6,
        help="extra gap between neighbouring track parts, m",
    )
    r.add_argument("--png-size", type=int, default=900)
    r.add_argument("--png")
    w = sub.add_parser("timeline")
    w.add_argument("file")
    w.add_argument("--length", type=float, required=True, help="seconds to tabulate")
    w.add_argument(
        "--window",
        type=float,
        required=True,
        help="table row length, s",
    )
    w.add_argument("--max-overlap", type=int, default=2)
    w.add_argument(
        "--quiet", type=float, default=0.8, help="breather wanted after a big wave, s"
    )
    w.add_argument(
        "--big",
        type=int,
        default=6,
        help="a wave with at least this many enemies needs a breather",
    )
    a = p.parse_args()
    {"side": side, "topdown": topdown, "track": track, "timeline": timeline}[a.mode](a)


if __name__ == "__main__":
    main()

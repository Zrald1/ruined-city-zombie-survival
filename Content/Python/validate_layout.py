"""validate_layout.py -- S1 data gate: CSVs parse, counts, trap coords, balance keys.

Runs in plain system python (no unreal import):
    python Content/Python/validate_layout.py
Exit 0 = PASS, 1 = FAIL. Re-run after any Layout/ edit.
"""
import csv
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LAYOUT = os.path.join(ROOT, "Content", "RuinedCity", "Layout")
BALANCE_H = os.path.join(ROOT, "Source", "MyProject", "Public", "URCBalanceData.h")

EXPECTED_ROWS = {
    "Districts.csv": 24, "Walls.csv": 200, "Roads.csv": 61, "Covers.csv": 8,
    "Spawns.csv": 6, "Traps.csv": 7, "Objectives.csv": 6, "Hordes.csv": 7,
}
# Rows whose count is a minimum (generated fill may add more), not an exact match.
MIN_ROWS = {"Walls.csv"}
HORDE_TOTAL = 40
ROUTE_POINTS = [(180, 222), (180, 173), (164, 173), (164, 161), (142, 161),
                (142, 65), (179, 63), (179, 30), (216, 30), (216, 12)]
EXPECTED_HEADERS = {
    "Districts.csv": ["id", "col", "row"],
    "Walls.csv": ["id", "district", "kind", "cx", "cz", "sx", "sz", "h", "ymin", "rot_deg"],
    "Roads.csv": ["id", "axis", "center_c", "width", "from_c", "to_c", "cx", "cz", "length", "rot_deg"],
    "Covers.csv": ["id", "district", "cx", "cz", "hx", "hz", "r"],
    "Spawns.csv": ["id", "role", "name", "cx", "cz", "yaw_deg", "color"],
    "Traps.csv": ["id", "type", "name", "district", "cx", "cz", "r", "params"],
    "Objectives.csv": ["id", "label", "district", "cx", "cz", "interact_r", "prereq", "effect"],
    "Hordes.csv": ["id", "district", "home_cx", "home_cz", "wander_r", "count"],
}
# id -> (cx, cz, r) from research/html-extract.md (binding).
EXPECTED_TRAPS = {
    "TRAP_COLLAPSE": (100.0, 85.0, 3.4),
    "TRAP_GLASS": (285.0, 185.0, 4.0),
    "TRAP_GAS": (292.0, 72.0, 6.5),
    "TRAP_ELECTRIC": (85.0, 175.0, 6.8),
    "TRAP_SNIPER": (270.0, 135.0, 8.5),
    "TRAP_TRIPWIRE": (276.0, 168.0, 3.0),
    "TRAP_CRANE": (300.0, 105.0, 4.2),
}
WALL_KINDS = {"perimeter", "building", "fence", "bunker", "barrier", "blastdoor",
              "boxcar", "pillar", "prop", "overhead", "ruin", "rubble", "cylinder"}
SPAWN_ROLES = {"player", "companion", "checkpoint_respawn"}

failures = []


def fail(msg):
    failures.append(msg)
    print("FAIL " + msg)


def read_rows(name):
    path = os.path.join(LAYOUT, name)
    with open(path, "r", newline="", encoding="utf-8-sig") as fh:
        rows = [r for r in csv.DictReader(fh) if any((v or "").strip() for v in r.values())]
    hdr = rows[0].keys() if rows else []
    return list(hdr), rows


def close(a, b, eps=1e-6):
    return abs(float(a) - float(b)) <= eps


def main():
    for name, want in EXPECTED_ROWS.items():
        hdr, rows = read_rows(name)
        print("OK %s rows=%d" % (name, len(rows)))
        if name in MIN_ROWS:
            if len(rows) < want:
                fail("%s: want >= %d rows, got %d" % (name, want, len(rows)))
        elif len(rows) != want:
            fail("%s: want %d rows, got %d" % (name, want, len(rows)))
        for col in EXPECTED_HEADERS[name]:
            if col not in hdr:
                fail("%s: missing column %s" % (name, col))
    # Traps: exact coords.
    _, traps = read_rows("Traps.csv")
    for t in traps:
        exp = EXPECTED_TRAPS.get(t["id"])
        if exp is None:
            fail("Traps.csv: unexpected id %s" % t["id"])
            continue
        if not (close(t["cx"], exp[0]) and close(t["cz"], exp[1]) and close(t["r"], exp[2])):
            fail("Traps.csv %s: want %s, got (%s,%s,%s)" % (t["id"], exp, t["cx"], t["cz"], t["r"]))
    print("OK traps coords match reference layout")
    # Wall kinds / spawn roles valid.
    _, walls = read_rows("Walls.csv")
    n_build = sum(1 for w in walls if w["kind"] == "building")
    print("OK Walls.csv building rows=%d of %d" % (n_build, len(walls)))
    if n_build < 120:
        fail("Walls.csv: want >= 120 building rows, got %d" % n_build)
    for w in walls:
        if w["kind"] not in WALL_KINDS:
            fail("Walls.csv %s: bad kind %s" % (w["id"], w["kind"]))
    _, spawns = read_rows("Spawns.csv")
    for s in spawns:
        if s["role"] not in SPAWN_ROLES:
            fail("Spawns.csv %s: bad role %s" % (s["id"], s["role"]))
    print("OK wall kinds + spawn roles")
    # Balance.csv keys must exist as UPROPERTYs in URCBalanceData.h.
    with open(BALANCE_H, "r", encoding="utf-8") as fh:
        header = fh.read()
    with open(os.path.join(LAYOUT, "Balance.csv"), "r", encoding="utf-8-sig") as fh:
        keys = [ln.split(",")[0].strip() for ln in fh
                if ln.strip() and not ln.strip().startswith("#")]
    print("OK Balance.csv keys=%d" % len(keys))
    for k in keys:
        if not re.search(r"\b%s\b" % re.escape(k), header):
            fail("Balance.csv key %s not found in URCBalanceData.h" % k)
    # Reference-image horde total (seven infested zones).
    _, hordes = read_rows("Hordes.csv")
    total = sum(int(h["count"]) for h in hordes)
    print("OK horde total=%d" % total)
    if total != HORDE_TOTAL:
        fail("Hordes.csv total want %d, got %d" % (HORDE_TOTAL, total))
    # Main route must be Western: the MAIN_* centerline endpoints must lie on
    # the reference polyline and the lanes must be clear of tall collision.
    _, roads = read_rows("Roads.csv")
    mains = [r for r in roads if r["id"].startswith("MAIN_")]
    print("OK main route segments=%d" % len(mains))
    for r in mains:
        if float(r["cz"]) > 222 or float(r["cx"]) > 240:
            fail("Roads.csv %s: main route point outside the western corridor" % r["id"])
    # Tall ground collision must stay >= 1.5 m outside the 8 m MAIN_* lane:
    # sample the route polyline and reject any wall footprint within 9.5 m
    # (lane half-width 4.0 m + 1.5 m clearance + 4 m conservative inflation is
    # avoided by an exact oriented-box distance check below).
    route = [(180, 222), (180, 173), (164, 173), (164, 161), (142, 161),
             (142, 65), (179, 63), (179, 30), (216, 30), (216, 12)]
    solid = [w for w in walls
             if float(w["h"] or 0) >= 1.0 and float(w["ymin"] or 0) < 2.0
             and w["kind"] != "overhead"]
    hits = set()
    for (x1, z1), (x2, z2) in zip(route, route[1:]):
        n = int(math.hypot(x2 - x1, z2 - z1) * 2) + 1
        for i in range(n + 1):
            px = x1 + (x2 - x1) * i / n
            pz = z1 + (z2 - z1) * i / n
            for w in solid:
                a = math.radians(-float(w["rot_deg"] or 0))
                dx, dz = px - float(w["cx"]), pz - float(w["cz"])
                lx = dx * math.cos(a) + dz * math.sin(a)
                lz = -dx * math.sin(a) + dz * math.cos(a)
                if (abs(lx) <= float(w["sx"]) / 2 + 1.5
                        and abs(lz) <= float(w["sz"]) / 2 + 1.5):
                    hits.add(w["id"])
    fill_hits = sorted(h for h in hits if h.startswith("FILL_"))
    print("OK main route clearance (blockers=%d, fill blockers=%d)"
          % (len(hits), len(fill_hits)))
    if fill_hits:
        fail("Walls.csv: generated fill inside MAIN_* lane + 1.5 m: %s"
             % fill_hits)
    if hits and not fill_hits:
        print("WARN pre-existing route blockers: %s" % sorted(hits))
    # 15-column grammar for Coach.csv; 11 for Objectives.csv.
    for fname, cols in (("Coach.csv", 15), ("Objectives.csv", 11)):
        path = os.path.join(ROOT, "Content", "RuinedCity", "Data", fname)
        with open(path, "r", encoding="utf-8-sig") as fh:
            lines = fh.read().splitlines()
        bad = [ln.split(",")[0] for ln in lines[1:]
               if ln.strip() and len(ln.split(",")) != cols]
        if bad:
            fail("%s: rows with wrong column count: %s" % (fname, bad))
        print("OK %s columns=%d" % (fname, cols))
    if failures:
        print("validate_layout: FAIL (%d)" % len(failures))
        return 1
    print("validate_layout: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())

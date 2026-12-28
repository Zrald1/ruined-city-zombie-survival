#!/usr/bin/env python3
"""Check that effects land on the recorded frames (reference tool; run in your scratch area).

You choose the moments to inspect with --times; spread them across the recording. Make the game print one line per effect
from simulation time (never wall clock) while capturing:
    FX_EVENT <name> <start_seconds> <visible_seconds> [signature]
e.g. print("FX_EVENT hammer_slam %.3f %.2f signature" % [Game.sim_time, 0.9])
Then:
    fx_schedule.py <godot_log.txt> --times 2,8,14 [--video preview.mp4 --out samples.jpg]
prints, for each sample time, which effects are visible, warns when a signature effect covers no sample, and
with --video tiles those frames so you can see whether the effects still read.
"""

import argparse
import re
import subprocess
import sys



def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("log")
    p.add_argument("--times", required=True, help="comma-separated seconds to inspect")
    p.add_argument("--video")
    p.add_argument("--out", default="samples.jpg")
    a = p.parse_args()
    TIMES = [float(x) for x in a.times.split(",") if x]
    ev = []
    for line in open(a.log, errors="replace"):
        m = re.search(r"FX_EVENT\s+(\S+)\s+([\d.]+)\s+([\d.]+)(\s+signature)?", line)
        if m:
            ev.append(
                (m.group(1), float(m.group(2)), float(m.group(3)), bool(m.group(4)))
            )
    if not ev:
        sys.exit(
            "no FX_EVENT lines found; print them from the game during --deterministic-capture"
        )
    for t in TIMES:
        alive = [f"{n}{'*' if s else ''}" for n, st, d, s in ev if st <= t <= st + d]
        kind = "frame"
        print(
            f"{kind} {t:5.2f}s: {', '.join(alive) if alive else '-- no effect visible --'}"
        )
    sig = {}
    for n, st, d, s in ev:
        if s:
            sig.setdefault(n, []).append(any(st <= t <= st + d for t in TIMES))
    for n, hits in sig.items():
        if not any(hits):
            print(
                f"WARNING: signature effect '{n}' fired {len(hits)}x but covers no sample time; retime the route or lengthen its residue"
            )
    if a.video:
        import os
        import tempfile

        with tempfile.TemporaryDirectory() as d:
            for k, t in enumerate(TIMES):
                subprocess.run(
                    [
                        "ffmpeg",
                        "-loglevel",
                        "error",
                        "-y",
                        "-ss",
                        f"{t:.3f}",
                        "-i",
                        a.video,
                        "-frames:v",
                        "1",
                        "-vf",
                        "scale=480:-2",
                        os.path.join(d, f"f_{k:02d}.png"),
                    ],
                    check=False,
                )
            subprocess.run(
                [
                    "ffmpeg",
                    "-loglevel",
                    "error",
                    "-y",
                    "-framerate",
                    "1",
                    "-i",
                    os.path.join(d, "f_%02d.png"),
                    "-vf",
                    f"tile=4x{-(-len(TIMES)//4)}:padding=4:color=white",
                    "-frames:v",
                    "1",
                    a.out,
                ],
                check=False,
            )
        print(
            f"wrote {a.out}: the chosen frames"
        )


if __name__ == "__main__":
    main()

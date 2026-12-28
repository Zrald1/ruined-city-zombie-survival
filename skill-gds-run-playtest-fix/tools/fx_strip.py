#!/usr/bin/env python3
"""Render an effect over time and tile the frames into one image you can open (reference tool).

Effects live for a fraction of a second; one screenshot cannot show anticipation -> impact -> decay.
This records N seconds of a scene with Godot's movie writer on a scratch COPY of the project (never the
game folder itself) and tiles every k-th frame, so you can see each phase and how long it stays visible.

usage: fx_strip.py <project_dir> [--scene res://fx_test.tscn] [--seconds 1.5] [--every 3] [--cols 5]
                   [--out strip.png] [-- <user args passed to the game, e.g. --demo=slash3d>]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

NOISE = ("xkbcommon", "at exit", "Unreferenced static string", "leaked")


def main() -> None:
    argv = sys.argv[1:]
    user = argv[argv.index("--") + 1 :] if "--" in argv else []
    argv = argv[: argv.index("--")] if "--" in argv else argv
    p = argparse.ArgumentParser()
    p.add_argument("project")
    p.add_argument("--scene", default="")
    p.add_argument("--seconds", type=float, default=1.5)
    p.add_argument("--every", type=int, default=3)
    p.add_argument("--cols", type=int, default=5)
    p.add_argument("--fps", type=int, default=30)
    p.add_argument("--width", type=int, default=384)
    p.add_argument("--out", default="strip.png")
    a = p.parse_args(argv)
    godot = os.environ.get("GODOT_BIN", "godot")
    with tempfile.TemporaryDirectory(prefix="fxstrip_") as d:
        proj = Path(d) / "p"
        shutil.copytree(a.project, proj, ignore=shutil.ignore_patterns(".godot"))
        env = dict(os.environ, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d)
        subprocess.run(
            [godot, "--headless", "--path", str(proj), "--editor", "--quit"],
            env=env,
            capture_output=True,
            timeout=300,
        )
        movie = Path(d) / "m.avi"
        frames = round(a.seconds * a.fps)
        cmd = [
            godot,
            "--path",
            str(proj),
            "--rendering-method",
            "gl_compatibility",
            "--resolution",
            "960x540",
            "--fixed-fps",
            str(a.fps),
            "--write-movie",
            str(movie),
            "--quit-after",
            str(frames),
        ]
        if a.scene:
            cmd.append(a.scene)
        for attempt in range(
            2
        ):  # parallel xvfb displays can collide and truncate a movie: verify, retry once
            r = subprocess.run(
                cmd + ["--"] + user,
                env=env,
                capture_output=True,
                text=True,
                timeout=600,
            )
            got = subprocess.run(
                [
                    "ffprobe",
                    "-v",
                    "error",
                    "-count_frames",
                    "-select_streams",
                    "v:0",
                    "-show_entries",
                    "stream=nb_read_frames",
                    "-of",
                    "csv=p=0",
                    str(movie),
                ],
                capture_output=True,
                text=True,
            ).stdout.strip()
            if got.isdigit() and int(got) >= frames:
                break
            print(f"movie has {got or 0}/{frames} frames, retrying", file=sys.stderr)
        errs = [
            l
            for l in (r.stderr + r.stdout).splitlines()
            if ("ERROR" in l or "Parse Error" in l) and not any(x in l for x in NOISE)
        ]
        if errs:
            print("\n".join(errs[:20]), file=sys.stderr)
        if not movie.is_file():
            sys.exit("no movie written")
        fr = Path(d) / "frames"
        fr.mkdir()
        subprocess.run(
            [
                "ffmpeg",
                "-loglevel",
                "error",
                "-i",
                str(movie),
                "-vf",
                f"select='not(mod(n\\,{a.every}))',scale={a.width}:-2",
                "-fps_mode",
                "passthrough",
                str(fr / "f_%04d.png"),
            ],
            check=False,
        )
        n = len(list(fr.glob("f_*.png")))
        rows = (n + a.cols - 1) // a.cols
        subprocess.run(
            [
                "ffmpeg",
                "-loglevel",
                "error",
                "-y",
                "-framerate",
                "1",
                "-i",
                str(fr / "f_%04d.png"),
                "-vf",
                f"tile={a.cols}x{rows}:padding=4:color=white",
                "-frames:v",
                "1",
                a.out,
            ],
            check=False,
        )
        print(
            f"wrote {a.out}: {n} frames, every {a.every} of {frames} ({a.every / a.fps:.2f}s apart); read left->right, top->bottom"
        )


if __name__ == "__main__":
    main()

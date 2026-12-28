#!/usr/bin/env python3
"""UI audit: run a throwaway copy of the game and report text that overflows, escapes its panel, is off-centre,
overlaps, hugs the screen edge, is tiny, low-contrast or uses the engine's default font.

Reference helper (run it from your scratch area; it never writes into game/):
    python3 ui_audit.py game --times 2,8,14 --out work/ui/audit                     # capture route, recorded moments
    python3 ui_audit.py game --times <moments you chose> --out work/ui/audit
    python3 ui_audit.py work/ui/lab --scene res://screens.tscn --times 0.5 --out work/ui/audit --no-capture-flag
Prints one `UI_AUDIT t=<s> <KIND> <node path> "<text>" ...` line per defect, then a total, and saves
audit_<t>.png screenshots with each checked text boxed in cyan and defects boxed in red (error) or yellow
(warning). Fix until it prints `errors=0`; look at each warning on the screenshot and fix the real ones.
Only text inside Controls (Label, Button, RichTextLabel) is visible to the audit: draw UI text with Controls,
not draw_string().
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("project")
    ap.add_argument("--times", required=True)
    ap.add_argument("--out", default="ui_audit")
    ap.add_argument(
        "--scene",
        default="",
        help="res:// path of a scene to run instead of the main scene",
    )
    ap.add_argument("--seed", default="1")
    ap.add_argument(
        "--no-capture-flag", action="store_true", help="do not pass --deterministic-capture"
    )
    ap.add_argument("--fps", type=int, default=30)
    a = ap.parse_args()
    src = Path(a.project).resolve()
    if not (src / "project.godot").is_file():
        sys.exit(f"no project.godot in {src}")
    out = Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("audit_*.png"):
        old.unlink()
    tmp = Path(tempfile.mkdtemp(prefix="ui_audit_"))
    proj = tmp / "p"
    shutil.copytree(
        src, proj, ignore=shutil.ignore_patterns(".godot", "preview", "*.mp4")
    )
    shutil.copyfile(HERE / "ui_audit_autoload.gd", proj / "_ui_audit.gd")
    (proj / "_ui_audit.cfg").write_text(f"times={a.times}\nout={out}\nfps={a.fps}\n")
    pg = (proj / "project.godot").read_text()
    line = 'UIAuditProbe="*res://_ui_audit.gd"'
    if re.search(r"^\[autoload\]", pg, re.M):
        pg = re.sub(
            r"^\[autoload\]\s*\n",
            "[autoload]\n\n" + line + "\n",
            pg,
            count=1,
            flags=re.M,
        )
    else:
        pg += "\n[autoload]\n\n" + line + "\n"
    (proj / "project.godot").write_text(pg)
    godot = os.environ.get("GODOT_BIN") or shutil.which("godot") or "godot"
    last = max(float(t) for t in a.times.split(","))
    frames = int(last * a.fps) + 10
    subprocess.run(
        [
            "timeout",
            "300",
            godot,
            "--headless",
            "--path",
            str(proj),
            "--editor",
            "--quit",
        ],
        capture_output=True,
        text=True,
    )
    cmd = [
        "timeout",
        str(int(last) + 240),
        godot,
        "--path",
        str(proj),
        "--write-movie",
        str(tmp / "m.png"),
        "--fixed-fps",
        str(a.fps),
        "--quit-after",
        str(frames),
    ]
    if a.scene:
        cmd.append(a.scene)
    user = [] if a.no_capture_flag else ["--deterministic-capture", f"--seed={a.seed}"]
    if user:
        cmd += ["--"] + user
    r = subprocess.run(cmd, capture_output=True, text=True)
    ne = nw = 0
    for l in (r.stdout + r.stderr).splitlines():
        if l.startswith("UI_AUDIT") or "SCRIPT ERROR" in l or "Parse Error" in l:
            print(l)
            if l.startswith("UI_AUDIT t="):
                if " ERROR " in l:
                    ne += 1
                else:
                    nw += 1
    shots = sorted(out.glob("audit_*.png"))
    print(
        f"UI_AUDIT_TOTAL errors={ne} warnings={nw}  (open the screenshots: {len(shots)} in {out})"
    )
    shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Render a specimen sheet of every installed font family with your own text, so you can pick a face by eye.

Reference helper (run it from your scratch area; it writes nothing into game/):
    python3 font_specimen.py --text "EMBER CROWN" --body "Score 012345  Lives 3" --out work/ui/specimen.png
Each row shows one font file: the text plain, then with outline + shadow, then letter-spaced caps.
Needs the `godot` command (or GODOT_BIN); it renders through --write-movie, which works without a display.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Sequence
from pathlib import Path

SKIP = (
    "cjk",
    "thai",
    "kufi",
    "armenian",
    "devanagari",
    "ethiopic",
    "georgian",
    "hebrew",
    "tamil",
    "japanese",
    "fallback",
    "symbol",
    "d050000l",
    "extralight",
    "thin",
)


def font_files() -> list[tuple[str, tuple[str, str]]]:
    out = subprocess.run(
        ["fc-list", "--format", "%{file}|%{family[0]}|%{style[0]}\n"],
        capture_output=True,
        text=True,
    ).stdout.splitlines()
    rows = {}
    for line in out:
        parts = line.split("|")
        if len(parts) < 3:
            continue
        f, fam, sty = parts
        if not f.lower().endswith((".ttf", ".otf")) or any(
            s in f.lower() for s in SKIP
        ):
            continue
        rows[f] = (fam, sty)
    return sorted(rows.items(), key=lambda kv: (kv[1][0], kv[1][1]))


GD = r"""
extends Node2D
var rows: Array = %ROWS%
var text: String = %TEXT%
var body: String = %BODY%
var out_path: String = %OUT%
var frame := 0
func _ready() -> void:
	RenderingServer.set_default_clear_color(Color(0.12, 0.12, 0.14))
	var y := 6.0
	for r in rows:
		var ff := FontFile.new()
		ff.load_dynamic_font(r[0])
		var name_l := Label.new()
		name_l.text = "%s  %s" % [r[1], r[2]]
		name_l.position = Vector2(8, y)
		name_l.add_theme_font_size_override("font_size", 12)
		name_l.modulate = Color(0.6, 0.65, 0.7)
		add_child(name_l)
		var x := 200.0
		for mode in 3:
			var l := Label.new()
			var ls := LabelSettings.new()
			ls.font = ff
			ls.font_size = 30
			ls.font_color = Color(1.0, 0.93, 0.78)
			l.text = text
			if mode == 1:
				ls.outline_size = 8
				ls.outline_color = Color(0.25, 0.08, 0.05)
				ls.shadow_size = 1
				ls.shadow_offset = Vector2(3, 4)
				ls.shadow_color = Color(0, 0, 0, 0.7)
				ls.font_color = Color(1.0, 0.8, 0.35)
			if mode == 2:
				var fv := FontVariation.new()
				fv.base_font = ff
				fv.spacing_glyph = 4
				ls.font = fv
				ls.font_size = 22
				l.text = text.to_upper() + "   " + body
			l.label_settings = ls
			l.position = Vector2(x, y + 14)
			add_child(l)
			x += 440.0 if mode < 2 else 0.0
		y += 58.0
func _process(_d: float) -> void:
	frame += 1
	if frame == 3:
		get_viewport().get_texture().get_image().save_png(out_path)
		get_tree().quit()
"""


def gd_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--text", default="The Ember Crown")
    ap.add_argument("--body", default="Score 012345 Lives 3")
    ap.add_argument("--out", default="specimen.png")
    ap.add_argument(
        "--filter",
        default="",
        help="substring of family names to keep, comma separated",
    )
    ap.add_argument(
        "--all", action="store_true", help="every style of every family (long)"
    )
    ap.add_argument("--per-page", type=int, default=16)
    a = ap.parse_args()
    rows = font_files()
    if a.filter:
        keys = [k.strip().lower() for k in a.filter.split(",")]
        rows = [
            r
            for r in rows
            if any(k in r[1][0].lower() or k in r[0].lower() for k in keys)
        ]
    elif not a.all:
        # one regular and one bold/heavy face per family keeps the sheet readable
        keep = {}
        for f, (fam, sty) in rows:
            st = sty.lower()
            kind = (
                "bold"
                if any(k in st for k in ("bold", "demi", "black", "heavy", "semibold"))
                else "regular"
            )
            if "italic" in st or "oblique" in st:
                if fam.startswith("Z003"):
                    kind = "regular"
                else:
                    continue
            if (
                any(
                    k in st
                    for k in ("light", "medium", "condensed", "semibold", "black")
                )
                and (fam, kind) in keep
            ):
                continue
            keep.setdefault((fam, kind), (f, (fam, sty)))
        rows = sorted(keep.values(), key=lambda kv: (kv[1][0], kv[1][1]))
    pages = [rows[i : i + a.per_page] for i in range(0, len(rows), a.per_page)] or [[]]
    outs = []
    for pi, page in enumerate(pages):
        out = a.out if len(pages) == 1 else a.out.replace(".png", f"_{pi + 1}.png")
        render(page, out, a)
        outs.append(out)
    print(
        ("wrote " if all(Path(o).exists() for o in outs) else "FAILED ")
        + ", ".join(outs)
        + f" ({len(rows)} fonts; open each page)"
    )


def render(
    rows: Sequence[tuple[str, tuple[str, str]]], out: str, a: argparse.Namespace
) -> None:
    gd_rows = (
        "["
        + ",".join(
            "[%s,%s,%s]" % (gd_str(f), gd_str(fam), gd_str(sty))
            for f, (fam, sty) in rows
        )
        + "]"
    )
    h = 12 + 58 * len(rows)
    tmp = Path(tempfile.mkdtemp(prefix="specimen_"))
    (tmp / "project.godot").write_text(
        'config_version=5\n[application]\nrun/main_scene="res://main.tscn"\n[display]\n'
        f"window/size/viewport_width=1700\nwindow/size/viewport_height={h}\n"
        '[rendering]\nrenderer/rendering_method="gl_compatibility"\n'
    )
    (tmp / "main.gd").write_text(
        GD.replace("%ROWS%", gd_rows)
        .replace("%TEXT%", gd_str(a.text))
        .replace("%BODY%", gd_str(a.body))
        .replace("%OUT%", gd_str(str(Path(out).resolve())))
    )
    (tmp / "main.tscn").write_text(
        '[gd_scene load_steps=2 format=3]\n[ext_resource type="Script" path="res://main.gd" id="1"]\n'
        '[node name="Main" type="Node2D"]\nscript = ExtResource("1")\n'
    )
    godot = os.environ.get("GODOT_BIN") or shutil.which("godot") or "godot"
    subprocess.run(
        [
            "timeout",
            "120",
            godot,
            "--path",
            str(tmp),
            "--write-movie",
            str(tmp / "m.png"),
            "--fixed-fps",
            "10",
            "--quit-after",
            "6",
        ],
        capture_output=True,
        text=True,
    )
    shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""ui_probe: a builder-side layout self-check for a Godot 4 game interface.

    python3 tools/ui_probe.py --project game --out /tmp/ui_probe [--keys "1.5:enter,4:p,6:escape"] [--at 1.0,5.0]

The tool copies the game into a throwaway directory (the source project is
never touched), runs it at 960x540 -- the 16:9 capture size -- with
ui_probe.gd wired in as the earliest autoload, and records every visible
Control at several instants (by default: title at 1.5 s, play 3 s after a
start key, pause). With `--ratios 16x9,9x16,4x3` it also runs 720x1280 and
960x720. It prints `UI_PROBE errors=N warnings=M (...)` plus grouped
findings. The layout pass itself needs no display (Control rects plus font
metrics only). Screenshots and a contact sheet appear only when a display
exists ($DISPLAY, or an Xvfb that can be started); otherwise a single line
says so. Stdlib plus PIL when present.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time
from collections.abc import Sequence
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
GD_NAME = "ui_probe_autoload.gd"
ALL_RATIOS = {"16x9": (960, 540), "9x16": (720, 1280), "4x3": (960, 720)}
RATIOS = dict(ALL_RATIOS)  # narrowed by --ratios in main()

FIX = {
    "text_cut": "keep text inside the screen: anchor to the edge it belongs to (anchors_preset + offsets), put it in a MarginContainer, never absolute x/y sized for one resolution",
    "text_overflow": "text is bigger than its box: let the box grow (PanelContainer/HBox/VBox, size_flags), or autowrap + max_lines_visible, or shrink the font for long strings (fit-to-width)",
    "text_overlap": "two texts drawn on top of each other: put them in one VBox/HBox, or hide one per screen state",
    "off_center": "meant to be centered: use anchors_preset CENTER/CENTER_TOP with grow_horizontal=BOTH, or a CenterContainer / size_flags SHRINK_CENTER, instead of a hand-computed position",
    "uneven_margins": "mirrored corner groups should share one edge margin: wrap HUD in a full-rect MarginContainer (theme constants margin_left/right/top/bottom)",
    "text_touches_border": "add inner padding: PanelContainer with StyleBox content_margin_*, or a MarginContainer inside",
    "tiny_text": "raise font_size (relative to the shortest window side), or use stretch mode canvas_items + aspect expand so UI scales with the window",
    "default_font": "load a font that fits the genre at runtime (FontFile from bytes) and set it in a Theme",
    "debug_text": "remove debug / placeholder / internal names from player-facing text",
    "hud_covers_play": "move HUD to the edges/corners; keep the middle of the screen for play; remove leftover overlays",
    "scaling": "set display/window/stretch/mode=canvas_items and aspect=expand, then anchor UI to edges so it reflows at 9:16 and 4:3",
    "hud_on_title": "hide HUD (score, timer, lives) until play starts: toggle the HUD CanvasLayer's visible on the state change",
    "uneven_menu": "menu buttons in one column share one width/height: VBoxContainer with size_flags_horizontal FILL (or custom_minimum_size = widest label + padding)",
    "title_not_dominant": "make the game title the largest, most prominent text on the title screen (clearly bigger than the buttons)",
    "low_contrast": "add an outline/shadow (LabelSettings outline_size) or a semi-opaque backing panel behind text",
    "box_too_big": "let the box hug its content: no custom_minimum_size or EXPAND on HUD panels/chips/banners; hide empty rows (visible = false) so the panel shrinks",
    "family_size": "elements of one kind share one size: same font size, padding and minimum height for sibling chips",
    "hud_heavy": "make the HUD smaller: merge values into fewer clusters, show secondary values on change or in pause, use bare symbols + numbers instead of a box per value",
    "word_labels": "name values with symbols (heart, coin, clock) instead of word labels; keep words only where no symbol reads",
}
SEV_ORDER = {
    "ERROR": 0,
    "WARN": 1,
}


# --------------------------------------------------------------------------- rect helpers
def R(r: Sequence[float]) -> tuple[float, float, float, float]:
    """Coerce a stored rect into four floats (x, y, width, height)."""
    vals = (float(r[0]), float(r[1]), float(r[2]), float(r[3]))
    return vals


def area(r: Sequence[float]) -> float:
    """Area of a rect, clamped so a negative side never yields a negative area."""
    wide = max(0.0, r[2])
    tall = max(0.0, r[3])
    return wide * tall


def inter(a: Sequence[float], b: Sequence[float]) -> tuple[float, float, float, float]:
    """Intersection of two rects, as (x, y, w, h) with non-negative sides."""
    left = max(a[0], b[0])
    top = max(a[1], b[1])
    right = min(a[0] + a[2], b[0] + b[2])
    bottom = min(a[1] + a[3], b[1] + b[3])
    width = max(0.0, right - left)
    height = max(0.0, bottom - top)
    return (left, top, width, height)


def alnum(t: str) -> int:
    """How many alphanumeric characters a string holds."""
    total = 0
    for ch in t:
        if ch.isalnum():
            total += 1
    return total


def short(p: str, n: int = 3) -> str:
    """Keep only the last few segments of a node path."""
    pieces = p.split("/")
    if len(pieces) > n:
        return "/".join(pieces[-n:])
    return p


def ancestors(items, it):
    """Yield a node's ancestors, nearest first, with a depth cap against cycles."""
    depth = 0
    idx = it.get("par", -1)
    while idx is not None and 0 <= idx < len(items) and depth < 64:
        yield items[idx]
        idx = items[idx].get("par", -1)
        depth += 1


BACKING = {
    "Button",
    "ColorRect",
    "NinePatchRect",
    "Panel",
    "PanelContainer",
}


def backing_of(items, it, vp):
    """Nearest ancestor that paints a visible box behind the text (not a full-screen backdrop)."""
    for anc in ancestors(items, it):
        paints_box = anc["c"] in BACKING
        opaque_enough = anc.get("fill", 0) >= 0.3
        modest = area(R(anc["r"])) < 0.6 * area(vp)
        if paints_box and opaque_enough and modest:
            return anc
    return None


# --------------------------------------------------------------------------- single checks
DEBUG_RX = [
    (re.compile(r"\b(TODO|FIXME|DEBUG|XXX)\b"), "debug marker"),
    (re.compile(r"(?i)\bfps\s*[:=]"), "fps counter"),
    (
        re.compile(
            r"(?i)\b(placeholder|lorem|sample text|new label)\b|^(Label|Button|Text|RichTextLabel)\d*$"
        ),
        "placeholder",
    ),
    (
        re.compile(
            r"\b(LEARN|ESCALATE|CLIMAX)\b|(?i:\bphase\s*:\s*(learn|escalate|climax|teach|twist))"
        ),
        "GDD phase name",
    ),
    (re.compile(r"(?<![\w/.])[a-z]+_[a-z0-9_]+(?![\w/.])"), "raw variable name"),
    (
        re.compile(r"(?i)(^|[\s:=(\[])(null|nan|inf|<null>|undefined)($|[\s,)\]])"),
        "null/NaN value",
    ),
    (re.compile(r"%[sd]|\{[a-z_]+\}|\[(Object|Node|Label)[:#]"), "unformatted string"),
]


def text_items(items):
    """Readable text nodes: non-empty, opaque enough, carrying at least one letter/digit."""
    kept = []
    for it in items:
        if it.get("t") and it.get("a", 1) >= 0.15 and alnum(it["t"]) >= 1:
            kept.append(it)
    return kept


def cut_findings(items, vp):
    """Text whose box sticks out past the viewport edge."""
    hits = {}
    for it in text_items(items):
        if it.get("w"):
            continue
        if alnum(it["t"]) < 2:
            continue
        box = R(it["tb"])
        size = area(box)
        if size < 1:
            continue
        overlap = inter(box, vp)
        inside = area(overlap) / size
        over = max(
            vp[0] - box[0],
            box[0] + box[2] - vp[0] - vp[2],
            vp[1] - box[1],
            box[1] + box[3] - vp[1] - vp[3],
        )
        partly_out = 0.0 < inside < 0.97
        badly_out = inside <= 0.9 or over >= 8
        if partly_out and badly_out:
            hits[it["p"]] = dict(
                sev="ERROR",
                check="text_cut",
                path=it["p"],
                text=it["t"],
                msg=f"runs {over:.0f}px off screen",
                rect=it["tb"],
            )
    return hits


def overflow_findings(items, vp):
    """Text that outgrows its own box: hidden lines, clipping, or spilling past a panel."""
    hits = []
    for it in text_items(items):
        if it.get("w"):
            continue
        txt = it["t"]
        path = it["p"]
        lines = it.get("lines")
        if lines and lines[0] > lines[1] >= 0 and alnum(txt) >= 2:
            hits.append(
                dict(
                    sev="ERROR",
                    check="text_overflow",
                    path=path,
                    text=txt,
                    rect=it["tb"],
                    msg=f"{lines[0] - lines[1]} of {lines[0]} lines hidden (box too short)",
                )
            )
            continue
        trimmed = it.get("trim")
        if (
            "full_w" in it
            and trimmed
            and it["full_w"] > it["box_w"] + 2
            and alnum(txt) >= 2
        ):
            hits.append(
                dict(
                    sev="ERROR",
                    check="text_overflow",
                    path=path,
                    text=txt,
                    rect=it["tb"],
                    msg=f"clipped/ellipsized: needs {it['full_w']:.0f}px, box {it['box_w']:.0f}px",
                )
            )
            continue
        wide_button = (
            it["c"] == "Button" and "full_w" in it and it["full_w"] > it["box_w"] + 3
        )
        if wide_button:
            hits.append(
                dict(
                    sev="ERROR",
                    check="text_overflow",
                    path=path,
                    text=txt,
                    rect=it["tb"],
                    msg=f"label wider than button ({it['full_w']:.0f} > {it['box_w']:.0f}px)",
                )
            )
            continue
        rich = it.get("rtl")
        if rich and not rich[2] and rich[0] > rich[1] + max(4, 0.3 * it.get("px", 16)):
            sev = "WARN" if rich[3] else "ERROR"
            suffix = " (scrolls)" if rich[3] else ""
            hits.append(
                dict(
                    sev=sev,
                    check="text_overflow",
                    path=path,
                    text=txt,
                    rect=it["r"],
                    msg=f"rich text {rich[0]:.0f}px tall in a {rich[1]:.0f}px box"
                    + suffix,
                )
            )
            continue
        back = None
        if it["c"] != "Button":
            back = backing_of(items, it, vp)
        if back is not None and alnum(txt) >= 2:
            tbox = R(it["tb"])
            bbox = R(back["r"])
            if area(bbox) >= 0.5 * area(tbox):
                px = it.get("px", 16)
                spill_x = max(bbox[0] - tbox[0], tbox[0] + tbox[2] - bbox[0] - bbox[2])
                spill_y = max(bbox[1] - tbox[1], tbox[1] + tbox[3] - bbox[1] - bbox[3])
                if spill_x > max(3.0, 0.15 * px) or spill_y > 0.35 * max(1.0, tbox[3]):
                    hits.append(
                        dict(
                            sev="ERROR",
                            check="text_overflow",
                            path=path,
                            text=txt,
                            rect=it["tb"],
                            msg=f"spills {max(spill_x, spill_y):.0f}px outside its panel {short(back['p'], 2)}",
                        )
                    )
                elif (
                    tbox[2] < bbox[2] - 4
                    and min(tbox[0] - bbox[0], bbox[0] + bbox[2] - tbox[0] - tbox[2])
                    < 1.0
                    and back["c"] != "ColorRect"
                ):
                    hits.append(
                        dict(
                            sev="WARN",
                            check="text_touches_border",
                            path=path,
                            text=txt,
                            rect=it["tb"],
                            msg=f"text touches the edge of {short(back['p'], 2)} (no inner padding)",
                        )
                    )
    return hits


def overlap_findings(items, vp):
    """Two text boxes drawn over each other (a modal hiding one of them does not count)."""
    hits = {}
    texts = [it for it in text_items(items) if alnum(it["t"]) >= 2]
    for i in range(len(texts)):
        first = texts[i]
        for j in range(i + 1, len(texts)):
            second = texts[j]
            rotated = abs(first.get("rot", 0) - second.get("rot", 0)) > 0.05
            same_text = first["t"] == second["t"]
            if rotated or same_text:
                continue
            if first.get("w") or second.get("w"):
                continue
            shared_parent = (
                first.get("pc")
                and first.get("pc") == second.get("pc")
                and first.get("par") == second.get("par")
            )
            if shared_parent:
                continue
            ra = R(first["tb"])
            rb = R(second["tb"])
            shared = inter(ra, rb)
            smaller = min(area(ra), area(rb))
            if shared[2] < 3 or shared[3] < 3 or area(shared) < 0.25 * smaller:
                continue
            if shared[3] < 0.3 * min(ra[3], rb[3]):
                continue
            first_anc = {q["i"] for q in ancestors(items, first)}
            second_anc = {q["i"] for q in ancestors(items, second)}
            if first["i"] in second_anc or second["i"] in first_anc:
                continue
            upper, lower = (
                (first, second)
                if (first["lay"], first["o"]) > (second["lay"], second["o"])
                else (second, first)
            )
            lower_box = rb if lower is second else ra
            upper_anc = {q["i"] for q in ancestors(items, upper)}
            # An opaque panel drawn above the lower text (and owning the upper one) hides it: a modal, not a collision.
            hidden = False
            for q in items:
                covers = (
                    q.get("fill", 0) >= 0.6
                    and q["i"] in upper_anc
                    and (q["lay"], q["o"]) > (lower["lay"], lower["o"])
                )
                if covers and area(inter(R(q["r"]), lower_box)) >= 0.8 * area(
                    lower_box
                ):
                    hidden = True
                    break
            if upper["c"] == "Button" and upper.get("fill", 0) >= 0.5:
                if area(inter(R(upper["r"]), R(lower["tb"]))) >= 0.8 * area(
                    R(lower["tb"])
                ):
                    hidden = True
            if hidden:
                continue
            key = tuple(sorted([first["p"], second["p"]]))
            hits[key] = dict(
                sev="ERROR",
                check="text_overlap",
                path=key[0],
                other=key[1],
                text=first["t"],
                msg=f"'{first['t'][:24]}' overlaps '{second['t'][:24]}' ({100 * area(shared) / max(1, smaller):.0f}%)",
                rect=[shared[0], shared[1], shared[2], shared[3]],
            )
    return hits


def center_findings(items, vp):
    """A node anchored to the centre whose actual centre is clearly off-centre."""
    hits = []
    for it in items:
        if it.get("w") or it.get("pc"):
            continue
        anchors = it["an"]
        box = R(it["r"])
        has_content = it.get("t") or it.get("fill", 0) > 0.2
        if box[2] < 40 or not has_content:
            continue
        parent = None
        if it.get("par", -1) >= 0:
            parent = items[it["par"]]
        ref = R(parent["r"]) if parent else vp
        # Only the horizontal axis is checked: vertical offsets from centre are usually deliberate (title above centre).
        if abs(anchors[0] - 0.5) < 1e-3 and abs(anchors[2] - 0.5) < 1e-3:
            centre = box[0] + box[2] / 2
            ref_centre = ref[0] + ref[2] / 2
            tol = max(8.0, 0.03 * ref[2])
            delta = centre - ref_centre
            if abs(delta) > tol and box[2] < ref[2]:
                hits.append(
                    dict(
                        sev="WARN",
                        check="off_center",
                        path=it["p"],
                        text=it.get("t", ""),
                        rect=it["r"],
                        msg=f"anchored to center but x is off by {delta:+.0f}px (offsets not symmetric)",
                    )
                )
    return hits


def visual_box(items, it, vp):
    """The painted box a text sits in, if any small filled ancestor encloses it."""
    box = R(it["tb"])
    for anc in ancestors(items, it):
        filled = anc.get("fill", 0) >= 0.3
        small = area(R(anc["r"])) < 0.25 * area(vp)
        if filled and small:
            box = R(anc["r"])
    return box  # the enclosing painted box, or the text box itself


def margin_findings(items, vp):
    """Mirrored top-left / top-right HUD groups with clearly different edge margins."""
    heads = [it for it in text_items(items) if not it.get("w") and alnum(it["t"]) >= 1]
    left_side, right_side = [], []
    for it in heads:
        box = visual_box(items, it, vp)
        too_low = box[1] + box[3] > vp[1] + 0.18 * vp[3]
        too_wide = box[2] > 0.45 * vp[2]
        if too_low or too_wide:
            continue
        centre_x = box[0] + box[2] / 2 - vp[0]
        if centre_x < 0.3 * vp[2]:
            left_side.append((box[0] - vp[0], it))
        elif centre_x > 0.7 * vp[2]:
            right_side.append((vp[0] + vp[2] - box[0] - box[2], it))
    if not left_side or not right_side:
        return []
    ml, left_it = min(left_side, key=lambda z: z[0])
    mr, right_it = min(right_side, key=lambda z: z[0])
    if ml < 0 or mr < 0:
        return []
    lo, hi = sorted([ml, mr])
    far_apart = hi - lo > max(16.0, 0.02 * vp[2])
    lopsided = hi > 2.0 * max(lo, 4.0)
    if far_apart and lopsided:
        return [
            dict(
                sev="WARN",
                check="uneven_margins",
                path=left_it["p"],
                other=right_it["p"],
                text=left_it["t"],
                msg=f"top-left margin {ml:.0f}px vs top-right {mr:.0f}px ({short(right_it['p'], 2)})",
                rect=left_it["tb"],
            )
        ]
    return []  # no mirrored pair to compare


def tiny_findings(items, short_side):
    """Text whose font is tiny relative to the shortest window side."""
    hits = []
    warn_at = 0.02 * short_side
    err_at = 0.013 * short_side
    for it in text_items(items):
        if it.get("w") or alnum(it["t"]) < 2 or "px" not in it:
            continue
        size = it["px"]
        if size < err_at:
            hits.append(
                dict(
                    sev="ERROR",
                    check="tiny_text",
                    path=it["p"],
                    text=it["t"],
                    px=size,
                    rect=it["tb"],
                    msg=f"{size:.1f}px font (unreadable; < {err_at:.0f}px = 1.3% of {short_side}px)",
                )
            )
        elif size < warn_at:
            hits.append(
                dict(
                    sev="WARN",
                    check="tiny_text",
                    path=it["p"],
                    text=it["t"],
                    px=size,
                    rect=it["tb"],
                    msg=f"{size:.1f}px font (< {warn_at:.0f}px = 2% of {short_side}px)",
                )
            )
    return hits


def debug_findings(items):
    """Player-facing text that looks like a debug marker, placeholder, or raw identifier."""
    hits = []
    for it in text_items(items):
        for pattern, reason in DEBUG_RX:
            found = pattern.search(it["t"])
            if found:
                hits.append(
                    dict(
                        sev="WARN",
                        check="debug_text",
                        path=it["p"],
                        text=it["t"],
                        rect=it["tb"],
                        msg=f"{reason}: '{found.group(0).strip()[:20]}'",
                    )
                )
                break
    return hits


def hud_cover(items, vp, n=40):
    """Share of the screen centre covered by layered UI, plus the two largest covers."""
    cx, cy = vp[0] + vp[2] * 0.25, vp[1] + vp[3] * 0.25
    cw, ch = vp[2] * 0.5, vp[3] * 0.5
    grid = [[False] * n for _ in range(n)]
    covers = []
    for it in items:  # every node that could cover the centre
        if it.get("w") or it.get("lay", 0) < 1:
            continue
        if it.get("t"):
            box = R(it["tb"])
        elif it.get("fill", 0) >= 0.35 and it["c"] != "TextureRect":
            box = R(it["r"])
            if area(box) >= 0.9 * area(vp):
                continue  # full-screen fades / tints are transient or deliberate
        else:
            continue
        shared = inter(box, (cx, cy, cw, ch))
        if area(shared) <= 0:
            continue
        covers.append((area(shared), it))
        gx_lo = int((shared[0] - cx) / cw * n)
        gx_hi = min(n, int(math.ceil((shared[0] + shared[2] - cx) / cw * n)))
        gy_lo = int((shared[1] - cy) / ch * n)
        gy_hi = min(n, int(math.ceil((shared[1] + shared[3] - cy) / ch * n)))
        for gx in range(gx_lo, gx_hi):
            for gy in range(gy_lo, gy_hi):
                grid[gy][gx] = True
    frac = sum(map(sum, grid)) / (n * n)
    covers.sort(key=lambda z: -z[0])
    return frac, [z[1] for z in covers[:2]]


def font_findings(all_text):
    """Every text on the default font, or a minority still on it while others use a custom one."""
    by_font = {}
    for it in all_text:
        by_font.setdefault(it.get("font", "none"), []).append(it)
    if not by_font:
        return []
    if set(by_font) <= {"default", "none"}:
        return [
            dict(
                sev="WARN",
                check="default_font",
                path="(all text)",
                text="",
                msg="every text uses Godot's default font (no custom font anywhere)",
            )
        ]
    leftovers = by_font.get("default", [])
    if leftovers:
        paths = sorted({it["p"] for it in leftovers})
        return [
            dict(
                sev="WARN",
                check="default_font",
                path=paths[0],
                text=leftovers[0]["t"],
                msg=f"{len(paths)} text node(s) still on the default font while others use a custom one",
            )
        ]
    return []  # every font is custom


def scaling_findings(g, ratio):
    """Project stretch settings that letterbox or distort the game at this ratio."""
    hits = []
    window = g["window"]
    content = g["content"]
    frac = area(R(content)) / max(1, window[0] * window[1])
    mode = g.get("stretch_mode", "")
    aspect = g.get("stretch_aspect", "")
    if frac < 0.6:
        hits.append(
            dict(
                sev="WARN",
                check="scaling",
                path="(project)",
                text="",
                msg=f"{ratio}: game draws in only {100 * frac:.0f}% of the window (stretch {mode}/{aspect}, "
                f"scale {g['scale'][1]:.2f}) - letterboxed, UI shrinks",
            )
        )
    stretched = aspect == "ignore" and abs(g["scale"][0] - g["scale"][1]) > 0.05
    if stretched:
        hits.append(
            dict(
                sev="WARN",
                check="scaling",
                path="(project)",
                text="",
                msg=f"{ratio}: stretch aspect=ignore distorts UI (scale {g['scale'][0]:.2f}x{g['scale'][1]:.2f})",
            )
        )
    return hits


def hud_on_title_findings(title_items, play_items, vp):
    """Text visible at title AND at play under the same node path that looks like a live value."""
    play_map = {it["p"]: it for it in text_items(play_items)}
    hits = []
    for it in text_items(title_items):
        other = play_map.get(it["p"])
        if other is None or it.get("w") or alnum(it["t"]) < 1:
            continue
        has_number = DIGIT.search(it["t"]) or DIGIT.search(other["t"])
        if not has_number:
            continue  # persistent title / hint text: live HUD values carry numbers (score, time, x/y)
        if covered(title_items, it, 0.85):
            continue
        hits.append(it)
    if not hits:
        return []
    first = hits[0]
    finding = dict(
        sev="WARN",
        check="hud_on_title",
        path=first["p"],
        text=first["t"],
        rect=first["tb"],
        msg=f"HUD visible on the title screen ({len(hits)} live text node(s): "
        + ", ".join("'" + o["t"][:14] + "'" for o in hits[:3])
        + "); hide it until play starts",
    )
    finding["nodes"] = [o["p"] for o in hits][:20]
    return [finding]


def covered(items, it, min_fill):
    """True when an opaque, unrelated node drawn above this text covers at least half of it."""
    box = R(it["tb"])
    own = {q["i"] for q in ancestors(items, it)}
    for q in items:
        unrelated = q["i"] not in own
        opaque = q.get("fill", 0) >= min_fill
        above = (q["lay"], q["o"]) > (it["lay"], it["o"])
        if (
            unrelated
            and opaque
            and above
            and area(inter(R(q["r"]), box)) >= 0.5 * area(box)
        ):
            return True
    return False


def uneven_menu_findings(items, vp):
    """Two or more text Buttons sharing one VBoxContainer whose widths or heights differ by over 8%.
    Loose groups were card hands / toolbars in real games, so only genuine menu columns count."""
    groups = {}
    for it in items:
        is_menu_button = (
            it["c"] == "Button"
            and it.get("t")
            and not it.get("w")
            and it.get("pc") == "VBoxContainer"
        )
        if is_menu_button:
            groups.setdefault(it.get("par", -1), []).append(it)
    hits = []
    for _par, buttons in groups.items():
        if len(buttons) < 2:
            continue
        widths = [b["r"][2] for b in buttons]
        heights = [b["r"][3] for b in buttons]
        problems = []
        if (max(widths) - min(widths)) > 0.08 * max(widths):
            problems.append(f"widths {min(widths):.0f}-{max(widths):.0f}px")
        if (max(heights) - min(heights)) > 0.08 * max(heights):
            problems.append(f"heights {min(heights):.0f}-{max(heights):.0f}px")
        if problems:
            rects = [b["r"] for b in buttons]
            x0 = min(r[0] for r in rects)
            y0 = min(r[1] for r in rects)
            x1 = max(r[0] + r[2] for r in rects)
            y1 = max(r[1] + r[3] for r in rects)
            hits.append(
                dict(
                    sev="WARN",
                    check="uneven_menu",
                    path=buttons[0]["p"].rsplit("/", 1)[0],
                    text=buttons[0]["t"],
                    rect=[x0, y0, x1 - x0, y1 - y0],
                    msg=f"{len(buttons)} stacked buttons, {' and '.join(problems)}: one column should share one size",
                )
            )
    return hits


CONTENT_CLASSES = {"ProgressBar", "TextureProgressBar", "TextureRect"}
DIGIT = re.compile(r"\d")
WORD_RX = re.compile(r"^[A-Za-z][A-Za-z'&.-]*( [A-Za-z][A-Za-z'&.-]*)?:?$")


# HUD membership test, shared by the HUD checks below.
def hud_items(items, vp):
    """Screen-space UI items (not world-anchored), on a layer, not full-screen backdrops."""
    kept = []
    for it in items:
        if it.get("w"):
            continue
        if it.get("lay", 0) < 1:
            continue
        if it.get("a", 1) < 0.15:
            continue
        rect = it.get("r")
        if rect is None:
            continue
        if area(R(rect)) >= 0.6 * area(vp):
            continue
        kept.append(it)
    return kept


def descendants(items, box):
    """Every item that has `box` among its ancestors."""
    target = box["i"]
    found = []
    for it in items:
        for anc in ancestors(items, it):
            if anc["i"] == target:
                found.append(it)
                break
    return found


def union_rect(rs):
    """Smallest rect containing all the given rects."""
    x0 = min(r[0] for r in rs)
    y0 = min(r[1] for r in rs)
    x1 = max(r[0] + r[2] for r in rs)
    y1 = max(r[1] + r[3] for r in rs)
    return (x0, y0, x1 - x0, y1 - y0)  # enclosing rect


def box_fit_findings(items, vp):
    """HUD / banner boxes far larger than their contents (a fixed width around a short label).
    Only boxes with measurable contents (text, icons, bars) are judged; a box holding a
    large custom-drawn child is left alone."""
    hits = []
    for box in hud_items(items, vp):
        # Guard every access to the box's class / rect: a malformed dump may omit either key,
        # and such a box cannot be judged -- skip it instead of raising KeyError.
        cls = box.get("c")
        if cls is None:
            continue
        if cls not in ("Panel", "PanelContainer", "NinePatchRect", "ColorRect"):
            continue
        if box.get("fill", 0) < 0.3:
            continue
        raw_rect = box.get("r")
        if raw_rect is None:
            continue
        br = R(raw_rect)
        if area(br) > 0.25 * area(vp) or br[2] < 40 or br[3] < 16:
            continue
        kids = descendants(items, box)
        content = []
        custom_drawn = False
        for kid in kids:
            raw = kid.get("tb") or kid.get("r")
            if raw is None:
                continue
            kr = R(raw)
            kid_cls = kid.get("c")
            if kid.get("t") and alnum(kid["t"]) >= 1:
                content.append(kr)
            elif kid_cls in CONTENT_CLASSES and area(kr) > 0:
                content.append(kr)
            elif kid_cls == "Control" and area(kr) > 0.3 * area(br):
                custom_drawn = True
        has_text_kid = any(kid.get("t") for kid in kids)
        if custom_drawn or not has_text_kid or not content:
            continue
        union = union_rect(content)
        spare_w = br[2] - union[2]
        spare_h = br[3] - union[3]
        problems = []
        if union[2] < 0.55 * br[2] and spare_w > 40:
            problems.append(f"{br[2]:.0f}px wide around {union[2]:.0f}px of content")
        if union[3] < 0.45 * br[3] and spare_h > 30:
            problems.append(f"{br[3]:.0f}px tall around {union[3]:.0f}px of content")
        if problems:
            first_text = next((kid.get("t") for kid in kids if kid.get("t")), "")
            hits.append(
                dict(
                    sev="WARN",
                    check="box_too_big",
                    path=box.get("p", ""),
                    text=first_text,
                    rect=list(br),
                    msg=" and ".join(problems) + ": the box should hug what it holds",
                )
            )
    return hits


def family_size_findings(items, vp):
    """Sibling boxes with text in one HBox/VBox/Grid (stat chips, counters) whose cross-size differs > 15%."""
    groups = {}
    for box in hud_items(items, vp):
        box_cls = box.get("c")
        parent_cls = box.get("pc")
        in_family = box_cls in ("Panel", "PanelContainer", "NinePatchRect")
        filled = box.get("fill", 0) >= 0.3
        stacked = parent_cls in (
            "HBoxContainer",
            "VBoxContainer",
            "GridContainer",
            "HFlowContainer",
            "VFlowContainer",
        )
        if in_family and filled and stacked:
            groups.setdefault((box.get("par", -1), parent_cls), []).append(box)
    hits = []
    for (_par, pc), boxes in groups.items():
        boxes = [b for b in boxes if any(kid.get("t") for kid in descendants(items, b))]
        if len(boxes) < 2:
            continue
        # Columns compare widths, rows compare heights.
        dim = 2 if pc.startswith("V") else 3
        vals = [R(b["r"])[dim] for b in boxes]
        spread = max(vals) - min(vals)
        if spread > 0.15 * max(vals) and spread > 6:
            word = "widths" if dim == 2 else "heights"
            hits.append(
                dict(
                    sev="WARN",
                    check="family_size",
                    path=boxes[0]["p"].rsplit("/", 1)[0],
                    text="",
                    rect=list(union_rect([R(b["r"]) for b in boxes])),
                    msg=f"{len(boxes)} sibling boxes with {word} {min(vals):.0f}-{max(vals):.0f}px: one kind, one size",
                )
            )
    return hits


def hud_weight_findings(items, vp, n=48):
    """During play: share of the whole frame covered by HUD boxes and text, and the number of separate boxes."""
    hud = hud_items(items, vp)
    grid = [[False for _ in range(n)] for _ in range(n)]
    boxes = 0
    for it in hud:
        if it.get("t") and alnum(it["t"]) >= 1:
            box = R(it["tb"])
        elif it.get("fill", 0) >= 0.3 and it["c"] in (
            "Panel",
            "PanelContainer",
            "NinePatchRect",
            "ColorRect",
            "TextureRect",
            "ProgressBar",
            "TextureProgressBar",
        ):
            box = R(it["r"])
            if it["c"] in ("Panel", "PanelContainer", "NinePatchRect"):
                boxes = boxes + 1
        else:
            continue
        gx_lo = max(0, int((box[0] - vp[0]) / vp[2] * n))
        gx_hi = min(n, int(math.ceil((box[0] + box[2] - vp[0]) / vp[2] * n)))
        gy_lo = max(0, int((box[1] - vp[1]) / vp[3] * n))
        gy_hi = min(n, int(math.ceil((box[1] + box[3] - vp[1]) / vp[3] * n)))
        for gx in range(gx_lo, gx_hi):
            for gy in range(gy_lo, gy_hi):
                grid[gy][gx] = True
    frac = sum(map(sum, grid)) / (n * n)
    hits = []
    if frac > 0.16 or boxes > 6:
        hits.append(
            dict(
                sev="WARN",
                check="hud_heavy",
                path="(hud)",
                text="",
                msg=f"HUD covers {100 * frac:.0f}% of the frame with {boxes} separate boxes during play",
            )
        )
    return hits


def word_label_findings(items, vp):
    """Word-only HUD labels (TIME, SCORE, LIVES) next to numbers during play."""
    hud = [it for it in hud_items(items, vp) if it.get("t")]
    nums = [it for it in hud if DIGIT.search(it["t"])]
    near: set = set()
    for it in nums:
        near.add(it.get("par", -1))
        parent_idx = it.get("par", -1)
        # Bounds-check the parent index before indexing: a dump whose parent
        # index is out of range must yield the word-labels WARN, never a crash.
        if parent_idx is not None and 0 <= parent_idx < len(items):
            near.add(items[parent_idx].get("par", -1))
    words = [
        it for it in hud if WORD_RX.match(it["t"].strip()) and it.get("par", -1) in near
    ]
    if len(words) >= 3:
        return [
            dict(
                sev="WARN",
                check="word_labels",
                path=words[0]["p"],
                text=", ".join(w["t"].strip() for w in words[:6]),
                msg=f"{len(words)} word labels next to numbers ({', '.join(w['t'].strip() for w in words[:4])}): "
                "use symbols where they read",
            )
        ]
    return []  # fewer than three word labels


def glyph_px(it):
    """Effective glyph size of a text node, counting bbcode [font_size] in rich text."""
    size = it.get("px", 0)
    rich = it.get("rtl")
    if rich:  # bbcode [font_size] can make rich text bigger than its theme size
        line_count = it["t"].count("\n") + 1
        size = max(size, rich[0] / (1.25 * line_count))
    return size


def title_dominance_findings(items, vp):
    """Title screen where no non-button text clearly dominates the button labels (no image logo either)."""
    texts = [it for it in text_items(items) if not it.get("w") and alnum(it["t"]) >= 2]
    buttons = [it for it in texts if it["c"] == "Button"]
    other = [
        it for it in texts if it["c"] != "Button" and not DIGIT.search(it["t"])
    ]  # HUD values are not titles
    if not buttons:
        return []
    with_text = {a["i"] for it in texts for a in ancestors(items, it)}
    for q in items:  # an image logo (TextureRect without text inside) is the title
        box = R(q["r"])
        is_logo = (
            q["c"] in ("TextureRect", "NinePatchRect")
            and q.get("fill", 0) > 0
            and q["i"] not in with_text
            and box[2] >= 0.2 * vp[2]
            and area(box) < 0.5 * area(vp)
            and box[1] + box[3] / 2 < vp[1] + 0.55 * vp[3]
        )
        if is_logo:
            return []
    biggest_button = max(buttons, key=glyph_px)
    biggest_other = max(other, key=glyph_px) if other else None
    if biggest_other is not None and glyph_px(biggest_other) >= 1.4 * glyph_px(
        biggest_button
    ):
        return []
    if biggest_other:
        msg = (
            f"largest non-button text '{biggest_other['t'][:20]}' is {glyph_px(biggest_other):.0f}px "
            f"vs button text {glyph_px(biggest_button):.0f}px (< 1.4x)"
        )
    else:
        msg = (
            f"no text larger than the button labels ({glyph_px(biggest_button):.0f}px)"
        )
    chosen = biggest_other or biggest_button
    return [
        dict(
            sev="WARN",
            check="title_not_dominant",
            path=chosen["p"],
            text=chosen["t"],
            rect=chosen["tb"],
            msg=msg,
        )
    ]


def lum(rgb: Sequence[float]) -> float:
    """Relative luminance of an (r, g, b) triple in 0..255."""

    def channel(v: float) -> float:
        scaled = v / 255.0
        if scaled <= 0.03928:
            return scaled / 12.92
        return ((scaled + 0.055) / 1.055) ** 2.4

    return (
        0.2126 * channel(rgb[0]) + 0.7152 * channel(rgb[1]) + 0.0722 * channel(rgb[2])
    )


def contrast_findings(items, img):
    """Text box pixels: WCAG contrast between the darkest and brightest 3% (glyph vs what is behind it)."""
    hits = []
    if img is None:
        return hits
    width, height = img.size
    for it in text_items(items):
        if it.get("w") or alnum(it["t"]) < 2 or it.get("ol", 0) > 0:
            continue
        x, y, w, h = R(it["tb"])
        if covered(items, it, 0.3):
            continue  # dimmed on purpose by an overlay drawn above it (pause veil, modal)
        x0 = max(0, int(x))
        y0 = max(0, int(y))
        x1 = min(width, int(x + w))
        y1 = min(height, int(y + h))
        if x1 - x0 < 6 or y1 - y0 < 6:
            continue
        crop = img.crop((x0, y0, x1, y1))
        crop.thumbnail((160, 60))  # cap the work per text box
        if hasattr(crop, "get_flattened_data"):
            px = crop.get_flattened_data()
        else:
            px = crop.getdata()
        levels = sorted(lum(p) for p in px)
        if len(levels) < 30:
            continue
        lo = levels[int(len(levels) * 0.03)]
        hi = levels[int(len(levels) * 0.97) - 1]
        ratio = (hi + 0.05) / (lo + 0.05)
        if ratio < 1.8:
            hits.append(
                dict(
                    sev="WARN",
                    check="low_contrast",
                    path=it["p"],
                    text=it["t"],
                    rect=it["tb"],
                    msg=f"text vs background contrast {ratio:.1f}:1",
                )
            )
    return hits


# --------------------------------------------------------------------------- analysis
def analyze(runs, shots_ok, pil):
    """runs[ratio] = {"geom":..., "snaps":[...], "info":[...]} -> list of findings (one per check/path/ratio)."""
    merged = {}
    every_text = []

    def register(finding, ratio, moment):
        key = (finding["check"], finding["path"], finding.get("other", ""), ratio)
        if key in merged:
            if moment not in merged[key]["moments"]:
                merged[key]["moments"].append(moment)
            return
        copy = dict(finding, ratio=ratio, moments=[moment])
        merged[key] = copy

    centre_map = {}
    for ratio, run in runs.items():
        geom = run.get("geom")
        if not geom:
            continue
        vp = R(geom["content"])
        short_side = min(geom["window"])
        for finding in scaling_findings(geom, ratio):
            register(finding, ratio, "-")
        for snap in run["snaps"]:
            items = snap["items"]
            items0 = snap.get("items0") or items
            moment = snap["moment"]
            every_text += text_items(items)
            base_cut = cut_findings(items0, vp)
            for path, finding in cut_findings(items, vp).items():
                if path in base_cut:
                    register(finding, ratio, moment)
            base_overlap = overlap_findings(items0, vp)
            for key, finding in overlap_findings(items, vp).items():
                if key in base_overlap:
                    register(finding, ratio, moment)
            # margin_findings: ~1/3 precision, off
            for fn in (overflow_findings, center_findings, uneven_menu_findings):
                for finding in fn(items, vp):
                    register(finding, ratio, moment)
            for finding in tiny_findings(items, short_side):
                register(finding, ratio, moment)
            for finding in debug_findings(items):
                register(finding, ratio, moment)
            is_title = moment == "title" or (
                moment.startswith("t") and snap.get("state_kind") == "title"
            )
            if is_title:
                for finding in title_dominance_findings(items, vp):
                    register(finding, ratio, moment)
                play_snap = None
                for candidate in run["snaps"]:
                    timed = candidate["moment"] == "play"
                    timed_play = (
                        candidate["moment"].startswith("t")
                        and candidate.get("state_kind") == "play"
                    )
                    if timed or timed_play:
                        play_snap = candidate
                        break
                if play_snap is not None:
                    for finding in hud_on_title_findings(items, play_snap["items"], vp):
                        register(finding, ratio, moment)
            for finding in box_fit_findings(items, vp) + family_size_findings(
                items, vp
            ):
                register(finding, ratio, moment)
            is_play = moment == "play" or (
                moment.startswith("t") and snap.get("state_kind") == "play"
            )
            if is_play:
                for finding in hud_weight_findings(items, vp) + word_label_findings(
                    items, vp
                ):
                    register(finding, ratio, moment)
                frac, top = hud_cover(items, vp)
                if frac > 0.2:
                    register(
                        dict(
                            sev="WARN",
                            check="hud_covers_play",
                            path=top[0]["p"] if top else "(hud)",
                            text="",
                            msg=f"HUD covers {100 * frac:.0f}% of the screen center during play",
                        ),
                        ratio,
                        moment,
                    )
            shot_ok = (
                shots_ok and pil and snap.get("shot") and Path(snap["shot"]).is_file()
            )
            if shot_ok:
                shot_img = pil.open(snap["shot"]).convert("RGB")
                for finding in contrast_findings(items, shot_img):
                    register(finding, ratio, moment)
            for it in items:
                if it.get("t") or it.get("fill", 0) > 0.2:
                    box = R(it["r"])
                    centre_map.setdefault((moment, it["p"]), {})[ratio] = (box, vp)
    # Centered at 16:9 but not in another ratio -> position hard-coded for one resolution.
    for (moment, path), per_ratio in centre_map.items():
        if "16x9" not in per_ratio:
            continue
        box, vp = per_ratio["16x9"]
        too_narrow = box[2] < 0.1 * vp[2]
        too_wide = box[2] > 0.9 * vp[2]
        off_centre = abs(box[0] + box[2] / 2 - vp[0] - vp[2] / 2) > 0.01 * vp[2]
        if too_narrow or too_wide or off_centre:
            continue
        for ratio, (box2, vp2) in per_ratio.items():
            if ratio == "16x9":
                continue
            drift = box2[0] + box2[2] / 2 - vp2[0] - vp2[2] / 2
            if abs(drift) > max(12.0, 0.04 * vp2[2]):
                register(
                    dict(
                        sev="WARN",
                        check="off_center",
                        path=path,
                        text="",
                        msg=f"centered at 16:9 but {drift:+.0f}px off center at {ratio} (absolute position)",
                        rect=list(box2),
                    ),
                    ratio,
                    moment,
                )
    for finding in font_findings(every_text):
        register(finding, "all", "-")
    # Tiny text: one finding per (ratio, severity) - the cause is one font-size / scaling decision, not N bugs.
    out = []
    tiny_groups = {}
    for finding in merged.values():
        if finding["check"] == "tiny_text":
            tiny_groups.setdefault((finding["ratio"], finding["sev"]), []).append(
                finding
            )
        else:
            out.append(finding)
    for (_ratio, _sev), group in tiny_groups.items():
        group.sort(key=lambda f: f["px"])
        first = dict(group[0])
        first["msg"] = (
            f"{len(group)} text node(s) at {group[0]['px']:.1f}-{group[-1]['px']:.1f}px; "
            + first["msg"].split("(", 1)[-1].rstrip(")")
        )
        first["nodes"] = [g["path"] for g in group][:20]
        first["moments"] = sorted({m for g in group for m in g["moments"]})
        out.append(first)
    out.sort(
        key=lambda f: (SEV_ORDER[f["sev"]], f["check"], f["path"], f["ratio"])
    )  # deterministic order
    return out  # findings, sorted


def summarize(findings):
    """Total ERROR/WARN counts, plus per-ratio [errors, warnings] tallies."""
    by_ratio = {r: [0, 0] for r in RATIOS}
    errors = 0
    warnings = 0
    for finding in findings:
        slot = 0 if finding["sev"] == "ERROR" else 1
        if finding["ratio"] in by_ratio:
            by_ratio[finding["ratio"]][slot] += 1
        if slot == 0:
            errors += 1
        else:
            warnings += 1
    return errors, warnings, by_ratio


def render_text(findings, max_lines=40):
    """Grouped human-readable lines: one header per (severity, check), up to 4 nodes each."""
    lines = []
    groups = {}
    for finding in findings:
        groups.setdefault((finding["sev"], finding["check"]), []).append(finding)
    ordered = sorted(groups.items(), key=lambda kv: (SEV_ORDER[kv[0][0]], kv[0][1]))
    for (sev, check), group in ordered:
        if len(lines) >= max_lines:
            break
        lines.append(f"[{sev}] {check} x{len(group)} - fix: {FIX.get(check, '')}")
        merged = {}
        for finding in group:
            merged.setdefault((finding["path"], finding.get("other", "")), []).append(
                finding
            )
        shown = 0
        for (path, _other), siblings in merged.items():
            if shown >= 4 or len(lines) >= max_lines:
                lines.append(f"    ... {len(merged) - shown} more node(s) in the JSON")
                break
            first = siblings[0]
            ratios = ",".join(sorted({g["ratio"] for g in siblings}))
            moments = ",".join(sorted({m for g in siblings for m in g["moments"]}))
            where = ratios + " @" + moments
            snippet = ""
            if first.get("text"):
                snippet = " '" + first["text"][:28].replace("\n", " / ") + "'"
            lines.append(
                f"  {short(path)}{snippet}: {first['msg']} [{where}]".replace(
                    "\n", " / "
                )
            )
            shown = shown + 1
    return lines


# --------------------------------------------------------------------------- running godot
def find_godot(explicit: str | None) -> str:
    """First usable Godot binary: --godot, $GODOT_BIN, then godot / godot4 on PATH."""
    for candidate in (
        explicit,  # --godot wins
        os.environ.get("GODOT_BIN"),
        shutil.which("godot"),
        shutil.which("godot4"),
    ):
        if candidate and Path(candidate).exists():
            return candidate
    raise SystemExit(
        "UI_PROBE errors=? warnings=? - no Godot binary (pass --godot or set GODOT_BIN)"
    )


def set_setting(text: str, section: str, key: str, value: str) -> str:
    """Set key=value in a project.godot section, adding the key (or the section) when absent."""
    key_pattern = rf"(?m)^{re.escape(key)}="
    if re.search(key_pattern, text):
        return re.sub(rf"(?m)^{re.escape(key)}=.*$", lambda m: f"{key}={value}", text)
    section_pattern = rf"(?m)^\[{section}\]\s*$"
    if not re.search(section_pattern, text):
        text = text.rstrip("\n") + f"\n\n[{section}]\n\n"
    inserted = re.sub(
        rf"(?m)^\[{section}\]\s*\n",
        lambda m: m.group(0) + f"{key}={value}\n",
        text,
        count=1,
    )
    return inserted


def inject(text: str) -> str:
    """Add the probe autoload (first, so it sees everything) and cap worker threads."""
    autoload_line = f'UIProbe="*res://{GD_NAME}"\n'
    if re.search(r"(?m)^\[autoload\]\s*$", text):
        text = re.sub(
            r"(?m)^\[autoload\]\s*\n",
            lambda m: m.group(0) + autoload_line,
            text,
            count=1,
        )
    else:
        text = text.rstrip("\n") + "\n\n[autoload]\n\n" + autoload_line
    capped = set_setting(text, "threading", "worker_pool/max_threads", "4")
    return capped


def copy_project(src: Path, dst: Path) -> None:
    """Copy the project to a scratch dir (dropping media / VCS / caches) and inject the probe."""
    if dst.exists():
        shutil.rmtree(dst)
    skip = shutil.ignore_patterns(
        "*.mp4", "*.webm", "*.ogv", "*.mov", ".git", "__pycache__", "*.zip"
    )
    shutil.copytree(src, dst, symlinks=True, ignore=skip)
    shutil.copy(HERE / "ui_probe.gd", dst / GD_NAME)
    project_file = dst / "project.godot"
    rewritten = inject(project_file.read_text(encoding="utf-8", errors="replace"))
    project_file.write_text(rewritten, encoding="utf-8")


def start_xvfb(log: Path) -> tuple[str | None, subprocess.Popen[bytes] | None, str]:
    """Start an Xvfb and return (display, proc, why_not)."""
    candidates = []
    # Resolve Xvfb once and reuse the plain string: calling which() again inside
    # the Popen argument list would hand Popen a fresh lookup result each time.
    xvfb_path = shutil.which("Xvfb")
    if xvfb_path:
        candidates.append([xvfb_path])
    if not candidates:
        return None, None, "no Xvfb on PATH"
    why = "Xvfb did not start"
    for base in candidates:
        read_fd, write_fd = os.pipe()
        try:
            proc = subprocess.Popen(
                base
                + [
                    "-displayfd",
                    str(write_fd),
                    "-screen",
                    "0",
                    "1280x1280x24",
                    "-nolisten",
                    "tcp",
                    "-ac",
                ],
                pass_fds=(write_fd,),
                stdout=log.open("a"),  # Xvfb chatter goes to the log
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
        except OSError as exc:
            os.close(read_fd)
            os.close(write_fd)
            why = f"Xvfb failed: {exc}"
            continue
        os.close(write_fd)
        got = ""
        try:
            if select.select([read_fd], [], [], 5)[0]:
                got = os.read(read_fd, 32).decode().strip()
        finally:
            os.close(read_fd)
        time.sleep(0.2)  # let Xvfb report its display number
        if got.isdigit() and proc.poll() is None:
            return f":{got}", proc, ""
        if proc.poll() is None:
            proc.kill()
        why = "Xvfb could not open a display socket (sandbox?)"
    return None, None, why  # no display available


def run_ratio(godot, proj, ratio, out, display, keys, at, wall):
    """Run the game once at one aspect ratio and harvest the UIP lines from its log."""
    width, height = RATIOS[ratio]
    # Isolate the run's XDG homes so parallel ratios never share state.
    xdg_root = out / "xdg" / ratio
    for sub in ("data", "config", "cache"):
        (xdg_root / sub).mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["XDG_DATA_HOME"] = str(xdg_root / "data")
    env["XDG_CONFIG_HOME"] = str(xdg_root / "config")
    env["XDG_CACHE_HOME"] = str(xdg_root / "cache")
    if display:
        env["DISPLAY"] = display
        window_args = [
            "--rendering-method",
            "gl_compatibility",
            "--windowed",
            "--resolution",
            f"{width}x{height}",
            "--position",
            "0,0",
        ]
    else:
        window_args = ["--headless"]
    cmd = [godot] + window_args
    cmd += [
        "--audio-driver",
        "Dummy",
        "--path",
        str(proj),
        "--fixed-fps",
        "60",
        "--",
        f"--uip-size={width}x{height}",
        f"--uip-ratio={ratio}",
    ]
    extra = []
    if display:
        extra.append(f"--uip-shots={out / 'shots'}")
    if keys:
        extra.append(f"--uip-keys={keys}")
    if at:
        extra.append(f"--uip-at={at}")
    cmd.extend(extra)
    log = out / "logs" / f"{ratio}{'_win' if display else ''}.log"
    try:
        with open(log, "w") as handle:
            subprocess.run(
                cmd,
                env=env,
                stdin=subprocess.DEVNULL,
                stdout=handle,
                stderr=subprocess.STDOUT,
                timeout=wall,
            )
    except subprocess.TimeoutExpired:
        pass
    run = {}
    run["geom"] = None
    run["snaps"] = []
    run["info"] = []
    run["done"] = False
    run["log"] = str(log)
    run["errors"] = []
    for line in log.read_text(errors="replace").splitlines():
        if line.startswith("UIP "):
            try:
                payload = json.loads(line[4:])
            except ValueError:
                continue
            kind = payload.get("kind")
            if kind == "geom":
                run["geom"] = payload
            elif kind == "snap":
                run["snaps"].append(payload)
            elif kind == "done":
                run["done"] = True
            else:
                run["info"].append(payload)
        elif ("SCRIPT ERROR" in line or line.startswith("ERROR:")) and len(
            run["errors"]
        ) < 5:
            run["errors"].append(line[:160])
    return run  # harvested log


def draw_string_scripts(src: Path) -> list[str]:
    """Script filenames (in the project, outside .godot / addons) that call draw_string."""
    found = []
    for script in sorted(src.rglob("*.gd")):
        if ".godot" in script.parts or "addons" in script.parts:
            continue
        try:
            body = script.read_text(errors="replace")
        except OSError:
            continue
        if re.search(r"\bdraw_(multiline_)?string(_outline)?\s*\(", body):
            found.append(script.name)
    return found


SANS = [
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
]


def _font(path_hint, proj: Path, px, cache={}):  # noqa: B006 (deliberate per-process memo)
    """PIL font for a res:// hint (or a system sans fallback), memoised per process."""
    from PIL import ImageFont  # local import keeps PIL optional

    cache_key = (path_hint, int(px))
    if cache_key in cache:
        return cache[cache_key]
    font = None
    candidates = []
    if path_hint and path_hint.startswith("res://"):
        candidates.append(proj / path_hint[6:])
    candidates += [Path(p) for p in SANS]
    for candidate in candidates:
        try:
            usable = candidate.is_file() and candidate.suffix.lower() in (
                ".ttf",
                ".otf",
                ".woff",
                ".woff2",
            )
            if usable:
                font = ImageFont.truetype(str(candidate), max(4, int(px)))
                break
        except OSError:
            continue
    if font is None:
        font = ImageFont.load_default()
    cache[cache_key] = font
    return font


def schematic(snap, geom, findings, ratio, proj: Path, pil):
    """Redraw a moment from the Control dump alone: viewport, panels, text in its font at its size, findings in red."""
    from PIL import ImageDraw

    win_w, win_h = geom["window"]
    img = pil.new("RGB", (win_w, win_h), (0, 0, 0))
    draw = ImageDraw.Draw(img, "RGBA")
    content = R(geom["content"])
    draw.rectangle(
        [content[0], content[1], content[0] + content[2], content[1] + content[3]],
        fill=(40, 44, 52),
    )
    items = snap["items"]  # dump for this moment
    for it in items:
        if it.get("w"):
            continue
        box = R(it["r"])
        if it.get("fill", 0) >= 0.3 and area(box) < 0.9 * area(content):
            draw.rectangle(
                [box[0], box[1], box[0] + box[2], box[1] + box[3]],
                fill=(90, 120, 170, 60),
                outline=(120, 160, 220),
                width=2,
            )
        elif it["c"] in (
            "TextureRect",
            "ColorRect",
            "ProgressBar",
            "TextureProgressBar",
        ) and area(box) < 0.9 * area(content):
            draw.rectangle(
                [box[0], box[1], box[0] + box[2], box[1] + box[3]],
                outline=(110, 110, 110),
                width=1,
            )
    for it in items:
        if not it.get("t") or it.get("w"):  # text pass only
            continue
        tbox = R(it["tb"])
        draw.rectangle(
            [tbox[0], tbox[1], tbox[0] + tbox[2], tbox[1] + tbox[3]],
            fill=(230, 230, 200, 40),
        )
        size = it.get("px", 16)
        font = _font(it.get("fpath"), proj, size)
        colour = tuple(int(255 * max(0.35, v)) for v in it.get("col", [1, 1, 1]))
        try:
            draw.multiline_text(
                (tbox[0], tbox[1] - 0.18 * size), it["t"], font=font, fill=colour
            )
        except Exception:
            pass
    moment = snap["moment"]
    for finding in findings:
        if (
            finding["ratio"] == ratio
            and moment in finding["moments"]
            and finding.get("rect")
        ):
            fx, fy, fw, fh = finding["rect"]
            outline = (255, 40, 40) if finding["sev"] == "ERROR" else (255, 200, 0)
            draw.rectangle(
                [fx - 3, fy - 3, fx + fw + 3, fy + fh + 3],
                outline=outline,
                width=4,
            )
    # Centre lines help judge centering.
    guide = (255, 255, 255, 50)
    mid_x = content[0] + content[2] / 2
    mid_y = content[1] + content[3] / 2
    draw.line([mid_x, content[1], mid_x, content[1] + content[3]], fill=guide, width=1)
    draw.line([content[0], mid_y, content[0] + content[2], mid_y], fill=guide, width=1)
    return img  # schematic frame


def contact_sheet(runs, out_png, pil, findings, cell=360, proj=None):
    """Grid of moments (rows) x ratios (columns): schematics when a project is given, else real screenshots."""
    from PIL import ImageDraw

    if pil is None:
        return False
    moments = []
    for ratio in RATIOS:
        for snap in runs.get(ratio, {}).get("snaps", []):
            if snap["moment"] not in moments:
                moments.append(snap["moment"])
    if not moments:
        return False
    sheet = pil.new(  # blank canvas for the grid
        "RGB", (cell * len(RATIOS) + 70, cell * len(moments) + 20), (32, 32, 32)
    )
    pen = ImageDraw.Draw(sheet)
    for col, ratio in enumerate(RATIOS):
        pen.text((70 + col * cell + 4, 4), ratio, fill=(230, 230, 230))
    drew_any = False
    for row, moment in enumerate(moments):
        pen.text((4, 20 + row * cell + cell // 2), moment[:9], fill=(230, 230, 230))
        for col, ratio in enumerate(RATIOS):
            snap = next(
                (
                    s
                    for s in runs.get(ratio, {}).get("snaps", [])
                    if s["moment"] == moment
                ),
                None,
            )
            if not snap:
                continue

            def paste_at(img, col=col, row=row):
                return (
                    70 + col * cell + (cell - img.width) // 2,
                    20 + row * cell + (cell - img.height) // 2,
                )

            if proj is not None:
                img = schematic(snap, runs[ratio]["geom"], findings, ratio, proj, pil)
                img.thumbnail((cell - 8, cell - 8))
                sheet.paste(img, paste_at(img))
                drew_any = True
                continue
            if not snap.get("shot") or not Path(snap["shot"]).is_file():
                continue
            img = pil.open(snap["shot"]).convert("RGB")
            annotator = ImageDraw.Draw(img)
            for finding in findings:
                if (
                    finding["ratio"] == ratio
                    and moment in finding["moments"]
                    and finding.get("rect")
                ):
                    fx, fy, fw, fh = finding["rect"]
                    outline = (
                        (255, 40, 40) if finding["sev"] == "ERROR" else (255, 200, 0)
                    )
                    annotator.rectangle(
                        [fx - 2, fy - 2, fx + fw + 2, fy + fh + 2],
                        outline=outline,
                        width=3,
                    )
            img.thumbnail((cell - 8, cell - 8))
            sheet.paste(img, paste_at(img))
            drew_any = True
    if drew_any:
        sheet.save(out_png)
    return drew_any


def main(argv: Sequence[str] | None = None) -> int:  # noqa: C901
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        "--project", required=True, help="dir with project.godot (never modified)"
    )
    parser.add_argument("--out", default="/tmp/ui_probe")
    parser.add_argument(
        "--keys",
        default="",
        help='timeline "sec:key,..." e.g. "1.5:enter,4:p,6:escape" (key = enter/space/'
        "escape/click/letter/InputMap action)",
    )
    parser.add_argument(
        "--at",
        default="",
        help="snapshot times in seconds (with --keys); default: before each key + 2 s after last",
    )
    parser.add_argument("--godot", default=None)
    parser.add_argument(
        "--ratios",
        default="16x9",
        help="comma list of 16x9,9x16,4x3 (default: 16x9 only)",
    )
    parser.add_argument("--shots", choices=["auto", "off"], default="auto")
    parser.add_argument("--wall", type=int, default=60, help="seconds per Godot run")
    parser.add_argument(
        "--reanalyze",
        action="store_true",
        help="re-run the analysis on <out>/ui_probe.json (no Godot)",
    )
    args = parser.parse_args(argv)
    wanted = ["16x9"] + [
        piece.strip()
        for piece in args.ratios.split(",")
        if piece.strip() and piece.strip() != "16x9"
    ]
    unknown = [r for r in wanted if r not in ALL_RATIOS]
    if unknown or not wanted:
        parser.error(f"--ratios: unknown {unknown}; use {','.join(ALL_RATIOS)}")
    RATIOS.clear()
    RATIOS.update(
        {
            ratio: ALL_RATIOS[ratio]
            for ratio in ALL_RATIOS
            if ratio in wanted or (args.reanalyze and ratio in wanted)
        }
    )
    started = time.time()
    src = Path(args.project).resolve()
    if not (src / "project.godot").is_file():
        print(f"UI_PROBE errors=? warnings=? - no project.godot in {src}")
        return 2
    out = Path(args.out).resolve()
    try:
        from PIL import Image as pil  # optional
    except ImportError:
        pil = None
    if args.reanalyze:
        previous = json.loads((out / "ui_probe.json").read_text())
        runs = {
            ratio: {
                "geom": previous["geom"][ratio],
                "snaps": previous["snaps"][ratio],
                "info": previous["info"][ratio],
                "errors": previous["script_errors"][ratio],
                "log": "",
            }
            for ratio in RATIOS
        }
        had_shot = any(sn.get("shot") for run in runs.values() for sn in run["snaps"])
        display = "(earlier run)" if had_shot else None
        return finish(
            runs,
            display,
            "earlier run had no display",
            src,
            out,
            out / "scratch" / "game",
            pil,
            started,
        )
    for subdir in ("logs", "shots"):
        if (out / subdir).exists():
            shutil.rmtree(out / subdir)
        (out / subdir).mkdir(parents=True, exist_ok=True)
    godot = find_godot(args.godot)
    proj = out / "scratch" / "game"
    copy_project(src, proj)
    imported = subprocess.run(
        [godot, "--headless", "--path", str(proj), "--import"],
        capture_output=True,
        text=True,
        timeout=180,
        stdin=subprocess.DEVNULL,
    )
    (out / "logs" / "import.log").write_text(
        (imported.stdout or "") + (imported.stderr or "")
    )
    display, xproc, why = None, None, ""
    if args.shots == "auto":
        existing_display = os.environ.get("DISPLAY")
        if existing_display:
            display = existing_display
        else:
            display, xproc, why = start_xvfb(out / "logs" / "xvfb.log")
    else:
        why = "--shots off"  # user disabled screenshots
    try:
        with ThreadPoolExecutor(3) as pool:
            futures = {
                ratio: pool.submit(
                    run_ratio,
                    godot,
                    proj,
                    ratio,
                    out,
                    display,
                    args.keys,
                    args.at,
                    args.wall,
                )
                for ratio in RATIOS
            }
            runs = {ratio: fut.result() for ratio, fut in futures.items()}
        if display:
            failed = [ratio for ratio, run in runs.items() if not run["snaps"]]
            if failed and len(failed) == len(runs):
                why = "windowed Godot failed on the display; fell back to headless"
                display = None
            with ThreadPoolExecutor(3) as pool:
                for ratio, run in zip(
                    failed,
                    pool.map(
                        lambda r: run_ratio(
                            godot, proj, r, out, None, args.keys, args.at, args.wall
                        ),
                        failed,  # ratios to redo headless
                    ),
                ):
                    runs[ratio] = run
    finally:
        if xproc and xproc.poll() is None:
            xproc.kill()
    return finish(runs, display, why, src, out, proj, pil, started)


def finish(runs, display, why, src, out, proj, pil, t0):
    """Analyse, write the JSON report + contact sheets, and print the summary lines."""
    shots_ok = bool(display) and any(
        snap.get("shot") for run in runs.values() for snap in run["snaps"]
    )
    findings = analyze(runs, shots_ok, pil)
    errors, warnings, by_ratio = summarize(findings)
    sheet = out / "sheet.png"
    layout_sheet = out / "layout_sheet.png"
    for stale in (sheet, layout_sheet):
        if stale.exists():
            stale.unlink()
    sheet_ok = shots_ok and contact_sheet(runs, sheet, pil, findings)
    layout_ok = pil is not None and contact_sheet(
        runs, layout_sheet, pil, findings, cell=420, proj=proj
    )
    report = {
        "project": str(src),
        "summary": {"errors": errors, "warnings": warnings, "by_ratio": by_ratio},
        "findings": findings,
        "geom": {ratio: run["geom"] for ratio, run in runs.items()},
        "moments": {
            ratio: [(snap["moment"], snap["state"], snap["t"]) for snap in run["snaps"]]
            for ratio, run in runs.items()
        },
        "info": {ratio: run["info"] for ratio, run in runs.items()},
        "script_errors": {ratio: run["errors"] for ratio, run in runs.items()},
        "snaps": {ratio: run["snaps"] for ratio, run in runs.items()},
        "secs": round(time.time() - t0, 1),
    }
    (out / "ui_probe.json").write_text(json.dumps(report, indent=1))
    print(
        f"UI_PROBE errors={errors} warnings={warnings} ("
        + ", ".join(
            f"{ratio} {counts[0]}/{counts[1]}" for ratio, counts in by_ratio.items()
        )
        + ")"
    )
    if shots_ok:
        print("mode: headless layout + real screenshots (display " + display + ")")
    else:
        print(
            f"mode: headless layout only, no screenshots ({why or 'no display'}); contrast check skipped"
        )
    first_snaps = runs["16x9"]["snaps"]
    problems = []
    for info in runs["16x9"]["info"]:
        if info.get("start") == "":
            problems.append(
                "no start input worked (Enter/Space/click/first action) - pass --keys"
            )
        if info.get("pause") == "none":
            problems.append("pause action/P/Esc did not pause")
    moments_line = (
        ", ".join(
            f"{snap['moment']}@{snap['t']:.1f}s[{snap['state']}]"
            for snap in first_snaps
        )
        or "none"
    )
    print("moments: " + moments_line + "".join(f"; {p}" for p in problems))
    for ratio, run in runs.items():
        if not run["snaps"]:
            print(f"!! {ratio}: no snapshot (game crashed or hung; see {run['log']})")
    text_count = sum(
        1
        for run in runs.values()
        for snap in run["snaps"]
        for it in snap["items"]
        if it.get("t")
    )
    drawn = draw_string_scripts(src)
    names = ", ".join(drawn[:3])
    if drawn and text_count == 0:
        print(
            f"note: no Control text found; {len(drawn)} script(s) draw text with draw_string ({names}) - "
            "the probe cannot measure that text; prefer Label/Button nodes for UI, or check the sheet by eye"
        )
    elif drawn:
        print(
            f"note: {len(drawn)} script(s) also draw text with draw_string ({names}); that text is not checked"
        )
    for line in render_text(findings):
        print(line)
    if layout_ok:
        print(
            f"layout sheet: {layout_sheet}  (drawn from Control rects + fonts; red = ERROR, yellow = WARN) - open it"
        )
    if sheet_ok:
        print(
            f"screenshot sheet: {sheet}  (real frames) - open it and judge hierarchy, legibility, genre fit"
        )
    print(f"json: {out / 'ui_probe.json'}  ({report['secs']:.0f}s)")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())

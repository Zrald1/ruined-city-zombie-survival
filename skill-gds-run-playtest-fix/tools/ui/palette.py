#!/usr/bin/env python3
"""Derive UI colour roles from the game's own pictures.

  python3 skill/tools/ui/palette.py inputs/*.png [shot.png ...] [--mode auto|dark|light] [--gd] [--json F] [--png F]

The tool reads reference art and/or in-game screenshots, extracts the colours
that dominate them, and suggests roles drawn from that art itself: base (the
darkest plate), surface (panel fill), ink (text), accent (things that invite
interaction, focus, or highlighting), danger, good, and muted (secondary
text). Printed contrast ratios keep text legible. --gd emits a GDScript
Dictionary for theme code; --png renders a swatch strip to look at. Output
is deterministic and uses only the standard library; images go through
headless Godot via gdimage.py, with --godot PATH when Godot is not on PATH.
"""

import argparse
import colorsys
import json
import os
import shutil
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True  # keep __pycache__ out of skill/tools
# pyrefly: ignore[missing-import]
import gdimage  # local helper for decoding through Godot


def lum(c):
    def ch(channel):
        scaled = channel / 255.0
        if scaled <= 0.04045:
            return scaled / 12.92
        return ((scaled + 0.055) / 1.055) ** 2.4

    red, green, blue = c
    return 0.2126 * ch(red) + 0.7152 * ch(green) + 0.0722 * ch(blue)


def contrast(a, b):
    high = max(lum(a), lum(b))
    low = min(lum(a), lum(b))
    return (high + 0.05) / (low + 0.05)


def hls(c):
    scaled = [channel / 255.0 for channel in c]
    return colorsys.rgb_to_hls(scaled[0], scaled[1], scaled[2])


def from_hls(h, lum, s):
    clamped_lum = max(0.0, min(1.0, lum))
    clamped_sat = max(0.0, min(1.0, s))
    rgb = colorsys.hls_to_rgb(h % 1.0, clamped_lum, clamped_sat)
    return tuple(int(round(channel * 255)) for channel in rgb)


def hexc(c):
    return "#%02x%02x%02x" % (c[0], c[1], c[2])


def mix(a, b, t):
    return tuple(int(round(x * (1 - t) + y * t)) for x, y in zip(a, b))


def dominant(paths, k, work, godot=None):
    specs = []
    for path in paths:
        specs.append((path, [["thumb", 160, 160], ["raw"]]))
    imgs = gdimage.load_images(specs, work, godot)
    all_bytes = b"".join(entry["raw"][0][2] for entry in imgs)
    quantised, counts, _unused = gdimage.mediancut(all_bytes, k)
    total = sum(counts)
    found = []
    for col, count in zip(quantised, counts):
        if count:
            found.append((col, count / total))
    found.sort(key=lambda entry: -entry[1])
    pixel_count = len(all_bytes) // 3
    stride = max(1, pixel_count // 4000)
    sampled = []
    for idx in range(0, pixel_count * 3, stride * 3):
        sampled.append(lum((all_bytes[idx], all_bytes[idx + 1], all_bytes[idx + 2])))
    med = statistics.median(sampled)
    return found, float(med)


def chroma(c):
    span = max(c) - min(c)
    return span / 255.0


def nearest_hue(cols, target, min_chroma=0.4, tol=0.07):
    champion = None
    for col, share in cols:
        hue, light, sat = hls(col)
        gap = abs(hue - target)
        circular = min(gap, 1 - gap)
        if chroma(col) < min_chroma:
            continue
        if not 0.2 < light < 0.8:
            continue
        if circular > tol:
            continue
        if champion is not None and share <= champion[1]:
            continue
        champion = (col, share)
    if champion is None:
        return None
    hue, light, sat = hls(champion[0])
    bounded_light = max(0.45, min(0.65, light))
    return from_hls(hue, bounded_light, min(sat, 0.75))


def fit_contrast(c, against, target, lighter):
    hue, light, sat = hls(c)
    step = 0.02 if lighter else -0.02
    tries = 0
    while tries < 40:
        candidate = from_hls(hue, light, sat)
        if contrast(candidate, against) >= target:
            break
        light += step
        tries += 1
    return from_hls(hue, light, sat)


def roles(cols, mode):
    darkest = min(cols, key=lambda entry: lum(entry[0]))[0]
    lightest = max(cols, key=lambda entry: lum(entry[0]))[0]
    # The dominant hue comes from the most common colour carrying saturation.
    saturated = []
    for entry in cols:
        if chroma(entry[0]) <= 0.12:
            continue
        if not 0.15 < hls(entry[0])[1] < 0.85:
            continue
        saturated.append(entry)
    pool = saturated if saturated else cols
    hue_c = pool[0][0]
    h0, _unused_light, s0 = hls(hue_c)
    if mode == "dark":
        darkest_light = hls(darkest)[1]
        base = from_hls(h0, min(darkest_light, 0.10), min(s0, 0.45))
        surface = from_hls(h0, 0.17, min(s0, 0.40))
        ink = from_hls(h0, 0.94, min(s0, 0.25))
    else:
        lightest_light = hls(lightest)[1]
        base = from_hls(h0, max(lightest_light, 0.90), min(s0, 0.35))
        surface = from_hls(h0, 0.84, min(s0, 0.35))
        ink = from_hls(h0, 0.10, min(s0, 0.40))
    ink = fit_contrast(ink, surface, 7.0, lighter=(mode == "dark"))
    # Accent: the most saturated colour with a real share, steering clear of
    # red/green semantics when a different saturated colour will do.
    candidates = []
    for entry in cols:
        col, share = entry
        if share < 0.004:
            continue
        if chroma(col) < 0.25:
            continue
        if not 0.25 < hls(col)[1] < 0.8:
            continue
        candidates.append(entry)
    candidates.sort(key=lambda entry: -chroma(entry[0]) * (entry[1] ** 0.5))
    if candidates:
        ha, la, sa = hls(candidates[0][0])
        accent = from_hls(ha, max(la, 0.5), max(sa, 0.6))
    else:
        # Muted art: pick a warm or cool counterpoint to the dominant hue.
        fallback_hue = h0 + 0.5 if s0 > 0.15 else 0.11
        accent = from_hls(fallback_hue, 0.6, 0.7)
    accent = fit_contrast(accent, surface, 3.0, lighter=(mode == "dark"))
    danger_pick = nearest_hue(cols, 0.0)
    if danger_pick is None:
        danger_pick = from_hls(0.0, 0.55, min(max(0.55, s0), 0.7))
    danger = danger_pick
    good_pick = nearest_hue(cols, 0.33, tol=0.12)
    if good_pick is None:
        good_pick = from_hls(0.36, 0.5, min(max(0.5, s0), 0.6))
    good = good_pick
    danger = fit_contrast(danger, surface, 3.0, lighter=(mode == "dark"))
    good = fit_contrast(good, surface, 3.0, lighter=(mode == "dark"))
    muted = mix(ink, surface, 0.42)
    result = {}
    result["base"] = base
    result["surface"] = surface
    result["ink"] = ink
    result["accent"] = accent
    result["danger"] = danger
    result["good"] = good
    result["muted"] = muted
    return result


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("images", nargs="+")
    ap.add_argument(
        "--mode",
        choices=["auto", "dark", "light"],
        default="auto",
        help="dark = light text on dark plates (default for HUDs over busy play)",
    )
    ap.add_argument("--k", type=int, default=24)
    ap.add_argument("--gd", action="store_true", help="print a GDScript Dictionary")
    ap.add_argument("--json")
    ap.add_argument("--png", help="write a swatch strip PNG")
    ap.add_argument(
        "--godot", help="Godot binary (default: $GODOT_BIN, godot/godot4 on PATH)"
    )
    a = ap.parse_args()
    scratch = gdimage.tmpdir()
    try:
        return run(a, scratch)
    except gdimage.GodotError as exc:
        gdimage.fail("PALETTE", exc)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def run(a, work):
    found_cols, median_lum = dominant(a.images, a.k, work, a.godot)
    if a.mode != "auto":
        mode = a.mode
    elif median_lum > 0.55:
        mode = "light"
    else:
        mode = "dark"
    role_map = roles(found_cols, mode)
    dominant_txt = " ".join(
        "%s(%d%%)" % (hexc(col), round(share * 100)) for col, share in found_cols[:8]
    )
    print(
        "PALETTE mode=%s from %d image(s); dominant: %s"
        % (mode, len(a.images), dominant_txt)
    )
    for name, col in role_map.items():
        suffix = ""
        if name in ("ink", "muted", "accent", "danger", "good"):
            suffix = " contrast vs surface %.1f:1" % contrast(col, role_map["surface"])
        print("  %-8s %s%s" % (name, hexc(col), suffix))
    print(
        "  Use: plates = base/surface (translucent over play), text = ink, secondary text = muted, "
        "focus/selection/call to action = accent only. Keep red/green for meaning."
    )
    if a.gd:
        entries = ", ".join(
            '"%s": Color("%s")' % (name, hexc(col)) for name, col in role_map.items()
        )
        print("var PALETTE := {" + entries + "}")
    if a.json:
        payload = {}
        for name, col in role_map.items():
            payload[name] = hexc(col)
        payload["mode"] = mode
        json.dump(payload, open(a.json, "w"), indent=1)
        print("wrote", a.json)
    if a.png:
        w = 96
        items = []
        for idx, col in enumerate(list(role_map.values())):
            items.append(
                {
                    "t": "rect",
                    "x": idx * w,
                    "y": 0,
                    "w": w,
                    "h": 120,
                    "color": list(col),
                }
            )
        for j, (col, _share) in enumerate(found_cols[:8]):
            items.append(
                {
                    "t": "rect",
                    "x": (len(role_map) + j) * w,
                    "y": 60,
                    "w": w,
                    "h": 60,
                    "color": list(col),
                }
            )
        total_w = w * (len(role_map) + min(8, len(found_cols)))
        job = {
            "ops": [
                {
                    "op": "render",
                    "out": os.path.abspath(a.png),
                    "bg": [0, 0, 0],
                    "h": 120,
                    "w": total_w,
                    "items": items,
                }
            ]
        }
        gdimage.run(job, work, a.godot)
        print(
            "wrote",
            a.png,
            "(roles left: %s; dominant colours right, lower half)"
            % ", ".join(role_map),
        )


# Script entry.
if __name__ == "__main__":
    sys.exit(main())

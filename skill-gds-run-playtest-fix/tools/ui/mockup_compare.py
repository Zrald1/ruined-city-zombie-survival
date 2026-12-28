#!/usr/bin/env python3
"""Set a UI concept mockup beside the current build screenshot, at one size,
with one labelled grid (columns A.., rows 1..) and palettes, so gaps can be
named cell by cell ("B1: title plate missing", "D4: bar has no frame").
Only the Python standard library is used; headless Godot through gdimage.py
reads, scales, and draws the images (--godot PATH when Godot is not found
on its own). Any screenshot works (preview frame, crop).

  python3 mockup_compare.py MOCKUP.png SHOT.png -o compare.png [--mode side|overlay|both] [--grid 6x4] [--width 960]

One line is printed: MOCKUP_COMPARE out=... cells_most_different=... plus the
numbers that matter: detail = edge density shot/mockup (well under 1 means
the build is flatter/plainer than the mockup: missing frames, ornaments,
texture); contrast = luminance std shot/mockup; palette = the 6 main colours
of each. Then LOOK at the image: the cell numbers only point at where to look.
"""

from __future__ import annotations

import argparse
import math
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True  # keep __pycache__ out of skill/tools
# pyrefly: ignore[missing-import]
import gdimage  # local helper for decoding through Godot

FONT_PATHS = (
    "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
)
# Luminance and edge helpers follow.


def luma(buf, W, H):
    """Rows of ints, as PIL's convert('L') would give them."""
    flat_luma = []
    for red, green, blue in zip(buf[0::3], buf[1::3], buf[2::3]):
        flat_luma.append((red * 19595 + green * 38470 + blue * 7471 + 0x8000) >> 16)
    grid_rows = []
    for y in range(H):
        grid_rows.append(flat_luma[y * W : (y + 1) * W])
    return grid_rows


def edges(L):
    """Edge map in the style of PIL's FIND_EDGES: a 3x3 kernel (centre 8,
    neighbours -1), with border pixels copied through unchanged."""
    height = len(L)
    triple_sums = []
    for row in L:
        sums = []
        for x in range(len(row) - 2):
            sums.append(row[x] + row[x + 1] + row[x + 2])
        triple_sums.append(sums)
    edged = [L[0][:]]
    for y in range(1, height - 1):
        col_sums = []
        for idx in range(len(triple_sums[y])):
            col_sums.append(
                triple_sums[y - 1][idx] + triple_sums[y][idx] + triple_sums[y + 1][idx]
            )
        edge_row = []
        for centre, total in zip(L[y][1:-1], col_sums):
            clamped = 9 * centre - total
            if clamped < 0:
                clamped = 0
            elif clamped > 255:
                clamped = 255
            edge_row.append(clamped)
        edged.append([L[y][0]] + edge_row + [L[y][-1]])
    edged.append(L[-1][:])
    return edged


def box_mean(M, x0, x1, y0, y1):
    acc = 0
    for row in M[y0:y1]:
        acc += sum(row[x0:x1])
    return acc / ((x1 - x0) * (y1 - y0))


def rgb_mean(buf, W, x0, x1, y0, y1):
    totals = [0, 0, 0]
    for y in range(y0, y1):
        segment = buf[(y * W + x0) * 3 : (y * W + x1) * 3]
        for channel in range(3):
            totals[channel] += sum(segment[channel::3])
    count = (x1 - x0) * (y1 - y0)
    return [value / count for value in totals]


def mean_std(M):
    count = len(M) * len(M[0])
    total = 0
    total_sq = 0
    for row in M:
        total += sum(row)
        for value in row:
            total_sq += value * value
    mean = total / count
    variance = total_sq / count - mean * mean
    return mean, math.sqrt(max(0.0, variance))


def palette(buf, n=6):
    quant, counts, _unused = gdimage.mediancut(buf, n)
    pairs = []
    for idx, count in enumerate(counts):
        if count:
            pairs.append((count, idx))
    pairs.sort(reverse=True)
    return [quant[idx] for _count, idx in pairs]


def grid_items(x, y, W, H, C, R, font):
    drawn = []
    for col_no in range(1, C):
        drawn.append(
            {
                "t": "rect",
                "x": x + W * col_no // C,
                "y": y,
                "w": 1,
                "h": H,
                "color": [255, 255, 255, 90],
            }
        )
    for row_no in range(1, R):
        drawn.append(
            {
                "t": "rect",
                "x": x,
                "y": y + H * row_no // R,
                "w": W,
                "h": 1,
                "color": [255, 255, 255, 90],
            }
        )
    for col_no in range(C):
        for row_no in range(R):
            lx = x + W * col_no // C + 3
            ly = y + H * row_no // R + 2
            lab = chr(65 + col_no) + str(row_no + 1)
            drawn.append(
                {
                    "t": "rect",
                    "x": lx - 1,
                    "y": ly,
                    "w": 8 * len(lab) + 6,
                    "h": 16,
                    "color": [0, 0, 0, 150],
                }
            )
            drawn.append(
                {
                    "t": "text",
                    "x": lx + 1,
                    "y": ly,
                    "text": lab,
                    "size": 14,
                    "color": [255, 235, 120],
                    "font": font,
                }
            )
    return drawn


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("mockup")
    ap.add_argument("shot")
    ap.add_argument("-o", "--output", default="compare.png")
    ap.add_argument("--mode", default="side", choices=["side", "overlay", "both"])
    ap.add_argument("--grid", default="6x4")
    ap.add_argument("--width", type=int, default=960)
    ap.add_argument(
        "--godot", help="Godot binary (default: $GODOT_BIN, godot/godot4 on PATH)"
    )
    opts = ap.parse_args()
    scratch = gdimage.tmpdir()
    try:
        run(opts, scratch)
    except gdimage.GodotError as exc:
        gdimage.fail("MOCKUP_COMPARE", exc)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def run(o, work):  # noqa: C901
    C, R = map(int, o.grid.lower().split("x"))
    W = o.width
    shot_ops = [
        ["resize_w", W],
        ["mark", "shot"],
        ["raw"],
        ["resize", 160, 90],
        ["raw"],
    ]
    mock_ops = [
        ["cover_as", "shot"],
        ["raw"],
        ["resize", 160, 90],
        ["raw"],
    ]
    shot, mock = gdimage.load_images(
        [(o.shot, shot_ops), (o.mockup, mock_ops)], work, o.godot
    )
    alerts = []
    mock_aspect = mock["src_w"] / mock["src_h"]
    shot_aspect = shot["src_w"] / shot["src_h"]
    if abs(mock_aspect - shot_aspect) > 0.05 * shot_aspect:
        alerts.append(
            f"aspect differs (mockup {mock['src_w']}x{mock['src_h']}, shot {shot['src_w']}x{shot['src_h']}): mockup "
            "centre-cropped to the shot's aspect - compare layout, not exact positions"
        )
    height = shot["raw"][0][1]
    mock_bytes, shot_bytes = mock["raw"][0][2], shot["raw"][0][2]
    # Per-cell differences: luminance, detail (edges), colour.
    mock_luma, shot_luma = luma(mock_bytes, W, height), luma(shot_bytes, W, height)
    mock_edges, shot_edges = edges(mock_luma), edges(shot_luma)
    scored = []
    for col_no in range(C):
        for row_no in range(R):
            x0 = W * col_no // C
            x1 = W * (col_no + 1) // C
            y0 = height * row_no // R
            y1 = height * (row_no + 1) // R
            lum_gap = abs(
                box_mean(mock_luma, x0, x1, y0, y1)
                - box_mean(shot_luma, x0, x1, y0, y1)
            )
            dl = lum_gap / 255
            edge_mock = box_mean(mock_edges, x0, x1, y0, y1)
            edge_shot = box_mean(shot_edges, x0, x1, y0, y1)
            de = abs(edge_mock - edge_shot) / max(edge_mock, edge_shot, 4)
            colour_gap = math.dist(
                rgb_mean(mock_bytes, W, x0, x1, y0, y1),
                rgb_mean(shot_bytes, W, x0, x1, y0, y1),
            )
            dc = colour_gap / 441
            scored.append((dl + de * 0.6 + dc, f"{chr(65 + col_no)}{row_no + 1}"))
    scored.sort(reverse=True)
    mock_edge_stats = mean_std(mock_edges)
    shot_edge_stats = mean_std(shot_edges)
    mock_luma_stats = mean_std(mock_luma)
    shot_luma_stats = mean_std(shot_luma)
    detail = shot_edge_stats[0] / max(mock_edge_stats[0], 1e-3)
    contrast = shot_luma_stats[1] / max(mock_luma_stats[1], 1e-3)
    mock_pal, shot_pal = palette(mock["raw"][1][2]), palette(shot["raw"][1][2])
    label_font = ""
    for path_try in FONT_PATHS:
        if os.path.exists(path_try):
            label_font = path_try
            break
    font_map = {"lab": {"path": label_font}}
    boards = []  # (title, raw path, palette)
    mock_raw_path = os.path.join(work, "a.rgb")
    shot_raw_path = os.path.join(work, "b.rgb")
    open(mock_raw_path, "wb").write(mock_bytes)
    open(shot_raw_path, "wb").write(shot_bytes)
    if o.mode in ("side", "both"):
        boards += [
            ("MOCKUP (target look)", mock_raw_path, mock_pal),
            ("BUILD (current)", shot_raw_path, shot_pal),
        ]
    if o.mode in ("overlay", "both"):
        blend = bytes((2 * p + (q - p)) // 2 for p, q in zip(mock_bytes, shot_bytes))
        # PIL Image.blend(a, b, 0.5)
        heat_map = bytearray(W * height * 3)
        pos = 0
        for row_a, row_b in zip(mock_luma, shot_luma):
            for p, q in zip(row_a, row_b):
                h = min(255, abs(p - q) * 2)
                heat_map[pos] = h
                heat_map[pos + 1] = h // 3
                heat_map[pos + 2] = h // 6
                pos += 3
        blend_path = os.path.join(work, "ov.rgb")
        heat_path = os.path.join(work, "heat.rgb")
        open(blend_path, "wb").write(blend)
        open(heat_path, "wb").write(bytes(heat_map))
        boards += [
            ("OVERLAY 50/50", blend_path, None),
            ("LUMINANCE DIFFERENCE", heat_path, None),
        ]
    grid_cols = 2 if len(boards) > 1 else 1
    grid_rows = (len(boards) + grid_cols - 1) // grid_cols
    panel_h = height + 26 + 30
    draw_items = []
    for board_idx, (title, path, board_pal) in enumerate(boards):
        board_x = 10 + (board_idx % grid_cols) * (W + 10)
        board_y = 10 + (board_idx // grid_cols) * panel_h
        draw_items.append(
            {
                "t": "text",
                "x": board_x,
                "y": board_y,
                "text": title,
                "size": 18,
                "color": [240, 240, 240],
                "font": "lab",
            }
        )
        draw_items.append(
            {
                "t": "raw",
                "x": board_x,
                "y": board_y + 24,
                "path": path,
                "w": W,
                "h": height,
            }
        )
        draw_items += grid_items(board_x, board_y + 24, W, height, C, R, "lab")
        if board_pal:
            for swatch_idx, col in enumerate(board_pal):
                draw_items.append(
                    {
                        "t": "rect",
                        "x": board_x + swatch_idx * 46,
                        "y": board_y + 28 + height,
                        "w": 41,
                        "h": 23,
                        "color": list(col),
                    }
                )
                draw_items.append(
                    {
                        "t": "text",
                        "x": board_x + swatch_idx * 46 + 2,
                        "y": board_y + 31 + height,
                        "text": "#%02X%02X%02X" % col,
                        "size": 9,
                        "font": "lab",
                        "color": [255, 255, 255] if sum(col) < 380 else [0, 0, 0],
                    }
                )
    out_path = os.path.abspath(o.output)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    job = {
        "fonts": font_map,
        "ops": [
            {
                "op": "render",
                "out": out_path,
                "bg": [22, 22, 26],
                "h": grid_rows * panel_h + 10,
                "w": grid_cols * (W + 10) + 10,
                "items": draw_items,
            }
        ],
    }
    gdimage.run(job, work, o.godot)
    top_cells = ",".join(name for _score, name in scored[:5])
    print(
        f"MOCKUP_COMPARE out={o.output} size={W}x{height} cells_most_different={top_cells} detail={detail:.2f} "
        f"contrast={contrast:.2f} warnings={len(alerts)}"
    )
    print("  palette mockup " + " ".join("#%02X%02X%02X" % c for c in mock_pal))
    print("  palette build  " + " ".join("#%02X%02X%02X" % c for c in shot_pal))
    if detail < 0.6:
        alerts.append(
            f"build has {detail:.0%} of the mockup's edge detail: UI is flatter than the target (frames, "
            "borders, ornaments, icon art, texture?)"
        )
    for alert in alerts:
        print("WARN " + alert)


# Script entry.
if __name__ == "__main__":
    main()

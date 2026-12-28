"""Image input/output for the skill's tools, using only the standard library
plus headless Godot (no PIL / numpy needed).

Godot (already present in the sandbox for ui_probe) decodes PNG/JPG/WebP,
resizes, draws rects and text, and writes PNG; this module launches it with
a JSON job (gdimage.gd) and hands Python raw RGB8 bytes to work on. It also
carries the median-cut quantizer shared by palette.py and mockup_compare.py
(the same algorithm as PIL's MEDIANCUT). Godot is located the same way as
in ui_probe: --godot, $GODOT_BIN, godot / godot4 on PATH,.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# The GDScript helper lives next to this module.
GD = os.path.join(HERE, "gdimage.gd")
# Failure raised when the Godot helper cannot run or reports an error.


class GodotError(RuntimeError):
    pass  # raised when the Godot helper cannot run or reports a failure


def find_godot(explicit=None):
    search_order = []
    search_order.append(explicit)
    search_order.append(os.environ.get("GODOT_BIN"))
    search_order.append(shutil.which("godot"))
    search_order.append(shutil.which("godot4"))
    for try_path in search_order:
        if try_path and os.path.exists(try_path):
            return try_path
    return None  # no Godot candidate existed


def tmpdir():
    return tempfile.mkdtemp(prefix="gdimage_")


def run(job, work, godot=None, timeout=300):
    """Run one JSON job through Godot. job holds fonts and ops; work is a
    scratch dir. The return value is the list of op results."""
    binary = find_godot(godot)
    if not binary:
        raise GodotError(
            "no Godot binary (pass --godot or set GODOT_BIN); these tools draw through headless Godot"
        )
    dest = os.path.join(work, "gdimage.gd")
    shutil.copy(GD, dest)
    job_for_godot = dict(job, result=os.path.join(work, "result.json"))
    job_file = os.path.join(work, "job.json")
    with open(job_file, "w") as handle:
        json.dump(job_for_godot, handle)
    # cwd = an empty temp dir, so Godot never picks up the game's project.godot
    try:
        proc = subprocess.run(
            [binary, "--headless", "--script", "res://gdimage.gd", "--", job_file],
            timeout=timeout,
            cwd=work,
            capture_output=True,
            text=True,
        )
    except subprocess.TimeoutExpired as exc:
        raise GodotError("Godot timed out after %ds" % timeout) from exc
    try:
        with open(job_for_godot["result"]) as handle:
            res = json.load(handle)
    except (OSError, ValueError):
        combined = (proc.stdout + proc.stderr).strip()
        lines = combined.splitlines()
        tail = "\n".join(lines[-8:])
        raise GodotError(
            "Godot exited %s without a result:\n%s" % (proc.returncode, tail)
        )
    if res.get("error"):
        raise GodotError(res["error"])
    ops_out = res["ops"]
    return ops_out


def read_raw(path):
    with open(path, "rb") as handle:
        return handle.read()


def load_images(specs, work, godot=None):
    """specs: [(src, steps)], where steps follow gdimage.gd (["raw"] here means:
    written to work/ and read back). Returns, per spec, a dict with
    w, h, src_w, src_h and raw=[(w, h, bytes), ...]."""
    job_ops = []
    raw_n = 0
    for src, steps in specs:
        steps_out = []
        for step in steps:
            if step[0] == "raw":
                raw_n += 1
                step = ["raw", os.path.join(work, "img%d.rgb" % raw_n)]
            steps_out.append(list(step))
        job_ops.append({"op": "load", "src": os.path.abspath(src), "steps": steps_out})
    results = []
    for entry in run({"ops": job_ops}, work, godot):
        entry["raw"] = [
            (one["w"], one["h"], read_raw(one["path"])) for one in entry["raw"]
        ]
        results.append(entry)
    return results


def fail(prefix, e):
    print(f"{prefix} error: {e}")
    sys.exit(2)


# ------------------------------------------ median cut
def mediancut(rgb, k):  # noqa: C901
    """Median-cut quantisation matching PIL Image.quantize(k, MEDIANCUT),
    without PIL: a port of Pillow's libImaging/Quant.c, with no k-means.
    rgb is bytes of RGB8 pixels. The return is (palette [(r, g, b), ...],
    counts [n, ...], {colour: index}). Repeatedly split the box holding
    the most pixels, along the channel whose luminance-weighted range is
    widest, at the pixel-weighted median (equal values stay together);
    each box's colour is its mean, and pixels map to the nearest colour."""
    freq = {}
    for offset in range(0, len(rgb) - 2, 3):
        colour = (rgb[offset], rgb[offset + 1], rgb[offset + 2])
        freq[colour] = freq.get(colour, 0) + 1
    pixel_total = len(rgb) // 3
    box_entries = []
    for colour, count in freq.items():
        box_entries.append((colour[0], colour[1], colour[2], count))
    root_box = [box_entries, pixel_total, None, None]  # entries, count, l, r
    queue = _Heap()
    queue.add(root_box)
    for _pass in range(k - 1):
        box = queue.pop()
        while box is not None and _volume(box[0]) == 1:
            box = queue.pop()
        if box is None:
            break
        left_box, right_box = _split(box[0], box[1])
        box[2] = [left_box, sum(entry[3] for entry in left_box), None, None]
        box[3] = [right_box, sum(entry[3] for entry in right_box), None, None]
        box[0] = None
        queue.add(box[2])
        queue.add(box[3])
    leaf_boxes = []
    pending = [root_box]
    while pending:
        current = pending.pop()
        if current[2] is None:
            if current[0]:
                leaf_boxes.append(current)
        else:
            pending.append(current[3])
            pending.append(current[2])
    palette_out = []
    owner_map = {}
    for leaf_idx, leaf in enumerate(leaf_boxes):
        totals = [0, 0, 0]
        for red, green, blue, count in leaf[0]:
            totals[0] += red * count
            totals[1] += green * count
            totals[2] += blue * count
            owner_map[(red, green, blue)] = leaf_idx
        palette_out.append(
            tuple(int(0.5 + channel_total / leaf[1]) for channel_total in totals)
        )
    # Nearest palette colour, searched in order of distance from the pixel's own box (ties keep the earlier one).
    box_count = len(palette_out)
    distance_order = []
    for i in range(box_count):
        dists = []
        for j in range(box_count):
            dist = (
                (palette_out[i][0] - palette_out[j][0]) ** 2
                + (palette_out[i][1] - palette_out[j][1]) ** 2
                + (palette_out[i][2] - palette_out[j][2]) ** 2
            )
            dists.append((dist, j))
        dists.sort()
        distance_order.append(dists)
    counts_out = [0] * box_count
    nearest_map = {}
    for colour, count in freq.items():
        home_idx = owner_map[colour]
        cr, cg, cb = palette_out[home_idx]
        best_idx = home_idx
        closest = (cr - colour[0]) ** 2 + (cg - colour[1]) ** 2 + (cb - colour[2]) ** 2
        cutoff = closest * 4
        for dist2, cand in distance_order[home_idx]:
            if dist2 > cutoff:
                break
            cr, cg, cb = palette_out[cand]
            cand_dist = (
                (cr - colour[0]) ** 2 + (cg - colour[1]) ** 2 + (cb - colour[2]) ** 2
            )
            if cand_dist < closest:
                best_idx = cand
                closest = cand_dist
        nearest_map[colour] = best_idx
        counts_out[best_idx] += count
    return palette_out, counts_out, nearest_map


class _Heap:
    """Pillow's QuantHeap, a 1-based max-heap keyed on pixel count, ported
    directly so that ties resolve in the same order."""

    def __init__(self):
        self.h = [None]  # slot 0 stays unused

    def add(self, v):
        slots = self.h
        slots.append(None)
        idx = len(slots) - 1
        while idx > 1:
            above = idx // 2
            if v[1] <= slots[above][1]:
                break
            slots[idx] = slots[above]
            idx = above
        slots[idx] = v

    def pop(self):
        slots = self.h
        count = len(slots) - 1
        if count == 0:
            return None
        first = slots[1]
        tail = slots[count]
        slots.pop()
        count -= 1
        idx = 1
        while idx * 2 <= count:
            kid = idx * 2
            if kid < count and slots[kid][1] < slots[kid + 1][1]:
                kid += 1
            if tail[1] > slots[kid][1]:
                break
            slots[idx] = slots[kid]
            idx = kid
        if count:
            slots[idx] = tail
        return first


def _volume(entries):
    space = 1
    for axis in range(3):
        low = min(item[axis] for item in entries)
        high = max(item[axis] for item in entries)
        space *= high - low + 1
    return space


def _split(entries, total):
    channel_weights = (77, 150, 29)
    weighted = []
    for axis, weight in enumerate(channel_weights):
        low = min(item[axis] for item in entries)
        high = max(item[axis] for item in entries)
        weighted.append((high - low) * weight)
    axis = 0
    for i in (1, 2):
        if weighted[axis] < weighted[i]:
            axis = i
    by_axis = sorted(entries, key=lambda item: -item[axis])
    # Pillow keeps its lists in descending order.
    left_sum = 0
    cut = 0
    while cut < len(by_axis):
        left_sum += by_axis[cut][3]
        cut += 1
        if left_sum * 2 > total:
            break
    if cut < len(by_axis):
        pivot = by_axis[cut - 1][axis]
        while cut < len(by_axis) and by_axis[cut][axis] == pivot:
            cut += 1
    if cut >= len(by_axis):
        # Everything landed left: the last run of equal values goes right.
        pivot = by_axis[-1][axis]
        while cut > 0 and by_axis[cut - 1][axis] == pivot:
            cut -= 1
    return by_axis[:cut], by_axis[cut:]

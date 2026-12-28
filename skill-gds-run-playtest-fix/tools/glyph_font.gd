# Reference helper: turns a generated character sheet into a Godot-loadable bitmap font (BMFont .fnt + .png).
# Run it from your scratch area, never inside game/ (it is a tool, not game code):
#   godot --headless -s glyph_font.gd -- --sheet letters.png --chars "ABCDEF|GHIJKL|MNOPQR|STUVWX|YZ0123|456789" \
#         --out work/ui/font/title --cap 48 [--sheet more.png --chars "..."] [--outline 3 --outline-color 1a0d08]
#         [--pixel] [--tracking 0.08] [--sample "STAGE CLEAR"] [--bg 000000]
# --chars lists the characters exactly as they appear on the sheet, rows separated by "|"; put "~" where the sheet
# has a junk or duplicate glyph you want skipped. Lowercase letters that are missing reuse the uppercase glyphs.
# Writes <out>.fnt, <out>.png and <out>_preview.png (every glyph in sheet order + sample lines). Open the preview:
# each glyph must sit under the right character and the sample lines must read with even spacing.
extends SceneTree

var cap := 48
var tracking := 0.08
var pixel := false
var normalize := true
var outline := 0
var outline_color := Color(0.08, 0.05, 0.04)
var key_lo := 0.10
var key_hi := 0.32
var seg := 0.30
var bg_override := ""
var samples: PackedStringArray = []
var out_path := ""
var glyphs: Dictionary = {}   # codepoint -> {img: Image, yoff: int}
var order: Array = []         # rows of codepoints for the preview
var warnings: PackedStringArray = []


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--help") or args.has("-h"):
		print("usage: --sheet img --chars 'ABCDEF|GHIJKL|...' [--sheet img2 --chars ...] --out path/name [--cap 48] [--tracking 0.08] [--outline N --outline-color RRGGBB] [--pixel] [--sample TEXT] [--bg RRGGBB] [--key lo,hi] [--seg 0.30] [--no-normalize]"); quit(0); return
	var sheets: Array = []
	var i := 0
	while i < args.size():
		var a: String = args[i]
		var v: String = args[i + 1] if i + 1 < args.size() else ""
		match a:
			"--sheet": sheets.append({"path": v, "chars": ""}); i += 1
			"--chars":
				if sheets.is_empty():
					push_error("--chars must follow --sheet"); quit(1); return
				sheets[-1]["chars"] = v; i += 1
			"--out": out_path = v; i += 1
			"--cap": cap = int(v); i += 1
			"--tracking": tracking = float(v); i += 1
			"--outline": outline = int(v); i += 1
			"--outline-color": outline_color = Color.html(v); i += 1
			"--key": key_lo = float(v.split(",")[0]); key_hi = float(v.split(",")[1]); i += 1
			"--seg": seg = float(v); i += 1
			"--bg": bg_override = v; i += 1
			"--sample": samples.append(v); i += 1
			"--pixel": pixel = true
			"--no-normalize": normalize = false
		i += 1
	if sheets.is_empty() or out_path == "":
		print("usage: --sheet img --chars 'ABC|DEF' [--sheet ...] --out path/name [--cap 48]"); quit(1); return
	for s in sheets:
		# first without row cuts; if some row does not match, retry cutting touching rows apart
		var g0 := glyphs.duplicate(); var o0 := order.duplicate(); var w0 := warnings.duplicate()
		var bad := process_sheet(s["path"], s["chars"], false)
		if bad != 0:
			var g1 := glyphs; var o1 := order; var w1 := warnings
			glyphs = g0.duplicate(); order = o0.duplicate(); warnings = w0.duplicate()
			var bad2 := process_sheet(s["path"], s["chars"], true)
			if bad2 < 0 or (bad > 0 and bad2 > bad):
				glyphs = g1; order = o1; warnings = w1
	if glyphs.is_empty():
		for w in warnings:
			print("WARN: ", w)
		print("ERROR: no glyphs extracted"); quit(1); return
	write_font()
	for w in warnings:
		print("WARN: ", w)
	quit(0)


func load_any(path: String) -> Image:
	var bytes := FileAccess.get_file_as_bytes(path)
	var img := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	if bytes.size() > 4 and bytes[0] == 0x89 and bytes[1] == 0x50:
		err = img.load_png_from_buffer(bytes)
	elif bytes.size() > 3 and bytes[0] == 0xFF and bytes[1] == 0xD8:
		err = img.load_jpg_from_buffer(bytes)
	elif bytes.size() > 12 and bytes[8] == 0x57 and bytes[9] == 0x45:
		err = img.load_webp_from_buffer(bytes)
	if err != OK:
		print("ERROR: cannot read ", path); return null
	img.convert(Image.FORMAT_RGBA8)
	return img


# heights and areas of the mask's connected components (used to decide whether rows form chains)
func cc_heights(mask: PackedByteArray, w: int, h: int) -> Array:
	var seen := PackedByteArray(); seen.resize(w * h)
	var out: Array = []
	var st := PackedInt32Array()
	for p0 in w * h:
		if mask[p0] == 0 or seen[p0] == 1:
			continue
		var y0 := h; var y1 := 0; var area := 0
		st.resize(0); st.append(p0); seen[p0] = 1
		while st.size() > 0:
			var q := st[st.size() - 1]; st.resize(st.size() - 1)
			var qx := q % w; var qy := q / w
			area += 1; y0 = mini(y0, qy); y1 = maxi(y1, qy + 1)
			if qx > 0 and mask[q - 1] == 1 and seen[q - 1] == 0: seen[q - 1] = 1; st.append(q - 1)
			if qx < w - 1 and mask[q + 1] == 1 and seen[q + 1] == 0: seen[q + 1] = 1; st.append(q + 1)
			if qy > 0 and mask[q - w] == 1 and seen[q - w] == 0: seen[q - w] = 1; st.append(q - w)
			if qy < h - 1 and mask[q + w] == 1 and seen[q + w] == 0: seen[q + w] = 1; st.append(q + w)
		if area > 40:
			out.append([y1 - y0, area])
	return out


func median(arr: Array) -> float:
	if arr.is_empty():
		return 0.0
	var c := arr.duplicate()
	c.sort()
	return float(c[c.size() / 2])


func process_sheet(path: String, chars: String, use_cuts: bool) -> int:
	var img := load_any(path)
	if img == null:
		return -1
	var w := img.get_width()
	var h := img.get_height()
	var data := img.get_data()
	# background colour: median of the outer border, unless given
	var bg := Color()
	if bg_override != "":
		bg = Color.html(bg_override)
	else:
		var rs: Array = []; var gs: Array = []; var bs: Array = []
		for x in range(0, w, 3):
			for y in [1, 3, h - 2, h - 4]:
				var o: int = (y * w + x) * 4
				rs.append(data[o]); gs.append(data[o + 1]); bs.append(data[o + 2])
		for y in range(0, h, 3):
			for x in [1, 3, w - 2, w - 4]:
				var o2: int = (y * w + x) * 4
				rs.append(data[o2]); gs.append(data[o2 + 1]); bs.append(data[o2 + 2])
		bg = Color(median(rs) / 255.0, median(gs) / 255.0, median(bs) / 255.0)
	# per-pixel distance to background -> alpha and segmentation mask
	var dist := PackedFloat32Array(); dist.resize(w * h)
	var mask := PackedByteArray(); mask.resize(w * h)
	var br := bg.r * 255.0; var bgg := bg.g * 255.0; var bb := bg.b * 255.0
	for p in w * h:
		var o3 := p * 4
		var dr := data[o3] - br; var dg := data[o3 + 1] - bgg; var db := data[o3 + 2] - bb
		var d := sqrt(dr * dr + dg * dg + db * db) / 441.7
		dist[p] = d
		mask[p] = 1 if d > seg else 0
	var rows_spec := chars.replace(" ", "|").split("|", false)
	var mismatches := 0
	# rows that touch each other (long ascenders, heavy outlines) form chains across rows: when the horizontal
	# projection does not show one clear gap per row boundary, cut the mask along the emptiest line near each
	# expected boundary
	var cut_lines: Array = []
	var nrow_want := rows_spec.size()
	if nrow_want > 1:
		var proj := PackedInt32Array(); proj.resize(h)
		for y in h:
			var c0 := 0
			for x in w:
				c0 += mask[y * w + x]
			proj[y] = c0
		var thr0 := maxi(2, int(w * 0.002))
		var bands := 0; var inside := false
		var top := -1; var bottom := -1
		for y in h:
			if proj[y] >= thr0:
				if not inside:
					bands += 1; inside = true
				if top < 0: top = y
				bottom = y
			else:
				inside = false
		if use_cuts and bands < nrow_want and top >= 0:
			var pitch := float(bottom - top) / nrow_want
			for k in range(1, nrow_want):
				var ey := int(top + pitch * k)
				var best_y := ey; var best_v := 1 << 30
				for y in range(maxi(top, ey - int(pitch * 0.3)), mini(bottom, ey + int(pitch * 0.3))):
					var v := proj[y] + (proj[y - 1] if y > 0 else 0) + (proj[y + 1] if y < h - 1 else 0)
					if v < best_v:
						best_v = v; best_y = y
				cut_lines.append(best_y)
			warnings.append("%s: rows touch; cut them apart at y=%s (check the preview)" % [path, str(cut_lines)])
	# shapes may not grow across a cut line
	var band_y := PackedInt32Array(); band_y.resize(h)
	for y in h:
		var b := 0
		for cy0 in cut_lines:
			if y >= cy0:
				b += 1
		band_y[y] = b
	# connected components of the mask (4-neighbour flood fill)
	var labels := PackedInt32Array(); labels.resize(w * h); labels.fill(-1)
	var comps: Array = []   # {x0,y0,x1,y1,area}
	var stack := PackedInt32Array()
	for p0 in w * h:
		if mask[p0] == 0 or labels[p0] >= 0:
			continue
		var id := comps.size()
		var c := {"x0": w, "y0": h, "x1": 0, "y1": 0, "area": 0}
		stack.resize(0); stack.append(p0); labels[p0] = id
		while stack.size() > 0:
			var q := stack[stack.size() - 1]; stack.resize(stack.size() - 1)
			var qx := q % w; var qy := q / w
			c["area"] += 1
			if qx < c["x0"]: c["x0"] = qx
			if qx >= c["x1"]: c["x1"] = qx + 1
			if qy < c["y0"]: c["y0"] = qy
			if qy >= c["y1"]: c["y1"] = qy + 1
			if qx > 0 and mask[q - 1] == 1 and labels[q - 1] < 0: labels[q - 1] = id; stack.append(q - 1)
			if qx < w - 1 and mask[q + 1] == 1 and labels[q + 1] < 0: labels[q + 1] = id; stack.append(q + 1)
			if qy > 0 and mask[q - w] == 1 and labels[q - w] < 0 and band_y[qy - 1] == band_y[qy]: labels[q - w] = id; stack.append(q - w)
			if qy < h - 1 and mask[q + w] == 1 and labels[q + w] < 0 and band_y[qy + 1] == band_y[qy]: labels[q + w] = id; stack.append(q + w)
		comps.append(c)
	# give soft edge pixels (glow, dark outlines, anti-aliasing) to the nearest shape so neighbours never bleed in
	var frontier := PackedInt32Array()
	for p1 in w * h:
		if labels[p1] >= 0:
			frontier.append(p1)
	var soft := key_lo * 0.6
	for _step in 40:
		var nxt := PackedInt32Array()
		for q in frontier:
			var lq := labels[q]
			var qx := q % w
			for nb in [q - 1, q + 1, q - w, q + w]:
				if nb < 0 or nb >= w * h or labels[nb] >= 0 or dist[nb] <= soft:
					continue
				if (nb == q - 1 and qx == 0) or (nb == q + 1 and qx == w - 1):
					continue
				if band_y[nb / w] != band_y[q / w]:
					continue
				labels[nb] = lq; nxt.append(nb)
		if nxt.is_empty():
			break
		frontier = nxt
	var areas: Array = comps.map(func(cc): return cc["area"])
	var big_thr := median(areas.filter(func(a): return a > 40)) * 0.15
	# glyph candidates: big components; small ones attach to an x-overlapping big neighbour or are dropped as specks
	var cands: Array = []
	for i in comps.size():
		var cc: Dictionary = comps[i]
		if cc["area"] >= big_thr:
			cands.append({"x0": cc["x0"], "x1": cc["x1"], "y0": cc["y0"], "y1": cc["y1"], "ids": [i], "area": cc["area"]})
	for i in comps.size():
		var cc2: Dictionary = comps[i]
		if cc2["area"] >= big_thr or cc2["area"] < 12:
			continue
		var best := -1; var bestd := 1e9
		for k in cands.size():
			var g: Dictionary = cands[k]
			var ox := mini(cc2["x1"], g["x1"]) - maxi(cc2["x0"], g["x0"])
			if ox <= 0:
				continue
			var dy := maxf(0.0, maxf(g["y0"] - cc2["y1"], cc2["y0"] - g["y1"]))
			if dy < bestd:
				bestd = dy; best = k
		if best >= 0 and bestd < (cands[best]["y1"] - cands[best]["y0"]) * 0.5:
			var g2: Dictionary = cands[best]
			g2["ids"].append(i); g2["area"] += cc2["area"]
			g2["x0"] = mini(g2["x0"], cc2["x0"]); g2["x1"] = maxi(g2["x1"], cc2["x1"])
			g2["y0"] = mini(g2["y0"], cc2["y0"]); g2["y1"] = maxi(g2["y1"], cc2["y1"])
	# glyphs from neighbouring rows that touch form one tall shape: cut it at its thinnest row
	var amed := median(cands.map(func(q): return q["area"]))
	var hs: Array = cands.filter(func(q): return q["area"] >= amed).map(func(q): return q["y1"] - q["y0"])
	var hmed := median(hs)
	var split_more := true
	while split_more:
		split_more = false
		for k in cands.size():
			var q: Dictionary = cands[k]
			var qh: int = q["y1"] - q["y0"]
			if qh <= hmed * 1.6:
				continue
			var cut: int = q["y0"] + qh / 2; var lo := 1 << 30
			for y in range(q["y0"] + int(qh * 0.3), q["y1"] - int(qh * 0.3)):
				var c3 := 0
				for x in range(q["x0"], q["x1"]):
					if mask[y * w + x] == 1:
						c3 += 1
				if c3 < lo:
					lo = c3; cut = y
			if lo > (q["x1"] - q["x0"]) * 0.45:
				continue   # no thin neck: one tall glyph, not two touching rows
			var top := q.duplicate(true); top["y1"] = cut; top["sy1"] = cut
			var bot := q.duplicate(true); bot["y0"] = cut; bot["sy0"] = cut
			cands[k] = top; cands.append(bot)
			warnings.append("%s: cut a shape spanning two rows at y=%d (letters touching vertically); check the preview" % [path, cut])
			split_more = true
			break
	# rows: split the y-centres at the largest gaps
	var nrows := rows_spec.size()
	cands.sort_custom(func(a, b): return a["y0"] + a["y1"] < b["y0"] + b["y1"])
	if cands.size() < nrows:
		warnings.append("%s: only %d glyph shapes found for %d rows" % [path, cands.size(), nrows]); return -1
	var gaps: Array = []
	for i in cands.size() - 1:
		gaps.append([(cands[i + 1]["y0"] + cands[i + 1]["y1"]) * 0.5 - (cands[i]["y0"] + cands[i]["y1"]) * 0.5, i])
	gaps.sort_custom(func(a, b): return a[0] > b[0])
	var cuts: Array = []
	for i in nrows - 1:
		cuts.append(gaps[i][1])
	cuts.sort()
	var rows_c: Array = []
	var st := 0
	for cidx in cuts + [cands.size() - 1]:
		rows_c.append(cands.slice(st, cidx + 1)); st = cidx + 1
	var sheet_glyphs: Array = []
	for r in nrows:
		var row: Array = rows_c[r]
		row.sort_custom(func(a, b): return a["x0"] + a["x1"] < b["x0"] + b["x1"])
		# merge pieces stacked over each other (broken letters, ! ? : ;)
		var rowh := 0
		for q in row:
			rowh = maxi(rowh, q["y1"] - q["y0"])
		var i2 := 0
		while i2 < row.size() - 1:
			var a1: Dictionary = row[i2]; var b1: Dictionary = row[i2 + 1]
			var ov := mini(a1["x1"], b1["x1"]) - maxi(a1["x0"], b1["x0"])
			var vgap := maxi(b1["y0"] - a1["y1"], a1["y0"] - b1["y1"])
			var hmax := maxi(a1["y1"] - a1["y0"], b1["y1"] - b1["y0"])
			if ov > 0.5 * mini(a1["x1"] - a1["x0"], b1["x1"] - b1["x0"]) and vgap < rowh * 0.45 and maxi(a1["y1"], b1["y1"]) - mini(a1["y0"], b1["y0"]) < rowh * 1.6:
				row[i2] = merge_c(a1, b1); row.remove_at(i2 + 1)
			else:
				i2 += 1
		var spec: String = rows_spec[r]
		if OS.get_environment("GLYPH_DEBUG") != "":
			print("row %d: %s" % [r + 1, str(row.map(func(q): return [q["x0"], q["y0"], q["x1"], q["y1"]]))])
		row = reconcile_row(row, spec.length(), mask, labels, w, path, r)
		if row.size() != spec.length():
			mismatches += 1
			warnings.append("%s row %d: found %d glyphs, expected %d (\"%s\"). Look at the sheet and pass the row as you see it, using ~ for junk." % [path, r + 1, row.size(), spec.length(), spec])
			continue
		var wmed := median(row.map(func(q): return q["x1"] - q["x0"]))
		for k in row.size():
			var ch := spec.substr(k, 1)
			if ch == "~":
				continue
			var g3: Dictionary = row[k]
			if g3["x1"] - g3["x0"] > wmed * 1.45 and "MWmw".find(ch) < 0 and ch.to_upper() != ch.to_lower() + "x" and (ch >= "A" and ch <= "Z" or ch >= "a" and ch <= "z" or ch >= "0" and ch <= "9"):
				warnings.append("%s row %d: the glyph for '%s' is unusually wide; it may be two touching letters (check the preview)" % [path, r + 1, ch])
			sheet_glyphs.append({"cp": ch.unicode_at(0), "x0": g3["x0"], "x1": g3["x1"], "y0": g3["y0"], "y1": g3["y1"], "row": r, "ids": g3["ids"],
				"sx0": g3.get("sx0", -1), "sx1": g3.get("sx1", 1 << 30), "sy0": g3.get("sy0", -1), "sy1": g3.get("sy1", 1 << 30)})
	if sheet_glyphs.is_empty():
		return -1
	# baseline and cap height per row
	var desc := "QJ,;gjpqy()-+=~*'\"^"
	var row_base: Dictionary = {}
	var caps: Array = []
	var row_cap: Dictionary = {}
	var nr := rows_spec.size()
	for r in nr:
		var bottoms: Array = []
		# flat-bottomed characters define the baseline best; round and pointed ones overshoot it
		for g in sheet_glyphs:
			if g["row"] == r and "BDEFHIKLMNPRTXZ1247bdhiklmnrxz!".find(String.chr(g["cp"])) >= 0:
				bottoms.append(g["y1"])
		if bottoms.size() < 2:
			bottoms.clear()
			for g in sheet_glyphs:
				if g["row"] == r and desc.find(String.chr(g["cp"])) < 0:
					bottoms.append(g["y1"])
		row_base[r] = median(bottoms) if not bottoms.is_empty() else median(sheet_glyphs.filter(func(q): return q["row"] == r).map(func(q): return q["y1"]))
		var rc: Array = []
		for g in sheet_glyphs:
			var chs := String.chr(g["cp"])
			if g["row"] == r and "ABDEFHIKLMNPRTUVWXYZ0123456789bdfhkl!?%/&#@$".find(chs) >= 0:
				rc.append(g["y1"] - g["y0"])
		caps.append_array(rc)
		# a low percentile ignores letters inflated by glow or a stray mark
		rc.sort()
		row_cap[r] = float(rc[int(rc.size() * 0.3)]) if not rc.is_empty() else 0.0
	var cap_src := median(caps)
	if cap_src <= 0:
		cap_src = median(sheet_glyphs.map(func(g): return g["y1"] - g["y0"]))
	var s := float(cap) / cap_src
	var row_cps: Array = []
	var cur_row := -1
	for g in sheet_glyphs:
		if g["row"] != cur_row:
			row_cps.append([]); cur_row = g["row"]
		row_cps[-1].append(g["cp"])
		var pad := maxi(3, int(cap_src * 0.05))
		var cx0: int = maxi(g["x0"] - pad, 0)
		var cx1: int = mini(g["x1"] + pad, w)
		var cy0: int = maxi(g["y0"] - pad, 0)
		var cy1: int = mini(g["y1"] + pad, h)
		var own: Dictionary = {}
		for id2 in g["ids"]:
			own[id2] = true
		var gw := cx1 - cx0; var gh := cy1 - cy0
		if gw <= 0 or gh <= 0:
			continue
		var gi := Image.create(gw, gh, false, Image.FORMAT_RGBA8)
		for y in gh:
			for x in gw:
				var p2 := (cy0 + y) * w + cx0 + x
				var lb := labels[p2]
				if lb < 0 or not own.has(lb) or cx0 + x < g["sx0"] or cx0 + x >= g["sx1"] or cy0 + y < g["sy0"] or cy0 + y >= g["sy1"]:
					continue
				var a := clampf((dist[p2] - key_lo) / (key_hi - key_lo), 0.0, 1.0)
				if a <= 0.0:
					continue
				var o4 := p2 * 4
				# remove the background tint from soft edges
				var col := Color(data[o4] / 255.0, data[o4 + 1] / 255.0, data[o4 + 2] / 255.0)
				var fr := clampf((col.r - bg.r * (1.0 - a)) / a, 0.0, 1.0)
				var fg := clampf((col.g - bg.g * (1.0 - a)) / a, 0.0, 1.0)
				var fb := clampf((col.b - bg.b * (1.0 - a)) / a, 0.0, 1.0)
				gi.set_pixel(x, y, Color(fr, fg, fb, a))
		if g["sx0"] >= 0 or g["sx1"] < (1 << 30):
			remove_edge_slivers(gi, pad + 2)   # only a split glyph can carry pieces of its neighbour
		gi.fix_alpha_edges()
		# scale per row: generators draw some rows larger than others
		var rs2: float = s
		if row_cap.get(g["row"], 0.0) > cap_src * 0.5:
			rs2 = float(cap) / row_cap[g["row"]]
		# a capital or digit drawn noticeably taller or shorter than its row is brought back to the row's height
		var gh0: float = g["y1"] - g["y0"]
		if normalize and "ABCDEFGHIKLMNOPRSTUVWXYZ0123456789".find(String.chr(g["cp"])) >= 0 and row_cap.get(g["row"], 0.0) > 0.0:
			var ratio: float = gh0 / float(row_cap[g["row"]])
			if ratio > 1.12 or ratio < 0.88:
				rs2 = float(cap) / gh0
				warnings.append("%s: '%s' was %d%% of its row's height; resized to match" % [path, String.chr(g["cp"]), int(ratio * 100)])
		var nw := maxi(1, int(round(gw * rs2))); var nh := maxi(1, int(round(gh * rs2)))
		if pixel:
			# average down by halves (keeps thin strokes), then snap to the exact size and make alpha binary
			while gi.get_width() >= nw * 2 and gi.get_height() >= nh * 2 and gi.get_width() > 2 and gi.get_height() > 2:
				gi.shrink_x2()
			gi.resize(nw, nh, Image.INTERPOLATE_BILINEAR)
			for yy in gi.get_height():
				for xx in gi.get_width():
					var pc := gi.get_pixel(xx, yy)
					if pc.a >= 0.45:
						pc.a = 1.0
						gi.set_pixel(xx, yy, pc)
					else:
						gi.set_pixel(xx, yy, Color(0, 0, 0, 0))
		else:
			gi.resize(nw, nh, Image.INTERPOLATE_LANCZOS)
		var yoff := int(round((cy0 - row_base[g["row"]]) * rs2))   # relative to baseline (negative = above)
		# marks that float are placed by rule (their row baseline is unreliable on a punctuation sheet)
		var chg := String.chr(g["cp"])
		var pad_out := int(round(pad * rs2))
		if "-+=~*^".find(chg) >= 0:
			yoff = -int(round(cap * 0.42)) - nh / 2
		elif "'\"".find(chg) >= 0:
			yoff = -cap - pad_out
		if outline > 0:
			gi = add_outline(gi, outline)
			yoff -= outline
		var il := gi.get_width(); var ir := 0; var ib := -1
		for yy in gi.get_height():
			for xx in gi.get_width():
				if gi.get_pixel(xx, yy).a > 0.3:
					il = mini(il, xx); ir = maxi(ir, xx + 1); ib = yy
		if ir <= il:
			il = 0; ir = gi.get_width()
		# generators place letters a little up or down at random: sit every glyph that rests on the baseline on it
		if ib >= 0 and desc.find(chg) < 0 and ",;".find(chg) < 0:
			yoff = -(ib + 1)
		glyphs[g["cp"]] = {"img": gi, "yoff": yoff, "il": il, "ir": ir}
	order.append_array(row_cps)
	print("%s: %d glyphs, source cap height %.0f px, scale %.3f, background %s" % [path, sheet_glyphs.size(), cap_src, s, bg.to_html(false)])
	return mismatches


func merge_c(a: Dictionary, b: Dictionary) -> Dictionary:
	var ids: Array = a["ids"].duplicate()
	for q in b["ids"]:
		if not ids.has(q):
			ids.append(q)
	return {"x0": mini(a["x0"], b["x0"]), "x1": maxi(a["x1"], b["x1"]), "y0": mini(a["y0"], b["y0"]),
		"y1": maxi(a["y1"], b["y1"]), "ids": ids, "area": a["area"] + b["area"]}


func reconcile_row(row: Array, want: int, mask: PackedByteArray, labels: PackedInt32Array, w: int, path: String, r: int) -> Array:
	# the generator often repeats a character ("C C"): drop near-identical neighbours first
	while row.size() > want:
		var best := -1; var bestsim := 0.70
		for k in row.size() - 1:
			var sim := similarity(labels, w, row[k], row[k + 1])
			if sim > bestsim:
				bestsim = sim; best = k
		if best < 0:
			break
		warnings.append("%s row %d: dropped a repeated glyph at position %d (similarity %.2f); check the preview" % [path, r + 1, best + 2, bestsim])
		row.remove_at(best + 1)
	# then drop specks far smaller than the rest
	if row.size() > want:
		var med := median(row.map(func(g): return g["area"]))
		row = row.filter(func(g): return g["area"] > med * 0.08) if row.filter(func(g): return g["area"] > med * 0.08).size() >= want else row
	# merge the closest pair while too many
	while row.size() > want:
		var bi := 0; var bg := 1 << 30
		for k in row.size() - 1:
			var gap: int = row[k + 1]["x0"] - row[k]["x1"]
			if gap < bg:
				bg = gap; bi = k
		row[bi] = merge_c(row[bi], row[bi + 1]); row.remove_at(bi + 1)
	# split touching glyphs at their thinnest column while too few
	while row.size() < want and row.size() > 0:
		var widths: Array = row.map(func(g): return g["x1"] - g["x0"])
		var wi := 0
		for k in row.size():
			if widths[k] > widths[wi]:
				wi = k
		if widths[wi] < median(widths) * 1.45 and row.size() > 2:
			break
		var g: Dictionary = row[wi]
		var a: int = g["x0"]; var b: int = g["x1"]
		var cut := (a + b) / 2; var lo := 1 << 30
		for x in range(a + (b - a) / 5, b - (b - a) / 5):
			var c := 0
			for y in range(g["y0"], g["y1"]):
				if mask[y * w + x] == 1:
					c += 1
			if c < lo:
				lo = c; cut = x
		var left := g.duplicate(true); left["x1"] = cut; left["sx1"] = cut; left["area"] = g["area"] / 2
		var right := g.duplicate(true); right["x0"] = cut; right["sx0"] = cut; right["area"] = g["area"] / 2
		row[wi] = left; row.insert(wi + 1, right)
		warnings.append("%s row %d: split touching glyphs at x=%d; check the preview" % [path, r + 1, cut])
	return row


func similarity(labels: PackedInt32Array, w: int, a: Dictionary, b: Dictionary) -> float:
	# IoU of the two glyph shapes sampled on a 24x24 grid of their own boxes
	var n := 24
	var aw: int = a["x1"] - a["x0"]; var bw: int = b["x1"] - b["x0"]
	var ah: int = a["y1"] - a["y0"]; var bh: int = b["y1"] - b["y0"]
	if float(mini(aw, bw)) / float(maxi(aw, bw)) < 0.8 or float(mini(ah, bh)) / float(maxi(ah, bh)) < 0.8:
		return 0.0
	var inter := 0; var uni := 0
	for gy in n:
		for gx in n:
			var la := labels[(a["y0"] + ah * gy / n) * w + a["x0"] + aw * gx / n]
			var lb := labels[(b["y0"] + bh * gy / n) * w + b["x0"] + bw * gx / n]
			var va: bool = la >= 0 and a["ids"].has(la)
			var vb: bool = lb >= 0 and b["ids"].has(lb)
			if va or vb:
				uni += 1
				if va and vb:
					inter += 1
	return float(inter) / float(maxi(uni, 1))


# pieces of a neighbouring glyph that were cut off at the crop's left or right edge show up as small islands
# touching that edge; they widen the glyph and look like stray dots, so drop them
func remove_edge_slivers(img: Image, margin: int) -> void:
	var w := img.get_width(); var h := img.get_height()
	var lab := PackedInt32Array(); lab.resize(w * h); lab.fill(-1)
	var comps: Array = []
	var st := PackedInt32Array()
	for p0 in w * h:
		if lab[p0] >= 0 or img.get_pixel(p0 % w, p0 / w).a <= 0.2:
			continue
		var id := comps.size()
		var area := 0; var touches := false
		st.resize(0); st.append(p0); lab[p0] = id
		while st.size() > 0:
			var q := st[st.size() - 1]; st.resize(st.size() - 1)
			var qx := q % w; var qy := q / w
			area += 1
			if qx <= margin or qx >= w - 1 - margin:
				touches = true
			for dy in [-1, 0, 1]:
				for dx in [-1, 0, 1]:
					var nx: int = qx + dx; var ny: int = qy + dy
					if nx < 0 or ny < 0 or nx >= w or ny >= h:
						continue
					var nq := ny * w + nx
					if lab[nq] < 0 and img.get_pixel(nx, ny).a > 0.2:
						lab[nq] = id; st.append(nq)
		comps.append([area, touches])
	var amax := 0
	for c in comps:
		amax = maxi(amax, c[0])
	for p1 in w * h:
		var l := lab[p1]
		if l >= 0 and comps[l][1] and comps[l][0] < amax * 0.25:
			img.set_pixel(p1 % w, p1 / w, Color(0, 0, 0, 0))
	# faint pixels around a removed island go too
	for p2 in w * h:
		if lab[p2] < 0 and img.get_pixel(p2 % w, p2 / w).a > 0.0:
			var keep := false
			var px := p2 % w; var py := p2 / w
			for dy in range(-3, 4):
				for dx in range(-3, 4):
					var nx: int = px + dx; var ny: int = py + dy
					if nx >= 0 and ny >= 0 and nx < w and ny < h:
						var l2 := lab[ny * w + nx]
						if l2 >= 0 and not (comps[l2][1] and comps[l2][0] < amax * 0.25):
							keep = true
			if not keep:
				img.set_pixel(px, py, Color(0, 0, 0, 0))


func add_outline(src: Image, r: int) -> Image:
	var w := src.get_width() + r * 2
	var h := src.get_height() + r * 2
	var out := Image.create(w, h, false, Image.FORMAT_RGBA8)
	var sa := PackedFloat32Array(); sa.resize(w * h)
	for y in src.get_height():
		for x in src.get_width():
			sa[(y + r) * w + x + r] = src.get_pixel(x, y).a
	for y in h:
		for x in w:
			var m := 0.0
			for dy in range(-r, r + 1):
				var yy := y + dy
				if yy < 0 or yy >= h:
					continue
				for dx in range(-r, r + 1):
					var xx := x + dx
					if xx < 0 or xx >= w or dx * dx + dy * dy > r * r + r:
						continue
					m = maxf(m, sa[yy * w + xx])
			if m > 0.0:
				var c := outline_color
				c.a = m
				var sx := x - r; var sy := y - r
				if sx >= 0 and sy >= 0 and sx < src.get_width() and sy < src.get_height():
					var f := src.get_pixel(sx, sy)
					c = Color(lerpf(c.r, f.r, f.a), lerpf(c.g, f.g, f.a), lerpf(c.b, f.b, f.a), maxf(m, f.a))
				out.set_pixel(x, y, c)
	return out


func kern_profile(g: Dictionary, ascent: int, slices: int, right: bool) -> PackedFloat32Array:
	var img: Image = g["img"]
	var prof := PackedFloat32Array(); prof.resize(slices)
	var top := -int(cap * 1.15)
	var span := int(cap * 1.35)
	for s in slices:
		prof[s] = -1.0
		var ya: int = top + span * s / slices - int(g["yoff"])
		var yb: int = top + span * (s + 1) / slices - int(g["yoff"])
		for y in range(maxi(ya, 0), mini(yb, img.get_height())):
			if right:
				for x in range(img.get_width() - 1, -1, -1):
					if img.get_pixel(x, y).a > 0.35:
						prof[s] = maxf(prof[s], float(x + 1)); break
			else:
				for x in img.get_width():
					if img.get_pixel(x, y).a > 0.35:
						prof[s] = float(x) if prof[s] < 0 else minf(prof[s], float(x)); break
	return prof


func write_font() -> void:
	var track := int(round(cap * tracking))
	var ascent := int(round(cap * 1.3)) + outline
	var line_h := int(round(cap * 1.75)) + outline * 2
	# lowercase falls back to uppercase when missing
	var ids: Dictionary = {}
	for cp in glyphs.keys():
		ids[cp] = cp
	for c in range(97, 123):
		if not glyphs.has(c) and glyphs.has(c - 32):
			ids[c] = c - 32
	# shelf-pack the atlas
	var atlas_w := 1024 if cap <= 64 else 2048
	var xs := 1; var ys := 1; var shelf := 0
	var place: Dictionary = {}
	var keys := glyphs.keys()
	keys.sort()
	for cp in keys:
		var im: Image = glyphs[cp]["img"]
		if xs + im.get_width() + 1 > atlas_w:
			xs = 1; ys += shelf + 2; shelf = 0
		place[cp] = Vector2i(xs, ys)
		xs += im.get_width() + 2
		shelf = maxi(shelf, im.get_height())
	var atlas_h := ys + shelf + 2
	var atlas := Image.create(atlas_w, atlas_h, false, Image.FORMAT_RGBA8)
	for cp in keys:
		var im2: Image = glyphs[cp]["img"]
		atlas.blit_rect(im2, Rect2i(0, 0, im2.get_width(), im2.get_height()), place[cp])
	var base_name := out_path.get_file()
	DirAccess.make_dir_recursive_absolute(out_path.get_base_dir())
	atlas.save_png(out_path + ".png")
	# kerning from glyph profiles: close up open pairs such as AV, LT, To
	var slices := 10
	var lp: Dictionary = {}; var rp: Dictionary = {}
	for cp in keys:
		lp[cp] = kern_profile(glyphs[cp], ascent, slices, false)
		rp[cp] = kern_profile(glyphs[cp], ascent, slices, true)
	var kerns: Array = []
	for a in keys:
		for b in keys:
			var wa: int = glyphs[a]["ir"]
			var lb0: int = glyphs[b]["il"]
			var mn := 1e9
			for s in slices:
				if rp[a][s] < 0:
					continue
				for d in [-1, 0, 1]:
					var t: int = s + d
					if t < 0 or t >= slices or lp[b][t] < 0:
						continue
					mn = minf(mn, (wa - rp[a][s]) + (lp[b][t] - lb0))
			if mn >= 1e8:
				continue
			var excess := mn - cap * 0.04
			if excess > cap * 0.05:
				var k := -int(round(minf(excess * 0.8, cap * 0.4)))
				if k != 0:
					kerns.append([a, b, k])
	var lines: PackedStringArray = []
	var size := int(round(cap / 0.7))
	lines.append('info face="%s" size=%d bold=0 italic=0 charset="" unicode=1 stretchH=100 smooth=%d aa=1 padding=0,0,0,0 spacing=1,1' % [base_name, size, 0 if pixel else 1])
	lines.append("common lineHeight=%d base=%d scaleW=%d scaleH=%d pages=1 packed=0" % [line_h, ascent, atlas_w, atlas_h])
	lines.append('page id=0 file="%s.png"' % base_name)
	var all_ids := ids.keys()
	all_ids.sort()
	lines.append("chars count=%d" % (all_ids.size() + 1))
	lines.append("char id=32 x=0 y=0 width=0 height=0 xoffset=0 yoffset=0 xadvance=%d page=0 chnl=15" % space_adv())
	for cid in all_ids:
		var src: int = ids[cid]
		var im3: Image = glyphs[src]["img"]
		var pos: Vector2i = place[src]
		lines.append("char id=%d x=%d y=%d width=%d height=%d xoffset=%d yoffset=%d xadvance=%d page=0 chnl=15" % [cid, pos.x, pos.y, im3.get_width(), im3.get_height(), -int(glyphs[src]["il"]), ascent + glyphs[src]["yoff"], int(glyphs[src]["ir"]) - int(glyphs[src]["il"]) + track])
	var kl: PackedStringArray = []
	for kp in kerns:
		for ca in all_ids:
			if ids[ca] != kp[0]:
				continue
			for cb in all_ids:
				if ids[cb] == kp[1]:
					kl.append("kerning first=%d second=%d amount=%d" % [ca, cb, kp[2]])
	lines.append("kernings count=%d" % kl.size())
	lines.append_array(kl)
	var f := FileAccess.open(out_path + ".fnt", FileAccess.WRITE)
	f.store_string("\n".join(lines) + "\n")
	f.close()
	write_preview(ids, track, ascent, line_h, kerns)
	print("wrote %s.fnt + .png: %d glyphs, %d kerning pairs, native size %d (use this font_size, or an integer multiple for pixel fonts), line height %d" % [out_path, glyphs.size(), kl.size(), size, line_h])


func write_preview(ids: Dictionary, track: int, ascent: int, line_h: int, kerns: Array) -> void:
	var kd: Dictionary = {}
	for kp in kerns:
		kd[Vector2i(kp[0], kp[1])] = kp[2]
	var lines_cp: Array = []
	for row in order:
		lines_cp.append(row)
	var text_lines := samples.duplicate()
	if text_lines.is_empty():
		text_lines = PackedStringArray(["THE QUICK BROWN FOX", "JUMPS OVER 1234567890", "AVATAR LT TOWER WAVE"])
	for t in text_lines:
		var row2: Array = []
		for ch in t:
			row2.append(ch.unicode_at(0))
		lines_cp.append(row2)
	var width := 64
	for row3 in lines_cp:
		var x := 0
		for cp in row3:
			x += advance(cp, ids, track) + track * (3 if lines_cp.find(row3) < order.size() else 0)
		width = maxi(width, x + 64)
	var height := line_h * lines_cp.size() + 64
	var img := Image.create(width, height, false, Image.FORMAT_RGBA8)
	img.fill(Color(0.16, 0.17, 0.2))
	for y in range(height / 2, height):
		for x in width:
			img.set_pixel(x, y, Color(0.55, 0.55, 0.58))
	var pen_y := 32
	for li in lines_cp.size():
		var pen_x := 32
		var prev := -1
		for cp in lines_cp[li]:
			if prev >= 0 and kd.has(Vector2i(ids.get(prev, prev), ids.get(cp, cp))) and li >= order.size():
				pen_x += kd[Vector2i(ids.get(prev, prev), ids.get(cp, cp))]
			if ids.has(cp):
				var g: Dictionary = glyphs[ids[cp]]
				var gi: Image = g["img"]
				img.blend_rect(gi, Rect2i(0, 0, gi.get_width(), gi.get_height()), Vector2i(pen_x - int(g["il"]), pen_y + ascent + g["yoff"]))
			elif cp != 32:
				var wmsg := "sample uses '%s' which the font lacks (add it to a sheet or set an installed font as fallback)" % String.chr(cp)
				if not warnings.has(wmsg):
					warnings.append(wmsg)
			pen_x += advance(cp, ids, track) + (track * 3 if li < order.size() else 0)
			prev = cp
		pen_y += line_h
	img.save_png(out_path + "_preview.png")


# word spaces must read clearly wider than letter gaps, also at small pixel sizes with a baked outline
func space_adv() -> int:
	return maxi(3, int(round(cap * 0.5))) + outline * 2


func advance(cp: int, ids: Dictionary, track: int) -> int:
	if cp == 32 or not ids.has(cp):
		return space_adv()
	return int(glyphs[ids[cp]]["ir"]) - int(glyphs[ids[cp]]["il"]) + track

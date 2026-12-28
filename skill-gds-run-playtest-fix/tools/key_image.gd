# Reference helper: cuts a generated image (logo, UI frame, icon) out of its flat background and prepares it for Godot.
# Run from your scratch area, never inside game/:
#   godot --headless -s key_image.gd -- --in logo.png --out work/ui/logo_keyed.png --mode logo --width 640
#   godot --headless -s key_image.gd -- --in frame.png --out work/ui/panel.png --mode frame --border 14
# logo  : every pixel near the background colour becomes transparent (letter counters too), cropped, resized to --width;
#         also writes <out>_check.png: the logo on dark and light, and (with --backdrop <gameplay image>) at its
#         title position over the dimmed backdrop. Open it: every letter must read and the logo must hold the frame.
# frame : only background connected to the image edge is removed (the panel interior stays), cropped, the border
#         thickness and ornament size are measured, the image is scaled so the border is about --border px, and the
#         9-slice margins to use (NinePatchRect patch_margin_* or StyleBoxTexture texture_margin_*) are printed.
# icons: a generated sheet of separate icons is keyed, split into one PNG per icon (reading order, left to right,
#         top to bottom), each fitted into a --size x --size square: --mode icons --size 32 --names heart,coin,key
#         writes <out>_heart.png, <out>_coin.png ... (or <out>_01.png ...) and <out>_icons_preview.png.
# Options: --bg RRGGBB (default: median of the image border), --tol 0.18 (distance to start keeping pixels),
#          --soft 0.12 (width of the soft edge), --pixel (nearest-neighbour resize for pixel art).
extends SceneTree

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--help") or args.has("-h"):
		print("usage: --in img --out out.png [--mode logo|frame|icons] [--width N (logo)] [--border N (frame)] [--size N --names a,b,c (icons)] [--backdrop img (logo check)] [--bg RRGGBB] [--tol 0.18] [--soft 0.12] [--pixel]"); quit(0); return
	var opt := {"in": "", "out": "", "mode": "logo", "width": "0", "border": "12", "bg": "", "tol": "0.18", "soft": "0.12", "pixel": "0", "size": "32", "names": "", "backdrop": "", "screen": "960"}
	var i := 0
	while i < args.size():
		var k: String = args[i].trim_prefix("--")
		if k == "pixel":
			opt["pixel"] = "1"
		elif i + 1 < args.size():
			opt[k] = args[i + 1]; i += 1
		i += 1
	if opt["in"] == "" or opt["out"] == "":
		print("usage: --in img --out out.png [--mode logo|frame] [--width N | --border N]"); quit(1); return
	var bytes := FileAccess.get_file_as_bytes(opt["in"])
	var img := Image.new()
	if bytes.size() > 3 and bytes[0] == 0xFF and bytes[1] == 0xD8:
		img.load_jpg_from_buffer(bytes)
	elif bytes.size() > 12 and bytes[8] == 0x57:
		img.load_webp_from_buffer(bytes)
	else:
		img.load_png_from_buffer(bytes)
	if img.is_empty():
		print("ERROR: cannot read ", opt["in"]); quit(1); return
	img.convert(Image.FORMAT_RGBA8)
	var w := img.get_width(); var h := img.get_height()
	var bg := Color.html(opt["bg"]) if opt["bg"] != "" else border_median(img)
	var tol := float(opt["tol"]); var soft := float(opt["soft"])
	var dist := PackedFloat32Array(); dist.resize(w * h)
	for y in h:
		for x in w:
			var c := img.get_pixel(x, y)
			dist[y * w + x] = Vector3(c.r - bg.r, c.g - bg.g, c.b - bg.b).length() / 1.732
	var remove := PackedByteArray(); remove.resize(w * h)
	if opt["mode"] == "frame":
		# flood fill from the edges through background-like pixels
		var stack := PackedInt32Array()
		for x in w:
			stack.append(x); stack.append((h - 1) * w + x)
		for y in h:
			stack.append(y * w); stack.append(y * w + w - 1)
		while stack.size() > 0:
			var p := stack[stack.size() - 1]; stack.resize(stack.size() - 1)
			if remove[p] == 1 or dist[p] > tol + soft:
				continue
			remove[p] = 1
			var px := p % w
			if px > 0: stack.append(p - 1)
			if px < w - 1: stack.append(p + 1)
			if p >= w: stack.append(p - w)
			if p < w * (h - 1): stack.append(p + w)
	else:
		for p in w * h:
			remove[p] = 1 if dist[p] <= tol + soft else 0
	var out := Image.create(w, h, false, Image.FORMAT_RGBA8)
	for y in h:
		for x in w:
			var p2 := y * w + x
			var c2 := img.get_pixel(x, y)
			var a := 1.0
			if remove[p2] == 1:
				a = clampf((dist[p2] - tol) / soft, 0.0, 1.0)
				if a <= 0.0:
					continue
				c2 = Color(clampf((c2.r - bg.r * (1.0 - a)) / a, 0, 1), clampf((c2.g - bg.g * (1.0 - a)) / a, 0, 1), clampf((c2.b - bg.b * (1.0 - a)) / a, 0, 1))
			c2.a = a
			out.set_pixel(x, y, c2)
	if opt["mode"] == "icons":
		split_icons(out, opt)
		quit(0); return
	var used := out.get_used_rect()
	if used.size.x <= 0:
		print("ERROR: everything was keyed out; pass --bg or lower --tol"); quit(1); return
	out = out.get_region(used)
	out.fix_alpha_edges()
	var interp := Image.INTERPOLATE_NEAREST if opt["pixel"] == "1" else Image.INTERPOLATE_LANCZOS
	if opt["mode"] == "frame":
		var m := measure_margins(out)
		var target := float(opt["border"])
		var s := target / maxf(1.0, m[4])
		var nw := int(round(out.get_width() * s)); var nh := int(round(out.get_height() * s))
		if opt["pixel"] == "1":
			out = snap_pixels(out, nw, nh)
		else:
			out.resize(nw, nh, interp)
		var ml := int(ceil(m[0] * s)) + 1; var mt := int(ceil(m[1] * s)) + 1
		var mr := int(ceil(m[2] * s)) + 1; var mb := int(ceil(m[3] * s)) + 1
		out.save_png(opt["out"])
		print("wrote %s %dx%d (background %s). 9-slice margins: left %d top %d right %d bottom %d. Border ~%d px. Put content inside those margins (StyleBoxTexture content margins = these plus your padding)." % [opt["out"], nw, nh, bg.to_html(false), ml, mt, mr, mb, int(target)])
		var prev := preview_9slice(out, ml, mt, mr, mb)
		prev.save_png(opt["out"].get_basename() + "_9slice_preview.png")
		print("preview of the frame stretched to three sizes: ", opt["out"].get_basename() + "_9slice_preview.png")
	else:
		var tw := int(opt["width"])
		if tw > 0:
			var th := int(round(out.get_height() * float(tw) / out.get_width()))
			if opt["pixel"] == "1":
				out = snap_pixels(out, tw, th)
			else:
				out.resize(tw, th, interp)
		out.save_png(opt["out"])
		print("wrote %s %dx%d (background %s)" % [opt["out"], out.get_width(), out.get_height(), bg.to_html(false)])
		var chk := logo_check(out, opt.get("backdrop", ""), int(opt.get("screen", "960")))
		chk.save_png(opt["out"].get_basename() + "_check.png")
		print("check image (logo on dark, on light, and in title position over the backdrop if given): ", opt["out"].get_basename() + "_check.png")
	quit(0)


# the logo on a dark and a light swatch, plus (with --backdrop) composed at its title position: centred, centre at
# 38% of the height, 55% of the screen width, over the backdrop dimmed by 30%
func logo_check(logo: Image, backdrop: String, screen_w: int) -> Image:
	var sw := screen_w; var sh := screen_w * 9 / 16
	var lw := int(sw * 0.55); var lh := maxi(1, int(round(logo.get_height() * float(lw) / logo.get_width())))
	var l2 := logo.duplicate() as Image
	l2.resize(lw, lh, Image.INTERPOLATE_LANCZOS)
	var sw_h := lh + 40
	var out := Image.create(sw, sw_h * 2 + (sh if backdrop != "" else 0), false, Image.FORMAT_RGBA8)
	out.fill_rect(Rect2i(0, 0, sw, sw_h), Color(0.08, 0.08, 0.1))
	out.fill_rect(Rect2i(0, sw_h, sw, sw_h), Color(0.9, 0.9, 0.88))
	out.blend_rect(l2, Rect2i(0, 0, lw, lh), Vector2i((sw - lw) / 2, 20))
	out.blend_rect(l2, Rect2i(0, 0, lw, lh), Vector2i((sw - lw) / 2, sw_h + 20))
	if backdrop != "":
		var bytes := FileAccess.get_file_as_bytes(backdrop)
		var b := Image.new()
		if bytes.size() > 3 and bytes[0] == 0xFF and bytes[1] == 0xD8:
			b.load_jpg_from_buffer(bytes)
		else:
			b.load_png_from_buffer(bytes)
		if not b.is_empty():
			b.convert(Image.FORMAT_RGBA8)
			# cover-fit the backdrop
			var sc := maxf(float(sw) / b.get_width(), float(sh) / b.get_height())
			b.resize(int(ceil(b.get_width() * sc)), int(ceil(b.get_height() * sc)), Image.INTERPOLATE_BILINEAR)
			b = b.get_region(Rect2i((b.get_width() - sw) / 2, (b.get_height() - sh) / 2, sw, sh))
			var dim := Image.create(sw, sh, false, Image.FORMAT_RGBA8)
			dim.fill(Color(0, 0, 0, 0.3))
			b.blend_rect(dim, Rect2i(0, 0, sw, sh), Vector2i.ZERO)
			b.blend_rect(l2, Rect2i(0, 0, lw, lh), Vector2i((sw - lw) / 2, int(sh * 0.38) - lh / 2))
			out.blit_rect(b, Rect2i(0, 0, sw, sh), Vector2i(0, sw_h * 2))
	return out


func split_icons(img: Image, opt: Dictionary) -> void:
	var w := img.get_width(); var h := img.get_height()
	var lab := PackedInt32Array(); lab.resize(w * h); lab.fill(-1)
	var boxes: Array = []
	var st := PackedInt32Array()
	for p0 in w * h:
		if lab[p0] >= 0 or img.get_pixel(p0 % w, p0 / w).a < 0.3:
			continue
		var b := Rect2i(p0 % w, p0 / w, 1, 1); var area := 0
		st.resize(0); st.append(p0); lab[p0] = boxes.size()
		while st.size() > 0:
			var q := st[st.size() - 1]; st.resize(st.size() - 1)
			var qx := q % w; var qy := q / w
			area += 1; b = b.expand(Vector2i(qx, qy))
			for d in [-1, 1, -w, w]:
				var nq: int = q + d
				if nq < 0 or nq >= w * h or (d == -1 and qx == 0) or (d == 1 and qx == w - 1):
					continue
				if lab[nq] < 0 and img.get_pixel(nq % w, nq / w).a >= 0.3:
					lab[nq] = boxes.size(); st.append(nq)
		boxes.append([b.grow_individual(0, 0, 1, 1), area])
	var amax := 0
	for bx in boxes:
		amax = maxi(amax, bx[1])
	var rects: Array = []
	for bx in boxes:
		if bx[1] >= amax * 0.01:
			rects.append(bx[0])
	# merge pieces that are close together into one icon
	var gap := int(mini(w, h) * 0.02)
	var merged := true
	while merged:
		merged = false
		for i in rects.size():
			for j in range(i + 1, rects.size()):
				if (rects[i] as Rect2i).grow(gap).intersects(rects[j]):
					rects[i] = (rects[i] as Rect2i).merge(rects[j]); rects.remove_at(j); merged = true
					break
			if merged:
				break
	# reading order: rows by vertical centre, then left to right
	rects.sort_custom(func(a, b): return a.get_center().y < b.get_center().y)
	var rows: Array = []
	for r in rects:
		if rows.is_empty() or r.get_center().y - rows[-1][0].get_center().y > rows[-1][0].size.y * 0.6:
			rows.append([r])
		else:
			rows[-1].append(r)
	var ordered: Array = []
	for row in rows:
		row.sort_custom(func(a, b): return a.position.x < b.position.x)
		ordered.append_array(row)
	var names: PackedStringArray = opt["names"].split(",", false) if opt["names"] != "" else PackedStringArray()
	var sz := int(opt["size"])
	var prev := Image.create(maxi(1, ordered.size()) * (sz + 8) + 8, sz + 16, false, Image.FORMAT_RGBA8)
	prev.fill(Color(0.3, 0.3, 0.32))
	var base: String = opt["out"].get_basename()
	for k in ordered.size():
		var r: Rect2i = ordered[k]
		var icon := img.get_region(r)
		var s2 := float(sz) / maxi(r.size.x, r.size.y)
		var nw := maxi(1, int(round(r.size.x * s2))); var nh := maxi(1, int(round(r.size.y * s2)))
		if opt["pixel"] == "1":
			icon = snap_pixels(icon, nw, nh)
		else:
			icon.resize(nw, nh, Image.INTERPOLATE_LANCZOS)
		var sq := Image.create(sz, sz, false, Image.FORMAT_RGBA8)
		sq.blit_rect(icon, Rect2i(0, 0, nw, nh), Vector2i((sz - nw) / 2, (sz - nh) / 2))
		var nm: String = names[k] if k < names.size() else "%02d" % (k + 1)
		sq.save_png("%s_%s.png" % [base, nm])
		prev.blend_rect(sq, Rect2i(0, 0, sz, sz), Vector2i(8 + k * (sz + 8), 8))
	prev.save_png(base + "_icons_preview.png")
	print("wrote %d icons as %s_<name>.png (%dx%d) and %s_icons_preview.png" % [ordered.size(), base, sz, sz, base])
	if names.size() > 0 and names.size() != ordered.size():
		print("WARN: found %d icons but %d names; open the preview and fix --names or regenerate with more space between icons" % [ordered.size(), names.size()])


# pixel art: average down by halves, snap to the exact size, make alpha binary
func snap_pixels(img: Image, w: int, h: int) -> Image:
	while img.get_width() >= w * 2 and img.get_height() >= h * 2:
		img.shrink_x2()
	img.resize(w, h, Image.INTERPOLATE_BILINEAR)
	for y in h:
		for x in w:
			var c := img.get_pixel(x, y)
			img.set_pixel(x, y, Color(c.r, c.g, c.b, 1.0) if c.a >= 0.45 else Color(0, 0, 0, 0))
	return img


func border_median(img: Image) -> Color:
	var cols: Array = []
	var w := img.get_width(); var h := img.get_height()
	for x in range(0, w, 4):
		cols.append(img.get_pixel(x, 2)); cols.append(img.get_pixel(x, h - 3))
	for y in range(0, h, 4):
		cols.append(img.get_pixel(2, y)); cols.append(img.get_pixel(w - 3, y))
	var r: Array = cols.map(func(c): return c.r); r.sort()
	var g: Array = cols.map(func(c): return c.g); g.sort()
	var b: Array = cols.map(func(c): return c.b); b.sort()
	return Color(r[r.size() / 2], g[g.size() / 2], b[b.size() / 2])


func cdiff(a: Color, b: Color) -> float:
	return absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b) + absf(a.a - b.a)


# returns [left, top, right, bottom, border_thickness] in source pixels
func measure_margins(img: Image) -> Array:
	var w := img.get_width(); var h := img.get_height()
	# interior reference: mean and spread of the central region
	var acc := Vector4.ZERO; var n := 0
	var samples: Array = []
	for y in range(h * 3 / 8, h * 5 / 8, 3):
		for x in range(w * 3 / 8, w * 5 / 8, 3):
			var c := img.get_pixel(x, y)
			samples.append(c); acc += Vector4(c.r, c.g, c.b, c.a); n += 1
	var mean := acc / maxf(1.0, n)
	var center := Color(mean.x, mean.y, mean.z, mean.w)
	var spread := 0.0
	for c in samples:
		spread += cdiff(c, center)
	spread /= maxf(1.0, samples.size())
	var tol := spread * 2.5 + 0.12
	var th := []
	for dir in [[0, 1, 0], [1, 0, 1], [2, -1, 0], [3, 0, -1]]:
		var best := 0
		# several scan lines; take the deepest border found
		for line in [0.3, 0.5, 0.7]:
			var x: int = 0; var y: int = 0
			match dir[0]:
				0: x = 0; y = int(h * line)
				1: x = int(w * line); y = 0
				2: x = w - 1; y = int(h * line)
				3: x = int(w * line); y = h - 1
			var dx: int = [1, 0, -1, 0][dir[0]]; var dy: int = [0, 1, 0, -1][dir[0]]
			var k := 0; var run := 0
			while x >= 0 and y >= 0 and x < w and y < h and k < mini(w, h) / 3:
				if cdiff(img.get_pixel(x, y), center) < tol:
					run += 1
					if run >= 5:
						break
				else:
					run = 0
				x += dx; y += dy; k += 1
			best = maxi(best, k - run + 1)
		th.append(maxi(2, best))
	var ml := corner_extent(img, th[1], true, false)
	var mr := corner_extent(img, th[1], true, true)
	var mt := corner_extent(img, th[0], false, false)
	var mb := corner_extent(img, th[0], false, true)
	var thick := float(th[0] + th[1] + th[2] + th[3]) / 4.0
	return [clampi(maxi(ml, th[0]), 2, w * 2 / 5), clampi(maxi(mt, th[1]), 2, h * 2 / 5), clampi(maxi(mr, th[2]), 2, w * 2 / 5), clampi(maxi(mb, th[3]), 2, h * 2 / 5), thick]


# along the top (or left) border strip, ornaments end where the strip starts to look like its own middle section
func corner_extent(img: Image, strip: int, horizontal: bool, from_end: bool) -> int:
	var w := img.get_width(); var h := img.get_height()
	var length := w if horizontal else h
	var refs: Array = []
	for r in range(length * 2 / 5, length * 3 / 5, maxi(1, length / 60)):
		var col: Array = []
		for k in range(0, strip, maxi(1, strip / 12)):
			col.append(img.get_pixel(r, k) if horizontal else img.get_pixel(k, r))
		refs.append(col)
	var run := 0
	for nn in range(0, length * 2 / 5):
		var pos := length - 1 - nn if from_end else nn
		var bestd := 1e9
		for col in refs:
			var d := 0.0; var idx := 0
			for k in range(0, strip, maxi(1, strip / 12)):
				var c := img.get_pixel(pos, k) if horizontal else img.get_pixel(k, pos)
				d += cdiff(c, col[idx]); idx += 1
			bestd = minf(bestd, d / maxf(1.0, idx))
		if bestd < 0.18:
			run += 1
			if run >= 4:
				return nn - run + 1
		else:
			run = 0
	return length * 2 / 5


func preview_9slice(src: Image, ml: int, mt: int, mr: int, mb: int) -> Image:
	var sizes := [Vector2i(src.get_width() * 2, src.get_height() / 2 + mt + mb), Vector2i(maxi(ml + mr + 8, src.get_width() / 2), src.get_height()), Vector2i(src.get_width() * 3 / 2, src.get_height() * 3 / 2)]
	var W := 0; var H := 0
	for s in sizes:
		W += s.x + 16; H = maxi(H, s.y + 16)
	var out := Image.create(W, H, false, Image.FORMAT_RGBA8)
	out.fill(Color(0.3, 0.3, 0.32))
	var ox := 8
	for s in sizes:
		var part := nine(src, s, ml, mt, mr, mb)
		out.blend_rect(part, Rect2i(Vector2i.ZERO, s), Vector2i(ox, 8))
		ox += s.x + 16
	return out


func nine(src: Image, size: Vector2i, ml: int, mt: int, mr: int, mb: int) -> Image:
	var out := Image.create(size.x, size.y, false, Image.FORMAT_RGBA8)
	var sw := src.get_width(); var sh := src.get_height()
	var xs := [0, ml, sw - mr, sw]; var ys := [0, mt, sh - mb, sh]
	var xd := [0, ml, size.x - mr, size.x]; var yd := [0, mt, size.y - mb, size.y]
	for iy in 3:
		for ix in 3:
			var sr := Rect2i(xs[ix], ys[iy], xs[ix + 1] - xs[ix], ys[iy + 1] - ys[iy])
			var dr := Vector2i(xd[ix + 1] - xd[ix], yd[iy + 1] - yd[iy])
			if sr.size.x <= 0 or sr.size.y <= 0 or dr.x <= 0 or dr.y <= 0:
				continue
			var piece := src.get_region(sr)
			piece.resize(dr.x, dr.y, Image.INTERPOLATE_BILINEAR)
			out.blit_rect(piece, Rect2i(Vector2i.ZERO, dr), Vector2i(xd[ix], yd[iy]))
	return out

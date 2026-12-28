extends SceneTree
## 2D art post-processing toolkit (reference source; run it, do not copy it into the game).
## Run headless, outside game/, from anywhere:
##   godot --headless --script <path>/art_tools.gd -- <command> [options] [files]
## Every command prints a short report (and WARN lines) and writes preview images you should open; previews go to
## --previews DIR (default work/art/previews relative to the current directory), never next to game assets.
##
## Commands
##   sheet   Generated pose sheet(s) on a flat key color -> registered animation frames.
##           sheet --out DIR --height PX [--pixel] [--palette PAL.png] [--colors N] [--anchor centroid|bbox]
##                 [--count anim=N,...] [--flip anim:i,...] [--drop anim:i,...] [--fps anim=N,...]
##                 anim1=sheet1.png anim2=sheet2.png ...
##           --halo also strips a pale paper patch or key-tinted wash that painterly styles paint around the subject.
##           The first anim listed sets the scale (its median frame height becomes PX); other sheets are matched
##           to it by silhouette area, so every frame of one character shares one scale, one canvas, one
##           bottom-center pivot. Writes DIR/<anim>_<i>.png; previews <name>_strip.png, <name>_onion.png, <name>_report.json.
##   cutout  Sheet of separate objects (props, pickups, icons, gates, tiles pieces) -> one PNG per object.
##           cutout --out DIR --names a,b,c [--height PX | --heights a=PX,b=PX | --scale S] [--pixel] [--palette PAL]
##                 [--grid CxR] sheet.png     (--grid: cut an even grid instead of finding silhouettes)
##   seamless  Surface or strip -> a tile that wraps without a seam, plus a 3x3 (or 3x1 / 1x3) preview.
##           seamless --out tile.png --size WxH [--mode xy|x|y] [--crop 0.06] [--blend 0.18] [--flatten 0.8]
##                 [--key] [--pixel] [--palette PAL] source.png
##           --key removes the flat key color around a strip (mid/near parallax layers, platform top strips) and crops
##           to it. --size 256x0 keeps the aspect ratio (height follows the width), 0x256 the reverse.
##   resize  Any image -> exact size (backgrounds, logos) at the game's density: [--pixel] [--palette PAL] [--key]
##           resize --out out.png --size WxH [--fit cover|contain|stretch] src.png
##   palette Build one shared palette from images (and optional hex colors): palette --out pal.png --colors 32
##                 [--hex 0b1020,33f0ff,...] img1 img2 ...
##   contact Line up assets at game scale on the real ground/background to check cohesion and motion.
##           contact --out c.png [--zoom 2] [--bg bg.png] [--ground tile.png] [--ground-h PX] [--size WxH]
##                 file.png ... [anim:DIR/run_]   (anim:prefix lays out that animation's frames as a walk-past)
##   pose    Side-view mannequin pose guides to pass as image references, so the generator copies real key poses
##           instead of inventing a walk from prose: pose --out DIR [--anims walk,run,idle,jump,attack,hurt]
##           [--build normal|chibi|beast] [--facing right|left]. For each anim writes DIR/<anim>_guide.png (neutral
##           mannequin, far limbs darker) and DIR/<anim>_control.png (same poses, far-side limbs red, near-side blue).
##   outline Add an outline of one colour around sprites, in place (frames keep one shared canvas; the canvas grows
##           left, right and up, feet stay on the bottom row): outline --color 1a1420 [--width 1] DIR_or_files...
##           Use a value opposite to the backgrounds (dark outline on light/mid scenes, light rim on dark scenes).
##   readability  Figure-ground check at a small size: actors composited at game scale over the stage background
##           (and ground), measured in value (luminance), plus a grayscale thumbnail to open.
##           readability --out r.png (--bg far.png [--layers mid.png,near.png] [--ground fill.png --ground-h PX]
##                 | --floor floor.png) [--base 960x540] actor.png ...   (--base = the game's base canvas; actor
##                 files at their delivered size). Per actor: edge value contrast (>= 0.12) and contrast vs. the
##                 clutter behind it (>= 1.5 for an actor an eighth of the screen tall; smaller actors need more);
##                 either failing is a FAIL. Typical (median) placement counts; the worst spot is printed.
##   board   One review image of a whole delivery folder: every character's frames in rows, every tile repeated 2x2,
##           every wide layer repeated 2x1, every other sprite in a row. board --out review.png [--zoom 3] DIR

var opts: Dictionary = {}
var files: PackedStringArray = []
var warnings: PackedStringArray = []

# ---------------------------------------------------------------- entry

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.is_empty():
		print("usage: art_tools.gd -- <sheet|cutout|seamless|resize|palette|contact> [options] files")
		quit(2)
		return
	var cmd: String = args[0]
	var i := 1
	while i < args.size():
		var a: String = args[i]
		if a.begins_with("--"):
			var k := a.substr(2)
			if k.contains("="):
				opts[k.get_slice("=", 0)] = k.substr(k.find("=") + 1)
			elif i + 1 < args.size() and not args[i + 1].begins_with("--") and not _is_flag(k):
				opts[k] = args[i + 1]
				i += 1
			else:
				opts[k] = "1"
		else:
			files.append(a)
		i += 1
	var t0 := Time.get_ticks_msec()
	var ok := true
	match cmd:
		"sheet": ok = cmd_sheet()
		"cutout": ok = cmd_cutout()
		"seamless": ok = cmd_seamless()
		"resize": ok = cmd_resize()
		"palette": ok = cmd_palette()
		"contact": ok = cmd_contact()
		"board": ok = cmd_board()
		"pose": ok = cmd_pose()
		"outline": ok = cmd_outline()
		"readability": ok = cmd_readability()
		_:
			print("unknown command ", cmd)
			ok = false
	for w in warnings:
		print("WARN ", w)
	print("done in %.1f s" % ((Time.get_ticks_msec() - t0) / 1000.0))
	quit(0 if ok else 1)

func _is_flag(k: String) -> bool:
	return k in ["pixel", "key", "help", "debug", "halo"]

## Previews never go into game/: they land in --previews DIR (default work/art/previews under the current dir).
func preview_path(name: String) -> String:
	var d := opt("previews", "work/art/previews")
	DirAccess.make_dir_recursive_absolute(d)
	return d.path_join(name)

func opt(k: String, d: String = "") -> String:
	return String(opts.get(k, d))

func optf(k: String, d: float) -> float:
	return float(opts.get(k, str(d)))

func parse_size(s: String) -> Vector2i:
	var p := s.to_lower().split("x")
	return Vector2i(int(p[0]), int(p[1]))

func parse_map(s: String) -> Dictionary:
	var d := {}
	if s == "":
		return d
	for part in s.split(","):
		if part.contains("="):
			d[part.get_slice("=", 0)] = part.get_slice("=", 1)
	return d

# ---------------------------------------------------------------- image io

## Generated files may be JPEG bytes under a .png name: load by magic bytes.
func load_any(path: String) -> Image:
	var bytes := FileAccess.get_file_as_bytes(path)
	var img := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	if bytes.size() > 3 and bytes[0] == 0xFF and bytes[1] == 0xD8:
		err = img.load_jpg_from_buffer(bytes)
	elif bytes.size() > 3 and bytes[0] == 0x89 and bytes[1] == 0x50:
		err = img.load_png_from_buffer(bytes)
	elif bytes.size() > 12 and bytes[8] == 0x57 and bytes[9] == 0x45:
		err = img.load_webp_from_buffer(bytes)
	if err != OK:
		push_error("cannot load " + path)
		return null
	img.convert(Image.FORMAT_RGBA8)
	return img

func save(img: Image, path: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	img.save_png(path)

# ---------------------------------------------------------------- keying

## Median of the border pixels = the background key color the generator actually painted.
func border_key(img: Image) -> Color:
	var w := img.get_width()
	var h := img.get_height()
	var rs: Array[float] = []
	var gs: Array[float] = []
	var bs: Array[float] = []
	var step := maxi(1, (w + h) / 400)
	for x in range(0, w, step):
		for y in [1, h - 2]:
			var c := img.get_pixel(x, y)
			rs.append(c.r); gs.append(c.g); bs.append(c.b)
	for y in range(0, h, step):
		for x in [1, w - 2]:
			var c := img.get_pixel(x, y)
			rs.append(c.r); gs.append(c.g); bs.append(c.b)
	rs.sort(); gs.sort(); bs.sort()
	var m := rs.size() / 2
	return Color(rs[m], gs[m], bs[m])

## Soft key: background connected to the border (plus any near-exact key pixels anywhere, e.g. holes between
## arm and body) becomes transparent; edge pixels get partial alpha, are un-mixed from the key and despilled.
## Interior pixels that merely resemble the key stay opaque. Keeps components >= min_frac of the largest
## object area near them (drops specks). Returns the keyed image (RGBA8).
func key_image(img: Image, from_top_only: bool = false) -> Image:
	var w := img.get_width()
	var h := img.get_height()
	var key := border_key(img)
	if from_top_only:
		key = img.get_pixel(w / 2, 2)
		var acc := Vector3.ZERO
		for x in range(0, w, maxi(1, w / 64)):
			var c := img.get_pixel(x, 2)
			acc += Vector3(c.r, c.g, c.b)
		acc /= float(len(range(0, w, maxi(1, w / 64))))
		key = Color(acc.x, acc.y, acc.z)
	var kr := key.r * 255.0
	var kg := key.g * 255.0
	var kb := key.b * 255.0
	var data := img.get_data()
	var n := w * h
	var dist := PackedFloat32Array()
	dist.resize(n)
	for p in n:
		var o := p * 4
		var dr := data[o] - kr
		var dg := data[o + 1] - kg
		var db := data[o + 2] - kb
		dist[p] = sqrt(dr * dr + dg * dg + db * db)
	var lo := 60.0
	var hi := 150.0
	var flood_t := 115.0
	# flood fill background from the border
	var bg := PackedByteArray()
	bg.resize(n)
	var stack := PackedInt32Array()
	for x in w:
		stack.append(x)
		if not from_top_only:
			stack.append((h - 1) * w + x)
	if not from_top_only:
		for y in h:
			stack.append(y * w)
			stack.append(y * w + w - 1)
	while stack.size() > 0:
		var p: int = stack[stack.size() - 1]
		stack.resize(stack.size() - 1)
		if bg[p] == 1 or dist[p] >= flood_t:
			continue
		bg[p] = 1
		var x := p % w
		var y := p / w
		if x > 0: stack.append(p - 1)
		if x < w - 1: stack.append(p + 1)
		if y > 0: stack.append(p - w)
		if y < h - 1: stack.append(p + w)
	# near-exact key anywhere (enclosed holes)
	for p in n:
		if dist[p] < 45.0:
			bg[p] = 1
	# --halo: painterly generators put a pale paper patch or a key-tinted wash around the subject; grow the
	# background through pale, unsaturated or key-tinted pixels until the subject's own edge (outline/colour)
	if opts.has("halo"):
		var st := PackedInt32Array()
		var depth := PackedInt32Array()
		depth.resize(n)
		for p in n:
			if bg[p] == 1:
				st.append(p)
		var seen := bg.duplicate()
		var maxd := maxi(8, h / 30)
		var head := 0
		while head < st.size():
			var p: int = st[head]
			head += 1
			if depth[p] >= maxd:
				continue
			var x := p % w
			var y := p / w
			for q in [p - 1 if x > 0 else -1, p + 1 if x < w - 1 else -1, p - w if y > 0 else -1, p + w if y < h - 1 else -1]:
				if q < 0 or seen[q] == 1:
					continue
				seen[q] = 1
				var r := data[q * 4] / 255.0
				var g := data[q * 4 + 1] / 255.0
				var b := data[q * 4 + 2] / 255.0
				var mx := maxf(r, maxf(g, b))
				var mn := minf(r, minf(g, b))
				var pale := mx > 0.8 and (mx - mn) < 0.2
				var tinted := dist[q] < 230.0 and ((key.r > 0.5 and key.b > 0.5 and minf(r, b) - g > 0.10) or (key.g > 0.5 and key.r < 0.5 and g - maxf(r, b) > 0.10))
				if pale or tinted:
					bg[q] = 1
					dist[q] = 0.0
					depth[q] = depth[p] + 1
					st.append(q)
	# rim = within 2 px of background
	var rim := PackedByteArray()
	rim.resize(n)
	for y in h:
		for x in w:
			var p := y * w + x
			if bg[p] == 1:
				continue
			var near := false
			for dy in range(-2, 3):
				var yy := y + dy
				if yy < 0 or yy >= h:
					continue
				for dx in range(-2, 3):
					var xx := x + dx
					if xx >= 0 and xx < w and bg[yy * w + xx] == 1:
						near = true
						break
				if near:
					break
			if near:
				rim[p] = 1
	var magenta := key.r > 0.55 and key.b > 0.55 and key.g < 0.45
	var green := key.g > 0.55 and key.r < 0.45 and key.b < 0.55
	var cyan := key.g > 0.55 and key.b > 0.55 and key.r < 0.45
	var blue := key.b > 0.55 and key.r < 0.4 and key.g < 0.4
	for p in n:
		var o := p * 4
		var a := 1.0
		if bg[p] == 1 or rim[p] == 1:
			a = clampf((dist[p] - lo) / (hi - lo), 0.0, 1.0)
		if bg[p] == 1 and a < 1.0:
			a = minf(a, 0.0 if dist[p] < flood_t else a)
		if a <= 0.0:
			data[o] = 0; data[o + 1] = 0; data[o + 2] = 0; data[o + 3] = 0
			continue
		var r := float(data[o])
		var g := float(data[o + 1])
		var b := float(data[o + 2])
		if a < 1.0:
			r = clampf((r - (1.0 - a) * kr) / a, 0.0, 255.0)
			g = clampf((g - (1.0 - a) * kg) / a, 0.0, 255.0)
			b = clampf((b - (1.0 - a) * kb) / a, 0.0, 255.0)
		if rim[p] == 1 or a < 1.0:
			if magenta:
				var s := maxf(0.0, minf(r, b) - g)
				r -= s; b -= s
			elif green:
				g -= maxf(0.0, g - maxf(r, b))
			elif cyan:
				var s2 := maxf(0.0, minf(g, b) - r)
				g -= s2; b -= s2
			elif blue:
				b -= maxf(0.0, b - maxf(r, g))
		data[o] = int(r); data[o + 1] = int(g); data[o + 2] = int(b); data[o + 3] = int(a * 255.0)
	var out := Image.create_from_data(w, h, false, Image.FORMAT_RGBA8, data)
	return out

## Connected components of alpha > 0.5 (4-neighbour). Returns {labels, areas, rects}.
func components(img: Image) -> Dictionary:
	var w := img.get_width()
	var h := img.get_height()
	var data := img.get_data()
	var n := w * h
	var lab := PackedInt32Array()
	lab.resize(n)
	lab.fill(-1)
	var areas := PackedInt32Array()
	var rects: Array[Rect2i] = []
	var stack := PackedInt32Array()
	for p0 in n:
		if lab[p0] != -1 or data[p0 * 4 + 3] < 128:
			continue
		var id := areas.size()
		var area := 0
		var x0 := w; var y0 := h; var x1 := 0; var y1 := 0
		stack.append(p0)
		lab[p0] = id
		while stack.size() > 0:
			var p: int = stack[stack.size() - 1]
			stack.resize(stack.size() - 1)
			area += 1
			var x := p % w
			var y := p / w
			x0 = mini(x0, x); x1 = maxi(x1, x); y0 = mini(y0, y); y1 = maxi(y1, y)
			for q in [p - 1 if x > 0 else -1, p + 1 if x < w - 1 else -1, p - w if y > 0 else -1, p + w if y < h - 1 else -1]:
				if q >= 0 and lab[q] == -1 and data[q * 4 + 3] >= 128:
					lab[q] = id
					stack.append(q)
		areas.append(area)
		rects.append(Rect2i(x0, y0, x1 - x0 + 1, y1 - y0 + 1))
	return {"labels": lab, "areas": areas, "rects": rects}

## Remove specks: components smaller than min_area pixels whose box is not inside a big component's box.
func despeckle(img: Image, min_area: int) -> Image:
	var cc := components(img)
	var areas: PackedInt32Array = cc["areas"]
	var rects: Array[Rect2i] = cc["rects"]
	var lab: PackedInt32Array = cc["labels"]
	var big: Array[Rect2i] = []
	for i in areas.size():
		if areas[i] >= min_area:
			big.append(rects[i])
	var kill := PackedByteArray()
	kill.resize(areas.size())
	for i in areas.size():
		if areas[i] >= min_area:
			continue
		var inside := false
		for r in big:
			if r.grow(int(r.size.y * 0.06)).encloses(rects[i]) and areas[i] >= 6:
				inside = true
				break
		if not inside:
			kill[i] = 1
	var data := img.get_data()
	for p in lab.size():
		if lab[p] >= 0 and kill[lab[p]] == 1:
			data[p * 4 + 3] = 0
		elif lab[p] < 0 and data[p * 4 + 3] < 128:
			# faint fringe pixels far from any object
			pass
	return Image.create_from_data(img.get_width(), img.get_height(), false, Image.FORMAT_RGBA8, data)

# ---------------------------------------------------------------- slicing

func runs(profile: PackedInt32Array, min_gap: int, min_len: int) -> Array[Vector2i]:
	var out: Array[Vector2i] = []
	var inside := false
	var s := 0
	var gap := 0
	for i in profile.size():
		if profile[i] > 0:
			if not inside:
				inside = true
				s = i
			gap = 0
		elif inside:
			gap += 1
			if gap >= min_gap:
				inside = false
				var e := i - gap + 1
				if e - s >= min_len:
					out.append(Vector2i(s, e))
	if inside:
		var e2 := profile.size() - gap
		if e2 - s >= min_len:
			out.append(Vector2i(s, e2))
	return out

## Objects in reading order (rows top to bottom, then left to right). expected <= 0 means unknown.
## Objects = connected silhouettes; small detached bits (sparks, tips, hair) join the nearest big object and
## a big silhouette lying mostly inside another one's box joins it.
func rect_gap(a: Rect2i, b: Rect2i) -> int:
	var dx := maxi(0, maxi(a.position.x - b.end.x, b.position.x - a.end.x))
	var dy := maxi(0, maxi(a.position.y - b.end.y, b.position.y - a.end.y))
	return maxi(dx, dy)

var _lab := PackedInt32Array()
var _crects: Array[Rect2i] = []

## Cut one object out of the keyed sheet, dropping pixels of neighbouring silhouettes that reach into its box.
func extract(img: Image, r: Rect2i) -> Image:
	var region := img.get_region(r)
	if _lab.size() != img.get_width() * img.get_height():
		return region
	var keep := {}
	var d := region.get_data()
	var w := img.get_width()
	for y in r.size.y:
		for x in r.size.x:
			var l := _lab[(r.position.y + y) * w + r.position.x + x]
			if l < 0:
				continue
			if not keep.has(l):
				var c := _crects[l]
				keep[l] = c.intersection(r).get_area() >= 0.5 * mini(c.get_area(), r.get_area())
			if not keep[l]:
				d[(y * r.size.x + x) * 4 + 3] = 0
	return Image.create_from_data(r.size.x, r.size.y, false, Image.FORMAT_RGBA8, d)

func slice_objects(img: Image, expected: int) -> Array[Rect2i]:
	var w := img.get_width()
	var h := img.get_height()
	var data := img.get_data()
	var cc := components(img)
	var areas: PackedInt32Array = cc["areas"]
	var crects: Array[Rect2i] = cc["rects"]
	_lab = cc["labels"]
	_crects = crects
	var amax := 0
	for a in areas:
		amax = maxi(amax, a)
	var rects: Array[Rect2i] = []
	var masses: Array[int] = []
	var small: Array[int] = []
	for i in areas.size():
		if areas[i] >= amax * 0.06:
			rects.append(crects[i])
			masses.append(areas[i])
		else:
			small.append(i)
	var touch := maxi(3, w / 240)
	var merged := true
	while merged:
		merged = false
		for i in rects.size():
			for j in range(i + 1, rects.size()):
				var inter := rects[i].intersection(rects[j])
				var smaller := mini(rects[i].get_area(), rects[j].get_area())
				if inter.get_area() >= smaller * 0.5:
					rects[i] = rects[i].merge(rects[j])
					masses[i] += masses[j]
					rects.remove_at(j)
					masses.remove_at(j)
					merged = true
					break
			if merged:
				break
	for si in small:
		var best := -1
		var bd := 1 << 30
		for i in rects.size():
			var d := rect_gap(rects[i], crects[si])
			if d < bd:
				bd = d
				best = i
		if best >= 0 and bd <= maxi(touch * 3, rects[best].size.y / 6):
			rects[best] = rects[best].merge(crects[si])
	# reading order
	rects.sort_custom(func(a: Rect2i, b: Rect2i) -> bool: return a.get_center().y < b.get_center().y)
	var hs: Array = rects.map(func(r: Rect2i) -> int: return r.size.y)
	var mh := median(hs)
	var rows: Array = []
	for r in rects:
		if rows.is_empty() or r.get_center().y > (rows[-1] as Array)[0].get_center().y + mh * 0.5:
			rows.append([r])
		else:
			(rows[-1] as Array).append(r)
	rects = []
	for row in rows:
		var rr: Array = row
		rr.sort_custom(func(a: Rect2i, b: Rect2i) -> bool: return a.position.x < b.position.x)
		for r in rr:
			rects.append(r)
	if expected > 0:
		# too many: merge the horizontally closest pair in the same band
		while rects.size() > expected:
			var best := -1
			var bestgap := 1 << 30
			for i in rects.size() - 1:
				var a := rects[i]
				var b := rects[i + 1]
				if absi(a.get_center().y - b.get_center().y) > maxi(a.size.y, b.size.y) / 2:
					continue
				var g := b.position.x - a.end.x
				if g < bestgap:
					bestgap = g
					best = i
			if best < 0:
				break
			rects[best] = rects[best].merge(rects[best + 1])
			rects.remove_at(best + 1)
		# too few: poses touch. Cut the widest objects into k equal cells, moving each cut to the emptiest
		# column within +-25% of a cell width (fewest solid pixels cut).
		var guard := 0
		while rects.size() < expected and guard < expected:
			guard += 1
			var widths: Array = rects.map(func(r: Rect2i) -> int: return r.size.x)
			var mw := median(widths)
			var wi := 0
			for i in rects.size():
				if rects[i].size.x > rects[wi].size.x:
					wi = i
			var r := rects[wi]
			var missing := expected - rects.size()
			var k := clampi(int(round(r.size.x / maxf(1.0, mw))), 2, missing + 1)
			if rects.size() == 1:
				k = missing + 1
			var cell := float(r.size.x) / k
			var cuts: Array[int] = [r.position.x]
			for c in range(1, k):
				var center := r.position.x + int(cell * c)
				var lo := center - int(cell * 0.25)
				var hi := center + int(cell * 0.25)
				var bx := center
				var bc := 1 << 30
				for x in range(maxi(lo, cuts[-1] + 2), mini(hi, r.end.x - 2)):
					var cnt := 0
					for y in range(r.position.y, r.end.y):
						if data[(y * w + x) * 4 + 3] >= 128:
							cnt += 1
					if cnt < bc:
						bc = cnt
						bx = x
				if bc > r.size.y * 0.03:
					warnings.append("cut through %d solid px at x=%d: poses touch; regenerate that sheet with fewer poses and wider gaps" % [bc, bx])
				cuts.append(bx)
			cuts.append(r.end.x)
			var parts: Array[Rect2i] = []
			for c in range(k):
				var part := img.get_region(Rect2i(cuts[c], r.position.y, cuts[c + 1] - cuts[c], r.size.y))
				var u := part.get_used_rect()
				if u.size.x > 0:
					parts.append(Rect2i(Vector2i(cuts[c], r.position.y) + u.position, u.size))
			rects.remove_at(wi)
			for c in range(parts.size()):
				rects.insert(wi + c, parts[c])
	return rects

# ---------------------------------------------------------------- palette and resampling

## Median cut over opaque pixels of the given images -> n colors.
func median_cut(samples: PackedColorArray, n: int) -> PackedColorArray:
	var boxes: Array = [samples]
	while boxes.size() < n:
		var bi := -1
		var brange := -1.0
		var bch := 0
		for i in boxes.size():
			var arr: PackedColorArray = boxes[i]
			if arr.size() < 2:
				continue
			var mn := Vector3(1, 1, 1)
			var mx := Vector3(0, 0, 0)
			for c in arr:
				mn = Vector3(minf(mn.x, c.r), minf(mn.y, c.g), minf(mn.z, c.b))
				mx = Vector3(maxf(mx.x, c.r), maxf(mx.y, c.g), maxf(mx.z, c.b))
			var d := mx - mn
			var rng := maxf(d.x, maxf(d.y, d.z)) * sqrt(float(arr.size()))
			if rng > brange:
				brange = rng
				bi = i
				bch = 0 if d.x >= d.y and d.x >= d.z else (1 if d.y >= d.z else 2)
		if bi < 0:
			break
		var arr2: Array = Array(boxes[bi])
		var ch := bch
		arr2.sort_custom(func(a: Color, b: Color) -> bool: return (a.r if ch == 0 else (a.g if ch == 1 else a.b)) < (b.r if ch == 0 else (b.g if ch == 1 else b.b)))
		var mid := arr2.size() / 2
		boxes[bi] = PackedColorArray(arr2.slice(0, mid))
		boxes.append(PackedColorArray(arr2.slice(mid)))
	var pal := PackedColorArray()
	for b in boxes:
		var arr3: PackedColorArray = b
		if arr3.is_empty():
			continue
		var acc := Vector3.ZERO
		for c in arr3:
			acc += Vector3(c.r, c.g, c.b)
		acc /= float(arr3.size())
		pal.append(Color(acc.x, acc.y, acc.z))
	return pal

func sample_colors(imgs: Array[Image], max_samples: int) -> PackedColorArray:
	var total := 0
	for im in imgs:
		total += im.get_width() * im.get_height()
	var step := maxi(1, total / max_samples)
	var out := PackedColorArray()
	var k := 0
	for im in imgs:
		var d := im.get_data()
		var n := im.get_width() * im.get_height()
		var p := k % step
		while p < n:
			if d[p * 4 + 3] >= 128:
				out.append(Color8(d[p * 4], d[p * 4 + 1], d[p * 4 + 2]))
			p += step
		k += n
	return out

func load_palette(path: String) -> PackedColorArray:
	var pal := PackedColorArray()
	var im := load_any(path)
	if im == null:
		return pal
	var seen := {}
	for y in im.get_height():
		for x in im.get_width():
			var c := im.get_pixel(x, y)
			if c.a < 0.5:
				continue
			var key := c.to_html(false)
			if not seen.has(key):
				seen[key] = true
				pal.append(Color(c.r, c.g, c.b))
	return pal

func nearest(pal: PackedColorArray, r: float, g: float, b: float) -> int:
	var best := 0
	var bd := 1e9
	for i in pal.size():
		var c := pal[i]
		# weighted RGB distance (perceptual enough for snapping)
		var dr := (c.r - r) * 0.30
		var dg := (c.g - g) * 0.59
		var db := (c.b - b) * 0.11
		var d := dr * dr + dg * dg + db * db
		if d < bd:
			bd = d
			best = i
	return best

## Smooth downscale for painted / vector styles: premultiplied Lanczos, then un-premultiply.
func scale_smooth(img: Image, w: int, h: int) -> Image:
	var im := img.duplicate() as Image
	im.premultiply_alpha()
	im.resize(maxi(1, w), maxi(1, h), Image.INTERPOLATE_LANCZOS)
	var d := im.get_data()
	for p in range(0, d.size(), 4):
		var a := d[p + 3]
		if a > 0 and a < 255:
			d[p] = mini(255, int(d[p] * 255.0 / a))
			d[p + 1] = mini(255, int(d[p + 1] * 255.0 / a))
			d[p + 2] = mini(255, int(d[p + 2] * 255.0 / a))
	return Image.create_from_data(im.get_width(), im.get_height(), false, Image.FORMAT_RGBA8, d)

## True pixel-art downscale: each output pixel takes the dominant palette color of its source block
## (not the average, which invents muddy in-between colors); alpha is hard (coverage >= 50%).
func scale_pixel(img: Image, w: int, h: int, pal: PackedColorArray) -> Image:
	var sw := img.get_width()
	var sh := img.get_height()
	var src := img.get_data()
	var out := PackedByteArray()
	out.resize(w * h * 4)
	var votes := PackedFloat32Array()
	votes.resize(pal.size())
	for oy in h:
		var y0 := int(float(oy) * sh / h)
		var y1 := maxi(y0 + 1, int(float(oy + 1) * sh / h))
		for ox in w:
			var x0 := int(float(ox) * sw / w)
			var x1 := maxi(x0 + 1, int(float(ox + 1) * sw / w))
			var cov := 0.0
			var cnt := 0
			votes.fill(0.0)
			var acc := Vector3.ZERO
			# sample at most ~64 points per block
			var sy := maxi(1, (y1 - y0) / 8)
			var sx := maxi(1, (x1 - x0) / 8)
			var y := y0
			while y < y1:
				var x := x0
				while x < x1:
					var o := (y * sw + x) * 4
					var a := src[o + 3] / 255.0
					cnt += 1
					if a >= 0.5:
						cov += 1.0
						var r := src[o] / 255.0
						var g := src[o + 1] / 255.0
						var b := src[o + 2] / 255.0
						if pal.size() > 0:
							votes[nearest(pal, r, g, b)] += 1.0
						else:
							acc += Vector3(r, g, b)
					x += sx
				y += sy
			var q := (oy * w + ox) * 4
			if cnt == 0 or cov / cnt < 0.5:
				continue
			var c: Color
			if pal.size() > 0:
				var bi := 0
				for i in votes.size():
					if votes[i] > votes[bi]:
						bi = i
				c = pal[bi]
			else:
				acc /= cov
				c = Color(acc.x, acc.y, acc.z)
			out[q] = int(c.r * 255.0); out[q + 1] = int(c.g * 255.0); out[q + 2] = int(c.b * 255.0); out[q + 3] = 255
	return Image.create_from_data(w, h, false, Image.FORMAT_RGBA8, out)

func get_pal(imgs: Array[Image]) -> PackedColorArray:
	if opt("palette") != "":
		var p := load_palette(opt("palette"))
		if p.size() > 0:
			var samples := sample_colors(imgs, 3000)
			var bad := 0
			for c in samples:
				var q := p[nearest(p, c.r, c.g, c.b)]
				if Vector3(c.r - q.r, c.g - q.g, c.b - q.b).length() > 0.08:
					bad += 1
			var frac := float(bad) / maxf(1.0, samples.size())
			print("palette fit: %d%% of pixels are far from every palette color" % int(frac * 100))
			if frac > 0.12:
				warnings.append("the shared palette misses %d%% of this image's colors: it will look posterized (flat blotches, wrong hues). Rebuild pal.png with this image among its sources (or more --colors), or give this asset its own palette with --colors 32 instead of --palette" % int(frac * 100))
			return p
		warnings.append("palette file unreadable; building one per asset")
	return median_cut(sample_colors(imgs, 20000), int(opt("colors", "24")))

func scale_img(img: Image, w: int, h: int, pixel: bool, pal: PackedColorArray) -> Image:
	if pixel:
		return scale_pixel(img, w, h, pal)
	return scale_smooth(img, w, h)

func alpha_area(img: Image) -> int:
	var d := img.get_data()
	var c := 0
	for p in range(3, d.size(), 4):
		if d[p] >= 128:
			c += 1
	return c

func centroid_x(img: Image) -> float:
	var w := img.get_width()
	var d := img.get_data()
	var sx := 0.0
	var n := 0.0
	for p in range(0, d.size() / 4):
		if d[p * 4 + 3] >= 128:
			sx += p % w
			n += 1.0
	return sx / n if n > 0 else w / 2.0

func median(a: Array) -> float:
	if a.is_empty():
		return 0.0
	var b := a.duplicate()
	b.sort()
	return float(b[b.size() / 2])

# ---------------------------------------------------------------- previews

func checker(w: int, h: int, cell: int, c1: Color, c2: Color) -> Image:
	var im := Image.create(w, h, false, Image.FORMAT_RGBA8)
	for y in range(0, h, cell):
		for x in range(0, w, cell):
			im.fill_rect(Rect2i(x, y, cell, cell), c1 if ((x / cell + y / cell) % 2 == 0) else c2)
	return im

func blend_onto(dst: Image, src: Image, pos: Vector2i, alpha: float = 1.0) -> void:
	if alpha >= 1.0:
		dst.blend_rect(src, Rect2i(Vector2i.ZERO, src.get_size()), pos)
		return
	var s := src.duplicate() as Image
	var d := s.get_data()
	for p in range(3, d.size(), 4):
		d[p] = int(d[p] * alpha)
	s = Image.create_from_data(s.get_width(), s.get_height(), false, Image.FORMAT_RGBA8, d)
	dst.blend_rect(s, Rect2i(Vector2i.ZERO, s.get_size()), pos)

func upscale(img: Image, z: int, pixel: bool) -> Image:
	var im := img.duplicate() as Image
	im.resize(img.get_width() * z, img.get_height() * z, Image.INTERPOLATE_NEAREST if pixel else Image.INTERPOLATE_BILINEAR)
	return im

func fit_preview(img: Image, maxw: int) -> Image:
	if img.get_width() <= maxw:
		return img
	var im := img.duplicate() as Image
	im.resize(maxw, int(img.get_height() * float(maxw) / img.get_width()), Image.INTERPOLATE_LANCZOS)
	return im

# ---------------------------------------------------------------- sheet

func cmd_sheet() -> bool:
	var outdir := opt("out")
	var target_h := int(opt("height", "0"))
	var pixel := opts.has("pixel")
	if outdir == "" or target_h <= 0 or files.is_empty():
		print("sheet needs --out DIR --height PX and anim=sheet.png arguments")
		return false
	var counts := parse_map(opt("count"))
	var fpsmap := parse_map(opt("fps"))
	var flips := {}
	var drops := {}
	for item in opt("flip").split(",", false):
		flips[item] = true
	for item in opt("drop").split(",", false):
		drops[item] = true
	# 1. key + slice every sheet
	var anims: Array[String] = []
	var frames: Dictionary = {}   # anim -> Array[Image] (full-res, keyed, cropped)
	for f in files:
		if not f.contains("="):
			warnings.append("ignoring %s (expected anim=path)" % f)
			continue
		var anim := f.get_slice("=", 0)
		var path := f.substr(f.find("=") + 1)
		var src := load_any(path)
		if src == null:
			return false
		var keyed := despeckle(key_image(src), int(src.get_width() * src.get_height() * 0.0004))
		var exp := int(counts.get(anim, "0"))
		var rects := slice_objects(keyed, exp)
		if exp > 0 and rects.size() != exp:
			warnings.append("%s: found %d objects, expected %d" % [anim, rects.size(), exp])
		var list: Array[Image] = []
		var idx := 0
		for r in rects:
			if r.position.x <= 2 or r.position.y <= 2 or r.end.x >= src.get_width() - 2 or r.end.y >= src.get_height() - 2:
				warnings.append("%s frame %d touches the sheet edge (probably cut off): regenerate or drop it" % [anim, idx])
			if not drops.has("%s:%d" % [anim, idx]):
				var fr := extract(keyed, r)
				if flips.has("%s:%d" % [anim, idx]):
					fr.flip_x()
				list.append(fr)
			idx += 1
		if list.is_empty():
			warnings.append("%s: no frames found (is the background a flat key color?)" % anim)
			continue
		anims.append(anim)
		frames[anim] = list
	if anims.is_empty():
		return false
	# 2. one scale per character: first anim's median height -> target; other anims matched by silhouette area
	var ref: String = anims[0]
	var ref_h := median((frames[ref] as Array).map(func(im: Image) -> int: return im.get_height()))
	var ref_a := median((frames[ref] as Array).map(func(im: Image) -> int: return alpha_area(im)))
	var base_s := target_h / maxf(1.0, ref_h)
	var scales := {}
	var report := {"anims": {}, "warnings": []}
	for anim in anims:
		var list: Array = frames[anim]
		var hs := list.map(func(im: Image) -> int: return im.get_height())
		var as_ := list.map(func(im: Image) -> int: return alpha_area(im))
		var s := base_s
		if anim != ref:
			s = base_s * sqrt(ref_a / maxf(1.0, median(as_)))
			var s_h := target_h / maxf(1.0, median(hs))
			if s / s_h > 1.45 or s_h / s > 1.45:
				warnings.append("%s: area match and height match disagree (%.3f vs %.3f); check _strip.png for a size pop" % [anim, s, s_h])
		scales[anim] = s
		var hmin: int = hs.min()
		var hmax: int = hs.max()
		if anim in ["idle", "run", "walk", "move"] and hmax > hmin * 1.15:
			warnings.append("%s: frame heights vary %d..%d px in the source (>15%%): a frame may include ground/shadow or be cut" % [anim, hmin, hmax])
		var ws_ := list.map(func(im: Image) -> int: return im.get_width())
		var mw := median(ws_)
		for fi in ws_.size():
			var fim: Image = list[fi]
			if fim.get_width() > fim.get_height() * 1.8 and not counts.has(anim):
				warnings.append("%s frame %d is much wider than tall: several touching poses may be merged into one frame; always pass --count %s=N (the number of poses you asked for)" % [anim, fi, anim])
		for fi in ws_.size():
			if ws_[fi] > mw * 1.7 and ws_.size() > 1:
				warnings.append("%s frame %d is %.1fx wider than the others: probably two poses merged into one frame (two characters in a frame is a visible bug); pass --count %s=N or regenerate with wider gaps" % [anim, fi, ws_[fi] / maxf(1.0, mw), anim])
		var amin: int = as_.min()
		var amax: int = as_.max()
		if amax > amin * 1.6:
			warnings.append("%s: silhouette area varies x%.1f between frames: check for a missing/merged frame" % [anim, float(amax) / maxf(1.0, amin)])
	# 3. palette (pixel mode): one per character so frames never flicker
	var pal := PackedColorArray()
	if pixel:
		var all: Array[Image] = []
		for anim in anims:
			for im in frames[anim]:
				all.append(im)
		pal = get_pal(all)
	# 4. scale every frame, measure anchor, place on one shared canvas (feet on the bottom row, anchor centered)
	var scaled: Dictionary = {}
	var anchors: Dictionary = {}
	var cw := 0
	var ch := 0
	for anim in anims:
		var s: float = scales[anim]
		var sl: Array[Image] = []
		var al: Array[float] = []
		for im in frames[anim]:
			var w := maxi(1, int(round(im.get_width() * s)))
			var h := maxi(1, int(round(im.get_height() * s)))
			var sm := scale_img(im, w, h, pixel, pal)
			var u := sm.get_used_rect()
			if u.size.x == 0:
				continue
			sm = sm.get_region(u)
			var ax := centroid_x(sm) if opt("anchor", "centroid") == "centroid" else sm.get_width() / 2.0
			sl.append(sm)
			al.append(ax)
			cw = maxi(cw, 2 * int(ceil(maxf(ax, sm.get_width() - ax))))
			ch = maxi(ch, sm.get_height())
		scaled[anim] = sl
		anchors[anim] = al
	cw += 2 + (cw % 2)
	ch += 1
	DirAccess.make_dir_recursive_absolute(outdir)
	var zoom := 4 if pixel else 2
	var maxn := 0
	for anim in anims:
		maxn = maxi(maxn, (scaled[anim] as Array).size())
	var strip := checker(cw * zoom * maxn + 8, (ch * zoom + 8) * anims.size(), 8 * zoom, Color(0.18, 0.18, 0.22), Color(0.26, 0.26, 0.3))
	var onion := checker((cw * zoom + 8) * anims.size(), ch * zoom + 8, 8 * zoom, Color(0.85, 0.85, 0.85), Color(0.75, 0.75, 0.75))
	var row := 0
	print("canvas %dx%d px (anchor bottom-center), %d animations" % [cw, ch, anims.size()])
	for anim in anims:
		var sl: Array = scaled[anim]
		var al: Array = anchors[anim]
		var hs: Array[int] = []
		for i in sl.size():
			var sm: Image = sl[i]
			var canvas := Image.create(cw, ch, false, Image.FORMAT_RGBA8)
			var px := int(round(cw / 2.0 - float(al[i])))
			canvas.blend_rect(sm, Rect2i(Vector2i.ZERO, sm.get_size()), Vector2i(px, ch - sm.get_height()))
			save(canvas, "%s/%s_%d.png" % [outdir, anim, i])
			hs.append(sm.get_height())
			var big := upscale(canvas, zoom, pixel)
			strip.blend_rect(big, Rect2i(Vector2i.ZERO, big.get_size()), Vector2i(4 + i * cw * zoom, 4 + row * (ch * zoom + 8)))
			blend_onto(onion, big, Vector2i(4 + row * (cw * zoom + 8), 4), 0.35 if sl.size() > 1 else 1.0)
		# baseline + anchor guides
		strip.fill_rect(Rect2i(0, 4 + row * (ch * zoom + 8) + ch * zoom - 1, strip.get_width(), 1), Color(1, 0.3, 0.3))
		onion.fill_rect(Rect2i(4 + row * (cw * zoom + 8) + cw * zoom / 2, 0, 1, onion.get_height()), Color(1, 0.2, 0.2, 0.6))
		var fps := int(fpsmap.get(anim, "10"))
		report["anims"][anim] = {"frames": sl.size(), "heights": hs, "scale": scales[anim], "fps": fps}
		print("  %-8s %d frames, heights %s px, scale %.4f" % [anim, sl.size(), str(hs), scales[anim]])
		row += 1
	var tag := outdir.trim_suffix("/").get_file()
	var sp := preview_path(tag + "_strip.png")
	var op := preview_path(tag + "_onion.png")
	save(strip, sp)
	save(onion, op)
	report["canvas"] = [cw, ch]
	report["warnings"] = Array(warnings)
	var fa := FileAccess.open(preview_path(tag + "_report.json"), FileAccess.WRITE)
	fa.store_string(JSON.stringify(report, "  "))
	fa.close()
	print("open %s (frames in order, red line = ground) and %s (all frames of each animation overlaid: the body should stay put, only limbs move)" % [sp, op])
	return true

# ---------------------------------------------------------------- cutout

func cmd_cutout() -> bool:
	var outdir := opt("out")
	var names := opt("names").split(",", false)
	var pixel := opts.has("pixel")
	if outdir == "" or files.is_empty():
		print("cutout needs --out DIR --names a,b,c sheet.png")
		return false
	var src := load_any(files[0])
	if src == null:
		return false
	var keyed := despeckle(key_image(src), int(src.get_width() * src.get_height() * 0.0003))
	if opts.has("debug"):
		save(keyed, preview_path("keyed.png"))
	var rects: Array[Rect2i] = []
	if opt("grid") != "":
		# the generator followed an even grid: cut cells, then crop each cell to its content
		var g := parse_size(opt("grid"))
		var cw := keyed.get_width() / g.x
		var chh := keyed.get_height() / g.y
		for gy in g.y:
			for gx in g.x:
				var cell := Rect2i(gx * cw, gy * chh, cw, chh)
				var u := keyed.get_region(cell).get_used_rect()
				if u.size.x > 4 and u.size.y > 4:
					rects.append(Rect2i(cell.position + u.position, u.size))
	else:
		rects = slice_objects(keyed, names.size())
	if names.size() > 0 and rects.size() != names.size():
		warnings.append("found %d objects, expected %d (names are assigned in reading order: rows top to bottom, left to right)" % [rects.size(), names.size()])
	var heights := parse_map(opt("heights"))
	var pieces: Array[Image] = []
	for r in rects:
		pieces.append(extract(keyed, r))
	var pal := get_pal(pieces) if pixel else PackedColorArray()
	DirAccess.make_dir_recursive_absolute(outdir)
	var outs: Array[Image] = []
	for i in pieces.size():
		var nm: String = names[i] if i < names.size() else "piece_%d" % i
		var im := pieces[i]
		var s := 1.0
		if heights.has(nm):
			s = float(heights[nm]) / im.get_height()
		elif opt("height") != "":
			s = float(opt("height")) / im.get_height()
		elif opt("scale") != "":
			s = optf("scale", 1.0)
		var o := scale_img(im, maxi(1, int(round(im.get_width() * s))), maxi(1, int(round(im.get_height() * s))), pixel, pal)
		save(o, "%s/%s.png" % [outdir, nm])
		outs.append(o)
		print("  %-14s %dx%d" % [nm, o.get_width(), o.get_height()])
	# preview in reading order on a checker
	var z := 3 if pixel else 1
	var tw := 8
	var th := 0
	for o in outs:
		tw += o.get_width() * z + 8
		th = maxi(th, o.get_height() * z)
	var prev := checker(tw, th + 16, 8, Color(0.2, 0.2, 0.24), Color(0.3, 0.3, 0.34))
	var x := 8
	for o in outs:
		var b := upscale(o, z, pixel)
		prev.blend_rect(b, Rect2i(Vector2i.ZERO, b.get_size()), Vector2i(x, 8 + th - b.get_height()))
		x += b.get_width() + 8
	var pp := preview_path(outdir.trim_suffix("/").get_file() + "_pieces.png")
	save(fit_preview(prev, 2400), pp)
	print("open %s (pieces in name order)" % pp)
	return true

# ---------------------------------------------------------------- seamless

## Divide out the large-scale light falloff (vignettes, hot spots) so repeats do not pulse light-dark.
func flatten_light(img: Image, strength: float) -> Image:
	var w := img.get_width()
	var h := img.get_height()
	var low := img.duplicate() as Image
	low.resize(6, 4, Image.INTERPOLATE_LANCZOS)
	low.resize(w, h, Image.INTERPOLATE_BILINEAR)
	var d := img.get_data()
	var ld := low.get_data()
	var mean := Vector3.ZERO
	var n := w * h
	for p in n:
		mean += Vector3(d[p * 4], d[p * 4 + 1], d[p * 4 + 2])
	mean /= float(n)
	for p in n:
		for c in 3:
			var m: float = mean[c]
			var l := maxf(8.0, float(ld[p * 4 + c]))
			var f := lerpf(1.0, m / l, strength)
			d[p * 4 + c] = clampi(int(d[p * 4 + c] * f), 0, 255)
	return Image.create_from_data(w, h, false, Image.FORMAT_RGBA8, d)

## Wrap cross-fade: the tile is the source minus a band; the band is cross-faded with the opposite edge so the
## last column flows into the first. Ghosting is limited to the band.
func wrap_x(img: Image, band: int) -> Image:
	var w := img.get_width()
	var h := img.get_height()
	var tw := w - band
	var src := img.get_data()
	var out := PackedByteArray()
	out.resize(tw * h * 4)
	for y in h:
		for x in tw:
			var o := (y * tw + x) * 4
			var a := (y * w + x) * 4
			if x < band:
				var t := smoothstep(0.0, 1.0, float(x) / band)
				var b := (y * w + x + tw) * 4
				for c in 4:
					out[o + c] = int(lerpf(src[b + c], src[a + c], t))
			else:
				for c in 4:
					out[o + c] = src[a + c]
	return Image.create_from_data(tw, h, false, Image.FORMAT_RGBA8, out)

func transpose(img: Image) -> Image:
	var im := img.duplicate() as Image
	im.rotate_90(CLOCKWISE)
	im.flip_x()
	return im

func seam_error_x(img: Image) -> float:
	var w := img.get_width()
	var h := img.get_height()
	var e := 0.0
	var inner := 0.0
	for y in range(0, h, 2):
		var a := img.get_pixel(w - 1, y)
		var b := img.get_pixel(0, y)
		var c := img.get_pixel(w / 2, y)
		var d := img.get_pixel(w / 2 + 1, y)
		e += absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b)
		inner += absf(c.r - d.r) + absf(c.g - d.g) + absf(c.b - d.b)
	return e / maxf(0.001, inner)

func cmd_seamless() -> bool:
	var out := opt("out")
	if out == "" or files.is_empty() or opt("size") == "":
		print("seamless needs --out tile.png --size WxH source.png")
		return false
	var mode := opt("mode", "xy")
	var src := load_any(files[0])
	if src == null:
		return false
	var crop := optf("crop", 0.06)
	var w := src.get_width()
	var h := src.get_height()
	var cx := int(w * crop) if mode != "y" else 0
	var cy := int(h * crop) if mode != "x" else 0
	var im := src.get_region(Rect2i(cx, cy, w - 2 * cx, h - 2 * cy))
	if opts.has("key"):
		im = despeckle(key_image(im), int(im.get_width() * im.get_height() * 0.0003))
		var ku := im.get_used_rect()
		if mode == "x":
			im = im.get_region(Rect2i(0, ku.position.y, im.get_width(), ku.size.y))
		elif mode == "y":
			im = im.get_region(Rect2i(ku.position.x, 0, ku.size.x, im.get_height()))
	var fl := optf("flatten", 0.8 if mode == "xy" else 0.5)
	if fl > 0.0 and not opts.has("key"):
		im = flatten_light(im, fl)
	var before := seam_error_x(im)
	var blend := optf("blend", 0.18)
	if mode == "xy" or mode == "x":
		im = wrap_x(im, int(im.get_width() * blend))
	if mode == "xy" or mode == "y":
		im = transpose(wrap_x(transpose(im), int(im.get_height() * blend)))
	var size := parse_size(opt("size"))
	if size.y <= 0:
		size.y = maxi(1, int(round(im.get_height() * float(size.x) / im.get_width())))
	elif size.x <= 0:
		size.x = maxi(1, int(round(im.get_width() * float(size.y) / im.get_height())))
	var pixel := opts.has("pixel")
	var pal := get_pal([im] as Array[Image]) if pixel else PackedColorArray()
	var tile := scale_img(im, size.x, size.y, pixel, pal)
	save(tile, out)
	var nx := 3 if mode != "y" else 1
	var ny := 3 if mode != "x" else 1
	var prev := Image.create(size.x * nx, size.y * ny, false, Image.FORMAT_RGBA8)
	prev.fill(Color(0.5, 0.5, 0.55))
	for j in ny:
		for i in nx:
			prev.blend_rect(tile, Rect2i(Vector2i.ZERO, size), Vector2i(i * size.x, j * size.y))
	if pixel and prev.get_width() < 900:
		prev = upscale(prev, maxi(1, 900 / prev.get_width()), true)
	var ppath := preview_path(out.get_file().get_basename() + "_tiled.png")
	save(fit_preview(prev, 1800), ppath)
	print("tile %dx%d (%s), seam jump before %.2f (1.0 = like any neighbouring column)" % [size.x, size.y, mode, before])
	print("open %s: look for a visible line, a light-dark pulse or one landmark repeating like wallpaper" % ppath)
	return true

# ---------------------------------------------------------------- resize

func cmd_resize() -> bool:
	var out := opt("out")
	if out == "" or files.is_empty() or opt("size") == "":
		print("resize needs --out out.png --size WxH src.png")
		return false
	var src := load_any(files[0])
	if src == null:
		return false
	if opts.has("key"):
		src = despeckle(key_image(src), int(src.get_width() * src.get_height() * 0.0003))
		var u := src.get_used_rect()
		src = src.get_region(u)
	var size := parse_size(opt("size"))
	var fit := opt("fit", "cover")
	var w := src.get_width()
	var h := src.get_height()
	var im := src
	if fit == "cover":
		var s := maxf(float(size.x) / w, float(size.y) / h)
		var rw := int(size.x / s)
		var rh := int(size.y / s)
		im = src.get_region(Rect2i((w - rw) / 2, (h - rh) / 2, rw, rh))
	var pixel := opts.has("pixel")
	var pal := get_pal([im] as Array[Image]) if pixel else PackedColorArray()
	var tw := size.x
	var th := size.y
	if fit == "contain":
		var s2 := minf(float(size.x) / w, float(size.y) / h)
		tw = int(w * s2)
		th = int(h * s2)
	var o := scale_img(im, tw, th, pixel, pal)
	save(o, out)
	print("wrote %s %dx%d" % [out, o.get_width(), o.get_height()])
	return true

# ---------------------------------------------------------------- palette

func cmd_palette() -> bool:
	var out := opt("out")
	if out == "":
		print("palette needs --out pal.png")
		return false
	var imgs: Array[Image] = []
	for f in files:
		var im := load_any(f)
		if im != null:
			# images generated on a flat key color (character masters, prop sheets): sample the subject only
			var k := border_key(im)
			if maxf(k.r, maxf(k.g, k.b)) - minf(k.r, minf(k.g, k.b)) > 0.6:
				im = key_image(im)
			imgs.append(im)
	var n := int(opt("colors", "32"))
	var fixed := PackedColorArray()
	for hx in opt("hex").split(",", false):
		fixed.append(Color.html(hx))
	var pal := fixed
	if not imgs.is_empty():
		pal.append_array(median_cut(sample_colors(imgs, 30000), maxi(2, n - fixed.size())))
	var im2 := Image.create(pal.size(), 1, false, Image.FORMAT_RGBA8)
	for i in pal.size():
		im2.set_pixel(i, 0, pal[i])
	save(im2, out)
	var sw := Image.create(pal.size() * 24, 24, false, Image.FORMAT_RGBA8)
	for i in pal.size():
		sw.fill_rect(Rect2i(i * 24, 0, 24, 24), pal[i])
	save(sw, out.get_basename() + "_swatch.png")
	print("palette of %d colors -> %s (swatch: %s_swatch.png)" % [pal.size(), out, out.get_basename()])
	return true

# ---------------------------------------------------------------- contact

func cmd_contact() -> bool:
	var out := opt("out")
	if out == "" or files.is_empty():
		print("contact needs --out c.png files...")
		return false
	var zoom := int(opt("zoom", "2"))
	var items: Array[Image] = []
	for f in files:
		if f.begins_with("anim:"):
			var prefix := f.substr(5)
			var i := 0
			while FileAccess.file_exists("%s%d.png" % [prefix, i]):
				items.append(load_any("%s%d.png" % [prefix, i]))
				i += 1
			if i == 0:
				warnings.append("no frames for " + prefix)
		else:
			var im := load_any(f)
			if im != null:
				items.append(im)
	var total_w := 16
	var max_h := 0
	for im in items:
		total_w += im.get_width() + 8
		max_h = maxi(max_h, im.get_height())
	var size := parse_size(opt("size", "%dx%d" % [maxi(total_w, 320), max_h + 64]))
	var canvas := Image.create(size.x, size.y, false, Image.FORMAT_RGBA8)
	canvas.fill(Color(0.35, 0.35, 0.4))
	if opt("bg") != "":
		var bg := load_any(opt("bg"))
		if bg != null:
			var s := float(size.y) / bg.get_height()
			var bw := maxi(1, int(bg.get_width() * s))
			bg.resize(bw, size.y, Image.INTERPOLATE_LANCZOS)
			var x := 0
			while x < size.x:
				canvas.blend_rect(bg, Rect2i(0, 0, bw, size.y), Vector2i(x, 0))
				x += bw
	var ground_y := size.y - int(opt("ground-h", "32"))
	if opt("ground") != "":
		var gt := load_any(opt("ground"))
		if gt != null:
			var gx := 0
			while gx < size.x:
				var gy := ground_y
				while gy < size.y:
					canvas.blend_rect(gt, Rect2i(Vector2i.ZERO, gt.get_size()), Vector2i(gx, gy))
					gy += gt.get_height()
				gx += gt.get_width()
	var x2 := 16
	for im in items:
		canvas.blend_rect(im, Rect2i(Vector2i.ZERO, im.get_size()), Vector2i(x2, ground_y - im.get_height()))
		x2 += im.get_width() + 8
	if x2 > size.x:
		warnings.append("items overflow the canvas width; pass a larger --size")
	var big := upscale(canvas, zoom, opt("filter", "nearest") == "nearest")
	save(big, out)
	print("open %s (assets at game scale x%d standing on the ground line: equal detail, one density, one light?)" % [out, zoom])
	return true

# ---------------------------------------------------------------- board

func list_pngs(dir: String, out: PackedStringArray) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	for f in d.get_files():
		if f.ends_with(".png") and not f.begins_with("_"):
			out.append(dir.path_join(f))
	for sub in d.get_directories():
		if not sub.begins_with("."):
			list_pngs(dir.path_join(sub), out)

func cmd_board() -> bool:
	var out := opt("out")
	if out == "" or files.is_empty():
		print("board needs --out review.png DIR")
		return false
	var root := files[0]
	var base := Vector2i(960, 540)
	var pixel := false
	if FileAccess.file_exists(root.path_join("MANIFEST.json")):
		var m = JSON.parse_string(FileAccess.get_file_as_string(root.path_join("MANIFEST.json")))
		if m is Dictionary:
			var br = m.get("base_resolution", [960, 540])
			base = Vector2i(int(br[0]), int(br[1]))
			pixel = String(m.get("filter", "linear")) == "nearest"
	var all := PackedStringArray()
	list_pngs(root, all)
	all.sort()
	var chars := {}     # dir -> [paths]
	var tiles: Array[String] = []
	var wide: Array[String] = []
	var other: Array[String] = []
	var tile_re := RegEx.create_from_string("(?i)(tile|fill|floor|ground|wall|surface|top|strip|terrain|water|grass|brick)")
	for p in all:
		var nm := p.get_file().get_basename()
		var dir := p.get_base_dir()
		if RegEx.create_from_string("_\\d+$").search(nm) != null and FileAccess.file_exists(dir.path_join(nm.substr(0, nm.rfind("_")) + "_0.png")):
			if not chars.has(dir):
				chars[dir] = []
			(chars[dir] as Array).append(p)
			continue
		var im := load_any(p)
		if im == null:
			continue
		if im.get_width() >= base.x * 0.8 or im.get_height() >= base.y * 0.8:
			wide.append(p)
		elif tile_re.search(p.get_file()) != null or tile_re.search(dir.get_file()) != null:
			tiles.append(p)
		else:
			other.append(p)
	var z := int(opt("zoom", "3" if pixel else "1"))
	var rows: Array[Image] = []
	var maxw := 2400
	for dir in chars.keys():
		var fl: Array = chars[dir]
		fl.sort_custom(func(a: String, b: String) -> bool:
			var na := a.get_file().get_basename()
			var nb := b.get_file().get_basename()
			var pa := na.substr(0, na.rfind("_"))
			var pb := nb.substr(0, nb.rfind("_"))
			if pa != pb:
				return pa < pb
			return int(na.substr(na.rfind("_") + 1)) < int(nb.substr(nb.rfind("_") + 1)))
		var ims: Array[Image] = []
		for p in fl:
			ims.append(upscale(load_any(p), z, pixel))
		rows.append(row_image(ims, maxw))
	var tims: Array[Image] = []
	for p in tiles:
		var t := load_any(p)
		var tz := z if t.get_width() * z * 2 <= 600 else 1
		var t2 := Image.create(t.get_width() * 2, t.get_height() * 2, false, Image.FORMAT_RGBA8)
		for j in 2:
			for i in 2:
				t2.blit_rect(t, Rect2i(Vector2i.ZERO, t.get_size()), Vector2i(i * t.get_width(), j * t.get_height()))
		tims.append(upscale(t2, tz, pixel) if tz > 1 else fit_preview(t2, 600))
	if not tims.is_empty():
		rows.append(row_image(tims, maxw))
	var wims: Array[Image] = []
	for p in wide:
		var w := load_any(p)
		var w2 := Image.create(w.get_width() * 2, w.get_height(), false, Image.FORMAT_RGBA8)
		w2.blit_rect(w, Rect2i(Vector2i.ZERO, w.get_size()), Vector2i.ZERO)
		w2.blit_rect(w, Rect2i(Vector2i.ZERO, w.get_size()), Vector2i(w.get_width(), 0))
		wims.append(fit_preview(w2, maxw / 2 - 8))
	if not wims.is_empty():
		rows.append(row_image(wims, maxw))
	var oims: Array[Image] = []
	for p in other:
		oims.append(upscale(load_any(p), z, pixel))
	if not oims.is_empty():
		rows.append(row_image(oims, maxw))
	var bw := 0
	var bh := 0
	for r in rows:
		bw = maxi(bw, r.get_width())
		bh += r.get_height() + 12
	if bw == 0:
		print("nothing to show in " + root)
		return false
	var board := checker(bw, bh, 16, Color(0.22, 0.22, 0.26), Color(0.3, 0.3, 0.34))
	var y := 0
	for r in rows:
		board.blend_rect(r, Rect2i(Vector2i.ZERO, r.get_size()), Vector2i(0, y))
		y += r.get_height() + 12
	save(board, out)
	print("board %dx%d: %d characters, %d tiles (2x2), %d wide layers (2x1), %d sprites -> open %s" % [bw, bh, chars.size(), tiles.size(), wide.size(), other.size(), out])
	return true

## Lay images left to right on a transparent strip, wrapping to new lines at maxw.
func row_image(ims: Array[Image], maxw: int) -> Image:
	var lines: Array = [[]]
	var lw := 0
	for im in ims:
		if lw + im.get_width() + 8 > maxw and lw > 0:
			lines.append([])
			lw = 0
		(lines[-1] as Array).append(im)
		lw += im.get_width() + 8
	var w := 0
	var h := 0
	for line in lines:
		var x := 0
		var lh := 0
		for im in line:
			x += (im as Image).get_width() + 8
			lh = maxi(lh, (im as Image).get_height())
		w = maxi(w, x)
		h += lh + 8
	var out := Image.create(maxi(1, w), maxi(1, h), false, Image.FORMAT_RGBA8)
	var y := 0
	for line in lines:
		var x2 := 0
		var lh2 := 0
		for im in line:
			lh2 = maxi(lh2, (im as Image).get_height())
		for im in line:
			var i2 := im as Image
			out.blit_rect(i2, Rect2i(Vector2i.ZERO, i2.get_size()), Vector2i(x2, y + lh2 - i2.get_height()))
			x2 += i2.get_width() + 8
		y += lh2 + 8
	return out

# ---------------------------------------------------------------- pose guides

## Key poses in degrees from straight down (positive = toward the facing direction). Each pose:
## [far_thigh, far_shin, near_thigh, near_shin, far_upper_arm, far_forearm, near_upper_arm, near_forearm, torso_lean, crouch]
## Shin and forearm angles are absolute (not relative). "Far" = the limb on the far side from the camera.
const POSES := {
	"walk": [  # far contact, passing, near contact, passing
		[28, 18, -22, -40, -24, -14, 26, 40, 3, 0.0],
		[2, 0, 18, -48, -4, 4, 6, 14, 3, 0.03],
		[-22, -40, 28, 18, 26, 40, -24, -14, 3, 0.0],
		[18, -48, 2, 0, 6, 14, -4, 4, 3, 0.03]],
	"run": [  # far contact, far push-off / near knee high (flight), near contact, flight
		[30, 8, -30, -75, -40, 30, 45, 120, 12, 0.06],
		[-35, -60, 60, -10, -25, 60, 55, 130, 14, 0.0],
		[-30, -75, 30, 8, 45, 120, -40, 30, 12, 0.06],
		[60, -10, -35, -60, 55, 130, -25, 60, 14, 0.0]],
	"idle": [  # breathe in, out, look/shift, out
		[-6, -6, 8, 8, -6, -2, 6, 10, 0, 0.0],
		[-6, -6, 8, 8, -5, -1, 5, 9, 1, 0.02],
		[-6, -6, 8, 8, -8, -4, 8, 14, -1, 0.0],
		[-6, -6, 8, 8, -5, -1, 5, 9, 1, 0.02]],
	"jump": [  # crouch, rise, apex tuck, fall
		[40, -40, 30, -45, -40, -30, -30, -20, 20, 0.28],
		[-8, -12, 4, -6, 150, 160, 160, 170, -4, 0.0],
		[70, -10, 85, 0, 60, 100, 70, 110, 8, 0.0],
		[10, -14, 25, -5, 120, 140, 130, 150, 0, 0.0]],
	"attack": [  # anticipation, strike, follow-through, recover
		[-20, -20, 25, 15, -30, -10, -120, -80, -10, 0.1],
		[-30, -35, 40, 10, -40, -20, 85, 90, 15, 0.08],
		[-30, -35, 40, 10, -40, -20, 60, 40, 18, 0.1],
		[-10, -10, 15, 10, -15, -5, 15, 30, 4, 0.03]],
	"hurt": [  # recoil, stagger, recover
		[25, 30, -10, -5, -60, -100, -50, -90, -18, 0.05],
		[30, 35, -15, -5, -45, -80, -40, -70, -12, 0.12],
		[10, 10, -5, -5, -15, -10, -10, 0, -4, 0.04]],
}

func draw_capsule(img: Image, a: Vector2, b: Vector2, r: float, col: Color) -> void:
	var w := img.get_width()
	var h := img.get_height()
	var x0 := maxi(0, int(minf(a.x, b.x) - r - 1))
	var x1 := mini(w - 1, int(maxf(a.x, b.x) + r + 1))
	var y0 := maxi(0, int(minf(a.y, b.y) - r - 1))
	var y1 := mini(h - 1, int(maxf(a.y, b.y) + r + 1))
	var ab := b - a
	var l2 := maxf(0.0001, ab.length_squared())
	for y in range(y0, y1 + 1):
		for x in range(x0, x1 + 1):
			var p := Vector2(x, y)
			var t := clampf((p - a).dot(ab) / l2, 0.0, 1.0)
			if p.distance_to(a + ab * t) <= r:
				img.set_pixel(x, y, col)

func limb_dir(deg: float, facing: float) -> Vector2:
	var r := deg_to_rad(deg)
	return Vector2(sin(r) * facing, cos(r))   # 0 deg = straight down (screen y grows down)

## Draws one pose; returns nothing. origin = hip position; s = unit (thigh length).
func draw_pose(img: Image, hip: Vector2, s: float, pose: Array, facing: float, build: String, control: bool) -> void:
	var thigh := s
	var shin := s
	var upper := s * 0.8
	var fore := s * 0.75
	var torso_len := s * 1.25
	var head_r := s * 0.42
	var limb_r := s * 0.2
	if build == "chibi":
		head_r = s * 0.75
		torso_len = s * 1.0
		upper = s * 0.65
		fore = s * 0.6
		limb_r = s * 0.2
	elif build == "beast":
		torso_len = s * 1.1
		limb_r = s * 0.22
	var lean := deg_to_rad(float(pose[8])) * facing
	var neck := hip + Vector2(sin(lean), -cos(lean)) * torso_len
	var shoulder := hip + (neck - hip) * 0.88
	var gray := Color(0.55, 0.55, 0.58)
	var far_c := Color(0.85, 0.15, 0.15) if control else Color(0.36, 0.36, 0.4)
	var near_c := Color(0.15, 0.35, 0.95) if control else Color(0.72, 0.72, 0.75)
	var joint := Color(0.1, 0.1, 0.1) if control else gray
	# far side first
	var fk := hip + limb_dir(pose[0], facing) * thigh
	var fa := fk + limb_dir(pose[1], facing) * shin
	draw_capsule(img, hip, fk, limb_r, far_c)
	draw_capsule(img, fk, fa, limb_r * 0.9, far_c)
	draw_capsule(img, fa, fa + Vector2(facing * s * 0.35, 0), limb_r * 0.7, far_c)
	var fe := shoulder + limb_dir(pose[4], facing) * upper
	var fw := fe + limb_dir(pose[5], facing) * fore
	draw_capsule(img, shoulder, fe, limb_r * 0.85, far_c)
	draw_capsule(img, fe, fw, limb_r * 0.75, far_c)
	# body
	draw_capsule(img, hip, neck, limb_r * 2.1, gray)
	var head := neck + Vector2(sin(lean), -cos(lean)) * head_r * 1.05
	draw_capsule(img, head, head, head_r, gray)
	# facing marker: a nose wedge so the generator reads the direction
	draw_capsule(img, head + Vector2(facing * head_r * 0.8, 0), head + Vector2(facing * head_r * 1.15, head_r * 0.15), head_r * 0.18, gray)
	# near side
	var nk := hip + limb_dir(pose[2], facing) * thigh
	var na := nk + limb_dir(pose[3], facing) * shin
	draw_capsule(img, hip, nk, limb_r, near_c)
	draw_capsule(img, nk, na, limb_r * 0.9, near_c)
	draw_capsule(img, na, na + Vector2(facing * s * 0.35, 0), limb_r * 0.7, near_c)
	var ne := shoulder + limb_dir(pose[6], facing) * upper
	var nw := ne + limb_dir(pose[7], facing) * fore
	draw_capsule(img, shoulder, ne, limb_r * 0.85, near_c)
	draw_capsule(img, ne, nw, limb_r * 0.75, near_c)
	if control:
		for j in [hip, fk, fa, nk, na, shoulder, fe, fw, ne, nw, neck]:
			draw_capsule(img, j, j, limb_r * 0.45, joint)

## Lowest foot point of a pose relative to the hip (to stand every pose on one ground line).
func pose_foot_y(pose: Array, s: float) -> float:
	var f := limb_dir(pose[0], 1) * s + limb_dir(pose[1], 1) * s
	var n := limb_dir(pose[2], 1) * s + limb_dir(pose[3], 1) * s
	return maxf(f.y, n.y)

func cmd_pose() -> bool:
	var outdir := opt("out")
	if outdir == "":
		print("pose needs --out DIR")
		return false
	var anims := opt("anims", "walk,run,idle,jump,attack,hurt").split(",", false)
	var facing := -1.0 if opt("facing", "right") == "left" else 1.0
	var build := opt("build", "normal")
	DirAccess.make_dir_recursive_absolute(outdir)
	for anim in anims:
		if not POSES.has(anim):
			warnings.append("no pose set for %s (have: %s)" % [anim, ", ".join(POSES.keys())])
			continue
		var poses: Array = POSES[anim]
		var n := poses.size()
		var W := 1536
		var H := 1024
		var cell := float(W) / n
		var s := minf(cell * 0.27, H * 0.19)
		var ground := H * 0.82
		for control in [false, true]:
			var img := Image.create(W, H, false, Image.FORMAT_RGBA8)
			img.fill(Color(1, 1, 1))
			for i in n:
				var pose: Array = poses[i]
				var foot := pose_foot_y(pose, s)
				var lift := 0.0
				if anim == "jump" and (i == 1 or i == 2 or i == 3):
					lift = s * (0.8 if i == 2 else 0.4)
				if anim == "run" and (i == 1 or i == 3):
					lift = s * 0.25
				var hip := Vector2(cell * (i + 0.5), ground - foot - lift + float(pose[9]) * s * 0.0)
				draw_pose(img, hip, s, pose, facing, build, control)
			var path := "%s/%s_%s.png" % [outdir, anim, "control" if control else "guide"]
			save(img, path)
		print("  %-7s %d key poses -> %s/%s_guide.png, %s_control.png" % [anim, n, outdir, anim, anim])
	print("pass <anim>_guide.png and <anim>_control.png as references AFTER the character master (see art-2d.md)")
	return true

# ---------------------------------------------------------------- readability

func luma(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

## Edge contrast of an actor placed at pos on canvas: mean |L(actor rim) - L(background just outside)|,
## plus the fraction of rim pixels whose difference exceeds 0.1 (a readable silhouette needs most of its edge).
func actor_contrast(canvas_bg: Image, actor: Image, pos: Vector2i) -> Vector2:
	var w := actor.get_width()
	var h := actor.get_height()
	var cw := canvas_bg.get_width()
	var ch := canvas_bg.get_height()
	var tot := 0.0
	var good := 0
	var n := 0
	for y in h:
		for x in w:
			if actor.get_pixel(x, y).a < 0.5:
				continue
			# rim pixel: has a transparent neighbour
			var out := Vector2i(-1, -1)
			for d in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
				var q: Vector2i = Vector2i(x, y) + d
				if q.x < 0 or q.y < 0 or q.x >= w or q.y >= h or actor.get_pixel(q.x, q.y).a < 0.5:
					out = q + d   # one more pixel out
					break
			if out.x == -1:
				continue
			var cx := pos.x + out.x
			var cy := pos.y + out.y
			if cx < 0 or cy < 0 or cx >= cw or cy >= ch:
				continue
			# sample the actor 1 px inside (the outline if there is one) and the background 2 px outside
			var la := luma(actor.get_pixel(x, y))
			var lb := luma(canvas_bg.get_pixel(cx, cy))
			var dd := absf(la - lb)
			tot += dd
			n += 1
			if dd > 0.1:
				good += 1
	if n == 0:
		return Vector2.ZERO
	return Vector2(tot / n, float(good) / n)

## Clutter: value spread (std of luma) of the background in the actor's box grown by half its size.
func local_clutter(canvas_bg: Image, actor: Image, pos: Vector2i) -> float:
	var gx := actor.get_width() / 2
	var gy := actor.get_height() / 2
	var x0 := maxi(0, pos.x - gx)
	var y0 := maxi(0, pos.y - gy)
	var x1 := mini(canvas_bg.get_width(), pos.x + actor.get_width() + gx)
	var y1 := mini(canvas_bg.get_height(), pos.y + actor.get_height() + gy)
	var step := maxi(1, (x1 - x0) / 48)
	var n := 0.0
	var sm := 0.0
	var sq := 0.0
	for y in range(y0, y1, step):
		for x in range(x0, x1, step):
			var l := luma(canvas_bg.get_pixel(x, y))
			n += 1.0
			sm += l
			sq += l * l
	if n < 2.0:
		return 0.0
	var m := sm / n
	return sqrt(maxf(0.0, sq / n - m * m))

## Body contrast: |median actor luma - median background luma in the actor's box|.
func body_contrast(canvas_bg: Image, actor: Image, pos: Vector2i) -> float:
	var la: Array[float] = []
	var lb: Array[float] = []
	for y in actor.get_height():
		for x in actor.get_width():
			var cx := pos.x + x
			var cy := pos.y + y
			if cx < 0 or cy < 0 or cx >= canvas_bg.get_width() or cy >= canvas_bg.get_height():
				continue
			if actor.get_pixel(x, y).a >= 0.5:
				la.append(luma(actor.get_pixel(x, y)))
			else:
				lb.append(luma(canvas_bg.get_pixel(cx, cy)))
	if la.is_empty() or lb.is_empty():
		return 0.0
	return absf(median(la) - median(lb))

func cmd_readability() -> bool:
	var out := opt("out")
	if out == "" or files.is_empty() or (opt("bg") == "" and opt("floor") == ""):
		print("readability needs --out r.png (--bg bg.png | --floor tile.png) actor.png ...")
		return false
	var base := parse_size(opt("base", "960x540"))
	var canvas := Image.create(base.x, base.y, false, Image.FORMAT_RGBA8)
	canvas.fill(Color(0.5, 0.5, 0.5))
	if opt("bg") != "":
		var bg := load_any(opt("bg"))
		if bg == null:
			return false
		# background drawn the way a game draws a far layer: scaled to the base height, repeated across
		var s := float(base.y) / bg.get_height()
		var bw := maxi(1, int(bg.get_width() * s))
		var bgs := bg.duplicate() as Image
		bgs.resize(bw, base.y, Image.INTERPOLATE_LANCZOS)
		var x := 0
		while x < base.x:
			canvas.blend_rect(bgs, Rect2i(0, 0, bw, base.y), Vector2i(x, 0))
			x += bw
	for layer in opt("layers").split(",", false):
		# extra parallax strips (keyed PNGs), drawn at native size along the bottom, repeated across
		var li := load_any(layer)
		if li != null:
			var lx := 0
			while lx < base.x:
				canvas.blend_rect(li, Rect2i(Vector2i.ZERO, li.get_size()), Vector2i(lx, base.y - li.get_height()))
				lx += li.get_width()
	if opt("floor") != "":
		# top-down: the floor texture tiled at native size over the whole screen
		var ft := load_any(opt("floor"))
		if ft != null:
			for fy in range(0, base.y, ft.get_height()):
				for fx in range(0, base.x, ft.get_width()):
					canvas.blend_rect(ft, Rect2i(Vector2i.ZERO, ft.get_size()), Vector2i(fx, fy))
	var ground_y := base.y
	if opt("ground") != "":
		var gt := load_any(opt("ground"))
		if gt != null:
			ground_y = base.y - int(opt("ground-h", str(gt.get_height())))
			var gx := 0
			while gx < base.x:
				var gy := ground_y
				while gy < base.y:
					canvas.blend_rect(gt, Rect2i(Vector2i.ZERO, gt.get_size()), Vector2i(gx, gy))
					gy += gt.get_height()
				gx += gt.get_width()
	else:
		ground_y = int(base.y * 0.8)
	var clean := canvas.duplicate() as Image
	var actors: Array[Image] = []
	for f in files:
		var im := load_any(f)
		if im != null:
			actors.append(im)
	# place each actor at three positions across the screen (left / centre / right) on the ground line, and
	# also in the upper middle (for flyers): the worst placement is the score
	var spots := [0.18, 0.5, 0.82]
	var worst_all := 1.0
	var lines: PackedStringArray = []
	var placed := canvas.duplicate() as Image
	var i := 0
	for a in actors:
		var worst := 1.0
		var worst_body := 1.0
		var cover := 1.0
		var clutter := 0.0
		var ratios: Array[float] = []
		var edges: Array[float] = []
		for sx in spots:
			var px := int(base.x * sx) - a.get_width() / 2 + (i * 7) % 23
			for py in [ground_y - a.get_height(), int(base.y * 0.35) - a.get_height() / 2]:
				var pos := Vector2i(px, py)
				var c := actor_contrast(clean, a, pos)
				var b := body_contrast(clean, a, pos)
				var cl := local_clutter(clean, a, pos)
				edges.append(c.x)
				cover = minf(cover, c.y)
				worst_body = minf(worst_body, b)
				clutter = maxf(clutter, cl)
				ratios.append(c.x / maxf(0.02, cl))
		# typical placement (median), so one unlucky spot does not decide; the worst is printed too
		worst = median(edges)
		var ratio := median(ratios)
		var rmin: float = ratios.min()
		var name := files[i].get_file()
		# small actors need more separation than large ones: the required contrast/clutter ratio scales with
		# how small the actor is on screen (1.5 at an eighth of the screen height, 0.9..2.25 at the extremes)
		var need := 1.5 * clampf(0.125 / maxf(0.01, float(a.get_height()) / base.y), 0.6, 1.5)
		var verdict := "OK" if worst >= 0.12 and cover >= 0.5 and ratio >= need else "FAIL"
		lines.append("  %-28s edge contrast %.2f, readable edge %d%%, clutter behind %.2f, contrast/clutter %.1f (needs %.1f; worst spot %.1f)  %s" % [name, worst, int(cover * 100), clutter, ratio, need, rmin, verdict])
		if verdict == "FAIL":
			var why := "low value contrast at its outline" if worst < 0.12 or cover < 0.5 else "the background behind it is busier than the actor stands out"
			warnings.append("%s is hard to read (%s): add a light or dark outline/rim, change the actor's value, or calm the background (lower its contrast, shift its value away from the actors)" % [name, why])
		worst_all = minf(worst_all, worst)
		var pos2 := Vector2i(int(base.x * spots[i % 3]) - a.get_width() / 2 + (i / 3) * a.get_width(), ground_y - a.get_height())
		placed.blend_rect(a, Rect2i(Vector2i.ZERO, a.get_size()), pos2)
		i += 1
	# background busyness behind the play band: std of luma
	var vals: Array[float] = []
	for yy in range(int(base.y * 0.25), ground_y, 2):
		for xx in range(0, base.x, 2):
			vals.append(luma(clean.get_pixel(xx, yy)))
	var mean := 0.0
	for v in vals:
		mean += v
	mean /= maxf(1.0, vals.size())
	var var_ := 0.0
	for v in vals:
		var_ += (v - mean) * (v - mean)
	var sd := sqrt(var_ / maxf(1.0, vals.size()))
	for l in lines:
		print(l)
	print("background behind the play band: mean value %.2f, value spread (std) %.2f%s" % [mean, sd, "  (busy: calm it down)" if sd > 0.16 else ""])
	if sd > 0.16:
		warnings.append("background is busy in value (std %.2f > 0.16): actors will get lost; lower its contrast" % sd)
	# grayscale thumbnail, zoomed for viewing
	var g := placed.duplicate() as Image
	var d := g.get_data()
	for p in range(0, d.size(), 4):
		var l := int(0.2126 * d[p] + 0.7152 * d[p + 1] + 0.0722 * d[p + 2])
		d[p] = l; d[p + 1] = l; d[p + 2] = l
	g = Image.create_from_data(g.get_width(), g.get_height(), false, Image.FORMAT_RGBA8, d)
	# shown at a small viewing size, zoomed x2 with nearest so nothing is sharpened
	var jw := 480
	var jh := 270
	var p1 := placed.duplicate() as Image
	var p2 := g
	if base.x != jw:
		p1.resize(jw, jh, Image.INTERPOLATE_BILINEAR)
		p2 = g.duplicate() as Image
		p2.resize(jw, jh, Image.INTERPOLATE_BILINEAR)
	var z := int(opt("zoom", "2"))
	var both := Image.create(jw * z * 2 + 8, jh * z, false, Image.FORMAT_RGBA8)
	both.fill(Color(0.1, 0.1, 0.1))
	var c1 := upscale(p1, z, true)
	var c2 := upscale(p2, z, true)
	both.blit_rect(c1, Rect2i(Vector2i.ZERO, c1.get_size()), Vector2i.ZERO)
	both.blit_rect(c2, Rect2i(Vector2i.ZERO, c2.get_size()), Vector2i(jw * z + 8, 0))
	save(both, out)
	print("open %s (colour | grayscale at a small size): can you point to the player, every threat and the walkable surface in the grayscale half?" % out)
	return true

# ---------------------------------------------------------------- outline

func cmd_outline() -> bool:
	if files.is_empty():
		print("outline needs --color HEX [--width N] DIR_or_files...")
		return false
	var col := Color.html(opt("color", "1a1420"))
	var wpx := int(opt("width", "1"))
	var paths := PackedStringArray()
	for f in files:
		if DirAccess.dir_exists_absolute(f):
			var d := DirAccess.open(f)
			for fn in d.get_files():
				if fn.ends_with(".png") and not fn.begins_with("_"):
					paths.append(f.path_join(fn))
		else:
			paths.append(f)
	var n := 0
	for p in paths:
		var im := load_any(p)
		if im == null:
			continue
		var w := im.get_width()
		var h := im.get_height()
		var out := Image.create(w + 2 * wpx, h + wpx, false, Image.FORMAT_RGBA8)
		var src := im.get_data()
		var od := out.get_data()
		var ow := w + 2 * wpx
		for y in range(h + wpx):
			for x in range(ow):
				var sx := x - wpx
				var sy := y - wpx
				var a := 0
				if sx >= 0 and sy >= 0 and sx < w and sy < h:
					a = src[(sy * w + sx) * 4 + 3]
				if a >= 128:
					var o := (y * ow + x) * 4
					var q := (sy * w + sx) * 4
					od[o] = src[q]; od[o + 1] = src[q + 1]; od[o + 2] = src[q + 2]; od[o + 3] = src[q + 3]
					continue
				# transparent here: outline if any opaque source pixel within wpx
				var hit := false
				for dy in range(-wpx, wpx + 1):
					for dx in range(-wpx, wpx + 1):
						if absi(dx) + absi(dy) > wpx:
							continue
						var tx := sx + dx
						var ty := sy + dy
						if tx >= 0 and ty >= 0 and tx < w and ty < h and src[(ty * w + tx) * 4 + 3] >= 128:
							hit = true
							break
					if hit:
						break
				if hit and sy < h:
					var o2 := (y * ow + x) * 4
					od[o2] = int(col.r * 255); od[o2 + 1] = int(col.g * 255); od[o2 + 2] = int(col.b * 255); od[o2 + 3] = 255
		out = Image.create_from_data(ow, h + wpx, false, Image.FORMAT_RGBA8, od)
		out.save_png(p)
		n += 1
	print("outlined %d images with #%s (%d px)" % [n, col.to_html(false), wpx])
	return true

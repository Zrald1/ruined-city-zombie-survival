extends SceneTree
# texprep.gd: turn an image_generation output into a game-ready texture for 3D (readable reference tool;
# run it from a scratch project, never inside game/).
#
#   timeout 120 godot --headless --path <scratch_project> --script <path>/texprep.gd -- \
#       in=generated.png out=game/models/tex/stone.png [size=512] [crop=0.08] [mode=tile|sky|plain] \
#       [normal=game/models/tex/stone_n.png] [strength=4] [pixel=64] [preview=work/models/stone_3x3.png]
#
# mode=tile : centre square crop (minus a border, generators vignette their edges), then offset-and-blend so the
#             wrap point falls inside the image (seamless), resize to size x size.
# mode=sky  : keep the 3:2 frame, make only the left/right edges wrap (for PanoramaSkyMaterial), resize to 2:1.
# mode=plain: crop/resize only.
# normal=   : also write a normal map derived from the luminance (bump) of the result.
# pixel=N   : downscale to N x N with nearest filtering for pixel-3D styles (keep filter Nearest in game).
# preview=  : write a 3x3 tiling (tile) or 2x1 (sky) so you can open it and look for seams and landmarks.
# Generated files are often JPEG bytes under a .png name; the loader picks the decoder by the first bytes.

func _initialize() -> void:
	var a := {}
	for s in OS.get_cmdline_user_args():
		var kv := s.split("=", true, 1)
		if kv.size() == 2:
			a[kv[0]] = kv[1]
	if not a.has("in") or not a.has("out"):
		printerr("texprep: need in= and out=")
		quit(1)
		return
	var img := _load_any(String(a["in"]))
	if img == null:
		printerr("texprep: cannot decode ", a["in"])
		quit(1)
		return
	img.convert(Image.FORMAT_RGBA8)
	var mode := String(a.get("mode", "tile"))
	var size := int(a.get("size", "512"))
	var crop := float(a.get("crop", "0.08"))
	if mode == "sky":
		var w := img.get_width()
		var h := img.get_height()
		img = _seam_x(img, int(w * 0.12))
		img.resize(size * 2, size, Image.INTERPOLATE_LANCZOS)
	else:
		var w := img.get_width()
		var h := img.get_height()
		var side := int(min(w, h) * (1.0 - 2.0 * crop))
		img = img.get_region(Rect2i((w - side) / 2, (h - side) / 2, side, side))
		if mode == "tile":
			img = _seamless(img)
		img.resize(size, size, Image.INTERPOLATE_LANCZOS)
	if a.has("pixel"):
		var n := int(a["pixel"])
		img.resize(n, n, Image.INTERPOLATE_BILINEAR)
	_mkdir_for(String(a["out"]))
	img.save_png(String(a["out"]))
	print("texprep: wrote ", a["out"], " ", img.get_size(), " mean_luma=", snappedf(_mean_luma(img), 0.01))
	if a.has("normal"):
		var n_img := img.duplicate() as Image
		n_img.bump_map_to_normal_map(float(a.get("strength", "4")))
		_mkdir_for(String(a["normal"]))
		n_img.save_png(String(a["normal"]))
		print("texprep: wrote normal ", a["normal"])
	if a.has("preview"):
		var nx := 2 if mode == "sky" else 3
		var ny := 1 if mode == "sky" else 3
		var src := img.duplicate() as Image
		if src.get_width() > 256 and mode != "sky":
			src.resize(256, 256, Image.INTERPOLATE_BILINEAR)
		var pv := Image.create(src.get_width() * nx, src.get_height() * ny, false, Image.FORMAT_RGBA8)
		for i in range(nx):
			for j in range(ny):
				pv.blit_rect(src, Rect2i(Vector2i.ZERO, src.get_size()), Vector2i(i * src.get_width(), j * src.get_height()))
		_mkdir_for(String(a["preview"]))
		pv.save_png(String(a["preview"]))
		print("texprep: wrote preview ", a["preview"])
	quit(0)

func _load_any(path: String) -> Image:
	var bytes := FileAccess.get_file_as_bytes(path)
	if bytes.size() < 4:
		return null
	var img := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	if bytes[0] == 0x89 and bytes[1] == 0x50:
		err = img.load_png_from_buffer(bytes)
	elif bytes[0] == 0xFF and bytes[1] == 0xD8:
		err = img.load_jpg_from_buffer(bytes)
	elif bytes[0] == 0x52 and bytes[1] == 0x49:
		err = img.load_webp_from_buffer(bytes)
	return img if err == OK else null

# Blend the image with a copy offset by half its size; the original's edges (which do not wrap) are replaced by
# the offset copy's centre, and the offset copy's centre seam is hidden under the original.
func _seamless(src: Image) -> Image:
	var w := src.get_width()
	var h := src.get_height()
	var out := Image.create(w, h, false, Image.FORMAT_RGBA8)
	for y in range(h):
		var fy := absf(float(y) / (h - 1) * 2.0 - 1.0)
		for x in range(w):
			var fx := absf(float(x) / (w - 1) * 2.0 - 1.0)
			var edge := maxf(fx, fy)
			var k := smoothstep(0.55, 0.95, edge)
			var c0 := src.get_pixel(x, y)
			var c1 := src.get_pixel((x + w / 2) % w, (y + h / 2) % h)
			out.set_pixel(x, y, c0.lerp(c1, k))
	return out

# Make only the horizontal wrap seamless (cross-fade the outer band of each side into the other side).
func _seam_x(src: Image, band: int) -> Image:
	var w := src.get_width()
	var h := src.get_height()
	var out := src.duplicate() as Image
	for y in range(h):
		for i in range(band):
			var k := 0.5 * (1.0 - float(i) / band)
			var l := src.get_pixel(i, y)
			var r := src.get_pixel(w - 1 - i, y)
			out.set_pixel(i, y, l.lerp(r, k))
			out.set_pixel(w - 1 - i, y, r.lerp(l, k))
	return out

func _mean_luma(img: Image) -> float:
	var s := 0.0
	var n := 0
	var step := maxi(1, img.get_width() / 64)
	for y in range(0, img.get_height(), step):
		for x in range(0, img.get_width(), step):
			var c := img.get_pixel(x, y)
			s += 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
			n += 1
	return s / maxf(n, 1.0)

func _mkdir_for(path: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())

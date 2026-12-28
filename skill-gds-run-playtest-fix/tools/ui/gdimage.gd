## gdimage.gd — a headless picture worker driven by the skill's Python helpers
## (palette.py, mockup_compare.py, fonts.py). gdimage.py launches it as
## `godot --headless --script gdimage.gd -- job.json`; the job's result JSON
## lands where the job says. Godot handles decoding, scaling, rect blending
## and text through the TextServer glyph atlas, all without a display, and
## hands raw RGB8 bytes back for Python to do the maths on. Never game code.
extends SceneTree

var sizes := {}  # output label -> Vector2i recorded by a mark step
var fonts := {}  # label -> Font; a blank label means the engine built-in face
var TS: TextServer


func _init() -> void:
	var cli_args := OS.get_cmdline_user_args()
	TS = TextServerManager.get_primary_interface()
	if cli_args.is_empty():
		printerr("usage: godot --headless --script gdimage.gd -- job.json")
		quit(2)
		return
	var job = JSON.parse_string(FileAccess.get_file_as_string(cli_args[0]))
	if typeof(job) != TYPE_DICTIONARY:
		printerr("gdimage: bad job file " + cli_args[0])
		quit(2)
		return
	var result := {"ops": []}
	var exit := 0
	for font_label in job.get("fonts", {}):
		fonts[font_label] = _load_font(job["fonts"][font_label])
	# Second pass: every face is in `fonts` now, so fallbacks can resolve.
	for font_label in job.get("fonts", {}):
		var spec: Dictionary = job["fonts"][font_label]
		var is_font_file := fonts[font_label] is FontFile
		if is_font_file and spec.has("fallbacks"):
			var fallback_list: Array[Font] = []
			for fallback_name in spec["fallbacks"]:
				var fallback_font = fonts.get(fallback_name)
				if fallback_font != null:
					fallback_list.append(fallback_font)
			(fonts[font_label] as FontFile).fallbacks = fallback_list
	for op in job.get("ops", []):
		var step_out: Dictionary
		var op_kind := String(op.get("op", ""))
		if op_kind == "load":
			step_out = _op_load(op)
		elif op_kind == "render":
			step_out = _op_render(op)
		elif op_kind == "measure":
			step_out = _op_measure(op)
		else:
			step_out = {"error": "unknown op %s" % op.get("op")}
		result["ops"].append(step_out)
		if step_out.has("error"):
			result["error"] = step_out["error"]
			exit = 1
			break
	var out_path := str(job.get("result", cli_args[0] + ".result.json"))
	var out_handle := FileAccess.open(out_path, FileAccess.WRITE)
	out_handle.store_string(JSON.stringify(result))
	out_handle.close()
	quit(exit)


# ------------------------------------------------------------------------------------------------ typefaces
func _load_font(spec) -> Font:
	var path_str := String(spec.get("path", "")) if spec != null else ""
	if spec == null or path_str == "":
		return ThemeDB.fallback_font
	var raw_bytes := FileAccess.get_file_as_bytes(spec["path"])
	if raw_bytes.is_empty():
		return null
	var face_font := FontFile.new()
	face_font.allow_system_fallback = false
	face_font.subpixel_positioning = TextServer.SUBPIXEL_POSITIONING_DISABLED
	face_font.data = raw_bytes
	if spec.get("pixel", false):
		face_font.generate_mipmaps = false
		face_font.hinting = TextServer.HINTING_NONE
		face_font.antialiasing = TextServer.FONT_ANTIALIASING_NONE
	return face_font


func _font(name) -> Font:
	if name == null:
		return ThemeDB.fallback_font
	if String(name) == "":
		return ThemeDB.fallback_font
	var found: Variant = fonts.get(name)
	return found


func _string_w(font: Font, size: int, text: String) -> float:
	var size_vec := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, size)
	return size_vec.x


func _wrap(font: Font, size: int, text: String, width: float) -> Array:
	var wrapped_lines := []
	var cur_line := ""
	for piece in text.split(" ", false):
		var trial := (cur_line + " " + piece).strip_edges()
		var fits_here := cur_line == "" or _string_w(font, size, trial) <= width
		if fits_here:
			cur_line = trial
		else:
			wrapped_lines.append(cur_line)
			cur_line = piece
	if cur_line != "":
		wrapped_lines.append(cur_line)
	return wrapped_lines


# ------------------------------------------------------------------------------------------------ loading
## load op: {"op":"load","src":path,"name":n,"steps":[["thumb",160,160],["resize",w,h],["resize_w",w],["cover",w,h],
##  ["cover_as",name],["resize_as",name],["mark",name],["raw",path]]}
##  yields {"w","h" (final),"src_w","src_h","raw":[{"path","w","h"}]}
func _op_load(op: Dictionary) -> Dictionary:
	var pic := Image.load_from_file(op["src"])
	var unreadable := pic == null or pic.is_empty()
	if unreadable:
		return {"error": "cannot read image %s" % op["src"]}
	if pic.is_compressed():
		pic.decompress()
	pic.convert(Image.FORMAT_RGB8)
	var result := {"src_w": pic.get_width(), "src_h": pic.get_height(), "raw": []}
	for step in op.get("steps", []):
		var step_kind := String(step[0])
		if step_kind == "thumb":
			# PIL Image.thumbnail: fit inside the box, keep aspect_ratio, never enlarge
			var box_width := int(step[1])
			var box_height := int(step[2])
			var cur_width := pic.get_width()
			var cur_height := pic.get_height()
			var must_shrink := box_width < cur_width or box_height < cur_height
			if must_shrink:
				var aspect_ratio := float(cur_width) / cur_height
				var wide := float(box_width) / box_height >= aspect_ratio
				if wide:
					box_width = _round_aspect(box_height * aspect_ratio, aspect_ratio, box_height, true)
				else:
					box_height = _round_aspect(box_width / aspect_ratio, aspect_ratio, box_width, false)
				pic.resize(box_width, box_height, Image.INTERPOLATE_LANCZOS)
		elif step_kind == "resize":
			pic.resize(int(step[1]), int(step[2]), Image.INTERPOLATE_LANCZOS)
		elif step_kind == "resize_w":
			var target_width := int(step[1])
			var scaled_height := maxi(1, int(round(float(target_width) * pic.get_height() / pic.get_width())))
			pic.resize(target_width, scaled_height, Image.INTERPOLATE_LANCZOS)
		elif step_kind == "resize_as":
			var named_size: Vector2i = sizes[step[1]]
			pic.resize(named_size.x, named_size.y, Image.INTERPOLATE_LANCZOS)
		elif step_kind == "cover" or step_kind == "cover_as":
			var target_w: int
			var target_h: int
			if step_kind == "cover":
				target_w = int(step[1])
				target_h = int(step[2])
			else:
				var named_size2: Vector2i = sizes[step[1]]
				target_w = named_size2.x
				target_h = named_size2.y
			var scale_k := maxf(float(target_w) / pic.get_width(), float(target_h) / pic.get_height())
			var resized_w := maxi(target_w, int(round(pic.get_width() * scale_k)))
			var resized_h := maxi(target_h, int(round(pic.get_height() * scale_k)))
			pic.resize(resized_w, resized_h, Image.INTERPOLATE_LANCZOS)
			var crop_rect := Rect2i((resized_w - target_w) / 2, (resized_h - target_h) / 2, target_w, target_h)
			pic = pic.get_region(crop_rect)
		elif step_kind == "mark":
			# remember the current size for a later cover_as / resize_as
			sizes[step[1]] = pic.get_size()
		elif step_kind == "raw":
			var raw_out := FileAccess.open(step[1], FileAccess.WRITE)
			raw_out.store_buffer(pic.get_data())
			raw_out.close()
			var raw_record := {"path": step[1], "w": pic.get_width(), "h": pic.get_height()}
			result["raw"].append(raw_record)
	result["w"] = pic.get_width()
	result["h"] = pic.get_height()
	return result


func _round_aspect(number: float, aspect: float, other: int, solving_x: bool) -> int:
	var low := maxi(int(floor(number)), 1)
	var high := maxi(int(ceil(number)), 1)
	var err_low: float
	var err_high: float
	if solving_x:
		err_low = absf(aspect - float(low) / other)
		err_high = absf(aspect - float(high) / other)
	else:
		err_low = absf(aspect - float(other) / low)
		err_high = absf(aspect - float(other) / high)
	if err_low <= err_high:
		return low
	return high


# ------------------------------------------------------------------------------------------------ measuring
## measure op: {"op":"measure","items":[{"font":n,"size":s,"text":t,"wrap":px?},{"font":n,"chars":"..."}]}
##  yields {"items":[{"w":px,"ascent":px,"lines":[..]} | {"missing":"..."}]}   (missing = not in that face itself)
func _op_measure(op: Dictionary) -> Dictionary:
	var results := []
	for it in op.get("items", []):
		var face := _font(it.get("font"))
		if face == null:
			return {"error": "font %s did not load" % it.get("font")}
		if it.has("chars"):
			var font_rid: RID = face.get_rids()[0]
			var missing_chars := ""
			for ch in String(it["chars"]):
				var present := TS.font_has_char(font_rid, ch.unicode_at(0))
				if not present:
					missing_chars += ch
			results.append({"missing": missing_chars})
			continue
		var size := int(it.get("size", 16))
		var text := String(it.get("text", ""))
		var entry := {"w": _string_w(face, size, text), "ascent": face.get_ascent(size)}
		if it.has("wrap"):
			entry["lines"] = _wrap(face, size, text, float(it["wrap"]))
		results.append(entry)
	return {"items": results}


# ------------------------------------------------------------------------------------------------ rendering
## render op: {"op":"render","w","h","bg":[r,g,b],"out":png,"items":[
##   items: {"t":"raw","path","w","h","x","y"}, {"t":"rect","x","y","w","h","color":[r,g,b,a?]},
##   {"t":"text","x","y","text","size","color":[r,g,b,a?],"font":name|null}]}   (text x,y = left, top of line; header reworded)
func _op_render(op: Dictionary) -> Dictionary:
	var W: int = int(op["w"])
	var H := int(op["h"])
	var pic := Image.create(W, H, false, Image.FORMAT_RGB8)
	var bg := _col(op.get("bg", [0, 0, 0]))
	pic.fill(bg)
	var text_good := true
	for item in op.get("items", []):
		var item_type := String(item["t"])
		if item_type == "raw":
			var raw_data := FileAccess.get_file_as_bytes(item["path"])
			var source_img := Image.create_from_data(int(item["w"]), int(item["h"]), false, Image.FORMAT_RGB8, raw_data)
			var source_rect := Rect2i(0, 0, source_img.get_width(), source_img.get_height())
			var dest_pos := Vector2i(int(item["x"]), int(item["y"]))
			pic.blit_rect(source_img, source_rect, dest_pos)
		elif item_type == "rect":
			var rect_color := _col(item["color"])
			_rect(pic, int(item["x"]), int(item["y"]), int(item["w"]), int(item["h"]), rect_color)
		elif item_type == "text":
			var font := _font(item.get("font"))
			var no_font := font == null or font.get_rids().is_empty()
			if no_font:
				text_good = false
				continue
			var draw_at := Vector2(float(item["x"]), float(item["y"]))
			_text(pic, font, int(item.get("size", 16)), draw_at, String(item["text"]), _col(item["color"]))
	var save_err := pic.save_png(op["out"])
	if save_err != OK:
		return {"error": "cannot write %s (%s)" % [op["out"], error_string(save_err)]}
	return {"out": op["out"], "w": W, "h": H, "text": text_good}


func _col(c) -> Color:
	var alpha := int(c[3]) if c.size() > 3 else 255
	return Color8(int(c[0]), int(c[1]), int(c[2]), alpha)


func _rect(img: Image, x: int, y: int, w: int, h: int, c: Color) -> void:
	var is_degenerate := w <= 0 or h <= 0
	if is_degenerate:
		return
	if c.a >= 0.999:
		var area := Rect2i(x, y, w, h)
		img.fill_rect(area, c)
		return
	var canvas_rect := Rect2i(0, 0, img.get_width(), img.get_height())
	var clipped := Rect2i(x, y, w, h).intersection(canvas_rect)
	if clipped.size.x <= 0 or clipped.size.y <= 0:
		return
	var region := img.get_region(clipped)
	region.convert(Image.FORMAT_RGBA8)
	var fill_img := Image.create(clipped.size.x, clipped.size.y, false, Image.FORMAT_RGBA8)
	fill_img.fill(c)
	var full_rect := Rect2i(Vector2i.ZERO, clipped.size)
	region.blend_rect(fill_img, full_rect, Vector2i.ZERO)
	region.convert(Image.FORMAT_RGB8)
	img.blit_rect(region, full_rect, clipped.position)


## Draws a single line and hands back the pen x afterwards. Glyphs come from the TextServer's CPU glyph atlas
## (works under --headless); a missing glyph becomes a hollow box like Godot's hex box.
func _text(img: Image, font: Font, size: int, pos: Vector2, text: String, c: Color) -> float:
	var line := TextLine.new()
	line.add_string(text, font, size)
	var line_rid := line.get_rid()
	var shaped := TS.shaped_text_get_glyphs(line_rid)
	var cursor := Vector2(pos.x, pos.y + line.get_line_ascent())
	var W := img.get_width()
	var H := img.get_height()
	for glyph in shaped:
		for _rep in range(int(glyph.get("repeat", 1))):
			var glyph_font_rid: RID = glyph["font_rid"]
			var glyph_idx: int = glyph["index"]
			var flags: int = glyph["flags"]
			var glyph_pos: Vector2 = cursor + glyph["offset"]
			var drawn := glyph_font_rid != RID() and glyph_idx != 0
			if drawn:
				_glyph(img, W, H, glyph_font_rid, int(glyph["font_size"]), glyph_idx, glyph_pos, c)
			else:
				var invalid := (flags & TextServer.GRAPHEME_IS_VALID) == 0
				var blank := (flags & TextServer.GRAPHEME_IS_SPACE) == 0
				if invalid and blank:
					var box_width := maxi(3, int(size * 0.5))
					var box_height := maxi(4, int(size * 0.7))
					var box_x := int(glyph_pos.x) + 1
					var box_y := int(cursor.y) - box_height
					for col_x in range(box_width):
						_px(img, W, H, box_x + col_x, box_y, c, 1.0)
						_px(img, W, H, box_x + col_x, box_y + box_height - 1, c, 1.0)
					for row_y in range(box_height):
						_px(img, W, H, box_x, box_y + row_y, c, 1.0)
						_px(img, W, H, box_x + box_width - 1, box_y + row_y, c, 1.0)
		cursor.x += float(glyph["advance"])
	return cursor.x


func _glyph(img: Image, W: int, H: int, frid: RID, fsize: int, gi: int, pos: Vector2, c: Color) -> void:
	var glyph_size := Vector2i(fsize, 0)
	TS.font_render_glyph(frid, glyph_size, gi)
	var tex_idx := TS.font_get_glyph_texture_idx(frid, glyph_size, gi)
	if tex_idx < 0:
		return
	var uv_rect := TS.font_get_glyph_uv_rect(frid, glyph_size, gi)
	var glyph_off := TS.font_get_glyph_offset(frid, glyph_size, gi)
	var atlas_img := TS.font_get_texture_image(frid, glyph_size, tex_idx)
	if atlas_img == null:
		return
	var is_colored := atlas_img.get_format() == Image.FORMAT_RGBA8
	var dst_x := int(floor(pos.x + glyph_off.x))
	var dst_y := int(floor(pos.y + glyph_off.y))
	var src_x := int(uv_rect.position.x)
	var src_y := int(uv_rect.position.y)
	for row_y in range(int(uv_rect.size.y)):
		var dst_y2 := dst_y + row_y
		var row_out := dst_y2 < 0 or dst_y2 >= H
		if row_out:
			continue
		for col_x in range(int(uv_rect.size.x)):
			var dst_x2 := dst_x + col_x
			var col_out := dst_x2 < 0 or dst_x2 >= W
			if col_out:
				continue
			var sample := atlas_img.get_pixel(src_x + col_x, src_y + row_y)
			if sample.a <= 0.0:
				continue
			if is_colored:
				_px(img, W, H, dst_x2, dst_y2, Color(sample.r, sample.g, sample.b), sample.a * c.a)
			else:
				_px(img, W, H, dst_x2, dst_y2, c, sample.a * c.a)


func _px(img: Image, W: int, H: int, x: int, y: int, c: Color, a: float) -> void:
	var outside := x < 0 or y < 0 or x >= W or y >= H
	if outside:
		return
	if a >= 0.999:
		var opaque := Color(c.r, c.g, c.b)
		img.set_pixel(x, y, opaque)
		return
	var dst_pixel := img.get_pixel(x, y)
	var mixed := Color(dst_pixel.r + (c.r - dst_pixel.r) * a, dst_pixel.g + (c.g - dst_pixel.g) * a, dst_pixel.b + (c.b - dst_pixel.b) * a)
	img.set_pixel(x, y, mixed)

extends Node
## ui_probe.gd — dropped in by ui_probe.py as the FIRST autoload of a THROWAWAY
## copy of the project (the original is never touched). It drives the game with
## genuine input events (Input.parse_input_event) and reports every visible
## Control at a handful of moments:
##   UIP {"kind":"geom"|"snap"|"info", ...}   one JSON object per line, read by ui_probe.py
## Args (after --): --uip-size=WxH --uip-ratio=16x9 [--uip-shots=DIR] [--uip-keys=1.5:enter,4:p] [--uip-at=1,5]
## Rects come out in WINDOW pixels (stretch transform already applied), so
## thresholds are measured against what a player actually sees.

var fpath := ""
var mouse := Vector2.ZERO
var VH := 720.0
var VW := 1280.0
var game: Object = null
var fno := 0
var on := false
var at_arg := ""
var keys_arg := ""
var shots := ""
var ratio := "16x9"
var size_arg := Vector2i(1280, 720)

const KEYMAP := {"enter": KEY_ENTER, "space": KEY_SPACE, "escape": KEY_ESCAPE,
	"esc": KEY_ESCAPE, "tab": KEY_TAB, "up": KEY_UP, "down": KEY_DOWN,
	"left": KEY_LEFT, "right": KEY_RIGHT, "backspace": KEY_BACKSPACE, "shift": KEY_SHIFT}
const PLAY := ["playing", "play", "game", "running", "run", "active",
	"ingame", "in_game", "gameplay", "live", "racing", "started"]
const TITLE := ["title", "menu", "main_menu", "mainmenu", "start",
	"start_screen", "splash", "attract", "press_start", "intro"]
const ENDS := ["won", "win", "victory", "lost", "lose", "gameover",
	"game_over", "dead", "over", "defeat", "complete", "finished", "end", "results"]


func _enter_tree() -> void:
	for arg in OS.get_cmdline_user_args():
		var value: String = arg.get_slice("=", 1) if arg.contains("=") else ""
		if arg.begins_with("--uip-size="):
			var p := value.split("x")
			size_arg = Vector2i(int(p[0]), int(p[1]))
			on = true
		elif arg.begins_with("--uip-ratio="):
			ratio = value
		elif arg.begins_with("--uip-shots="):
			shots = value
		elif arg.begins_with("--uip-keys="):
			keys_arg = value
		elif arg.begins_with("--uip-at="):
			at_arg = value
	if not on:
		return
	# A headless run starts with a tiny root viewport; force the wanted size first.
	get_tree().root.size = size_arg
	process_mode = Node.PROCESS_MODE_ALWAYS
	process_priority = -100000
	if DisplayServer.get_name() != "headless":
		# Draw only the frames we capture.
		RenderingServer.render_loop_enabled = false


func _ready() -> void:
	# Start the run once this node has entered the tree.
	if on == true:
		_run.call_deferred()  # deferred so _ready finishes first


func out(kind: String, d: Dictionary) -> void:
	# Tag every payload the same way so the Python side can sort by kind.
	d["kind"] = kind
	d["ratio"] = ratio
	d["t"] = snappedf(fno / 60.0, 0.01)
	print("UIP " + JSON.stringify(d))  # one JSON object per line


func step(n: int = 1) -> void:
	# Advance n frames, counting each one.
	for _tick in n:
		await get_tree().process_frame
		fno = fno + 1


func wait_until(t: float) -> void:
	var target := int(round(t * 60.0))
	if target > fno:
		await step(target - fno)


# ------------------------------------------------------------------ input events
func key(code: int, down: bool) -> void:
	var evt := InputEventKey.new()
	evt.keycode = code as Key
	evt.physical_keycode = code as Key
	evt.key_label = code as Key
	evt.pressed = down
	if down and code >= 32 and code < 127:
		evt.unicode = code + 32 if (code >= 65 and code <= 90) else code
	Input.parse_input_event(evt)


func tap_key(code: int) -> void:
	# Press, hold briefly, release.
	key(code, true)  # press
	await step(4)
	key(code, false)  # release
	await step(1)  # settle after release


func to_win(p: Vector2) -> Vector2:
	var xf := get_tree().root.get_final_transform()
	return xf * p


func click(p: Vector2) -> void:
	var motion := InputEventMouseMotion.new()
	motion.position = to_win(p)
	motion.global_position = motion.position
	Input.parse_input_event(motion)
	await step(1)
	for down in [true, false]:
		var btn := InputEventMouseButton.new()
		btn.position = to_win(p)
		btn.global_position = btn.position
		btn.button_index = MOUSE_BUTTON_LEFT
		btn.pressed = down
		btn.button_mask = 1 if down else 0
		Input.parse_input_event(btn)
		var settle := 4 if down else 1
		await step(settle)


func act_key(action: String) -> int:
	for ev in InputMap.action_get_events(action):  # scan the action's bindings
		if ev is InputEventKey:
			var key_evt: InputEventKey = ev
			var code_out: int = key_evt.keycode if key_evt.keycode != KEY_NONE else (key_evt.physical_keycode if key_evt.physical_keycode != KEY_NONE else key_evt.key_label)
			if code_out != KEY_NONE:
				return code_out
	return KEY_NONE  # no usable key


func press(name: String) -> void:
	var key_name := name.strip_edges().to_lower()
	if key_name == "click":
		await click(get_tree().root.get_visible_rect().get_center())
	elif KEYMAP.has(key_name):
		await tap_key(KEYMAP[key_name])
	elif InputMap.has_action(name.strip_edges()) and act_key(name.strip_edges()) != KEY_NONE:
		await tap_key(act_key(name.strip_edges()))
	elif key_name.length() == 1:
		await tap_key(OS.find_keycode_from_string(key_name.to_upper()))
	else:
		var found_code := OS.find_keycode_from_string(name.strip_edges())
		if found_code != KEY_NONE:
			await tap_key(found_code)


# ------------------------------------------------------------------ game state
func find_game() -> void:
	game = get_node_or_null("/root/Game")  # preferred root node
	if game != null:
		return
	for candidate in get_tree().root.get_children():
		if candidate != self and "state" in candidate:
			game = candidate
			return
	var scene := get_tree().current_scene
	if scene != null and "state" in scene:
		game = scene


func state() -> String:
	var no_game := game == null or not is_instance_valid(game)
	if no_game or not ("state" in game):
		return "none"
	var v: Variant = game.get("state")
	if typeof(v) == TYPE_INT and game.get_script() != null:
		var constants: Dictionary = game.get_script().get_script_constant_map()
		for const_name in constants:
			if typeof(constants[const_name]) == TYPE_DICTIONARY:
				for const_key in constants[const_name]:
					if typeof(constants[const_name][const_key]) == TYPE_INT and constants[const_name][const_key] == v:
						v = const_key
	var lowered := str(v).to_lower()
	var s := lowered.replace(" ", "_").replace("-", "_").trim_prefix("state_")
	return s  # normalised state name


func kind_of(s: String) -> String:
	if s.contains("pause") or get_tree().paused:
		return "pause"
	if PLAY.has(s):
		return "play"
	for tag: String in TITLE:
		if s == tag or s.contains("title") or s.contains("menu"):
			return "title"
	for tag: String in ENDS:
		if s == tag or s.contains(tag):
			return "end"
	if s == "none":
		return "unknown"
	return "other"


func texts() -> Dictionary:
	var seen := {}
	for candidate in all_nodes():
		var is_text_node := candidate is Label or candidate is Button or candidate is RichTextLabel
		if is_text_node and (candidate as Control).is_visible_in_tree():
			var label_text := text_of(candidate).strip_edges()
			if label_text != "":
				seen[label_text] = true
	return seen


func left_screen(pre: Dictionary, pre_scene: Node) -> bool:
	var current := get_tree().current_scene
	if current != pre_scene:
		return true
	if pre.size() == 0:
		return false
	var current_texts := texts()
	var gone_count := 0
	for label_text in pre:
		if not current_texts.has(label_text):
			gone_count += 1
	return gone_count >= max(1, int(ceil(pre.size() * 0.6)))


# ------------------------------------------------------------------ tree dump
func all_nodes() -> Array:
	var collected := []
	var pending := [get_tree().root]
	while not pending.is_empty() and collected.size() < 5000:
		var node_item: Node = pending.pop_back()
		if node_item == self:
			continue
		collected.append(node_item)
		var children := node_item.get_children()
		for i in range(children.size() - 1, -1, -1):
			pending.append(children[i])
	return collected


func text_of(n: Node) -> String:
	if n is RichTextLabel:  # rich text reads its parsed text
		var rtl := n as RichTextLabel
		return rtl.get_parsed_text()
	if n is Label or n is Button or n is LineEdit:
		var label_text: String = n.text
		if n is Label and (n as Label).uppercase:
			label_text = label_text.to_upper()
		return label_text
	return String()


func alpha(n: Node) -> float:
	var opacity := 1.0
	var walker: Node = n
	var first := true
	while walker != null:
		if walker is CanvasItem:
			var canvas_item := walker as CanvasItem
			opacity *= canvas_item.modulate.a * (canvas_item.self_modulate.a if first else 1.0)
		if walker is CanvasLayer and not (walker as CanvasLayer).visible:
			return 0.0
		first = false
		walker = walker.get_parent()
	return opacity


func layer_of(n: Node) -> int:
	var walker := n.get_parent()
	while walker != null:
		if walker is CanvasLayer:
			return (walker as CanvasLayer).layer
		walker = walker.get_parent()
	return 0  # no canvas layer above


func is_world(n: Node) -> bool:
	var walker := n.get_parent()
	while walker != null:
		if walker is Node2D or walker is Node3D:
			return true
		if walker is CanvasLayer:
			return false
		walker = walker.get_parent()
	return false  # reached the top without a 2D/3D parent


func fill_of(c: Control) -> float:
	## strength with which this control paints its own rect (0 means an invisible container)
	if c is ColorRect:
		return (c as ColorRect).color.a
	var style_name := ""
	if c is Panel or c is PanelContainer:
		style_name = "panel"
	elif c is Button:
		style_name = "normal"
	elif c is ProgressBar:
		style_name = "background"
	elif c is LineEdit:
		style_name = "normal"
	if style_name != "":
		var style_box: StyleBox = c.get_theme_stylebox(style_name)
		if style_box is StyleBoxFlat:
			var flat_box: StyleBoxFlat = style_box
			var border_total: int = flat_box.border_width_left + flat_box.border_width_top
			return max(flat_box.bg_color.a if flat_box.draw_center else 0.0, 0.3 if border_total > 0 and flat_box.border_color.a > 0.3 else 0.0)
		if style_box is StyleBoxTexture:
			return 1.0
		return 0.0  # no recognised stylebox paint
	# Texture-backed controls paint fully when they actually hold a texture.
	if c is TextureRect:
		return 1.0 if (c as TextureRect).texture != null else 0.0  # textured
	if c is NinePatchRect:
		var patch_tex := (c as NinePatchRect).texture
		return 1.0 if patch_tex != null else 0.0
	if c is TextureProgressBar:
		return 1.0  # progress bars always paint
	return 0.0  # nothing paints here


func font_info(c: Control) -> Array:
	## [face id, point size, colour, outline]
	var face: Font = null
	var pt_size := 16
	var ink := Color.WHITE
	var outline := 0
	if c is RichTextLabel:
		face = c.get_theme_font("normal_font")
		pt_size = c.get_theme_font_size("normal_font_size")
		ink = c.get_theme_color("default_color")
		outline = c.get_theme_constant("outline_size")
	else:
		face = c.get_theme_font("font")
		pt_size = c.get_theme_font_size("font_size")
		ink = c.get_theme_color("font_color")
		outline = c.get_theme_constant("outline_size")
		if c is Label and (c as Label).label_settings != null:
			var settings: LabelSettings = (c as Label).label_settings
			if settings.font != null:
				face = settings.font
			pt_size = settings.font_size
			ink = settings.font_color
			outline = settings.outline_size if settings.outline_color.a > 0.3 else 0
			if settings.shadow_color.a > 0.3 and settings.shadow_size > 0:
				outline = max(outline, settings.shadow_size)
		if c.get_theme_color("font_shadow_color").a > 0.3:
			outline = max(outline, 1)
	var font_id := "none"
	fpath = ""
	if face != null:
		var base_face: Font = face
		if face is FontVariation and (face as FontVariation).base_font != null:
			base_face = (face as FontVariation).base_font
		if base_face == ThemeDB.fallback_font or face == ThemeDB.fallback_font:
			font_id = "default"
		elif base_face.resource_path != "":
			font_id = base_face.resource_path.get_file()
			fpath = base_face.resource_path
		elif base_face is FontFile and (base_face as FontFile).get_meta("path", "") != "":
			font_id = str(base_face.get_meta("path")).get_file()
		elif base_face is SystemFont:
			font_id = "system:" + ",".join((base_face as SystemFont).font_names)
		else:
			var face_name := base_face.get_font_name()
			font_id = "custom:" + (face_name if face_name != "" else base_face.get_class())
	return [face, pt_size, ink, outline, font_id]


func text_box(c: Control, f: Font, fs: int) -> Rect2:
	## local rect of the text raw_lines (line boxes trimmed toward glyph ink)
	if f == null:
		return Rect2(Vector2.ZERO, c.size)
	if c is RichTextLabel:
		var rtl: RichTextLabel = c
		var max_width := rtl.size.x
		var label_text := rtl.text
		if not (label_text.contains("[center]") or label_text.contains("[right]") or label_text.contains("[fill]")):
			max_width = min(rtl.size.x, float(rtl.get_content_width()))
		var h := float(rtl.get_content_height())
		return Rect2(0, h * 0.06, max_width, h * 0.88)
	var label_text := text_of(c).strip_edges(false, true)
	var line_height: float = f.get_height(fs)
	var text_size := Vector2.ZERO
	var wrap: bool = ("autowrap_mode" in c) and c.autowrap_mode != TextServer.AUTOWRAP_OFF
	if wrap and c.size.x > 4:
		text_size = f.get_multiline_string_size(label_text, HORIZONTAL_ALIGNMENT_LEFT, c.size.x, fs)
		text_size.x = min(text_size.x, c.size.x)
	else:
		var max_width := 0.0
		var raw_lines := label_text.split("\n")
		for line_text in raw_lines:
			max_width = max(max_width, f.get_string_size(line_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x)
		text_size = Vector2(max_width, line_height * raw_lines.size())
	var left := 0.0
	var top := 0.0
	var halign := HORIZONTAL_ALIGNMENT_CENTER
	if c is Label:
		halign = (c as Label).horizontal_alignment
		var valign := (c as Label).vertical_alignment
		if valign == VERTICAL_ALIGNMENT_CENTER:
			top = (c.size.y - text_size.y) / 2.0
		elif valign == VERTICAL_ALIGNMENT_BOTTOM:
			top = c.size.y - text_size.y
	elif c is Button:
		halign = (c as Button).alignment
		top = (c.size.y - text_size.y) / 2.0
		var style_box: StyleBox = c.get_theme_stylebox("normal")
		var inner_width: float = c.size.x - (style_box.get_margin(SIDE_LEFT) + style_box.get_margin(SIDE_RIGHT) if style_box != null else 0.0)
		if (c as Button).icon != null:
			inner_width -= (c as Button).icon.get_width()
		text_size.x = text_size.x if text_size.x <= inner_width + 1 else text_size.x  # keep full width: overflow is measured from it
	elif c is LineEdit:
		halign = (c as LineEdit).alignment
		top = (c.size.y - text_size.y) / 2.0
	if halign == HORIZONTAL_ALIGNMENT_CENTER:
		left = (c.size.x - text_size.x) / 2.0
	elif halign == HORIZONTAL_ALIGNMENT_RIGHT:
		left = c.size.x - text_size.x
	return Rect2(left, top + line_height * 0.18, text_size.x, max(1.0, text_size.y - line_height * 0.36))


func wrect(xf: Transform2D, r: Rect2) -> Array:
	var corners := [xf * r.position, xf * Vector2(r.end.x, r.position.y), xf * Vector2(r.position.x, r.end.y), xf * r.end]
	var bounds := Rect2(corners[0], Vector2.ZERO)
	for corner in corners:
		bounds = bounds.expand(corner)
	return [snappedf(bounds.position.x, 0.1), snappedf(bounds.position.y, 0.1), snappedf(bounds.size.x, 0.1), snappedf(bounds.size.y, 0.1)]


func dump() -> Array:
	var entries := []
	var by_id := {}
	var root := get_tree().root
	var final_xf := root.get_final_transform()
	var all_nodes_list := all_nodes()
	for i in all_nodes_list.size():
		var node_item: Node = all_nodes_list[i]
		if not (node_item is Control):
			continue
		var c: Control = node_item
		if not c.is_visible_in_tree() or c.get_viewport() != root:
			continue
		var opacity := alpha(c)
		if opacity < 0.1:
			continue
		var xf: Transform2D = final_xf * c.get_global_transform_with_canvas()
		var parent_node := c.get_parent()
		var parent_idx := -1
		var walker := parent_node
		while walker != null and not (walker is CanvasLayer) and not (walker is Viewport):
			if walker is Control and by_id.has(walker.get_instance_id()):
				parent_idx = by_id[walker.get_instance_id()]
				break
			walker = walker.get_parent()
		var entry := {"i": entries.size(), "p": str(c.get_path()).trim_prefix("/root/"), "c": c.get_class(), "r": wrect(xf, Rect2(Vector2.ZERO, c.size)),
			"par": parent_idx, "pc": parent_node.get_class() if parent_node is Container else "", "an": [c.anchor_left, c.anchor_top, c.anchor_right, c.anchor_bottom],
			"fill": snappedf(fill_of(c) * opacity, 0.01), "lay": layer_of(c), "o": i, "a": snappedf(opacity, 0.01), "w": is_world(c),
			"rot": snappedf(xf.get_rotation(), 0.01), "clip": c.clip_contents, "nm": String(c.name)}
		if c is Label or c is Button or c is RichTextLabel or c is LineEdit:
			var label_text := text_of(c)
			if label_text.strip_edges() != "":
				var font_data := font_info(c)
				var face_font: Font = font_data[0]
				var fs: int = font_data[1]
				var scale_y: float = abs(xf.get_scale().y)
				entry["t"] = label_text.strip_edges().left(80)
				entry["fs"] = fs
				entry["px"] = snappedf(fs * scale_y, 0.1)
				entry["font"] = font_data[4]
				if fpath != "":
					entry["fpath"] = fpath
				var col: Color = font_data[2]
				entry["col"] = [snappedf(col.r, 0.01), snappedf(col.g, 0.01), snappedf(col.b, 0.01)]
				entry["ol"] = font_data[3]
				entry["tb"] = wrect(xf, text_box(c, face_font, fs))
				if c is Label:
					var l: Label = c
					entry["lines"] = [l.get_line_count(), l.get_visible_line_count()]
					entry["trim"] = l.clip_text or l.text_overrun_behavior != TextServer.OVERRUN_NO_TRIMMING
					entry["wrap"] = l.autowrap_mode != TextServer.AUTOWRAP_OFF
					if entry["trim"] and face_font != null and not entry["wrap"]:
						var full_width := 0.0
						for line_text in label_text.split("\n"):
							full_width = max(full_width, face_font.get_string_size(line_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x)
						entry["full_w"] = snappedf(full_width * scale_y, 0.1)
						entry["box_w"] = snappedf(c.size.x * scale_y, 0.1)
				elif c is Button:
					var b: Button = c
					entry["trim"] = b.clip_text or b.text_overrun_behavior != TextServer.OVERRUN_NO_TRIMMING
					if face_font != null and b.autowrap_mode == TextServer.AUTOWRAP_OFF:
						var btn_width := 0.0
						for line_text in label_text.strip_edges().split("\n"):
							btn_width = max(btn_width, face_font.get_string_size(line_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x)
						entry["full_w"] = snappedf(btn_width * scale_y, 0.1)
						entry["box_w"] = snappedf(max(0.0, b.size.x - (b.icon.get_width() if b.icon != null and not b.expand_icon else 0)) * scale_y, 0.1)
				elif c is RichTextLabel:
					var r: RichTextLabel = c
					entry["rtl"] = [snappedf(r.get_content_height() * scale_y, 0.1), snappedf(r.size.y * scale_y, 0.1), r.fit_content, r.scroll_active]
		by_id[c.get_instance_id()] = entries.size()
		entries.append(entry)
	return entries


func geom() -> Dictionary:
	var tree_root := get_tree().root
	var visible_rect := tree_root.get_visible_rect()
	var final_xf := tree_root.get_final_transform()
	var scale_x: float = abs(final_xf.get_scale().x)
	var scale_y: float = abs(final_xf.get_scale().y)
	var win_size := Vector2(tree_root.size)
	var mode_str := str(ProjectSettings.get_setting("display/window/stretch/mode", "disabled"))
	var aspect_str := str(ProjectSettings.get_setting("display/window/stretch/aspect", "keep"))
	var shown_rect := Rect2(final_xf.origin, visible_rect.size * Vector2(scale_x, scale_y)).intersection(Rect2(Vector2.ZERO, win_size))
	return {"window": [tree_root.size.x, tree_root.size.y], "visible": [visible_rect.position.x, visible_rect.position.y, visible_rect.size.x, visible_rect.size.y],
		"content": [snappedf(shown_rect.position.x, 0.1), snappedf(shown_rect.position.y, 0.1), snappedf(shown_rect.size.x, 0.1), snappedf(shown_rect.size.y, 0.1)],
		"scale": [snappedf(scale_x, 0.001), snappedf(scale_y, 0.001)],
		"stretch_mode": mode_str,
		"stretch_aspect": aspect_str,
		"base": [ProjectSettings.get_setting("display/window/size/viewport_width", 0),
			ProjectSettings.get_setting("display/window/size/viewport_height", 0)],
		"display": DisplayServer.get_name()}  # engine backend


func take_shot(name: String) -> String:
	var headless := DisplayServer.get_name() == "headless"
	if shots == "" or headless:
		return ""
	RenderingServer.render_loop_enabled = true
	await step(3)
	var tree_root := get_tree().root
	var shot_img := tree_root.get_texture().get_image()
	RenderingServer.render_loop_enabled = false
	if shot_img == null or shot_img.is_empty():
		return ""
	var win_size := tree_root.size
	if shot_img.get_size() != win_size:
		var final_xf := tree_root.get_final_transform()
		var visible_rect := tree_root.get_visible_rect()
		var want_size := Vector2i(int(round(visible_rect.size.x * abs(final_xf.get_scale().x))), int(round(visible_rect.size.y * abs(final_xf.get_scale().y))))
		if want_size.x > 0 and want_size.y > 0 and shot_img.get_size() != want_size:
			shot_img.resize(want_size.x, want_size.y, Image.INTERPOLATE_BILINEAR)
		shot_img.convert(Image.FORMAT_RGB8)
		var canvas_img := Image.create_empty(win_size.x, win_size.y, false, Image.FORMAT_RGB8)
		canvas_img.fill(Color.BLACK)
		canvas_img.blit_rect(shot_img, Rect2i(Vector2i.ZERO, shot_img.get_size()), Vector2i(int(round(final_xf.origin.x)), int(round(final_xf.origin.y))))
		shot_img = canvas_img
	var file_name := shots.path_join("%s_%s.png" % [name, ratio])
	return file_name if shot_img.save_png(file_name) == OK else ""


func snap(name: String, extra: Dictionary = {}) -> void:
	## two samples 0.3 s apart; an overlap / cut finding must hold in both (drops mid-tween frames)
	var first_dump := dump()
	await step(18)
	var second_dump := dump()
	var shot_file := await take_shot(name)
	var game_state := state()
	var payload := {"moment": name, "state": game_state, "state_kind": kind_of(game_state), "tree_paused": get_tree().paused, "items": second_dump, "items0": first_dump, "shot": shot_file}
	payload.merge(extra)
	out("snap", payload)


# ------------------------------------------------------------------ scenarios (auto / timeline)
func _run() -> void:
	# Geometry first, then the chosen scenario, then a done marker.
	out("geom", geom())
	if not keys_arg.is_empty():
		await timeline()
	else:
		await auto()
	out("done", {})  # signal completion to the harness
	get_tree().quit()  # exit the harness run


func timeline() -> void:
	var events := []
	for chunk in keys_arg.split(",", false):
		if chunk.contains(":"):
			events.append([float(chunk.get_slice(":", 0)), chunk.get_slice(":", 1)])
	events.sort_custom(func(x, y): return x[0] < y[0])
	var snap_times := []
	if at_arg != "":
		for s in at_arg.split(",", false):
			snap_times.append(float(s))
	else:
		for e in events:
			snap_times.append(max(0.5, e[0] - 0.4))
		snap_times.append((float(events[-1][0]) if not events.is_empty() else 1.0) + 2.0)
	snap_times.sort()
	var schedule := []
	for e in events:
		schedule.append([e[0], "key", e[1]])
	for t in snap_times:
		schedule.append([t, "snap", "t%s" % str(t)])
	schedule.sort_custom(func(x, y): return x[0] < y[0] or (x[0] == y[0] and x[1] == "snap" and y[1] == "key"))
	await wait_until(0.2)
	find_game()
	for entry in schedule:
		await wait_until(entry[0])
		if entry[1] == "key":
			await press(entry[2])
		else:
			await snap(entry[2])


func auto() -> void:
	await wait_until(1.5)  # let the game boot
	find_game()
	var first_kind := kind_of(state())
	var boots_in_play := first_kind == "play" or first_kind == "other"  # nonstandard state names (battle, explore, build) = play
	await snap("play" if boots_in_play else "title")
	if not boots_in_play:
		var before_texts := texts()
		var before_scene := get_tree().current_scene
		var started_via := ""
		for approach in ["enter", "space", "click", "action"]:
			if approach == "action":
				var action_name := ""
				for action_id in InputMap.get_actions():
					var act_name := String(action_id)
					if not act_name.begins_with("ui_") and not act_name.contains("pause") and not act_name.contains("menu") and act_key(act_name) != KEY_NONE:
						action_name = act_name
						break
				if action_name == "":
					continue
				await tap_key(act_key(action_name))
			else:
				await press(approach)
			for i in 90:
				await step(1)
				if kind_of(state()) == "play" or (game == null and left_screen(before_texts, before_scene)):
					break
			if kind_of(state()) == "play" or left_screen(before_texts, before_scene):
				started_via = approach
				break
		out("info", {"start": started_via, "state": state()})
		if started_via == "":
			return
		await step(180)
		await snap("play")
		# pause: the game's pause action, then P, then Esc
		var attempts := []
		for action_id in InputMap.get_actions():
			if String(action_id).to_lower().contains("pause") and act_key(String(action_id)) != KEY_NONE:
				attempts.append(act_key(String(action_id)))
				break
		for pause_code in [KEY_P, KEY_ESCAPE]:
			if not pause_code in attempts:
				attempts.append(pause_code)
		var before_texts2 := texts()
		for pause_code in attempts:
			await tap_key(pause_code)
			await step(20)
			var current_texts := texts()
			var pause_seen := false
			for txt in current_texts:
				if not before_texts2.has(txt) and String(txt).to_lower().contains("paus"):
					pause_seen = true
			if get_tree().paused or kind_of(state()) == "pause" or pause_seen:
				await snap("pause", {"how": OS.get_keycode_string(pause_code)})
				await tap_key(pause_code)
				return
			if kind_of(state()) != "play" and game != null:
				break
		out("info", {"pause": "none", "tried": attempts.size()})

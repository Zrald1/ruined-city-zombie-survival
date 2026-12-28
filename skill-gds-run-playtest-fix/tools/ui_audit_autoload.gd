# Reference helper injected by ui_audit.py into a throwaway COPY of the project (never into game/).
# At each requested time it walks every visible Control that shows text, prints one "UI_AUDIT" line per defect,
# and saves a screenshot with the defects boxed (red = error, yellow = warning, cyan = text box checked).
extends Node

var times: PackedFloat32Array = []
var out_dir := ""
var frame := 0
var fps := 30.0
var next_i := 0
var errors := 0


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	var cfg := FileAccess.get_file_as_string("res://_ui_audit.cfg").split("\n")
	for line in cfg:
		if line.begins_with("times="):
			for t in line.substr(6).split(","):
				times.append(float(t))
		elif line.begins_with("out="):
			out_dir = line.substr(4)
		elif line.begins_with("fps="):
			fps = float(line.substr(4))


func _process(_d: float) -> void:
	frame += 1
	if next_i < times.size() and frame >= int(round(times[next_i] * fps)):
		audit(times[next_i])
		next_i += 1


func text_of(c: Control) -> String:
	if c is Label:
		return (c as Label).text
	if c is Button:
		return (c as Button).text
	if c is RichTextLabel:
		return (c as RichTextLabel).get_parsed_text()
	if c is LineEdit:
		return (c as LineEdit).text
	return ""


func screen_rect(c: CanvasItem, r: Rect2) -> Rect2:
	var xf := c.get_global_transform_with_canvas()
	var a := xf * r.position
	var b := xf * (r.position + r.size)
	return Rect2(a.min(b), (b - a).abs())


func effective_alpha(c: CanvasItem) -> float:
	var a := 1.0
	var n: Node = c
	while n != null:
		if n is CanvasItem:
			a *= (n as CanvasItem).modulate.a * (n as CanvasItem).self_modulate.a if n == c else (n as CanvasItem).modulate.a
		n = n.get_parent()
	return a


func font_info(c: Control) -> Array:
	var font: Font = null
	var size := 16
	var outline := 0
	if c is Label and (c as Label).label_settings != null:
		var ls := (c as Label).label_settings
		font = ls.font
		size = ls.font_size
		outline = ls.outline_size
	if font == null:
		font = c.get_theme_font("normal_font" if c is RichTextLabel else "font")
	if not (c is Label and (c as Label).label_settings != null):
		size = c.get_theme_font_size("normal_font_size" if c is RichTextLabel else "font_size")
		outline = c.get_theme_constant("outline_size")
	return [font, size, outline]


# where the glyphs actually are inside the control (local coordinates)
func ink_rect(c: Control, text: String, font: Font, size: int) -> Rect2:
	var lines := text.split("\n")
	var wmax := 0.0
	for l in lines:
		wmax = maxf(wmax, font.get_string_size(l, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x)
	var line_h := font.get_height(size)
	var nlines := lines.size()
	var halign := HORIZONTAL_ALIGNMENT_LEFT
	var valign := VERTICAL_ALIGNMENT_TOP
	var r := Rect2(Vector2.ZERO, c.size)
	if c is Label:
		var lb := c as Label
		halign = lb.horizontal_alignment
		valign = lb.vertical_alignment
		if lb.autowrap_mode != TextServer.AUTOWRAP_OFF:
			nlines = maxi(1, lb.get_visible_line_count())
			wmax = minf(wmax, c.size.x)
		if lb.clip_text or lb.text_overrun_behavior != TextServer.OVERRUN_NO_TRIMMING:
			wmax = minf(wmax, c.size.x)
	elif c is Button:
		halign = (c as Button).alignment
		valign = VERTICAL_ALIGNMENT_CENTER
		var sb := c.get_theme_stylebox("normal")
		if sb:
			r = Rect2(Vector2(sb.get_margin(SIDE_LEFT), sb.get_margin(SIDE_TOP)), c.size - sb.get_minimum_size())
	elif c is RichTextLabel:
		var rt := c as RichTextLabel
		return Rect2(Vector2.ZERO, Vector2(minf(c.size.x, rt.get_content_width()), minf(c.size.y, rt.get_content_height())))
	var hh := line_h * nlines
	# bitmap fonts drawn at a scaled size measure small; calibrate against the control's own layout
	if c is Label:
		var lb2 := c as Label
		var sbm := Vector2.ZERO
		var sbn := c.get_theme_stylebox("normal")
		if sbn:
			sbm = sbn.get_minimum_size()
		var minsz := c.get_minimum_size() - sbm
		if lb2.autowrap_mode == TextServer.AUTOWRAP_OFF and not lb2.clip_text and lb2.text_overrun_behavior == TextServer.OVERRUN_NO_TRIMMING:
			var k := minsz.x / maxf(1.0, wmax)
			if k > 1.05 or k < 0.95:
				wmax = minsz.x
				hh = minsz.y
				line_h = hh / nlines
	var x := r.position.x
	if halign == HORIZONTAL_ALIGNMENT_CENTER:
		x = r.position.x + (r.size.x - wmax) * 0.5
	elif halign == HORIZONTAL_ALIGNMENT_RIGHT:
		x = r.position.x + r.size.x - wmax
	var y := r.position.y
	if valign == VERTICAL_ALIGNMENT_CENTER:
		y = r.position.y + (r.size.y - hh) * 0.5
	elif valign == VERTICAL_ALIGNMENT_BOTTOM:
		y = r.position.y + r.size.y - hh
	# trim the empty space above caps and below the baseline so centring is judged on what the eye sees
	var asc := font.get_ascent(size)
	var desc := font.get_descent(size)
	var kk := line_h / maxf(1.0, font.get_height(size))
	var top_trim := asc * 0.22 * kk
	var bot_trim := desc * kk * (0.15 if text.to_upper() != text else 0.85)
	return Rect2(x, y + top_trim, wmax, maxf(1.0, hh - top_trim - bot_trim))


func is_frame(n: Node) -> bool:
	if n is PanelContainer or n is Panel or n is NinePatchRect or n is Button:
		return true
	if n is TextureRect or n is ColorRect:
		return (n as Control).get_child_count() > 0
	return false


func frame_inner(f: Control) -> Rect2:
	var m := [0.0, 0.0, 0.0, 0.0]
	var sb: StyleBox = null
	if f is PanelContainer or f is Panel:
		sb = f.get_theme_stylebox("panel")
	elif f is Button:
		sb = f.get_theme_stylebox("normal")
	if sb != null:
		m = [sb.get_margin(SIDE_LEFT), sb.get_margin(SIDE_TOP), sb.get_margin(SIDE_RIGHT), sb.get_margin(SIDE_BOTTOM)]
		if sb is StyleBoxFlat:
			var sf := sb as StyleBoxFlat
			m = [maxf(m[0], sf.border_width_left + 1), maxf(m[1], sf.border_width_top + 1), maxf(m[2], sf.border_width_right + 1), maxf(m[3], sf.border_width_bottom + 1)]
	elif f is NinePatchRect:
		var np := f as NinePatchRect
		m = [np.patch_margin_left * 0.5, np.patch_margin_top * 0.5, np.patch_margin_right * 0.5, np.patch_margin_bottom * 0.5]
	var r := Rect2(Vector2(m[0], m[1]), f.size - Vector2(m[0] + m[2], m[1] + m[3]))
	return screen_rect(f, r)


func luminance(c: Color) -> float:
	var f := func(v: float) -> float: return v / 12.92 if v <= 0.03928 else pow((v + 0.055) / 1.055, 2.4)
	return 0.2126 * f.call(c.r) + 0.7152 * f.call(c.g) + 0.0722 * f.call(c.b)


func audit(t: float) -> void:
	var vp := get_viewport()
	var img := vp.get_texture().get_image()
	var vis := vp.get_visible_rect().size
	var sc := Vector2(img.get_width(), img.get_height()) / vis
	var items: Array = []   # [control, ink_rect_screen, text]
	var frames: Array = []
	# preorder walk = draw order inside a canvas layer; the layer number comes first
	var order: Array = []
	collect(get_tree().root, 0, order)
	var draw_key: Dictionary = {}
	for i in order.size():
		draw_key[order[i][0]] = order[i][1] * 100000 + i
	for entry in order:
		var n: Node = entry[0]
		if not (n is Control):
			continue
		var c := n as Control
		if not c.is_visible_in_tree() or effective_alpha(c) < 0.1:
			continue
		if is_frame(c):
			var fr := screen_rect(c, Rect2(Vector2.ZERO, c.size))
			if fr.size.x * fr.size.y < vis.x * vis.y * 0.5:
				frames.append([c, fr])
		var txt := text_of(c).strip_edges()
		if txt == "":
			continue
		var fi := font_info(c)
		if fi[0] == null:
			continue
		var ink := screen_rect(c, ink_rect(c, txt, fi[0], fi[1]))
		items.append([c, ink, txt, fi])
	var visible_items: Array = []
	var covered_by: Dictionary = {}
	for it in items:
		var covered := false
		for f in frames:
			var fc: Control = f[0]
			if fc.is_ancestor_of(it[0]) or fc == it[0]:
				continue
			if draw_key.get(fc, 0) > draw_key.get(it[0], 0) and (f[1] as Rect2).encloses(it[1]) and not (fc is Button):
				covered = true
				covered_by[it[0]] = fc
				break
		if not covered:
			visible_items.append(it)
	items = visible_items
	var frame_of: Dictionary = {}
	var per_frame: Dictionary = {}
	for it0 in items:
		var c0: Control = it0[0]
		var p0: Node = c0 if (c0 is Button) else c0.get_parent()
		while p0 != null and not (p0 is Control and is_frame(p0)):
			p0 = p0.get_parent()
		frame_of[c0] = p0
		if p0 != null:
			per_frame[p0] = per_frame.get(p0, 0) + 1
	var marks: Array = []   # [rect, color]
	var lines: PackedStringArray = []
	var fallback := ThemeDB.fallback_font
	for it in items:
		var c: Control = it[0]
		var ink: Rect2 = it[1]
		var txt: String = it[2]
		var fi: Array = it[3]
		var path := str(c.get_path()).replace("/root/", "")
		var short := txt.substr(0, 28).replace("\n", " ")
		marks.append([ink, Color(0, 0.9, 1, 0.6)])
		# 1. default engine font
		if fi[0] == fallback or (fi[0] is FontFile and (fi[0] as FontFile).data.is_empty() and (fi[0] as FontFile).get_font_name() == ""):
			lines.append("DEFAULT_FONT %s \"%s\": set a themed font (Theme default font or LabelSettings)" % [path, short])
			marks.append([ink, Color.YELLOW])
		# 2. text cut off by its own box
		if c is Label:
			var lb := c as Label
			if lb.autowrap_mode != TextServer.AUTOWRAP_OFF and lb.get_visible_line_count() < lb.get_line_count():
				lines.append("TEXT_CLIPPED %s \"%s\": %d of %d lines visible" % [path, short, lb.get_visible_line_count(), lb.get_line_count()])
				marks.append([ink, Color.RED])
			var full_w := (fi[0] as Font).get_string_size(txt, HORIZONTAL_ALIGNMENT_LEFT, -1, fi[1]).x
			if lb.autowrap_mode == TextServer.AUTOWRAP_OFF and (lb.clip_text or lb.text_overrun_behavior != TextServer.OVERRUN_NO_TRIMMING) and full_w > c.size.x + 1:
				lines.append("TEXT_TRUNCATED %s \"%s\": needs %d px, has %d" % [path, short, full_w, c.size.x])
				marks.append([ink, Color.YELLOW])
		if c is RichTextLabel:
			var rt := c as RichTextLabel
			if not rt.fit_content and rt.get_content_height() > c.size.y + 2:
				lines.append("TEXT_CLIPPED %s \"%s\": content %d px tall in %d px box" % [path, short, rt.get_content_height(), c.size.y])
				marks.append([screen_rect(c, Rect2(Vector2.ZERO, c.size)), Color.RED])
		# 3. off screen or hugging the screen edge
		var screen := Rect2(Vector2.ZERO, vis)
		if not screen.grow(1).encloses(ink):
			lines.append("OFFSCREEN %s \"%s\": text at %s leaves the %dx%d screen" % [path, short, ink, vis.x, vis.y])
			marks.append([ink, Color.RED])
		elif not screen.grow(-vis.y * 0.012).encloses(ink):
			lines.append("EDGE_HUG %s \"%s\": text within %d px of the screen edge; add a safe margin" % [path, short, int(vis.y * 0.012)])
			marks.append([ink, Color.YELLOW])
		# 4. escapes / crowds / is off-centre in its frame
		var p: Node = frame_of[c]
		var dp := c.get_parent()
		if p == null and dp is Control and not (dp is Container) and dp != get_tree().root:
			var pr := screen_rect(dp as Control, Rect2(Vector2.ZERO, (dp as Control).size))
			if pr.get_area() < vis.x * vis.y * 0.6 and pr.get_area() > 4 and not pr.grow(2).encloses(ink):
				lines.append("ESCAPES_PARENT %s \"%s\": text runs outside its parent %s by %s; wrap it (autowrap + fixed width) or shrink it" % [path, short, dp.name, overflow_str(ink, pr)])
				marks.append([ink, Color.RED]); marks.append([pr, Color.RED])
		if p != null and (p as Control).is_visible_in_tree():
			var inner := frame_inner(p as Control)
			var outer := screen_rect(p as Control, Rect2(Vector2.ZERO, (p as Control).size))
			if not outer.grow(1).encloses(ink):
				lines.append("ESCAPES_FRAME %s \"%s\": text runs outside %s by %s" % [path, short, p.name, overflow_str(ink, outer)])
				marks.append([ink, Color.RED]); marks.append([outer, Color.RED])
			elif not inner.grow(1).encloses(ink):
				lines.append("CROWDED %s \"%s\": text touches the border of %s (needs padding: %s)" % [path, short, p.name, overflow_str(ink, inner)])
				marks.append([ink, Color.RED]); marks.append([outer, Color.YELLOW])
			# a frame that holds a single line should centre it vertically
			if per_frame.get(p, 0) == 1 and outer.size.y < ink.size.y * 2.6 and outer.encloses(ink):
				var top := ink.position.y - outer.position.y
				var bot := outer.end.y - ink.end.y
				if absf(top - bot) > maxf(3.0, ink.size.y * 0.3):
					lines.append("OFF_CENTER %s \"%s\": %d px above vs %d px below inside %s" % [path, short, top, bot, p.name])
					marks.append([ink, Color.YELLOW])
		# 4b. characters the font does not have (tofu boxes, or a stray system font)
		var fnt: Font = fi[0]
		var missing := ""
		for ch in txt:
			var cp := ch.unicode_at(0)
			if cp <= 32 or ch == "\n" or ch == "\t":
				continue
			if not fnt.has_char(cp) and missing.find(ch) < 0:
				missing += ch
		if missing != "":
			lines.append("MISSING_GLYPH %s \"%s\": the font has no %s; it shows as a box or in a mismatched system font. Draw symbols as icons, add the glyphs, or set a fallback font that has them" % [path, short, missing])
			marks.append([ink, Color.RED])
		# 5. tiny text
		var px_h := ink.size.y * sc.y
		if px_h < 7.0:
			lines.append("TINY_TEXT %s \"%s\": glyphs about %d screen px tall" % [path, short, px_h])
			marks.append([ink, Color.YELLOW])
		# 6. contrast: the most distinct pixels inside the text box against the ring around it
		var ratio := contrast(img, Rect2(ink.position * sc, ink.size * sc))
		if ratio < 2.5:
			lines.append("LOW_CONTRAST %s \"%s\": about %.1f:1 against what is behind it; add an outline/shadow or a backing panel" % [path, short, ratio])
			marks.append([ink, Color.YELLOW])
	# 6b. panels much bigger than what they hold
	for f in frames:
		var pc: Control = f[0]
		if pc is Button:
			continue
		var inner := frame_inner(pc)
		if inner.get_area() < vis.x * vis.y * 0.012 or inner.get_area() > vis.x * vis.y * 0.6:
			continue
		var bbox := Rect2(); var has := false
		var st2: Array = [pc]
		while not st2.is_empty():
			var nd: Node = st2.pop_back()
			for chn in nd.get_children():
				st2.append(chn)
			if nd == pc or not (nd is Control) or not (nd as Control).is_visible_in_tree():
				continue
			var cr: Rect2
			var ok := false
			for it in items:
				if it[0] == nd:
					cr = it[1]; ok = true
			if not ok and (nd is TextureRect or nd is Range or nd is ColorRect or nd is NinePatchRect or nd is Panel or nd is PanelContainer or nd is Button):
				cr = screen_rect(nd as Control, Rect2(Vector2.ZERO, (nd as Control).size)); ok = true
			if ok and cr.get_area() > 1:
				bbox = cr if not has else bbox.merge(cr); has = true
		if not has:
			continue
		var fill := bbox.intersection(inner).get_area() / inner.get_area()
		if fill < 0.35:
			lines.append("EMPTY_PANEL %s: content fills only %d%% of the panel; shrink the panel to its content (shrink size flags, no large minimum size) or give it content" % [str(pc.get_path()).replace("/root/", ""), int(fill * 100)])
			marks.append([f[1], Color.RED])
	# 7. text overlapping other text or a panel it does not belong to
	for i in items.size():
		var a: Array = items[i]
		for j in range(i + 1, items.size()):
			var b: Array = items[j]
			if (a[0] as Node).is_ancestor_of(b[0]) or (b[0] as Node).is_ancestor_of(a[0]):
				continue
			var ov: Rect2 = (a[1] as Rect2).intersection(b[1])
			if ov.size.x > 1 and ov.size.y > 1 and ov.get_area() > 0.08 * minf((a[1] as Rect2).get_area(), (b[1] as Rect2).get_area()):
				lines.append("OVERLAP %s \"%s\" overlaps %s \"%s\"" % [str((a[0] as Node).get_path()).replace("/root/", ""), (a[2] as String).substr(0, 20), str((b[0] as Node).get_path()).replace("/root/", ""), (b[2] as String).substr(0, 20)])
				marks.append([ov, Color.RED])
		for f in frames:
			var fc2: Control = f[0]
			if fc2 == a[0] or fc2.is_ancestor_of(a[0]) or (a[0] as Node).is_ancestor_of(fc2):
				continue
			# a label laid over a bar or badge inside the same small widget is intended
			var anc: Node = (a[0] as Node).get_parent()
			var composite := false
			for _k in 3:
				if anc == null or not (anc is Control):
					break
				var ar := screen_rect(anc as Control, Rect2(Vector2.ZERO, (anc as Control).size))
				if ar.get_area() > vis.x * vis.y * 0.2:
					break
				if anc.is_ancestor_of(fc2):
					composite = true
					break
				anc = anc.get_parent()
			if composite:
				continue
			if draw_key.get(fc2, 0) < draw_key.get(a[0], 0) and (f[1] as Rect2).encloses(a[1]):
				continue
			var ov2: Rect2 = (a[1] as Rect2).intersection(f[1])
			if ov2.size.x > 2 and ov2.size.y > 2 and ov2.get_area() > 0.15 * (a[1] as Rect2).get_area():
				lines.append("OVERLAPS_PANEL %s \"%s\" sits on top of %s" % [str((a[0] as Node).get_path()).replace("/root/", ""), (a[2] as String).substr(0, 20), str(fc2.get_path()).replace("/root/", "")])
				marks.append([ov2, Color.RED])
	if items.is_empty() and t < 2.0:
		lines.append("NO_CONTROL_TEXT: no Label/Button/RichTextLabel text on screen. If the title or HUD is drawn with draw_string() it cannot be audited and is usually hand-placed; rebuild it from Controls in containers")
	# text hidden under a panel drawn later: fine under a modal end card, a defect under a banner or HUD piece
	var nc := 0
	for k in covered_by.keys():
		nc += 1
		if nc > 6:
			break
		lines.append("COVERED %s \"%s\" is hidden under %s (fine under a modal card; a defect under a banner or HUD panel)" % [str((k as Node).get_path()).replace("/root/", ""), text_of(k).substr(0, 20), (covered_by[k] as Node).name])
	var warn_kinds := ["OFF_CENTER", "EDGE_HUG", "TINY_TEXT", "LOW_CONTRAST", "TEXT_TRUNCATED", "COVERED"]
	var ne := 0
	for l in lines:
		if not warn_kinds.has(l.split(" ")[0]):
			ne += 1
	print("UI_AUDIT_SUMMARY t=%.2f texts=%d errors=%d warnings=%d" % [t, items.size(), ne, lines.size() - ne])
	for l in lines:
		print("UI_AUDIT t=%.2f %s %s" % [t, "WARN" if warn_kinds.has(l.split(" ")[0]) else "ERROR", l])
	errors += lines.size()
	for m in marks:
		box(img, Rect2((m[0] as Rect2).position * sc, (m[0] as Rect2).size * sc), m[1])
	if out_dir != "":
		img.save_png(out_dir.path_join("audit_%05.2f.png" % t))


func collect(n: Node, layer: int, out: Array) -> void:
	var l := layer
	if n is CanvasLayer:
		l = (n as CanvasLayer).layer
	out.append([n, l])
	for ch in n.get_children():
		collect(ch, l, out)


func overflow_str(a: Rect2, b: Rect2) -> String:
	var parts: PackedStringArray = []
	if a.position.x < b.position.x: parts.append("left %dpx" % (b.position.x - a.position.x))
	if a.end.x > b.end.x: parts.append("right %dpx" % (a.end.x - b.end.x))
	if a.position.y < b.position.y: parts.append("top %dpx" % (b.position.y - a.position.y))
	if a.end.y > b.end.y: parts.append("bottom %dpx" % (a.end.y - b.end.y))
	return ", ".join(parts)


func contrast(img: Image, r: Rect2) -> float:
	var lb := luminance(sample_bg(img, r))
	var ds: Array = []
	for gy in 16:
		for gx in 32:
			var x := clampi(int(r.position.x + r.size.x * (gx + 0.5) / 32.0), 0, img.get_width() - 1)
			var y := clampi(int(r.position.y + r.size.y * (gy + 0.5) / 16.0), 0, img.get_height() - 1)
			var l := luminance(img.get_pixel(x, y))
			ds.append((maxf(l, lb) + 0.05) / (minf(l, lb) + 0.05))
	ds.sort()
	return ds[int(ds.size() * 0.95)]


func sample_bg(img: Image, r: Rect2) -> Color:
	# median colour of a ring just outside the text box approximates what the text sits on
	var ls: Array = []
	var cols: Array = []
	var g := r.grow(maxf(3.0, r.size.y * 0.25))
	for k in 40:
		var u := float(k) / 40.0
		for pt in [Vector2(g.position.x + g.size.x * u, g.position.y), Vector2(g.position.x + g.size.x * u, g.end.y),
				Vector2(g.position.x, g.position.y + g.size.y * u), Vector2(g.end.x, g.position.y + g.size.y * u)]:
			var x := clampi(int(pt.x), 0, img.get_width() - 1)
			var y := clampi(int(pt.y), 0, img.get_height() - 1)
			var c := img.get_pixel(x, y)
			cols.append(c); ls.append(luminance(c))
	var idx := range(ls.size())
	idx.sort_custom(func(a, b): return ls[a] < ls[b])
	return cols[idx[idx.size() / 2]]


func box(img: Image, r: Rect2, col: Color) -> void:
	var x0 := clampi(int(r.position.x), 0, img.get_width() - 1)
	var y0 := clampi(int(r.position.y), 0, img.get_height() - 1)
	var x1 := clampi(int(r.end.x), 0, img.get_width() - 1)
	var y1 := clampi(int(r.end.y), 0, img.get_height() - 1)
	for x in range(x0, x1 + 1):
		img.set_pixel(x, y0, col); img.set_pixel(x, y1, col)
	for y in range(y0, y1 + 1):
		img.set_pixel(x0, y, col); img.set_pixel(x1, y, col)

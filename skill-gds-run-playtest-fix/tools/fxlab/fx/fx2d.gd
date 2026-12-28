# Reference only: the same layered recipes in 2D. In pixel-art games, add effects inside the base-resolution
# viewport and pass steps > 0 so they posterize like the art; particles are 1-3 px squares in palette colors.
class_name Fx2D

static func _mat(path: String, pal: Dictionary, steps := 0.0) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load(path)
	for k in ["dark", "body", "hot"]:
		m.set_shader_parameter("col_" + k, pal[k])
	m.set_shader_parameter("steps", steps)
	return m

static func _quad(parent: Node2D, size: float, mat: Material) -> ColorRect:
	var q := ColorRect.new()
	q.size = Vector2(size, size)
	q.position = -q.size * 0.5
	q.material = mat
	q.mouse_filter = Control.MOUSE_FILTER_IGNORE
	parent.add_child(q)
	return q

static var _spark_tex: Texture2D

# A tiny elongated soft spark drawn once at startup. Untextured particles render as flat white squares,
# which only belong in pixel art (pass pixel := true there).
static func spark_texture() -> Texture2D:
	if _spark_tex == null:
		var img := Image.create(8, 16, false, Image.FORMAT_RGBA8)
		for y in 16:
			for x in 8:
				var d := Vector2((x - 3.5) / 4.0, (y - 7.5) / 8.0).length()
				img.set_pixel(x, y, Color(1, 1, 1, clampf(1.0 - d, 0.0, 1.0) ** 1.5))
		_spark_tex = ImageTexture.create_from_image(img)
	return _spark_tex

static func sparks(parent: Node2D, amount: int, col: Color, seed_value: int, dir: Vector2, spread: float, speed: Vector2, life: float, px := 3.0, pixel := false) -> CPUParticles2D:
	var p := CPUParticles2D.new()
	if not pixel:
		p.texture = spark_texture()
		p.particle_flag_align_y = true   # streak follows its velocity
		px = px / 2.5          # texture is 16 px long; scale back to the requested size
	p.amount = amount; p.one_shot = true; p.explosiveness = 1.0; p.lifetime = life
	p.use_fixed_seed = true; p.seed = seed_value
	p.direction = dir; p.spread = spread
	p.initial_velocity_min = speed.x; p.initial_velocity_max = speed.y
	p.damping_min = speed.x * 1.2; p.damping_max = speed.y * 1.2   # decelerate: sparks hang, not fly off-screen
	p.gravity = Vector2(0, 120)
	p.scale_amount_min = px; p.scale_amount_max = px * 1.6
	var curve := Curve.new(); curve.add_point(Vector2(0, 1)); curve.add_point(Vector2(1, 0))
	p.scale_amount_curve = curve
	p.color = col
	if not pixel:
		var ramp := Gradient.new(); ramp.set_color(0, Color(1, 1, 1, 1)); ramp.set_color(1, Color(col.r, col.g, col.b, 0.0))
		p.color_ramp = ramp       # hot at birth, cooling to transparent body color
		p.color = Color.WHITE
	parent.add_child(p)
	p.emitting = true
	return p

static func slash(parent: Node2D, pos: Vector2, angle: float, pal: Dictionary, radius := 70.0, arc_deg := 160.0, life := 0.4, steps := 0.0, seed_value := 1) -> Node2D:
	var root := Node2D.new(); parent.add_child(root)
	root.position = pos; root.rotation = angle
	var mi := MeshInstance2D.new()
	mi.mesh = FxMesh.crescent(arc_deg, radius * 0.3, radius, 40, 0.0, true)
	mi.material = _mat("res://fx/crescent_2d.gdshader", pal, steps)
	(mi.material as ShaderMaterial).set_shader_parameter("seed", float(seed_value))
	root.add_child(mi)
	sparks(root, 10, pal.hot, seed_value, Vector2(1, -0.3), 40.0, Vector2(radius * 2.0, radius * 4.0), 0.35, maxf(1.0, radius / 30.0), steps > 0.0)
	FxLife.run(root, life, func(t: float) -> void:
		var m := mi.material as ShaderMaterial
		m.set_shader_parameter("head", 1.0 - pow(1.0 - clampf(t / 0.3, 0.0, 1.0), 3.0))
		m.set_shader_parameter("fade", 1.0 - smoothstep(0.35, 1.0, t)))
	return root

# Impact: flash + motif spokes + ring; `ring_only` for a shockwave; sparks thrown along the hit direction.
static func burst(parent: Node2D, pos: Vector2, pal: Dictionary, size := 120.0, life := 0.45, points := 8.0, ring_only := false, steps := 0.0, seed_value := 2, dir := Vector2.UP) -> Node2D:
	var root := Node2D.new(); parent.add_child(root); root.position = pos
	var q := _quad(root, size, _mat("res://fx/burst_2d.gdshader", pal, steps))
	var m := q.material as ShaderMaterial
	m.set_shader_parameter("points", points); m.set_shader_parameter("ring_only", 1.0 if ring_only else 0.0)
	m.set_shader_parameter("seed", float(seed_value))
	if not ring_only:
		sparks(root, 14, pal.hot, seed_value, dir, 70.0, Vector2(size * 1.5, size * 3.5), 0.5, maxf(1.0, size / 50.0), steps > 0.0)
	FxLife.run(root, life, func(t: float) -> void: m.set_shader_parameter("age", t))
	return root

static func flame(parent: Node2D, pos: Vector2, pal: Dictionary, size := 60.0, steps := 0.0, seed_value := 3) -> Node2D:
	var root := Node2D.new(); parent.add_child(root); root.position = pos
	var q := _quad(root, size, _mat("res://fx/flame_2d.gdshader", pal, steps))
	q.position = Vector2(-size * 0.5, -size)
	var m := q.material as ShaderMaterial
	m.set_shader_parameter("seed", float(seed_value))
	var clock := [0.0]
	var tick := FxLife.run(root, 1.0, func(_t: float) -> void: pass)
	tick.update = func(_t: float) -> void:
		clock[0] += root.get_process_delta_time(); tick.age = 0.0
		m.set_shader_parameter("clock", clock[0])
	return root

# Cluster explosion: staggered noise puffs (hot) + one smoke puff + sparks + ring.
static func explosion(parent: Node2D, pos: Vector2, pal: Dictionary, size := 90.0, life := 0.8, steps := 0.0, seed_value := 6) -> Node2D:
	var root := Node2D.new(); parent.add_child(root); root.position = pos
	var offs := [Vector2.ZERO, Vector2(0.35, -0.25), Vector2(-0.3, -0.2), Vector2(0.05, -0.45)]
	var mats: Array[ShaderMaterial] = []
	var quads: Array[ColorRect] = []
	for i in 4:
		var s: float = size * [1.0, 0.7, 0.65, 1.1][i]
		var q := _quad(root, s, _mat("res://fx/blob_2d.gdshader", pal, steps))
		q.position = offs[i] * size - Vector2(s, s) * 0.5
		var m := q.material as ShaderMaterial
		m.set_shader_parameter("seed", float(seed_value * 5 + i) * 1.9)
		m.set_shader_parameter("heat", 0.0 if i == 3 else 1.0)
		mats.append(m); quads.append(q)
	burst(root, Vector2.ZERO, pal, size * 2.0, life * 0.7, 8.0, true, steps, seed_value)
	sparks(root, 16, pal.hot, seed_value, Vector2.UP, 180.0, Vector2(size * 1.5, size * 3.0), 0.6, maxf(1.0, size / 40.0), steps > 0.0)
	FxLife.run(root, life, func(t: float) -> void:
		for i in 4:
			var delay: float = [0.0, 0.08, 0.12, 0.2][i]
			var lt := clampf((t - delay) / (1.0 - delay), 0.0, 1.0)
			quads[i].visible = t >= delay
			mats[i].set_shader_parameter("progress", lt))
	return root

# Text pop-up: overshoot pop (0 -> 1.3 -> 1 in ~0.12 s), rise, hold, fade in the last third. Themed font and
# outline come from the caller's Theme/LabelSettings; color carries meaning (damage, heal, score, status).
static func popup(parent: Node2D, pos: Vector2, text: String, col: Color, size := 44, life := 0.8, rise := 40.0, font: Font = null) -> Node2D:
	var root := Node2D.new(); parent.add_child(root); root.position = pos
	var l := Label.new(); l.text = text
	var ls := LabelSettings.new(); ls.font_size = size; ls.font_color = col
	ls.outline_size = maxi(2, size / 6); ls.outline_color = Color(0, 0, 0, 0.85)
	if font: ls.font = font
	l.label_settings = ls
	root.add_child(l)
	l.reset_size(); l.position = -l.size * 0.5; l.pivot_offset = l.size * 0.5
	FxLife.run(root, life, func(t: float) -> void:
		var pop := 1.0 - pow(1.0 - clampf(t / 0.15, 0.0, 1.0), 3.0)
		var s := pop * (1.0 + 0.3 * sin(clampf(t / 0.15, 0.0, 1.0) * PI))   # overshoot then settle
		l.scale = Vector2(s, s)
		root.position = pos + Vector2(0, -rise * (1.0 - pow(1.0 - t, 2.0)))
		l.modulate.a = 1.0 - smoothstep(0.65, 1.0, t))
	return root

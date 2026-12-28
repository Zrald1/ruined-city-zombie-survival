# Reference only: layered 3D effects composed from the shared shaders. Each recipe is anticipation -> impact
# -> decay, and layers core (flash), body (shaped mesh), secondary (sparks/shards), residue (ring, scorch,
# embers) that outlives the impact so recorded frames still show what happened. Palette = {dark, body, hot}.
class_name Fx3D

static func _mat(path: String, pal: Dictionary) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load(path)
	for k in ["dark", "body", "hot"]:
		m.set_shader_parameter("col_" + k, pal[k])
	return m

static func _mesh(parent: Node3D, mesh: Mesh, mat: Material) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	parent.add_child(mi)
	return mi

# Seeded one-shot particles: fixed seed so the capture repeats; shards are real meshes, not dots.
static func particles(parent: Node3D, amount: int, col: Color, seed_value: int, mesh: Mesh, speed: Vector2, life: float, spread: float = 180.0, gravity: float = -9.8) -> CPUParticles3D:
	var p := CPUParticles3D.new()
	p.amount = amount
	p.one_shot = true
	p.explosiveness = 1.0
	p.lifetime = life
	p.use_fixed_seed = true
	p.seed = seed_value
	p.mesh = mesh
	p.direction = Vector3.UP
	p.spread = spread
	p.initial_velocity_min = speed.x
	p.initial_velocity_max = speed.y
	p.gravity = Vector3(0, gravity, 0)
	p.angular_velocity_min = -360.0
	p.angular_velocity_max = 360.0
	p.scale_amount_min = 0.6
	p.scale_amount_max = 1.2
	var curve := Curve.new()                 # shrink out instead of popping
	curve.add_point(Vector2(0, 1)); curve.add_point(Vector2(0.7, 0.8)); curve.add_point(Vector2(1, 0))
	p.scale_amount_curve = curve
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = col
	p.material_override = m
	parent.add_child(p)
	p.emitting = true
	return p

# Swing arc: anticipation is the caller's wind-up pose; the arc sweeps in ~0.1 s, lingers, dissolves.
# A second, delayed and narrower "echo" arc gives thickness for little cost.
static func slash(parent: Node3D, xf: Transform3D, pal: Dictionary, arc_deg := 150.0, radius := 2.2, life := 0.6, seed_value := 1) -> Node3D:
	var root := Node3D.new()
	parent.add_child(root)
	root.global_transform = xf
	var mesh := FxMesh.crescent(arc_deg, radius * 0.4, radius, 48, radius * 0.2)
	var main := _mesh(root, mesh, _mat("res://fx/crescent.gdshader", pal))
	var echo := _mesh(root, mesh, _mat("res://fx/crescent.gdshader", pal))
	echo.scale = Vector3(0.82, 1.0, 0.82)
	echo.position.y = 0.25
	for mi in [main, echo]:
		(mi.material_override as ShaderMaterial).set_shader_parameter("seed", float(seed_value) * 1.7)
	FxLife.run(root, life, func(t: float) -> void:
		var sweep := 1.0 - pow(1.0 - clampf(t / 0.2, 0.0, 1.0), 3.0)      # fast in, eased out
		var sweep2 := 1.0 - pow(1.0 - clampf((t - 0.06) / 0.25, 0.0, 1.0), 3.0)
		var fade := 1.0 - smoothstep(0.3, 1.0, t)
		(main.material_override as ShaderMaterial).set_shader_parameter("head", sweep)
		(main.material_override as ShaderMaterial).set_shader_parameter("fade", fade)
		(echo.material_override as ShaderMaterial).set_shader_parameter("head", sweep2)
		(echo.material_override as ShaderMaterial).set_shader_parameter("fade", fade * 0.7))
	return root

# Ground shockwave: flash + expanding ring decal + hollow dome shell + debris + a light pulse.
static func shockwave(parent: Node3D, pos: Vector3, pal: Dictionary, radius := 4.0, life := 0.9, seed_value := 2) -> Node3D:
	var root := Node3D.new()
	parent.add_child(root)
	root.global_position = pos
	var ring := _mesh(root, FxMesh.quad(radius * 2.0, true), _mat("res://fx/ring.gdshader", pal))
	ring.position.y = 0.03
	var shell := _mesh(root, FxMesh.dome(), _mat("res://fx/shell.gdshader", pal))
	var flash := _mesh(root, FxMesh.quad(radius * 0.9), _mat("res://fx/flash.gdshader", pal))
	flash.position.y = 0.6
	var shard := PrismMesh.new(); shard.size = Vector3(0.12, 0.3, 0.12)
	var debris := particles(root, 24, pal.body, seed_value, shard, Vector2(3.0, 6.5), 0.8, 70.0)
	debris.position.y = 0.2
	var light := OmniLight3D.new(); light.light_color = pal.body; light.omni_range = radius * 1.5
	root.add_child(light); light.position.y = 1.0
	FxLife.run(root, life, func(t: float) -> void:
		var g := 1.0 - pow(1.0 - t, 3.0)
		(ring.material_override as ShaderMaterial).set_shader_parameter("progress", t)
		(shell.material_override as ShaderMaterial).set_shader_parameter("progress", clampf(t * 1.6, 0.0, 1.0))
		shell.scale = Vector3(radius * g * 0.9 + 0.01, radius * 0.45 * g + 0.01, radius * g * 0.9 + 0.01)
		(flash.material_override as ShaderMaterial).set_shader_parameter("age", clampf(t * 4.0, 0.0, 1.0))
		light.light_energy = 3.0 * pow(1.0 - t, 2.0))
	return root

# Kill shatter: 6-frame flash in the hit motif, angular shards with gravity, a thin ground ring as residue.
static func shatter(parent: Node3D, pos: Vector3, pal: Dictionary, life := 1.2, seed_value := 3) -> Node3D:
	var root := Node3D.new()
	parent.add_child(root)
	root.global_position = pos
	var flash := _mesh(root, FxMesh.quad(2.2), _mat("res://fx/flash.gdshader", pal))
	(flash.material_override as ShaderMaterial).set_shader_parameter("points", 6.0)
	var shard := PrismMesh.new(); shard.size = Vector3(0.18, 0.45, 0.06)
	particles(root, 18, pal.body, seed_value, shard, Vector2(2.5, 5.5), 1.1, 60.0)
	particles(root, 10, pal.hot, seed_value + 1, shard, Vector2(1.5, 3.5), 0.9, 90.0)
	var ring := _mesh(root, FxMesh.quad(3.0, true), _mat("res://fx/ring.gdshader", pal))
	ring.position.y = -pos.y + 0.03
	(ring.material_override as ShaderMaterial).set_shader_parameter("spokes", 6.0)
	FxLife.run(root, life, func(t: float) -> void:
		(flash.material_override as ShaderMaterial).set_shader_parameter("age", clampf(t * 5.0, 0.0, 1.0))
		(ring.material_override as ShaderMaterial).set_shader_parameter("progress", clampf(t * 1.2, 0.0, 1.0)))
	return root

# Persistent fire (brazier, watch fire, burning wreck): crossed flame quads at 3 scales + embers + flicker light.
static func fire(parent: Node3D, pos: Vector3, pal: Dictionary, size := 1.2, seed_value := 4) -> Node3D:
	var root := Node3D.new()
	parent.add_child(root)
	root.global_position = pos
	var mats: Array[ShaderMaterial] = []
	for i in 3:
		var f := _mesh(root, FxMesh.quad(1.0), _mat("res://fx/flame.gdshader", pal))
		var s: float = size * [1.0, 0.75, 0.5][i]
		f.scale = Vector3(s * 0.7, s * 1.4, 1.0)
		f.position = Vector3([0.0, 0.12, -0.1][i] * size, s * 0.6, [0.0, 0.08, 0.1][i])
		var m := f.material_override as ShaderMaterial
		m.set_shader_parameter("seed", float(seed_value * 3 + i) * 2.3)
		mats.append(m)
	var ember := SphereMesh.new(); ember.radius = 0.03; ember.height = 0.06; ember.radial_segments = 4; ember.rings = 2
	var e := particles(root, 16, pal.hot, seed_value, ember, Vector2(0.6, 1.4), 1.6, 20.0, 0.6)
	e.one_shot = false; e.explosiveness = 0.0
	var light := OmniLight3D.new(); light.light_color = pal.body; light.omni_range = size * 5.0
	root.add_child(light); light.position.y = size
	var clock := [0.0]
	var tick := FxLife.run(root, 1.0, func(_t: float) -> void: pass)
	tick.update = func(_t: float) -> void:
		clock[0] += root.get_process_delta_time()
		for m in mats: m.set_shader_parameter("clock", clock[0])
		light.light_energy = 1.6 + 0.25 * sin(clock[0] * 11.0) + 0.15 * sin(clock[0] * 23.0)
		tick.age = 0.0                                   # never ends
	return root

# Ribbon trail behind a moving node: a strip rebuilt each frame from the last N positions; width and alpha
# taper to the tail. Use for weapon tips, dashes, projectiles, boats' wakes (lay it flat on the water).
static func ribbon(parent: Node3D, follow: Node3D, pal: Dictionary, width := 0.5, points := 16) -> MeshInstance3D:
	var im := ImmediateMesh.new()
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.vertex_color_use_as_albedo = true
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	var mi := MeshInstance3D.new(); mi.mesh = im; mi.material_override = m
	parent.add_child(mi)
	var hist: Array[Vector3] = []
	var tick := FxLife.run(mi, 1.0, func(_t: float) -> void: pass)
	tick.update = func(_t: float) -> void:
		tick.age = 0.0
		hist.push_front(follow.global_position)
		if hist.size() > points: hist.pop_back()
		im.clear_surfaces()
		if hist.size() < 2: return
		im.surface_begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
		for i in hist.size():
			var k := float(i) / (hist.size() - 1)
			var c: Color = (pal.hot as Color).lerp(pal.body, k); c.a = (1.0 - k) * 0.9
			im.surface_set_color(c)
			im.surface_add_vertex(hist[i] + Vector3.UP * width * (1.0 - k) * 0.5)
			im.surface_set_color(c)
			im.surface_add_vertex(hist[i] - Vector3.UP * width * (1.0 - k) * 0.5)
		im.surface_end()
	return mi

# Explosion: flash, 3 noise blobs (hot, offset, smaller) + 1 smoke blob that lingers, debris, light pulse.
static func explosion(parent: Node3D, pos: Vector3, pal: Dictionary, size := 1.2, life := 1.1, seed_value := 5) -> Node3D:
	var root := Node3D.new()
	parent.add_child(root)
	root.global_position = pos
	var sphere := SphereMesh.new(); sphere.radius = 1.0; sphere.height = 2.0; sphere.radial_segments = 24; sphere.rings = 12
	var blobs: Array[MeshInstance3D] = []
	var offs := [Vector3.ZERO, Vector3(0.5, 0.3, 0.2), Vector3(-0.4, 0.5, -0.1), Vector3(0.0, 0.8, 0.0)]
	for i in 4:
		var b := _mesh(root, sphere, _mat("res://fx/blob.gdshader", pal))
		var m := b.material_override as ShaderMaterial
		m.set_shader_parameter("seed", float(seed_value * 7 + i) * 1.3)
		m.set_shader_parameter("heat", 0.0 if i == 3 else 1.0)       # last one is smoke
		b.position = offs[i] * size
		blobs.append(b)
	var flash := _mesh(root, FxMesh.quad(size * 3.0), _mat("res://fx/flash.gdshader", pal))
	(flash.material_override as ShaderMaterial).set_shader_parameter("points", 8.0)
	var chunk := BoxMesh.new(); chunk.size = Vector3(0.12, 0.12, 0.12)
	particles(root, 16, pal.dark, seed_value, chunk, Vector2(3.0, 7.0), 1.0, 80.0)
	var light := OmniLight3D.new(); light.light_color = pal.body; light.omni_range = size * 6.0; root.add_child(light)
	FxLife.run(root, life, func(t: float) -> void:
		for i in 4:
			var delay: float = [0.0, 0.06, 0.1, 0.15][i]
			var lt := clampf((t - delay) / (1.0 - delay), 0.0, 1.0)
			var base: float = [0.9, 0.6, 0.55, 1.0][i]
			var sc := size * base * (0.3 + 0.7 * (1.0 - pow(1.0 - lt, 3.0)))
			blobs[i].scale = Vector3.ONE * maxf(sc, 0.001)
			blobs[i].visible = t >= delay
			if i == 3: blobs[i].position.y = (0.8 + lt * 1.2) * size          # smoke rises
			(blobs[i].material_override as ShaderMaterial).set_shader_parameter("progress", lt)
		(flash.material_override as ShaderMaterial).set_shader_parameter("age", clampf(t * 6.0, 0.0, 1.0))
		light.light_energy = 4.0 * pow(1.0 - t, 2.5))
	return root

# 3D text pop-up: a billboard Label3D with the same pop, rise and fade as the 2D one.
static func popup(parent: Node3D, pos: Vector3, text: String, col: Color, size := 96, life := 0.8, rise := 0.8) -> Label3D:
	var l := Label3D.new(); l.text = text; l.font_size = size; l.modulate = col
	l.outline_size = maxi(4, size / 6); l.outline_modulate = Color(0, 0, 0, 0.85)
	l.billboard = BaseMaterial3D.BILLBOARD_ENABLED; l.no_depth_test = true; l.pixel_size = 0.01
	parent.add_child(l); l.global_position = pos
	FxLife.run(l, life, func(t: float) -> void:
		var k := clampf(t / 0.15, 0.0, 1.0)
		var s := (1.0 - pow(1.0 - k, 3.0)) * (1.0 + 0.3 * sin(k * PI))
		l.scale = Vector3.ONE * maxf(s, 0.001)
		l.global_position = pos + Vector3.UP * rise * (1.0 - pow(1.0 - t, 2.0))
		l.modulate.a = 1.0 - smoothstep(0.65, 1.0, t))
	return l

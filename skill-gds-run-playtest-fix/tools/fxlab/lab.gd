# fxlab gallery (reference tool). Run on a scratch copy:
#   godot --path /tmp/fxlab --fixed-fps 30 --write-movie /tmp/x.avi --quit-after 45 -- --demo=slash3d --palette=ice --bg=light
#   easier: python3 ../fx_strip.py <copy of fxlab> --seconds 3 --every 4 --out s.png -- --demo=combo3d --palette=ice --bg=dark
# Demos: turn3d roll3d (--snap / --naive show the failure) combo3d combo2d boom3d boom2d slash3d shock3d shatter3d fire3d trail3d slash2d burst2d ring2d flame2d dissolve2d transition
# Flags: --palette=ice|ember|arcane|toxic|gold|rose  --bg=dark|light  --pixel (2D at 480x270, posterized)
extends Node

const PALETTES := {
	"ice": ["#1E3A6E", "#6FB8FF", "#F0FAFF", "#27324A", "#DDE6F0"],
	"ember": ["#6E1A10", "#FF6A1F", "#FFF0B0", "#2A1720", "#D9C3A5"],
	"arcane": ["#2E1060", "#9A5CFF", "#F4E6FF", "#1A1226", "#CFC6DA"],
	"toxic": ["#12402A", "#4FE07A", "#EAFFD8", "#14201A", "#C9D6C0"],
	"gold": ["#5A3A10", "#F2B84B", "#FFF6DA", "#20180F", "#E6DCC6"],
	"rose": ["#5A0A24", "#FF3D7A", "#FFE0EC", "#1E1018", "#E2D2D8"],
}
var args := {}
var pal := {}
var bg := Color.BLACK
var world2d: Node2D
var world3d: Node3D
var feel: Feel
var frame := 0
var steps := 0.0

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var p: Array = PALETTES[args.get("palette", "ice")]
	pal = {"dark": Color(p[0]), "body": Color(p[1]), "hot": Color(p[2])}
	bg = Color(p[4]) if args.get("bg", "dark") == "light" else Color(p[3])
	if args.get("bg", "dark") == "light":   # bright scene: shift the ramp down so effects keep value contrast
		pal = {"dark": pal.dark.darkened(0.45), "body": pal.dark, "hot": pal.body}
	feel = Feel.new(); add_child(feel)
	var demo: String = args.get("demo", "slash3d")
	if demo.ends_with("3d"):
		_setup_3d()
	else:
		_setup_2d()

func _setup_3d() -> void:
	world3d = Node3D.new(); add_child(world3d)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR; env.background_color = bg.darkened(0.2)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR; env.ambient_light_color = bg.lightened(0.3); env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new(); we.environment = env; world3d.add_child(we)
	var sun := DirectionalLight3D.new(); sun.rotation_degrees = Vector3(-50, -35, 0); sun.light_energy = 0.7 if args.get("bg", "dark") == "light" else 1.0
	sun.shadow_enabled = true; world3d.add_child(sun)
	var ground := MeshInstance3D.new(); var pm := PlaneMesh.new(); pm.size = Vector2(40, 40); ground.mesh = pm
	var gm := StandardMaterial3D.new(); gm.albedo_color = bg; ground.material_override = gm; world3d.add_child(ground)
	var cam := Camera3D.new(); cam.position = Vector3(0, 2.6, 4.4); world3d.add_child(cam); cam.look_at(Vector3(0, 0.9, -1.2))
	cam.fov = 60.0; feel.cam = cam
	var hero := _capsule(Vector3(0, 0, 0), pal.dark.lightened(0.2)); hero.name = "Hero"
	var foe := _capsule(Vector3(0.3, 0, -2.4), Color(0.35, 0.35, 0.4)); foe.name = "Foe"

func _capsule(pos: Vector3, c: Color) -> MeshInstance3D:
	var mi := MeshInstance3D.new(); var cm := CapsuleMesh.new(); cm.radius = 0.35; cm.height = 1.4; mi.mesh = cm
	var m := StandardMaterial3D.new(); m.albedo_color = c; mi.material_override = m
	world3d.add_child(mi); mi.position = pos + Vector3(0, 0.7, 0)
	return mi

func _setup_2d() -> void:
	var holder: Node = self
	var size := Vector2(960, 540)
	if args.has("pixel"):
		var svc := SubViewportContainer.new(); svc.stretch = true; svc.stretch_shrink = 2; svc.size = Vector2(960, 540)
		svc.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
		add_child(svc)
		var sv := SubViewport.new(); sv.size = Vector2i(480, 270); sv.canvas_item_default_texture_filter = Viewport.DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST
		svc.add_child(sv); holder = sv; size = Vector2(480, 270); steps = 4.0
	world2d = Node2D.new(); holder.add_child(world2d)
	var back := ColorRect.new(); back.color = bg; back.size = size; world2d.add_child(back)
	var cam := Camera2D.new(); cam.position = size * 0.5; world2d.add_child(cam); feel.cam = cam
	world2d.set_meta("size", size)

func _box(pos: Vector2, s: Vector2, c: Color) -> ColorRect:
	var r := ColorRect.new(); r.color = c; r.size = s; r.position = pos - Vector2(s.x * 0.5, s.y); world2d.add_child(r)
	return r

func _process(_d: float) -> void:
	frame += 1
	var demo: String = args.get("demo", "slash3d")
	var k := 0.5 if args.has("pixel") else 1.0
	var size: Vector2 = world2d.get_meta("size") if world2d else Vector2.ZERO
	var c := size * 0.5
	match demo:
		"slash3d":
			if frame == 3:
				Fx3D.slash(world3d, Transform3D(Basis(Vector3.FORWARD, -0.5) * Basis(Vector3.RIGHT, 0.5), Vector3(0, 0.9, -0.3)), pal, 160.0, 2.4)
			if frame == 8: feel.hitstop(3); feel.kick(Vector2(0, 1), 0.6)
		"boom3d":
			if frame == 3: Fx3D.explosion(world3d, Vector3(0.3, 0.9, -2.4), pal, 1.0); world3d.get_node("Foe").visible = false; feel.hitstop(4); feel.add_trauma(0.4)
		"combo3d":
			if frame == 1:
				Fx3D.fire(world3d, Vector3(-2.2, 0, -3.0), pal, 0.9, 7)
				for i in 2: _capsule(Vector3([-1.6, 1.8][i], 0, [-2.2, -1.8][i]), Color(0.35, 0.35, 0.4)).name = "Foe%d" % i
			if frame == 4: Fx3D.slash(world3d, Transform3D(Basis(Vector3.FORWARD, -0.5) * Basis(Vector3.RIGHT, 0.5), Vector3(0, 0.9, -0.3)), pal, 160.0, 2.4)
			if frame == 9: feel.hitstop(3); feel.kick(Vector2(0, 1), 0.5); Fx3D.popup(world3d, Vector3(0.3, 1.8, -2.4), "-24", pal.hot, 96)
			if frame == 12: Fx3D.shatter(world3d, Vector3(0.3, 0.8, -2.4), pal); world3d.get_node("Foe").visible = false; feel.hitstop(6)
			if frame == 34: Fx3D.explosion(world3d, Vector3(1.8, 0.9, -1.8), pal, 0.9); world3d.get_node("Foe1").visible = false; feel.add_trauma(0.35)
			if frame == 56: Fx3D.shockwave(world3d, Vector3(0, 0, -0.6), pal, 4.5); feel.add_trauma(0.55); feel.hitstop(6); world3d.get_node("Foe0").visible = false
		"turn3d", "roll3d":
			_motion_demo(demo)
		"shock3d":
			if frame == 3: Fx3D.shockwave(world3d, Vector3(0, 0, -1.2), pal, 4.0); feel.add_trauma(0.5); feel.hitstop(5)
		"shatter3d":
			if frame == 3: Fx3D.shatter(world3d, Vector3(0.3, 0.8, -2.4), pal); world3d.get_node("Foe").visible = false; feel.hitstop(6)
		"fire3d":
			if frame == 1: Fx3D.fire(world3d, Vector3(-1.2, 0, -1.6), pal, 1.0); Fx3D.fire(world3d, Vector3(1.6, 0, -3.0), pal, 0.7, 9)
		"trail3d":
			if frame == 1:
				var orb := MeshInstance3D.new(); var sm := SphereMesh.new(); sm.radius = 0.15; sm.height = 0.3; orb.mesh = sm; orb.name = "Orb"
				world3d.add_child(orb); Fx3D.ribbon(world3d, orb, pal, 0.5, 18)
			var o := world3d.get_node("Orb") as Node3D
			o.position = Vector3(sin(frame * 0.12) * 2.0, 1.0 + sin(frame * 0.2) * 0.3, -1.5 + cos(frame * 0.12) * 1.0)
		"slash2d":
			if frame == 1: _box(c + Vector2(-30, 40) * k, Vector2(24, 48) * k, pal.dark); _box(c + Vector2(60, 40) * k, Vector2(30, 52) * k, Color(0.4, 0.4, 0.45))
			if frame == 3: Fx2D.slash(world2d, c + Vector2(-20, 10) * k, -0.3, pal, 80.0 * k, 160.0, 0.4, steps)
			if frame == 9: feel.hitstop(3); Fx2D.burst(world2d, c + Vector2(60, 15) * k, pal, 90.0 * k, 0.4, 4.0, false, steps, 5, Vector2(1, -0.2))
		"boom2d":
			if frame == 3: Fx2D.explosion(world2d, c, pal, 140.0 * k, 0.9, steps); feel.add_trauma(0.4)
		"combo2d":
			if frame == 1:
				for i in 3: Fx2D.flame(world2d, c + Vector2((i - 1) * 300, 110) * k, pal, 70.0 * k, steps, i + 1)
				_box(c + Vector2(-120, 60) * k, Vector2(28, 56) * k, pal.dark.lightened(0.15))
				for i in 2: _box(c + Vector2([10, 170][i], 60) * k, Vector2(34, 58) * k, Color(0.4, 0.4, 0.45)).name = "E%d" % i
			if frame == 4: Fx2D.slash(world2d, c + Vector2(-80, 20) * k, -0.2, pal, 110.0 * k, 160.0, 0.45, steps)
			if frame == 10: feel.hitstop(3); Fx2D.burst(world2d, c + Vector2(10, 30) * k, pal, 110.0 * k, 0.45, 4.0, false, steps, 5, Vector2(1, -0.3)); Fx2D.popup(world2d, c + Vector2(10, -40) * k, "-12", pal.hot, int(48 * k))
			if frame == 26: Fx2D.explosion(world2d, c + Vector2(10, 30) * k, pal, 130.0 * k, 0.9, steps); world2d.get_node("E0").visible = false; feel.add_trauma(0.35)
			if frame == 50: Fx2D.burst(world2d, c + Vector2(170, 40) * k, pal, 300.0 * k, 0.8, 0.0, true, steps); feel.add_trauma(0.5); feel.hitstop(5)
			if frame == 52: Fx2D.explosion(world2d, c + Vector2(170, 30) * k, pal, 100.0 * k, 0.8, steps, 9); world2d.get_node("E1").visible = false
		"burst2d":
			if frame == 3: Fx2D.burst(world2d, c, pal, 220.0 * k, 0.6, 8.0, false, steps); feel.hitstop(4)
		"ring2d":
			if frame == 3: Fx2D.burst(world2d, c, pal, 360.0 * k, 0.8, 0.0, true, steps); feel.add_trauma(0.6)
		"flame2d":
			if frame == 1:
				for i in 3: Fx2D.flame(world2d, c + Vector2((i - 1) * 140, 60) * k, pal, [70.0, 110.0, 70.0][i] * k, steps, i + 1)
		"dissolve2d":
			if frame == 1:
				var img := Image.create(64, 96, false, Image.FORMAT_RGBA8); img.fill(Color(0.45, 0.45, 0.5))
				for y in 96:
					for x in 64:
						if Vector2(x - 32, (y - 30) * 0.8).length() > 30 and y < 60: img.set_pixel(x, y, Color(0, 0, 0, 0))
				var sp := Sprite2D.new(); sp.texture = ImageTexture.create_from_image(img); sp.position = c; sp.scale = Vector2(2, 2) * k
				var m := ShaderMaterial.new(); m.shader = load("res://fx/dissolve_2d.gdshader")
				m.set_shader_parameter("col_edge", pal.body); m.set_shader_parameter("col_hot", pal.hot); sp.material = m
				sp.name = "Victim"; world2d.add_child(sp)
			var v := world2d.get_node("Victim") as Sprite2D
			var mm := v.material as ShaderMaterial
			mm.set_shader_parameter("flash", 1.0 if frame >= 3 and frame < 6 else 0.0)
			mm.set_shader_parameter("amount", clampf((frame - 6) / 30.0, 0.0, 1.0))
		"transition":
			if frame == 1:
				var cl := CanvasLayer.new(); cl.layer = 10; add_child(cl)
				var r := ColorRect.new(); r.size = Vector2(960, 540); r.name = "T"
				var m2 := ShaderMaterial.new(); m2.shader = load("res://fx/transition.gdshader"); r.material = m2
				m2.set_shader_parameter("col_fill", pal.dark.darkened(0.6)); m2.set_shader_parameter("col_edge", pal.body); m2.set_shader_parameter("col_hot", pal.hot)
				cl.add_child(r); cl.name = "TL"
				for i in 6: _box(c + Vector2((i - 2.5) * 120, 80) * k, Vector2(60, 90 + i * 15) * k, pal.body.darkened(0.3))
			var tr := get_node("TL/T") as ColorRect
			var style := int(args.get("style", "0"))
			var per := 24
			(tr.material as ShaderMaterial).set_shader_parameter("style", style)
			(tr.material as ShaderMaterial).set_shader_parameter("progress", clampf(float(frame % (per * 2)) / per, 0.0, 2.0) if frame % (per * 2) < per else 2.0 - float(frame % (per * 2)) / per)

# Motion demos. turn3d: a boat on a slalom; --snap sets facing instantly (jerky), default damps yaw, banks into
# the turn and follows with a damped chase camera. roll3d: a dodge roll; --naive spins around the feet (the
# body sweeps through the floor), default spins around the body center lifted by its radius.
var _yaw := 0.0
var _bank := 0.0
var _prev_yaw := 0.0
func _motion_demo(demo: String) -> void:
	var dt := 1.0 / 30.0
	if frame == 1:
		var boat := Node3D.new(); boat.name = "Boat"; world3d.add_child(boat)
		var hull := MeshInstance3D.new(); var pm := PrismMesh.new(); pm.size = Vector3(0.9, 0.5, 2.0); hull.mesh = pm
		hull.rotation_degrees = Vector3(-90, 0, 0); hull.position.y = 0.25
		var m := StandardMaterial3D.new(); m.albedo_color = pal.body; hull.material_override = m; boat.add_child(hull)
		var fin := MeshInstance3D.new(); var bm := BoxMesh.new(); bm.size = Vector3(0.08, 0.5, 0.6); fin.mesh = bm; fin.position = Vector3(0, 0.6, 0.5); boat.add_child(fin)
		for nm in ["Foe"]: world3d.get_node(nm).visible = false
		world3d.get_node("Hero").visible = demo == "roll3d"
		if demo == "turn3d":
			for i in 8:
				var buoy := MeshInstance3D.new(); var sm := SphereMesh.new(); sm.radius = 0.25; sm.height = 0.5; buoy.mesh = sm
				world3d.add_child(buoy); buoy.position = Vector3(sin(i * 0.9) * 3.0 + (1.6 if i % 2 == 0 else -1.6), 0.25, -i * 4.0)
	var boat3 := world3d.get_node("Boat") as Node3D
	var cam := feel.cam as Camera3D
	if demo == "turn3d":
		var z := -frame * 0.35
		var x := sin(frame * 0.09) * 3.0
		var nx := sin((frame + 1) * 0.09) * 3.0
		var want := atan2(-(nx - x), 0.35)          # heading toward the next point
		if args.has("snap"):
			_yaw = want if frame % 6 == 0 else _yaw    # discrete facing updates: the "jerky" failure
			_bank = 0.0
		else:
			_yaw = Motion.damp_angle(_yaw, want, 10.0, dt)
			var rate := angle_difference(_prev_yaw, _yaw) / dt
			_bank = Motion.damp(_bank, Motion.bank_target(rate, 10.0), 8.0, dt)
		_prev_yaw = _yaw
		boat3.position = Vector3(x, 0, z)
		boat3.rotation = Vector3(0, _yaw, _bank)
		var behind := boat3.position + Vector3(sin(_yaw), 0, cos(_yaw)) * 5.5 + Vector3.UP * 2.4
		cam.position = behind if args.has("snap") or frame == 1 else Motion.damp_v3(cam.position, behind, 4.0, dt)
		cam.look_at(boat3.position + Vector3.UP * 0.8 - Vector3(sin(_yaw), 0, cos(_yaw)) * 3.0)
	else:
		boat3.visible = false
		var hero := world3d.get_node("Hero") as MeshInstance3D
		var t := clampf((frame - 5) / 14.0, 0.0, 1.0)
		var ang := -TAU * (1.0 - pow(1.0 - t, 2.0))
		var x2 := lerpf(-1.5, 1.5, t)
		if args.has("naive"):     # pivot at the feet: the capsule sweeps below the floor
			hero.transform = Transform3D(Basis(Vector3.BACK, ang), Vector3(x2, 0, -1.2)) * Transform3D(Basis(), Vector3(0, 0.7, 0))
		else:                     # tuck (squash) and spin around the center, kept one radius above the floor
			var tuck := sin(t * PI)
			var b := Basis(Vector3.BACK, ang).scaled(Vector3(1.0, 1.0 - 0.45 * tuck, 1.0))
			hero.transform = Transform3D(b, Vector3(x2, 0.7 - 0.3 * tuck, -1.2))

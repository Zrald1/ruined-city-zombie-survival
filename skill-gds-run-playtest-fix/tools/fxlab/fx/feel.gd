# Reference only: hit-stop, camera punch and trauma shake as one small node. Hit-stop counts rendered
# frames (not seconds) while Engine.time_scale is ~0, so it is deterministic under a fixed-fps capture.
class_name Feel
extends Node

var cam: Node                 # Camera2D or Camera3D
var trauma := 0.0             # 0..1, added by big events only, decays fast
var punch := Vector2.ZERO     # directional kick toward the hit, springs back
var _stop_frames := 0
var _frame := 0
var _base := Vector3.ZERO

func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS

func hitstop(frames: int) -> void:     # light 2-3, heavy 5-8, kill/parry 8-12
	_stop_frames = maxi(_stop_frames, frames)
	Engine.time_scale = 0.02

func kick(dir: Vector2, amount: float) -> void:
	punch += dir.normalized() * amount

func add_trauma(a: float) -> void:
	trauma = minf(1.0, trauma + a)

func _process(_delta: float) -> void:
	_frame += 1
	if _stop_frames > 0:
		_stop_frames -= 1
		if _stop_frames == 0:
			Engine.time_scale = 1.0
	var dt := 1.0 / 30.0
	trauma = maxf(0.0, trauma - dt * 2.5)
	punch = punch.lerp(Vector2.ZERO, 0.35)
	# Smooth, deterministic shake: sines at unrelated rates, scaled by trauma squared (small hits barely move).
	var s := trauma * trauma
	var off := Vector2(sin(_frame * 1.7) + sin(_frame * 0.63), cos(_frame * 1.3) + sin(_frame * 0.91)) * 0.5 * s + punch
	if cam is Camera2D:
		(cam as Camera2D).offset = off * 8.0
	elif cam is Camera3D:
		(cam as Camera3D).h_offset = off.x * 0.15
		(cam as Camera3D).v_offset = off.y * 0.15

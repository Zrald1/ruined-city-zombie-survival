# Reference only: the one timing primitive every effect uses. The effect owns its clock (age in seconds),
# advanced from _process delta, so Engine.time_scale slow-mo and hit-stop freeze it and the capture repeats.
class_name FxLife
extends Node

var life := 0.5
var age := 0.0
var update: Callable          # update.call(t) with t = age / life in 0..1
var target: Node              # freed when the effect ends (defaults to the parent)

static func run(owner_node: Node, seconds: float, fn: Callable) -> FxLife:
	var l := FxLife.new()
	l.life = seconds
	l.update = fn
	l.target = owner_node
	owner_node.add_child(l)
	fn.call(0.0)
	return l

func _process(delta: float) -> void:
	age += delta
	var t := clampf(age / life, 0.0, 1.0)
	update.call(t)
	if t >= 1.0:
		target.queue_free()

# Reference only: smooth motion helpers. Everything that turns, follows or settles uses exponential damping
# toward a target (frame-rate independent, never overshoots, deterministic under a fixed-fps capture), so
# nothing snaps: facing, banking, camera position and camera yaw all lag their targets a little.
class_name Motion

# Move `from` toward `to`, closing about (1 - e^-rate) of the gap per second; rate 8-15 snappy, 3-6 floaty.
static func damp(from: float, to: float, rate: float, dt: float) -> float:
	return lerpf(from, to, 1.0 - exp(-rate * dt))

static func damp_v3(from: Vector3, to: Vector3, rate: float, dt: float) -> Vector3:
	return from.lerp(to, 1.0 - exp(-rate * dt))

# Shortest-way angle damping (wraps at +-PI), optionally capped in radians per second.
static func damp_angle(from: float, to: float, rate: float, dt: float, max_speed := INF) -> float:
	var step := angle_difference(from, to) * (1.0 - exp(-rate * dt))
	return from + clampf(step, -max_speed * dt, max_speed * dt)

# Bank (roll) into a turn: proportional to yaw rate times speed, clamped, itself damped by the caller.
static func bank_target(yaw_rate: float, speed: float, gain := 0.04, max_bank := 0.45) -> float:
	return clampf(-yaw_rate * speed * gain, -max_bank, max_bank)

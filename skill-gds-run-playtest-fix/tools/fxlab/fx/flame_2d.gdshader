// Reference only: 2D flame/plasma tongue on a quad; `clock` script-owned seconds. Use for torches, muzzle
// fire, burning residue, a fireball head (rotate the quad so "up" points back along travel).
shader_type canvas_item;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.55, 0.10, 0.05);
uniform vec3 col_body : source_color = vec3(1.0, 0.45, 0.10);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.75);
uniform float clock = 0.0;
uniform float seed = 0.0;
uniform float intensity = 1.0;
uniform float steps = 0.0;

void fragment() {
	vec2 p = vec2(UV.x * 2.0 - 1.0, 1.0 - UV.y);
	float n = fx_noise(vec2(p.x * 3.0 + seed, p.y * 4.0 - clock * 3.5));
	float n2 = fx_noise(vec2(p.x * 7.0 - seed, p.y * 9.0 - clock * 6.0));
	float w = mix(0.75, 0.05, pow(p.y, 0.8)) * (0.8 + 0.4 * n);
	float x = abs(p.x + (n - 0.5) * 0.5 * p.y);
	float shape = smoothstep(w, w * 0.4, x) * smoothstep(0.0, 0.08, p.y) * smoothstep(1.0, 0.6, p.y + n2 * 0.25);
	float heat = shape * (1.2 - p.y) * (0.7 + 0.5 * n2) * intensity;
	float a = clamp(shape * intensity * 1.5, 0.0, 1.0);
	if (steps > 0.0) { heat = fx_steps(heat, steps); a = step(0.35, a); }
	COLOR = vec4(fx_ramp(col_dark, col_body, col_hot, heat), a);
}

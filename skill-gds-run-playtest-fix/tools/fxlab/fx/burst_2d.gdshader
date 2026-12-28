// Reference only: 2D impact on a quad (ColorRect/Sprite2D sized to the effect): core flash, motif spokes,
// expanding ring with noise breakup. `age` 0->1 from script; `steps` > 0 posterizes for pixel art.
shader_type canvas_item;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.10, 0.18, 0.40);
uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float age = 0.3;
uniform float points = 8.0;
uniform float ring_only = 0.0;    // 1 = shockwave ring without the flash
uniform float seed = 0.0;
uniform float steps = 0.0;

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r = length(p);
	float a = atan(p.y, p.x);
	float grow = 1.0 - pow(1.0 - age, 3.0);
	float n = fx_noise(vec2(a * 2.5 + seed, r * 5.0 - age * 3.0));
	float ring = fx_band(r, grow * 0.9 + (n - 0.5) * 0.05, mix(0.14, 0.04, age)) * smoothstep(0.35, 0.6, n + 0.3 * (1.0 - age));
	float flash = (1.0 - ring_only) * exp(-r * r * mix(40.0, 8.0, 1.0 - age)) * pow(1.0 - age, 2.0);
	float star = (1.0 - ring_only) * pow(abs(cos(a * points * 0.5 + 0.4)), 30.0) * smoothstep(grow, 0.0, r) * (1.0 - age);
	float e = (ring * 1.1 + flash * 1.6 + star) * pow(1.0 - age, 0.8) * smoothstep(1.0, 0.9, r);
	float t = clamp(e * 0.8 + flash, 0.0, 1.0);
	float al = clamp(e * 1.3, 0.0, 1.0);
	if (steps > 0.0) { t = fx_steps(t, steps); al = step(0.3, al); }
	COLOR = vec4(fx_ramp(col_dark, col_body, col_hot, t), al);
}

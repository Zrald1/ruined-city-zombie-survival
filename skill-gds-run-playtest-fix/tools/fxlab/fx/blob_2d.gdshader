// Reference only: 2D explosion / puff on a quad: a noisy disc whose heat and dissolve both come from one
// noise field. progress 0->1 swells, cools and breaks up. Stack 3-5 at offsets for a cluster explosion.
shader_type canvas_item;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.25, 0.08, 0.06);
uniform vec3 col_body : source_color = vec3(1.0, 0.45, 0.10);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.75);
uniform float progress = 0.3;
uniform float seed = 0.0;
uniform float heat = 1.0;
uniform float steps = 0.0;

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r = length(p) / (0.55 + 0.4 * (1.0 - pow(1.0 - progress, 3.0)));
	float n = fx_noise(p * 3.0 + seed + progress) * 0.65 + fx_noise(p * 7.0 - seed) * 0.35;
	float body = n - r * 0.9 + 0.45;                         // >0 inside the lumpy disc
	float cut = progress * 0.9 - 0.15;
	float a = step(cut, body);
	float t = clamp((body - cut) * 2.2 + (1.0 - progress) * 0.6 - r * 0.3, 0.0, 1.0) * heat;
	float rim = smoothstep(0.08, 0.0, body - cut);
	if (steps > 0.0) { t = fx_steps(t, steps); }
	vec3 c = fx_ramp(col_dark, col_body, col_hot, t);
	vec3 smoke = mix(col_dark, vec3(dot(col_dark, vec3(0.33))), 0.6) * (0.7 + 0.4 * n);
	c = mix(smoke, c, heat);
	COLOR = vec4(mix(c, col_body, rim * heat * 0.6), a);
}

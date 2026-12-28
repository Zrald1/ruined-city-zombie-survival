// Reference only: explosion / fireball / smoke puff on a sphere displaced by noise. Heat comes from the same
// noise through the ramp; as `progress` goes 0->1 the blob swells, cools from hot to dark and dissolves
// through the noise. Layer 2-3 copies with different seeds and sizes plus a darker smoke copy.
shader_type spatial;
render_mode unshaded, blend_mix, cull_back, depth_draw_opaque, shadows_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.25, 0.08, 0.06);
uniform vec3 col_body : source_color = vec3(1.0, 0.45, 0.10);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.75);
uniform float progress = 0.3;
uniform float seed = 0.0;
uniform float heat = 1.0;        // 1 = fireball, 0 = smoke (stays in the dark end of the ramp)
varying float n_v;

void vertex() {
	vec3 d = normalize(VERTEX);
	float n = fx_noise(d.xy * 2.5 + seed + progress * 1.5) * 0.6 + fx_noise(d.yz * 5.0 - seed) * 0.4;
	n_v = n;
	VERTEX = d * (1.0 + (n - 0.5) * 0.55 + progress * 0.25);
}

void fragment() {
	float facing = clamp(dot(NORMAL, VIEW), 0.0, 1.0);
	float t = clamp(n_v * 0.6 + facing * 0.6 - progress * 1.1 + 0.15, 0.0, 1.0) * heat;
	float cut = progress * 1.15 - 0.1;                     // dissolve: low-noise parts vanish first
	if (n_v * 0.8 + facing * 0.2 < cut) { discard; }
	float rim = smoothstep(cut + 0.06, cut, n_v * 0.8 + facing * 0.2);
	vec3 c = fx_ramp(col_dark, col_body, col_hot, t);
	vec3 smoke = mix(col_dark, vec3(dot(col_dark, vec3(0.33))), 0.6) * (0.6 + 0.5 * facing);   // smoke: desaturated, lit by the view
	c = mix(smoke, c, heat);
	ALBEDO = mix(c, col_body, rim * heat);
}

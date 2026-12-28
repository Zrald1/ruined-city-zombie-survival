// Reference only: a blast shell on a dome or sphere. Fresnel rim + noise filaments, mostly hollow so the
// scene stays readable through it. `progress` 0->1 from script (the script also scales the mesh).
shader_type spatial;
render_mode unshaded, blend_add, cull_disabled, depth_draw_never, shadows_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float progress = 0.5;
uniform float seed = 0.0;
varying vec3 local_pos;

void vertex() { local_pos = VERTEX; }

void fragment() {
	float rim = pow(1.0 - clamp(abs(dot(NORMAL, VIEW)), 0.0, 1.0), 3.0);
	float n = fx_noise(local_pos.xz * 3.0 + vec2(seed, local_pos.y * 2.0 - progress * 3.0));
	float filaments = fx_band(n, 0.5, 0.06);
	float base = smoothstep(0.25, 0.0, local_pos.y);           // hot girdle where the dome meets the ground
	float e = (rim * 0.8 + filaments * 0.5 + base * 0.6) * pow(1.0 - progress, 1.6);
	ALBEDO = mix(col_body, col_hot, clamp(filaments + base * 0.5, 0.0, 1.0)) * e;
	ALPHA = clamp(e, 0.0, 1.0);
}

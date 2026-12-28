// Reference only: a flame tongue on a camera-facing quad. Shape = teardrop distorted by noise scrolling upward;
// color = palette ramp by heat. `clock` is script-owned seconds (pausable by hit-stop, deterministic).
shader_type spatial;
render_mode unshaded, blend_add, cull_disabled, depth_draw_never, shadows_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.55, 0.10, 0.05);
uniform vec3 col_body : source_color = vec3(1.0, 0.45, 0.10);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.75);
uniform float clock = 0.0;
uniform float seed = 0.0;
uniform float intensity = 1.0;

void vertex() {   // Y-axis billboard that keeps the node's scale
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(vec4(normalize(cross(vec3(0.0, 1.0, 0.0), INV_VIEW_MATRIX[2].xyz)), 0.0),
		vec4(0.0, 1.0, 0.0, 0.0), vec4(normalize(cross(INV_VIEW_MATRIX[0].xyz, vec3(0.0, 1.0, 0.0))), 0.0), MODEL_MATRIX[3]);
	MODELVIEW_MATRIX = MODELVIEW_MATRIX * mat4(vec4(length(MODEL_MATRIX[0].xyz), 0.0, 0.0, 0.0),
		vec4(0.0, length(MODEL_MATRIX[1].xyz), 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));
}

void fragment() {
	vec2 p = vec2(UV.x * 2.0 - 1.0, 1.0 - UV.y);                // p.y: 0 at base, 1 at top
	float n = fx_noise(vec2(p.x * 3.0 + seed, p.y * 4.0 - clock * 3.5));
	float n2 = fx_noise(vec2(p.x * 7.0 - seed, p.y * 9.0 - clock * 6.0));
	float w = mix(0.75, 0.05, pow(p.y, 0.8)) * (0.8 + 0.4 * n);  // teardrop width shrinking upward
	float x = abs(p.x + (n - 0.5) * 0.5 * p.y);
	float shape = smoothstep(w, w * 0.4, x) * smoothstep(0.0, 0.08, p.y) * smoothstep(1.0, 0.6, p.y + n2 * 0.25);
	float heat = shape * (1.2 - p.y) * (0.7 + 0.5 * n2);
	ALBEDO = fx_ramp(col_dark, col_body, col_hot, heat) * shape * intensity;
	ALPHA = clamp(shape * intensity, 0.0, 1.0);
}

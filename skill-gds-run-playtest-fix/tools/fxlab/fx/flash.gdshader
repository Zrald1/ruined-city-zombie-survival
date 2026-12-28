// Reference only: an impact flash on a camera-facing quad: hot core + star spokes in the game's motif + a thin
// ring. Lives 4-8 frames at most; the lasting evidence of the hit comes from sparks, ring and residue.
shader_type spatial;
render_mode unshaded, blend_add, cull_disabled, depth_draw_never, shadows_disabled, depth_test_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float age = 0.0;          // 0..1
uniform float points = 4.0;       // motif: 4 = cross glint, 6 = snowflake, 8 = starburst
uniform float spin = 0.4;

void vertex() {
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0] * length(MODEL_MATRIX[0].xyz),
		INV_VIEW_MATRIX[1] * length(MODEL_MATRIX[1].xyz), INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);
}

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r = length(p);
	float a = atan(p.y, p.x) + spin;
	float core = exp(-r * r * 30.0) * (1.0 - age);
	float star = pow(abs(cos(a * points * 0.5)), 60.0) * smoothstep(1.0, 0.0, r) * (1.0 - age);
	float ring = fx_band(r, mix(0.2, 0.9, age), 0.06) * (1.0 - age);
	float e = core * 1.5 + star * 1.2 + ring * 0.6;
	ALBEDO = mix(col_body, col_hot, clamp(core + star * 0.5, 0.0, 1.0)) * e;
	ALPHA = clamp(e, 0.0, 1.0);
}

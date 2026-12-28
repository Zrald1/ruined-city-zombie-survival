// Reference only: the same swing arc for 2D (MeshInstance2D with a crescent ArrayMesh). `steps` > 0 posterizes
// color and alpha so the arc matches pixel art rendered at the base resolution.
shader_type canvas_item;
render_mode blend_mix;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.10, 0.18, 0.40);
uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float head = 1.0;
uniform float fade = 1.0;
uniform float seed = 0.0;
uniform float steps = 0.0;

void fragment() {
	float u = UV.x;
	float r = UV.y;
	float behind = head - u;
	float drawn = smoothstep(-0.02, 0.01, behind);
	float tail = exp(-max(behind, 0.0) * 2.2);
	float n = fx_noise(vec2(u * 7.0 - head * 3.0 + seed, r * 3.0));
	float edge = fx_band(r, 0.88, 0.14);
	float body = smoothstep(0.0, 0.7, r) * (0.55 + 0.45 * n);
	float lead = exp(-pow(behind * 14.0, 2.0)) * smoothstep(0.2, 0.9, r);
	float keep = smoothstep(1.0 - fade, 1.0 - fade + 0.3, r * 0.75 + n * 0.35);
	float taper = smoothstep(0.0, 0.08, u) * smoothstep(0.0, 0.05, 1.0 - r);
	float e = (drawn * tail * (body * 0.6 + edge * 1.3) + lead) * keep * taper;
	float t = e * 0.7 + edge * 0.5;
	float a = clamp(e * 2.0, 0.0, 1.0);
	if (steps > 0.0) { t = fx_steps(t, steps); a = step(0.25, a) * fx_steps(a, 2.0); }
	COLOR = vec4(fx_ramp(col_dark, col_body, col_hot, t), a);
}

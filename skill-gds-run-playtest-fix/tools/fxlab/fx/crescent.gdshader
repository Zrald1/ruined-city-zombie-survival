// Reference only: a swing arc painted on a crescent mesh (UV.x = along the swing 0..1, UV.y = inner 0 .. outer 1).
// The script owns time: it drives `head` (leading edge, eased 0->1 fast) and `fade` (1->0 during decay).
shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.10, 0.18, 0.40);
uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float head = 1.0;
uniform float fade = 1.0;
uniform float seed = 0.0;

void fragment() {
	float u = UV.x;
	float r = UV.y;
	float behind = head - u;                                   // >0 where the blade has already passed
	float drawn = smoothstep(-0.02, 0.01, behind);
	float tail = exp(-max(behind, 0.0) * 1.6);                 // older part of the stroke is thinner
	float n = fx_noise(vec2(u * 7.0 - head * 3.0 + seed, r * 3.0));
	float edge = fx_band(r, 0.9, 0.12);                        // hot cutting edge near the outer rim
	float seam = fx_band(r, 0.72 + (n - 0.5) * 0.08, 0.05);    // dark seam gives the band form on light scenes
	float body = smoothstep(0.1, 0.85, r) * (0.45 + 0.55 * n);
	float lead = exp(-pow(behind * 14.0, 2.0)) * smoothstep(0.2, 0.9, r);
	// Decay: the stroke thins from the inside and breaks into noise (a dissolve), never a uniform alpha fade.
	float keep = smoothstep(1.0 - fade, 1.0 - fade + 0.3, r * 0.75 + n * 0.35);
	float taper = smoothstep(0.0, 0.08, u) * smoothstep(0.0, 0.05, 1.0 - r);
	float e = (drawn * tail * (body * 0.6 + edge * 1.3) + lead) * keep * taper;
	vec3 c = fx_ramp(col_dark, col_body, col_hot, e * 0.9 + edge * 0.6 * drawn);
	c = mix(c, col_dark * 0.5, seam * drawn * 0.8);
	ALBEDO = c;
	ALPHA = clamp(e * 1.7 + seam * drawn * keep * taper * 0.5, 0.0, 1.0);
}

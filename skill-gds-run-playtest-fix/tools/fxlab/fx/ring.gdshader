// Reference only: an expanding shock ring on a flat quad (ground decal or billboard). `progress` 0->1 from script.
shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_dark : source_color = vec3(0.10, 0.18, 0.40);
uniform vec3 col_body : source_color = vec3(0.45, 0.75, 1.0);
uniform vec3 col_hot : source_color = vec3(0.95, 0.99, 1.0);
uniform float progress = 0.5;
uniform float spokes = 12.0;     // motif: cracks / spokes count; 0 = clean ring
uniform float seed = 0.0;

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r = length(p);
	float a = atan(p.y, p.x);
	float grow = 1.0 - pow(1.0 - progress, 3.0);               // fast out, slow settle
	float n = fx_noise(vec2(a * 3.0 + seed, r * 6.0 - progress * 4.0));
	float front = grow * 0.92;
	float width = mix(0.10, 0.03, progress);                    // ring thins as it travels
	float ring = fx_band(r, front + (n - 0.5) * 0.04, width);
	float wake = smoothstep(front, front * 0.4, r) * smoothstep(0.0, front * 0.6, r) * 0.35 * n;
	float crack = spokes > 0.0 ? pow(max(0.0, cos(a * spokes + n * 1.5)), 40.0) * step(r, front) * smoothstep(0.1, 0.3, r) : 0.0;
	float life = pow(1.0 - progress, 1.3);
	float e = (ring * 1.2 + wake + crack * 0.8) * life * smoothstep(1.0, 0.95, r);
	ALBEDO = fx_ramp(col_dark, col_body, col_hot, ring * life + crack * 0.6);
	ALPHA = clamp(e, 0.0, 1.0);
}

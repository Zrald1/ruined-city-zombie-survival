// Reference only: full-screen stage transition on a ColorRect in a top CanvasLayer. `progress` 0->1 covers,
// then the script swaps the stage and runs 1->0 (optionally with `flip`) to reveal. The edge carries the
// theme (embers, frost, ink, glitch) so a transition is part of the art, not a black fade. One cheap pass.
shader_type canvas_item;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_fill : source_color = vec3(0.05, 0.03, 0.08);
uniform vec3 col_edge : source_color = vec3(1.0, 0.55, 0.2);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.8);
uniform float progress = 0.5;
uniform int style = 0;            // 0 diagonal burn, 1 iris, 2 tile flip, 3 noise dissolve
uniform vec2 center = vec2(0.5);
uniform float aspect = 1.7778;
uniform float cells = 9.0;

void fragment() {
	vec2 uv = UV;
	float f;                       // pixel's threshold: covered when f < progress
	if (style == 0) {
		f = (uv.x * 0.75 + (1.0 - uv.y) * 0.25) + (fx_noise(uv * vec2(8.0, 5.0)) - 0.5) * 0.18;
	} else if (style == 1) {
		f = 1.0 - length((uv - center) * vec2(aspect, 1.0)) / 1.1;
		f = 1.0 - f;
	} else if (style == 2) {
		vec2 cell = floor(uv * vec2(cells * aspect, cells)) / vec2(cells * aspect, cells);
		f = cell.x * 0.7 + (1.0 - cell.y) * 0.3 + fx_hash(cell) * 0.04;
	} else {
		f = fx_noise(uv * vec2(9.0 * aspect, 9.0)) * 0.8 + fx_noise(uv * 31.0) * 0.2;
	}
	float p = progress * 1.25 - 0.12;
	float covered = step(f, p);
	float edge = smoothstep(0.07, 0.0, abs(f - p)) * (1.0 - covered * 0.6);
	if (style == 2) {
		// Diamond tiles that grow in along a diagonal sweep: each cell is a clean shape with a hot rim.
		vec2 g = fract(uv * vec2(cells * aspect, cells)) - 0.5;
		float d = abs(g.x) + abs(g.y);                      // 0 at cell center, 1 at corners
		float grow = clamp((p - f) * 6.0, 0.0, 1.05);
		covered = step(d, grow);
		edge = (1.0 - covered) * smoothstep(0.08, 0.0, abs(d - grow)) * step(0.01, grow);
	}
	vec3 c = mix(col_fill, mix(col_edge, col_hot, edge * edge), edge * (1.0 - covered * 0.5));
	COLOR = vec4(c, clamp(covered + edge, 0.0, 1.0));
}

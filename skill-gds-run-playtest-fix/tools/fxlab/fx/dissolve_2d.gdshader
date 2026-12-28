// Reference only: dissolve a sprite with a glowing edge (death, teleport, card burn). `amount` 0 = whole,
// 1 = gone. The edge color comes from the game's ramp, so a frost enemy burns blue-white, a demon burns orange.
shader_type canvas_item;
#include "res://fx/fx_common.gdshaderinc"

uniform vec3 col_edge : source_color = vec3(1.0, 0.6, 0.2);
uniform vec3 col_hot : source_color = vec3(1.0, 0.95, 0.8);
uniform float amount = 0.0;
uniform float edge_width = 0.08;
uniform float grain = 6.0;         // noise cells across the sprite; lower = chunkier pieces
uniform vec2 direction = vec2(0.0, -0.6); // bias: burn from the bottom up
uniform float flash = 0.0;         // hit flash: mix the sprite toward white for 2-4 frames

void fragment() {
	vec4 tex = texture(TEXTURE, UV);
	// Three octaves: big organic tongues plus fine crumbling. One octave of coarse noise reads as blocky mosaic.
	float n = fx_noise(UV * grain) * 0.6 + fx_noise(UV * grain * 2.7) * 0.28 + fx_noise(UV * grain * 7.0) * 0.12;
	float field = n * 0.7 + dot(UV - 0.5, direction) + 0.35;
	float cut = amount * 1.4 - 0.2;
	float edge = smoothstep(cut + edge_width, cut, field) * step(cut, field);
	vec3 c = mix(tex.rgb, vec3(1.0), flash);
	c = mix(c, mix(col_edge, col_hot, edge * edge), edge);
	COLOR = vec4(c, tex.a * step(cut, field));
}

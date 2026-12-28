// Reference only: shared helpers for every effect shader in one game (one include = one visual language).
// Read for technique; write your own include in your game with your palette and motifs.

// A soft-edged stripe around `c` of half-width `w`: the workhorse for edges, rings and seams.
float fx_band(float v, float c, float w) { return 1.0 - smoothstep(w * 0.35, w, abs(v - c)); }

float fx_hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

// Value noise: cheap enough for a software renderer at effect sizes (one or two calls per pixel).
float fx_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(fx_hash(i), fx_hash(i + vec2(1.0, 0.0)), f.x),
		mix(fx_hash(i + vec2(0.0, 1.0)), fx_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// Three-stop palette ramp: shadow -> body -> hot core. Every effect colors itself from the same ramp.
vec3 fx_ramp(vec3 dark, vec3 body, vec3 hot, float t) {
	t = clamp(t, 0.0, 1.0);
	return t < 0.5 ? mix(dark, body, t * 2.0) : mix(body, hot, t * 2.0 - 1.0);
}

// Pixel-art mode: snap a value to n steps so effects match a posterized, low-color world.
float fx_steps(float v, float n) { return floor(v * n + 0.5) / n; }

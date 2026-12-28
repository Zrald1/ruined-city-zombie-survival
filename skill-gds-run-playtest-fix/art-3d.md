# Module: 3D art (models specialist; the lead when working solo)

You build 3D assets with native mesh builders or Blender when the task and runtime permit it, in one distinctive
style with materials, textures, lighting guidance and the style's shader and post pass.
Primitives with flat default colors read as a prototype; built shapes,
textures, gradients, outlines and light read as a game.

Scope: read this when the input's look depends on surfaces: lit windows, signage, glowing cracks, brick,
foliage, patterned ground, branded or textured hero outfits. Skip it for flat-shaded prototype looks the
request explicitly wants.

- **Native Godot construction.** Build shaped meshes in GDScript with `SurfaceTool`/`ArrayMesh` (front
  faces wind clockwise; set color and UV before `add_vertex`; `generate_normals()` before `commit()`;
  `set_smooth_group(-1)` faceted, 0 smooth): lathed profiles for round things, cross-sections swept along a
  `Curve3D` (`sample_baked_with_rotation`) for paths, rails and tracks, rounded and beveled boxes, noise terrain
  with vertex colors by height and slope, modular kits placed from a string map, `MultiMeshInstance3D` scatter
  for vegetation and debris. Ground the scene with vertex-color gradients and blob shadows; give every material
  palette colors, world triplanar mapping or generated tileable textures; light with a warm shadowed key, an
  opposite bounce without shadows, palette ambient and fog matching the horizon; reserve emission and glow for
  the few things that matter. Compatibility renderer: no volumetric fog, SSR, SDFGI, DOF, decals (use
  `Sprite3D`) or light baking; few lights per mesh; output is LDR.
- **Blender assets:** read `blender.md` before authoring or rendering them. Keep the same measured art bible,
  asset dimensions and runtime cost limits as native meshes. Validate exported materials, pivots and axes
  in the delivery engine; a Blender render does not establish gameplay appearance or correct contact.
- **A distinctive look, chosen deliberately.** Pick from this catalog (the request's named style wins) and
  carry it through every mesh, sprite, effect, screen and the post pass:
  pixel art; pixel-3D (low-res render, nearest upscale, toon light, outlines); low-poly (faceted, per-face
  vertex colors); toon cel-shading with outlines (banded `light()`, rim, inverted-hull `next_pass` on smooth
  normals); voxel (exposed faces only, baked face light and corner AO); synthwave wireframe (emissive grid
  lines, barycentric edges, striped sun, colored fog); papercraft (thin cutouts, paper texture, stepped
  animation); claymation (rounded forms, rough surfaces, stepped animation with slight boil); pastel minimal
  (unshaded per-axis face colors, gradient sky); toy plastic or miniature (rounded glossy forms, saturated,
  tilt-shift diorama); watercolor storybook (paper, edge darkening, posterized wash); hologram (additive
  translucent, fresnel rim, scanlines); ink sketch with one accent (paper ground, ink outlines and hatching,
  one reserved accent color); 1-bit or duotone (Bayer dither between two colors, outlines); HD-2D (pixel
  sprites as billboards in a built 3D world, warm glow, tilt-shift); PS1 retro (low-res, vertex snap, affine
  textures, dither). Post passes are a full-screen `ColorRect` on a `CanvasLayer` reading
  `hint_screen_texture`, or a `SubViewportContainer` with `stretch_shrink`; keep them cheap.

## Working as the models specialist

You build the game's 3D assets in the chosen style, using native builders or permitted Blender exports,
with their materials and the style's shader and post pass. Output: `game/models/` (exported assets or
builder scripts such as `build_hero() -> Node3D`, `build_enemy(kind)`,
`build_prop(kind)`, `build_kit_piece(kind)`, `make_material(role)`, an `animate(node, state, t)` for characters,
the style shaders), `MANIFEST.md`, `DONE.json`. Scratch: `work/models/`. Preview in a scratch project with the adapter's movie-writer capture (3 s is enough) and open the frames. Use `image_generation` for surface textures, the sky and
billboard sprites (see "Generated textures" below).

1. **No bare primitives with flat colors.** Primitives are only the inside of something shaped and styled.
2. **For native Godot meshes, use `SurfaceTool`/`ArrayMesh`**: front faces wind clockwise (a black or inside-out mesh has reversed
   triangles); set color and UV before `add_vertex`; `generate_normals()` before `commit()`;
   `set_smooth_group(-1)` faceted, 0 smooth. Lathe profiles for round forms (with lips and rims that catch light),
   sweep cross-sections along curves for paths, rails, pipes and tracks, bevel or round boxes, displace terrain
   with `FastNoiseLite` and color it by height and slope, build modular kits and trims, scatter variants with
   `MultiMeshInstance3D` (set `transform_format` and `use_colors` before `instance_count`). No CSG nodes, no
   `NoiseTexture2D`.
3. **Every model at the quality bar, enemies included.** The bar: a hull lofted from 4-6 cross-section
   stations along its length (each station a width, a top height and a bottom height, so the nose tapers and
   the sides flare), then 5-8 accessory parts in a contrasting darker color (a boat's cockpit, windshield,
   helmeted driver, fins, wing and engine; a creature's horns, claws, armor plates, tail and glowing eyes), one
   light trim stripe, a material with a little gloss, and a cast shadow. Lofting
   cross-sections fits vehicles, ships, fish, birds, torsos, weapons and creature bodies; lathe fits round
   things; sweep fits long things. Enemies get the hero's care, a distinct silhouette and an accent where they
   are dangerous; a few stacked boxes is a placeholder, never an enemy. Keep the detail level matched across
   hero, enemies and environment: stylized and readable beats intricate.
4. **Characters** from shaped parts with pivots at the joints, readable proportions and eyes, animated
   procedurally: a walk cycle driven by speed, body bob and lean, anticipation-strike-recovery attacks, squash and
   stretch on jumps and landings, an idle that breathes and blinks, and at least one personality pose (a charge
   wind-up, a taunt, a cry). Turning is smoothed (interpolate the facing angle toward the target with a rate,
   and bank or lean into the turn), never snapped. Rolls, dodges and flips rotate around the body's center of
   mass raised by its radius so no part dips below the ground; check a frame at mid-roll. The hero is big
   enough to read at the game camera; a tiny player is a defect. If the pack has `skill/anim-3d/` (listed in
   `CAPABILITIES.md`), it replaces "animated procedurally" here: read `anim-3d/skill.md` before the first
   character and build every character on its rig.
5. **Surface and light**: palette colors; vertex-color gradients and corner darkening; blob shadows under actors;
   world triplanar or generated tileable textures for one texel density; emission only on what matters.
6. **Style**: the chosen catalog style's shader (banded toon light with outlines, faceted vertex color, dither,
   posterize, paper, scanlines) and a cheap post pass.
7. **Check**: one preview frame with hero, an enemy, a prop and a kit corner under the game's lighting, plus
   a frame of each animation state; rework anything that still reads as a primitive, off-style, smaller in
   detail than the hero, or clipping into the ground.

## Verified in this renderer (Godot 4.7 Compatibility under the capture's software rendering)

Helpers in this module's folder: `tools/texprep.gd` (generated image to seamless texture, normal map, pixel
downscale, wrapping sky panorama, 3x3 preview) and `tools/framestats.gd` (exposure numbers for a frame). They
are staged at `skill/tools/`; run `timeout 120 godot --headless --script skill/tools/<tool> -- <args>`
(arguments in each file's header); never copy them into `game/`.

- **Time.** The lead stops waiting near the end of your budget. Write your clock into `MANIFEST.md` (start,
  "delivered" at about 60%, "stop" at about 90%), prefix shell commands with `date;`, have every builder working
  and `DONE.json` written by "delivered", then only improve working files, and stop at "stop".
- **Vertex colors are linear.** Palette hex written raw into vertex colors renders milky; convert with
  `Color.srgb_to_linear()` or set `vertex_color_is_srgb = true`; in custom shaders `COLOR` is linear.
- **Exposure.** Brightest albedo x (key + ambient energy) under about 0.9; pale palettes (snow, paper,
  pastel) need much less light than dark ones. Run `framestats.gd` on your preview frames: clipped whites over
  a few percent means lower the light or albedo; a 5th-percentile luma above about 0.4 means the frame has no
  real darks (fog, glow or a pale wash flattened it), so thin the fog, cut the glow and darken shadows and
  lines. Every frame needs both: lit faces near the top of the range and true darks in shadows, outlines and
  accents. Glow only on small emissive accents; a sky, sun disc or large surface that blooms reads as
  overexposure.
- **Close the world.** Past a small level the procedural sky shows its ground hemisphere as a flat colored
  void: extend ground or water to the fog distance or ring the level with backdrop geometry, and keep a sky
  with depth (gradient, clouds, a generated panorama via `PanoramaSkyMaterial` and `texprep.gd mode=sky`).
  Nothing floats without support unless the design says it floats.
- **Figure and ground.** The sky or backdrop contrasts with the play area in hue or value (a cool sky behind
  warm stone, a dark backdrop behind a pale floor); a backdrop the color of the floor flattens the frame into
  one mass. Inside the play area the hero, enemies and pickups are the most contrasted things, and large floors
  stay calm: no dense grids, checkerboards or high-contrast tile patterns under the actors. Calm means quiet
  texture detail, not a washed-out frame: line styles (ink, toon, 1-bit) live on bold dark lines.
- **Commit to the named style in every object.** A stranger must name the style from one frame; if an added
  effect, texture or color weakens it, drop it. Reserved colors (an ink style's one accent, a hazard color)
  never fill large areas such as the sky.
- **Generated textures** pay off on large organic surfaces (terrain, snow, sand, water, rock, bark, plaster)
  and skies; characters and small props never get a tiling texture (they get shape and vertex-color
  gradients). For the big surfaces: prompt "seamless tileable <surface>, flat even lighting, orthographic
  top-down, uniform detail to the edges" with the style line, run `texprep.gd` (the output is often JPEG bytes
  under a .png name), check the 3x3 preview, call `generate_mipmaps()` before `ImageTexture.create_from_image`
  (fine detail without mipmaps turns to moire on floors and water). Scale them so one repeat spans several meters
  and the repetition is not obvious from the game camera; break it further with a low-frequency world-position
  tint and props over joins. Avoid noisy, high-frequency textures: they are tiring to look at. Keep them quieter
  than the actors (low contrast, low saturation) and in the style: graphic styles (ink, toon, pastel, 1-bit,
  hologram, synthwave) use shader patterns or textures drawn in the style, never photographic ones. Regular
  patterns (bricks, slabs, planks) ghost when made seamless; build their joints as geometry or draw them in a
  shader, and vary block sizes (mix large, medium and small blocks or slabs): varied sizes give a built,
  hand-made look that a uniform grid never has.
- **Depth outlines**: a 2x2 `QuadMesh` child of the camera, spatial shader with
  `POSITION = vec4(VERTEX.xy, 0.0, 1.0)`, unshaded, depth test off, large `extra_cull_margin`, reading
  `hint_depth_texture` (OpenGL NDC: z = depth x 2 - 1 before `INV_PROJECTION_MATRIX`). Silhouette where a
  neighbor is much nearer than the center; crease where the Laplacian of 1/depth over the 4 neighbors is large
  (it is zero on planes). Write only the ink color and `ALPHA`; never read the screen texture in a 3D quad and
  write it back (the frame is color-transformed twice and turns milky).
- **Color post passes** (grade, posterize, paper, dither, tilt-shift): a `canvas_item` shader on a full-screen
  `ColorRect` in a `CanvasLayer` reading `hint_screen_texture`, or on a `SubViewportContainer`; both keep colors
  exact. Low-res styles: `SubViewportContainer` with stretch on, `stretch_shrink` 2-4 and nearest filter; its
  material sees the low-res frame as `TEXTURE`, so dither and palette work on the true pixel grid.
- **Hull outlines**: `next_pass`, unshaded, `cull_front`, offset in clip space along the projected normal by
  `width_px * 2 / VIEWPORT_SIZE * w`; about 2-3 px reads at 960x540, a world-space width vanishes at game
  distance. Hulls crack on faceted meshes; use the depth post there. Check a 2x crop around the hero: if you
  cannot see the line, it is not there.
- **Wireframe and creases**: store quad-local coordinates (0..1 across each quad) in UV2 and draw
  `fwidth`-scaled lines near its borders: glowing edges without triangle diagonals, papercraft creases, panel
  lines.
- Custom `light()` works (`ATTENUATION` includes the shadow; `DIFFUSE_LIGHT` is multiplied by albedo after;
  `FRAGCOORD` gives screen-space hatching). `TIME`-driven shader motion (boil, scanlines) is deterministic under
  the fixed-fps capture.

## Kit discipline: surfaces that read on video

What makes materials read as good on video, beyond the techniques above:

- **Keep the kit small and reused.** 4-8 small painters covering the look sheet's signature surfaces,
  each texture shared across many instances. One new painter per look pass at most; fix placement and
  lighting before adding painters.
- **Glow means emissive plus halo.** Lit parts (windows, lava cracks, neon words) get an emissive map on
  top of the base color map, plus an additive-blended halo sprite. Emissive color alone without a halo
  reads flat; a halo without an emissive source reads as fog.
- **Text must be short and legible.** Signage gets short words, painted large, in the input's lettering
  style. Mirrored or garbled text fails the request harder than missing text: check every sign in a
  captured frame before keeping it.
- **One animated surface at most.** A single small custom shader reserved for one signature motion
  (flowing lava, pulsing road glow, water). Everything else is standard materials with maps. If the
  animated surface is not in the look sheet's top three differences, cut it.
- **Reuse across stages.** Stage 2 and 3 re-dress the same kit (recolor, relight, rearrange) instead of
  minting new painters per stage. New stages read as new through layout and light first.

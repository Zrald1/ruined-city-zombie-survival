# Module: feel, effects and presentation (lead; fx specialist if one is used)

Effects are where a slice reads as crafted or as AI-made. The bar: a few shaped, themed effects that share one
visual language (like a shipped action game's attack effects), not many generic particle sprays. Everything
here is principle plus a small set of verified techniques; numbers are starting points to tune against frames.

Scope: every slice needs feel, effects and capture direction. The fx specialist reads all of it; the lead
reads the feel and capture sections.

## 0. Who builds the effects

With a `workflow` team (the entry file's section 3), add an `fx` role to the team call. Its brief: "read skill/vfx.md fully
before anything else; its tools are in skill/tools/", the
palette ramps (dark, body, hot) per element, the effect table from section 1, the camera (2D base resolution,
or 3D camera distance and angle) and the hero's size. Output dir `game/fx/`, scratch `work/fx/`. It delivers
one shader include, each effect as a static function or scene taking (parent, position, direction,
strength), a `game/fx/FX_API.md` with one line per effect and the gameplay event that triggers it, and strips
of every effect from its own test project under `work/fx/` (never run the engine on `game/`). Its `res://` paths
assume `game/` is the project root. The lead calls the API on gameplay events after the capture gate.
Without a team, the lead builds the minimum set (section 7, step 3) right after the capture gate.

## 1. Plan the effects before building them (10-15 lines in `NOTES.md`)

One row per effect, in priority order: event, tier, silhouette, colors, timing, layers. Tiers set the budget:

| Tier | Examples | Size / brightness | Screen response |
|---|---|---|---|
| Signature | the verb the request is about (hammer smash, Firestorm bomb, ward shatter, tier-3 drift boost) | biggest, the only effect allowed a white-hot core plus a light pulse | hit-stop, camera punch and shake, a big text pop-up, maybe one short flash |
| Heavy | kills, charged attacks, boss hits, explosions | large, body color with a hot edge | short hit-stop, trauma shake, text pop-up |
| Light | normal hits, shots, footsteps, bullet impacts | small and quick, body color | a 2-3 frame hit flash on the target, small number pop-up |
| Reward | pickups, checkpoints, level-up | round, soft, rising | HUD counter punch, rising "+1" pop-up |
| Ambient | weather, dust, embers, fireflies | low contrast, slow, never brighter than gameplay | none |

The signature effect gets the most distinctive treatment and is built first; ambient effects stay quiet. Players
and reviewers love juice (shake, effects, text pop-ups) and notice when it is missing; what reads as cheap is
uniform juice. Scale every response to the tier: if everything flashes, glows and shakes the same, nothing reads.

## 2. Design principles (check every effect against these)

- **Bright scenes first, because it is the most common failure.** If the stage behind an effect is light
  (snow, sand, sky, pale stone, daylight), additive blending and white-hot cores turn into washed-out white
  blobs that a viewer cannot read. There: normal (mix) blending, the ramp shifted one step darker, a dark
  rim or seam around the shape, saturated body color, and no bloom. Light blue on snow or gold on sand is
  invisible even when the hue differs: the effect needs a clear value step from what is behind it. Check one
  strip frame of every effect over the brightest background it will appear on, once in grayscale
  (`ffmpeg -i strip.png -vf hue=s=0 gray.png`): if the effect disappears in gray, darken its body or rim.
- **Silhouette matches the action.** A swing is an arc that follows the weapon path; a slam is a ring on the
  ground plus a dome or upward debris; a beam is a long tapered band; a dash is a ribbon; a shot is a streak
  stretched along its velocity; a pickup is round and rises; a curse is a spiral or a drip. Sharp, angular
  shapes mean damage; round, soft shapes mean reward or healing. Effect size matches the hitbox.
- **Derive the shape from this game's verb, not from a default.** Ask what the weapon or element physically
  does and draw that: a hammer cracks and heaves the ground outward, a blade leaves a thin crescent, an axe a
  heavy wedge, claws three parallel rakes, a spear a narrow thrust cone, a whip an S-shaped ribbon, a fist a
  shock disc, an arrow a streak with a wake, a spell the theme's own sigil geometry, a boat spray and foam
  lace, a card a fold or burn. Two games with different verbs should never share a slash.
- **Anticipation, impact, decay.** Anticipation is a wind-up pose, a gather of sparks inward or a glint (0.1-0.3 s;
  short for the player, long and readable for enemy telegraphs). Impact is fast: the shape appears in 2-4
  frames with ease-out. Decay is slow and is never a uniform alpha fade: the shape thins, breaks up through a
  noise threshold (dissolve), drifts and cools in color from hot to body to dark.
- **Layers.** Core (a hot flash, 2-6 frames), body (the shaped mesh or polygon carrying the silhouette, 0.2-0.6
  s), secondary (sparks, shards, droplets thrown along the hit direction, with drag so they hang instead of
  flying off-screen), residue (a ground ring, scorch, cracks, settling dust, embers, shards that rest for 1-3 s).
  Residue is what the recorded frames catch: an effect that lives 6 frames is in one sample out of
  eight at best.
- **Palette.** Each effect family uses a three-stop ramp from the art bible (dark, body, hot) and one secondary
  accent at most. The element or faction picks the ramp (frost blue-white, ember orange-gold, arcane violet,
  curse green). Never random hues per particle; never rainbow.
- **Value contrast with where it plays.** Shifting the ramp darker means dark becomes a deep shade, body
  becomes the old dark, hot becomes the old body. Keep additive blending and white-hot cores for dark scenes,
  night stages and light sources, where they read best.
- **Internal structure, never a flat slab.** A one-color arc, ring or beam reads as plastic. Every shape has a
  value structure: a hot edge, a body gradient, a darker seam or rim, and noise breakup toward its tail.
- **Scale and camera.** Size effects against the hero and the real camera distance: a melee arc spans about
  1.5-2.5 hero heights, a slam ring covers the damage radius, a hit spark is about half a hero; build and judge
  them in a test scene with the game's camera and a real stage background, not a black void. Even small
  events (a pickup on a far board, a hit in a wide shot) need one bold, high-contrast element that survives in
  the small recorded frame (section 6).
- **Match the art.** Pixel art: effects are drawn inside the low-resolution viewport, posterized to the
  palette, hard-edged alpha, 1-3 px square particles, no smooth glows or soft gradients. Painted 2D: soft,
  brushy shapes with texture. Low-poly 3D: faceted shards and flat-shaded debris. Toon: hard color bands.
  Same light direction as the scene.
- **Painted and illustrated styles.** Procedural shapes can look vector-flat next to painted art. Effect
  textures generated with `image_generation` on a pure black background (a brush-stroke slash, a smoke puff,
  a sigil, an ink splash), used with additive blending or with luminance as alpha, carry the art's
  brushwork; animate them with the same timing rules (scale, sweep mask, dissolve).
- **Theme motif.** One shape idea from the theme recurs across the game's effects and transitions: six-point
  glints for ice, tongues and embers for fire, runes or sigils for magic, droplets and foam for water, gears
  and sparks for machines, petals for nature. This, more than particle count, makes effects feel designed.
- **Readable timing on capture.** Effects are driven by the game's own clock (age advanced by `delta`), so
  slow-motion and hit-stop freeze them and the capture repeats exactly. Schedule the signature effect so its
  body or residue is on screen at one of the recorded moments.

## 3. Verified building blocks (Godot 4.7, Compatibility renderer, cheap under software rendering)

A working gallery of every block below lives in this skill folder at `tools/fxlab/` (shaders and short
GDScript, each file commented), with `tools/fx_strip.py` to render any effect over time into one image. They
are staged at `skill/tools/` (`skill/tools/FILES.txt` lists the shared paths); read the files for technique. Do not
copy them unchanged into the game: the gallery is deliberately generic. Your versions change the silhouette
proportions, add this theme's motif inside the shape (rune ticks, crystal facets, ember tongues, foam lace),
use this game's ramp and retime to this game's weapon speeds. Render the gallery once with your palette to see
the quality bar (section 6).

1. **One shared shader include** (`fx_common.gdshaderinc`): a soft band function (the workhorse for edges,
   rings and seams), a hash value-noise, a three-stop ramp and a posterize step. Every effect shader includes
   it, which keeps the language consistent. No `NoiseTexture2D` (breaks capture determinism); hash noise in
   the shader is fine at effect sizes.
2. **Shaped mesh plus band shader** (arc slash, crescent, cone, beam, ring). Build the silhouette as a mesh
   whose UVs run along the shape (u along the swing, v from inner to outer radius); the shader paints energy
   with bands: a hot edge near the outer rim, a body that thickens toward it, a dark seam for form, a leading
   edge at the sweep head, tapered tips. The script drives `head` (fast ease-out sweep) and `fade` (decay as a
   noise dissolve from the inside out). A second, narrower copy delayed by about 0.06 s gives thickness. In 3D,
   tilt the swing plane so it faces the camera at least 30 degrees; a horizontal arc seen from a chase camera
   collapses to a line. In 2D use `MeshInstance2D` with the same mesh in XY.
3. **Shell or dome with fresnel**: a hemisphere scaled out over 0.3-0.6 s, alpha from the rim term
   (1 - |N.V|)^3 plus thin noise filaments, so it reads as a pressure wave and stays mostly hollow.
4. **Ground ring decal**: a flat quad whose shader draws an expanding ring that thins as it travels, a faint
   wake inside and optional radial cracks (spoke count = theme motif). Outlives the flash by 0.5-1 s.
5. **Impact flash billboard**: hot core plus motif spokes plus a thin expanding ring, 4-8 frames, camera-facing.
6. **Seeded mesh particles**: `CPUParticles2D/3D` with `use_fixed_seed = true` and a `seed`, one-shot with
   explosiveness 1, real meshes in 3D (prisms for shards, small low-poly spheres for embers), a scale curve
   that shrinks to zero instead of popping, damping or drag, gravity matched to the material (shards fall,
   embers rise). A few large, well-shaped pieces beat hundreds of dots. A particle node with no mesh or
   texture draws flat white squares, the most common AI tell: always give it a shaped texture or mesh (a
   soft dot, a shard, a streak, a petal drawn into an `Image` at startup) and a color ramp from the palette.
   Square pixels are right only in pixel art, at 1-3 base pixels.
7. **Flame or plasma tongue**: a teardrop on a quad distorted by two scrolling noise octaves, colored by heat
   through the ramp; three crossed copies at different scales plus rising embers and a flickering light make a
   fire. Rotate it to make a fireball head or a muzzle flame.
8. **Dissolve with a glowing edge** for deaths, teleports, card burns: a noise field plus a direction bias;
   pixels below the threshold vanish, a thin band above it takes the ramp's hot color. The same shader carries
   a `flash` parameter for the 2-3 frame white hit flash. Give each instance its own material (duplicate it),
   or every enemy flashes together.
9. **Ribbon trail**: a strip rebuilt each frame from the last 10-20 positions of a weapon tip, projectile,
   dash or boat (laid flat on water for a wake), width and alpha tapering to the tail.
10. **Light pulse**: an `OmniLight3D` or `PointLight2D` in the body color whose energy decays with the effect;
    it lights the ground and nearby characters, which sells an impact more than extra particles.
11. **Screen transition shader** on a `ColorRect` in a top `CanvasLayer`: a threshold field per pixel
    (diagonal with noise, iris centered on the player or door, tiles that grow in, noise dissolve) and a
    themed edge band in the ramp (burning edge, frost crystals, ink). Cover in 0.25-0.4 s, swap the stage
    while covered, show the stage name on a themed card (never an empty screen), reveal in 0.25-0.4 s. Any
    single frame of it must read as intentional: a clean shaped edge with the theme's motif. Pixelate,
    mosaic, glitch and smear transitions read as a broken capture in a still frame; avoid them unless the
    theme is literally digital, and then keep the blocks large and clean.
12. **Text pop-up**: a `Label` (2D) or billboard `Label3D` with outline, driven by the effect clock through pop,
    rise, hold and fade (section 4).
13. **Damped motion helpers** (`motion.gd`): damp a value, vector or angle toward a target at a rate, and a
    bank target from turn rate and speed; the lab's `turn3d` and `roll3d` demos show smooth versus snapped
    turning and a center-pivot roll versus one that sinks through the floor (`--snap`, `--naive`).

Illustrative only (not code to paste): every layer is built from one soft band function peaking at
its center and falling to zero across its width, reaching full strength about a third of the way out.
Edges, seams and rings are bands of this shape: an edge band near the outer rim, a narrower seam band,
a ring band whose width tightens as its front advances.

## 4. Feel: hit-stop, camera, motion

- **Hit-stop by tier**: light hits none or 2 frames, heavy 4-6, signature or kill 6-10. Count rendered frames
  while `Engine.time_scale` is near zero, from a node with `process_mode = ALWAYS`, then restore. Never on
  pickups, jumps or minor events (it reads as lag).
- **Camera response**: a directional punch toward the hit direction that springs back in about 0.15 s is
  better than random shake. Trauma shake (offset = max * trauma^2, smooth deterministic noise, decays in 0.3-0.5
  s, max about 1% of frame height) only for heavy and signature events. Speed: FOV widens 5-10 degrees with
  boost and speed lines at the frame edges. Finales: brief slow motion (time scale 0.3 for 0.3-0.5 s).
- **Camera framing**: smoothed follow with lookahead along movement or aim, limits at room edges, deliberate
  zoom for set pieces; the hero and the current threat both in frame.
- **Character motion**: squash and stretch about 1.15/0.9 on jump and land, preserving volume, back to rest in
  80-180 ms with ease-out; knockback eased, not linear; pickups pop up, rise and fade instead of vanishing.
- **Nothing snaps: turning, banking, following.** Facing, aim and vehicle heading move toward their target
  with exponential damping (`lerp_angle` by `1 - exp(-rate * delta)`, shortest way round, optionally capped in
  degrees per second), never set instantly or updated in steps. Vehicles and flyers bank into turns in
  proportion to turn rate times speed and pitch with acceleration and landings; characters lean into runs
  and turns. The camera damps its position and yaw a little more slowly than the subject it follows, so turns
  read as a sweep rather than a jolt; never parent it rigidly. Rotate the visual mesh, not the collider. In 2D,
  a facing flip gets a 2-3 frame squash or turn pose rather than a mirror pop.
- **Rolls, flips and spins stay above the ground.** Rotating a body around its feet pivot sweeps it through
  the floor. Spin around the body's center, lift that center by the body's radius during the roll, tuck
  (squash) the body while it rotates, and check a side-view strip that the lowest point never goes below the
  floor. The same applies to knockback and death tumbles: clamp to the ground, never into walls.
- **Text pop-ups** carry meaning in a word or number: damage, "CRIT", "GRAZE +100", "+1 EMBER", "WARD BROKEN",
  combo counts. Themed display font with a dark outline, color by meaning (damage, heal, reward, status), a
  pop with overshoot (scale 0 to about 1.3 to 1 in 0.1-0.15 s), a rise, a short hold and a fade; offset so it
  never covers the hero's face; a few at a time, not a cloud. Size them for a viewer (section 6).
- **Animated title**: the logo arrives (letters or a logo card scale or drop in with overshoot, staggered) and
  then keeps living (a slow rotation or sway of a 3D logo or `Label3D` with depth, a shine sweeping across the
  letters, theme particles drifting around it) over live, moving gameplay; it leaves with the game's transition.
  The logo art itself comes from the type/UI work; the motion is yours.
- **Platformer controller**: coyote time 0.08-0.12 s, jump buffer 0.1 s, variable jump height, apex hang, fall
  gravity 1.6-2x rise, capped fall speed, acceleration and friction, corner correction. Top-down: 4-8 frames
  of acceleration and a dodge with brief invulnerability.

## 5. Presentation systems, one at a time

Build the P1 systems from `NOTES.md` one by one to finished quality, checking each in the frame grid:
- **Lighting.** 2D: `CanvasModulate` darkens the base; `PointLight2D` pools (soft radial gradient texture,
  palette color) at every lamp, fire, sign and window in the art; additive sprites for glows. 3D: one key
  light matching the art bible's direction and temperature, a cooler or warmer fill, fog for depth layering,
  local lights at fires and effects. Glow (bloom) only if the grid shows it helps, with a high threshold so
  only the hottest pixels bloom: glow belongs on the player, danger and reward, not on everything.
- **Read the input's light first.** Name the key direction, whether it is warm or cool, the glow colors,
  and the fill. Write these four into the look sheet before touching any light. Raise light on the
  subject, never whole-scene exposure.
- **Night and neon cap.** At most 4 colored point lights (warm windows, cool rim, neon accents) plus
  emissive accents; every glowing thing gets emissive color and a halo sprite.
- **One pass per look pass.** Lighting is fixed in the surface-and-light gap round. Do not relight after
  the final look pass; observe, then decide in the next capture.
- **Atmosphere** matched to the stage: weather or dust as seeded particles in 2-3 depth layers (big, blurred
  and fast near the camera; small and slow far away), scrolling fog bands at low alpha, light shafts as
  additive gradient quads, a gentle vignette. It sits behind gameplay in value.
- **Transitions are required at every stage, level, area and screen change** (block 11): a hard cut from one
  stage to the next is noticed and reads as unfinished. Each one carries the theme's edge and the next stage's
  name; it lands between recorded frames. Death to restart in under 1 s with a themed wipe or dissolve, not a
  black cut.
- **The theme's signature system**: slow-mo with desaturation, rewind, typewriter dialogue with portraits,
  parry flash and freeze, a meter that visibly charges the world (glowing weapon runes, spray color tiers).
- **Shaders worth having**: hit flash and dissolve (block 8), outline (4 neighbor samples; pad sprites 2 px),
  palette swap for stage variants, foliage or cloth sway in the vertex shader, one full-screen post pass on a
  top `CanvasLayer` (`uniform sampler2D s : hint_screen_texture, filter_nearest;`) kept cheap: the capture
  runs on a software renderer.

## 6. Make the effects readable in a recording

Record a short run and check frames spread across it. An effect nobody can see at ordinary viewing size, or one that only exists for a moment with no residue, isn't doing its job.

- **Give effects a body and residue.** The signature effect should leave something visible after impact, and combat generally should show an effect, its residue or a pop-up. A brief slow-motion or hit-stop can help a big impact read.
- **Frame.** During combat the hero is 10-15% of frame height (side view) or 8-12% (top-down and 3D chase). A high or far camera that suits exploration makes every attack a few pixels, so ease in a little for signature moments.
- **Size for a small player.** Check the recording at a reduced size: the signature effect at its peak spans at least a quarter of the frame height, and pop-up text stays legible.
- **Keep the screen clean.** No full-screen flash or colour wash should swallow ordinary gameplay, and big shakes settle quickly.
- **Check it.** Print one line per effect from simulation time while recording (`FX_EVENT <name> <start> <visible seconds> [signature]`) and run `tools/fx_schedule.py <log> --times <the moments you chose>` to see what's visible when.

## 7. Workflow for whoever owns effects

1. Spend at most a tenth of your time on the gallery. In one shell call, copy `tools/fxlab` to a scratch
   folder and render two demos close to this game (a `combo3d` or `combo2d` with the nearest palette and
   background; commands at the top of `tools/fxlab/lab.gd`), then open the strips. Read `fx_common.gdshaderinc`
   and the one or two shaders nearest your signature effect; open the others only when you build that block.
2. Write the game's own shared include and build the signature effect first in a small test scene that
   triggers it on a backdrop like the real stage. Render it with `fx_strip.py` (every 2-3 frames over 1-1.5 s)
   and look: is the silhouette right, does the impact land in 2-4 frames, is the decay a breakup and not a
   fade, is it visible against this background, does residue remain after 1 s? Then look at the same strip
   at a small size (`fx_strip.py ... --width 480`, the default is 384): whatever disappears at that
   size does not exist for a viewer.
3. Build the rest of the table from the same include and ramp, cheapest tier last. If time is short, the
   minimum set is: signature effect, hit, kill or death, pickup, stage transition, one ambient layer. Each
   effect is a function or scene the gameplay code triggers with a position, direction and strength.
4. Integrate on gameplay events (hit, kill, pickup, stage change), then record it (section 6): combat framed close, every effect checked in the small
   frames with `fx_schedule.py`. A full effects library the recorded frames never show is worth nothing.

## 8. AI tells to remove on sight

Constant or large shake, shake or hit-stop on minor events, rainbow or random-hue particles, glow or bloom on
everything, white glow blobs on light backgrounds, characters or vehicles that snap or jerk when turning, a
camera rigidly bolted to the subject, rolls that sink through the floor, text pop-ups too small to read,
default white square particles, generic white circle particles, symmetric puffs for every event, the same
burst reused for hit, death and pickup, effects that live 1-3 frames and never appear in a sample, linear
fades and instant pops, smooth glowing gradients inside a pixel-art world, additive white effects on bright
backgrounds, full-screen white flashes or color washes, always-on chromatic aberration or CRT, emoji or
default icons, neon-on-black when the reference is not neon, particles that fly out of frame, damage numbers
covering the action.

## 9. Audio

Generate SFX with a stdlib Python script (`wave`, `math`, seeded `random`): envelopes over noise and
square/saw/sine oscillators with pitch sweeps for jump, land, attack, hit, death, pickup, door, UI; a 4-8 bar
loop in the theme's style. Buses Master <- Music, SFX; music 6-10 dB under SFX; pitch +/-5% per play. Layer
the signature verb's sound like its visual: a transient, a body, a tail.

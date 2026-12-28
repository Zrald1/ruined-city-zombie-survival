# Module: 2D art (art specialist; the lead when working solo)

You make every 2D image asset: generated, keyed, animated, layered, and readable at a glance. Output goes to
`game/assets/art/` with `MANIFEST.md` (and any manifest format the lead's brief names) and `DONE.json` last;
scratch work in `work/art/`. Never run the engine on `game/`.

Scope: this module overrides the 3D-default guidance in the entry file where they conflict. Read it when the
request asks for a 2D or 2.5D game; if the request does not declare a dimensionality, build 3D and note
the assumption in `NOTES.md`.

If an `image_generation` tool is offered, every visible asset is generated: characters, ground, walls,
platforms, backgrounds, props, gates, pickups and icons. Code-drawn tiles next to generated art look like
programmer art. Issue independent image calls together in one response. Use the code-art fallback at the end
only if the tool fails twice.

## 1. Readability is the first rule

A viewer must find the player, every threat and the walkable surface instantly, in a 480x270 thumbnail, in
grayscale. Beautiful art that fails this fails the game. Separation is by **value** (light against dark), not
by hue: neon pink on navy is invisible in grayscale and almost as weak in colour.
- **Background calm and pushed back.** Behind the play plane, backgrounds are lower in contrast and narrower in
  value range than the actors: either darker and desaturated (night, caves, space) or lighter and hazier (day,
  sky, paper). Busy, high-contrast detail belongs on actors and props, never behind them.
- **Actors pop.** Hero, enemies, projectiles, pickups and hazards sit in a value band the background does not
  use, or carry an outline or rim of the opposite value (a light rim on dark scenes, a dark outline on light
  scenes). Give the hero one bright accent that no background uses. Ask the lead for a soft contact shadow
  under every grounded actor.
- **Threats read as threats.** Enemies and enemy projectiles use a reserved hue *and* value (often the hottest,
  brightest element on screen); player shots use another. In a shoot-'em-up the background is the quietest
  layer of all: dark, calm, low-saturation, with nothing shaped like a bullet or an enemy.
- **Walkable reads as walkable.** Floors and platform tops are the brightest or most defined horizontal edges in
  the play band; nothing in the background looks like a ledge.
- **Size.** A tiny hero is a defect: in side view at least about an eighth of the screen height, top-down about
  a tenth. If the brief's sizes are smaller, follow them and put the size you recommend at the top of
  `MANIFEST.md` so the lead can zoom the camera.
- **Check it with the tool** (`readability`, section 3) for every stage: actors at game scale over that
  stage's background, a value score per actor, and a colour and grayscale thumbnail at a small size. Every
  actor must score OK and you must be able to point at each in the grayscale half. If one fails, fix the
  cheapest layer: calm and shift the background's value, re-light the actor, or add an outline (`outline`).

## 2. Choose a look the pipeline can hold

"AI art" is recognised by mismatch and over-detail. Pick a style whose level of detail can be repeated on every
asset: bold readable silhouettes, flat colours with one shade and one highlight, a limited palette, one outline
rule, shapes simplified by the same amount for hero, enemies, props, portraits and scenery. In every prompt,
push toward less detail: "simple bold shapes, flat colors, minimal texture, clean silhouette" (unless the
request asks for realism). Close-ups (card art, portraits, faces) get the same simplification as sprites.

**Default away from pixel art.** Cohesive pixel art is very hard to get from an image generator (fake pixel
grids, hundreds of colours, mixed densities). Use it only when the request or a reference image asks for it.
Otherwise pick the look from this menu that fits the theme, and hold it everywhere:

| Look | Holds together because | Watch for |
|---|---|---|
| Cut-paper / papercraft theatre | flat layered shapes, visible paper edges and grain, natural depth bands | keep paper texture identical across layers; no frame/border around the screen |
| Painted storybook (gouache) | soft shapes, limited palette, painterly edges forgive small mismatches | over-detailed faces; keep brush size consistent |
| Flat vector / cartoon | clean shapes, solid fills, one outline rule; easy value control | gradients that differ per asset; busy backgrounds |
| Ink and wash | strong ink linework carries identity; washes stay calm behind actors | line weight drifting between assets |
| Clay / felt / toy | chunky simple forms, soft light, tactile | glossy highlights reading as different lighting |
| Chalk / crayon / woodcut | texture hides seams, strong graphic silhouettes | texture noise behind actors (keep backgrounds smooth) |

Hold the look: one style line in every prompt; the first finished asset (usually the hero master) becomes the
**style reference** passed to every later image; one outline weight, one edge softness, one light direction;
any grain, paper or print treatment is one full-screen overlay the lead adds in the engine, never baked
differently into each asset.

**When pixel art is required** (follow the discipline of shipped pixel-art games):
- One base canvas (for example 480x270 or 320x180), integer-scaled to the window; every asset is authored at
  that canvas's pixel size and nothing is ever scaled by a non-integer factor or rotated smoothly.
- One small fixed palette (16-32 colours) built once and applied to everything (`palette`, `--pixel`), or at
  least the same colours reused across sprites. Fewer colours and a coarser grid read as authored; dense
  "high-res pixel art" reads as generated.
- The world, the UI and any map can each have their own style (for example pixel world, smooth high-res UI) as
  long as each stays internally consistent and styles never leak between them.
- Parallax layers each live on the base pixel grid; tell the lead to snap layers to whole pixels when the camera
  stops (avoids jitter). When in doubt, choose more consistency, not more detail.

## 3. The toolkit: process, then look

The skill folder has `tools/art_tools.gd`, a readable GDScript tool that does the image processing for you.
It is staged at `skill/tools/art_tools.gd`; run it headless from the workspace root, outside `game/`:
`timeout 300 godot --headless --script skill/tools/art_tools.gd -- <command> [options] [files]`.
Read its header once for the options. Commands:

| Command | Does | Writes (previews in `work/art/previews/`) |
|---|---|---|
| `pose` | side-view mannequin key poses (walk, run, idle, jump, attack, hurt) as image references | `<anim>_guide.png`, `<anim>_control.png` |
| `sheet` | key the background, find each pose, register all frames of one character to one scale, one canvas and a bottom-center pivot, downscale | `<anim>_<i>.png`; previews strip and onion |
| `cutout` | key and split a sheet of separate objects (props, gates, pickups, icons, occluders) | one PNG per object; preview |
| `seamless` | crop the vignette, flatten the light, wrap-blend edges (both axes, or one axis for strips) | the tile; 3x3, 3x1 or 1x3 preview |
| `resize` | exact draw size for full-screen layers and logos (optionally keyed) | the image |
| `palette` | one shared palette (pixel styles) | `pal.png`, swatch |
| `outline` | outline or rim of one colour around sprites, in place | the same files |
| `readability` | actors at game scale over a stage background, value score per actor, colour + grayscale thumbnail at 480x270 | one image + scores |
| `contact` | assets at game scale on the real ground in front of the real background | one image |
| `board` | one review image of a whole folder | one image |

`--pixel` (pixel styles only) makes every output pixel one palette colour with hard alpha; pass the same
`--palette work/art/pal.png` everywhere. Without it the tool downsamples smoothly. `--halo` strips the paper
patch or wash painterly generators leave around a subject. A `WARN` line is a defect to fix, not noise. The
tool is fast: chain several commands in one shell call. If it is missing, do the same steps in your own
scratch engine script (load by magic bytes, `convert(Image.FORMAT_RGBA8)`, key by flood fill from the border,
slice at empty columns, one scale per character, bottom-center pivot, save PNG).

## 4. Order of work (time is short: parallel calls, deliver in stages)

1. **Locks** (first turn): the look (section 2), the style line (medium, palette, light, outline; no
   subject), one light direction, the value plan (which band the backgrounds use, which the actors use), the
   hero's draw size, and the key colour (magenta `#FF00FF`; green `#00FF00` for pink or purple subjects). In the
   same response run `pose` and generate: the hero master, a stage-1 concept frame (an in-game frame at the real
   camera, the style and layout target; never loaded into the game), the stage-1 ground surface and the stage-1
   background clean plate.
2. **Chains** (second turn): every later image passes references, each with one stated job (below): hero
   animation sheets from the master plus pose guides; enemy masters with the hero as style reference; props and
   pickups with the hero and the ground; other stages from the stage-1 plate and concept.
3. **Process and look**: run the tool on everything, open every preview, fix by regenerating with one
   corrective sentence (never re-roll the same prompt unchanged).
4. **Deliver stage 1 first** (hero frames, stage-1 ground and plate, the first enemy) and update the manifest so
   the lead can integrate; then the remaining stages, enemies, props, icons and logo.
5. **Readability and cohesion checks** (`readability` per stage, `contact`, `board`) before `DONE.json`.
6. **Use all of your time.** Your brief's time is a budget, not a record to beat: the lead integrates files as
   they land, so later rounds only improve the game. Before writing `DONE.json`, check the clock; if more than a
   fifth of your time remains, run a round: name the three weakest assets (the actor that reads worst, the
   stiffest animation, the most obvious repeat, the plainest prop), regenerate or reprocess them, and overwrite
   the same file names and sizes.

## 5. Prompts and references

- Style line verbatim in every prompt, plus one fixed light sentence. No booster words (masterpiece, 8k,
  cinematic, epic, highly detailed), no file or code names (the generator paints them as text).
- **One job per reference image**, stated in the prompt: "Image 1 sets identity and appearance only. Image 2
  sets the poses only, read left to right. Image 3 repeats those poses with left/right limbs coloured; do not
  copy its colours. Image 4 sets the style only." Two references fighting over the same property (two style
  sources, a scene image when you want an isolated sprite) produce drift and copied scenery.
- Isolated things (characters, props, gates, pickups, icons, occluders, strips): "on a perfectly flat solid
  magenta (#FF00FF) background, no ground, no floor, no platform, no cast shadow, no glow, nothing else in the
  image, no magenta on the subject". Generators add a ledge or a glow halo under a character; both break the
  cut-out. Painterly media add a paper patch or wash: add "the flat background color reaches right up to the
  outline" and pass `--halo` when processing.
- Scenes and plates end with "empty scene, no characters, no creatures, no UI, no text".
- Never ask for transparency, text, labels, numbers, grid lines or cell borders. The engine adds glow, shadows,
  particles, motion blur and all text. Logos: generate the emblem; generator lettering is often misspelled.

## 6. Characters animate, every time

A static image sliding around is unacceptable.
- **Master pose first**: the full character at the game's camera angle, facing right (top-down 3/4:
  side-facing), large in the frame, readable stance, in the style line, with its value plan built in (a
  contrasting rim or outline, a bright accent).
- **Pose-guided sheets.** Do not ask the generator to invent a walk from prose. `pose --out work/art/poses
  --anims walk,run,idle,jump,attack,hurt [--build chibi|beast]` renders side-view mannequin key poses (walk:
  far-leg contact, passing, near-leg contact, passing). For each animation pass, in this order: the master
  (identity), `<anim>_guide.png` (poses), `<anim>_control.png` (left/right limbs), and say: "Output exactly N
  separate full-body instances of the character from image 1 in one row, cell k in the pose of guide cell k;
  equal scale, one ground line, wide empty gaps, facing right; do not copy the mannequin's colours or style."
  Up to five poses per sheet; a walk or run cycle covers both legs (at least four frames); issue all of a
  character's sheets in one response. Where a pose guide does not fit (a slime, a ship, a ghost), describe the
  beats in image-space terms instead (squash, stretch, bank left, bank right).
- **Personality poses.** Every character gets one pose that shows who it is: an idle gesture (lantern raised,
  a blink, looking around), an anticipation pose before an attack, an expressive hurt; enemies too.
- **Process all of a character's sheets in one `sheet` call**, always with `--count`:
  `sheet --out game/assets/art/hero --height 64 --count idle=4,run=4,jump=4,attack=4,hurt=3 idle=a.png run=b.png jump=c.png attack=d.png hurt=e.png`
  (add `--pixel --palette work/art/pal.png` for pixel styles). Open the strip and onion previews and fix: a pose
  facing left (`--flip run:2`), a junk or cut-off frame (`--drop run:5`), two characters in one frame (pass the
  right `--count`, or regenerate with wider gaps), legs that barely change in the onion image or a design that
  drifts (regenerate that sheet), a size pop between animations.
- **Enemies and bosses the same way**, with the hero master as style reference: at least a move or idle loop
  plus an attack or hit pose. Pickups, torches, flags, hazards and doors get a 2-4 frame loop or a state pair
  from one sheet. Never ship a single still for anything that moves. Tell the lead the fps per animation and
  the secondary motion that sells it in code (squash on land, lean into velocity, bob, hit flash).

## 7. Scenes are layered: clean plate, kit, actors, occluders

- **Clean plate**: each stage's background is one wide, character-free painted image (sky, distance,
  architecture), generated with the concept frame as the layout reference and "empty scene" in the prompt.
  Then the **play plane** as kit pieces (platform strips and fills, walls, doors, gates), the **actors**
  separately, and **foreground occluders** (a pillar, foliage, a railing, a beam) as separate keyed cut-outs the
  lead draws in front of the actors. Nothing is baked twice (a lamp painted into the plate is not also a prop).
- Pass the stage plate as the style and lighting reference for that stage's kit, props and occluders so they
  share its light. Characters stay neutral-lit; the lead adds local light and contact shadows.
- Big painted plates look best; make them wide enough for the camera's travel at their scroll factor. A plate
  that must repeat goes through `seamless --mode x` (or `--mode y` for vertical scrollers) and its preview; a
  plate that cannot be made seamless never repeats.
- Mid and near parallax layers are strips of silhouettes on the key colour (`seamless --mode x --key`), each
  generated with the plate as reference. Layer stack: sky, 1-2 far layers, mid, play plane, foreground
  occluders; roughly 0.1 / 0.3 / 0.6 / 1.0 / 1.3 scroll.
- A scrolling background is a place, not a pattern: ask for the scene itself (for a vertical scroller, the
  terrain from above with believable roads, roofs or clouds), never "a seamless pattern" (that returns wallpaper
  or a maze). Keep it dark or hazy and calm (section 1).
- Painted structures in the play band must be real collision geometry or pushed back (darker, hazier). Never
  butt two unrelated backgrounds; a zone change happens behind a door, a wall or a transition.

## 8. Surfaces: generated, seamless, calm

- Ask for the material itself ("seamless tileable <surface> texture, <camera> view, flat even ambient lighting,
  large calm shapes, no objects, no borders, no perspective") and turn it into a tile with `seamless`. Drop light
  sources from the style line for surfaces (a painted light pool repeats as polka dots). Never ask for a grid
  of framed tile squares or a Wang/blob set.
- **Side view**: a platform is a top strip (generated as a horizontal strip on the key colour, `seamless --mode x
  --key`) plus a fill (`--mode xy`) that is darker and calmer than the strip; end caps and supports come from a
  `cutout` sheet.
- **Top-down**: one large floor fill per zone (each repeat at least a third of the screen wide), variants or
  decals over joins, walls and edges as separate strips or objects. Floors stay mid-value and calm so actors
  separate (section 1).
- Avoid fine speckle and busy high-contrast patterns: they hurt in motion and make every repeat obvious.
  Check every repeating piece in its tiled preview and again under the actors in the readability image.

## 9. One game, not a collage

- One density: every asset is downscaled by the tool to the exact size it is drawn at; the engine never scales
  art by a non-integer factor.
- Equal detail: gates, doors, props, pickups, hazards, projectiles and UI icons are generated with the hero and
  the ground as references, never drawn as plain shapes next to a rich tileset.
- `contact` before delivering: a hero frame, every enemy, a gate, two props and a pickup on the stage ground in
  front of the stage plate. Whatever stands out (detail, outline, light direction, scale, pixel size) gets
  regenerated or reprocessed.

## 10. Manifest

For every file: draw size in base pixels, anchor (characters: bottom-center), frames and fps per animation,
which axes a tile repeats in, scroll factor and draw order per layer (plate, parallax, play plane, actors,
occluders), the texture filter (nearest for pixel art), the readability scores per stage, and a note on
anything missing or approximated. Write it as files land.

## 11. Code-art fallback (no image tool, or it failed twice)

Vertical gradient sky; 2-3 silhouette layers drawn with `_draw()` polygons and seeded details, each fading
toward the sky colour; tiles rendered once into an `Image` with a lit top lip, a darker calm face and a few
large features, with at least two variants; characters from 4-6 `Polygon2D` parts with a contrasting outline,
animated by rotating the parts (a walk cycle at the hips and shoulders, squash on land); the same readability
rules.

## 12. 2D and 2.5D gameplay rules

Art is sprites here, not models, and the engine's 2D systems replace this skill's 3D defaults:

- **2D means sprites, not models.** The hero is a sprite sheet (idle, move, jump, attack, hurt frames),
  not a rigged multi-part model. No walk cycles, no joint pivots, no blob shadows: a soft ellipse shadow
  only where the input shows grounding. Tilemaps for levels, parallax layers for depth.
- **2D camera.** A `Camera2D` (or the engine's 2D equivalent) with fixed orientation: side view stays side
  view, top-down stays top-down. No orbit, no pitch recovery, no near/far plane tuning. Limits and
  smoothing only.
- **2D physics.** `CharacterBody2D` (or equivalent), gravity and `move_and_slide` in pixels. Collision
  shapes are rectangles, circles and capsules fitted to the sprite, aligned to the sprite's feet or
  center. One-way platforms where the input shows hopping up through floors.
- **2.5D means 2D gameplay with 3D rendering.** Movement on a plane, fixed camera angle, depth only for
  looks: billboarded sprites or flat-shaded low-poly stand-ins, orthographic or narrow-FOV camera, no
  camera orbit. Gameplay collision stays 2D even when the dressing is 3D.
- **Feedback translates, physics does not.** Floating numbers, hit flashes, screen shake, telegraphs,
  stage banners: all apply unchanged. Walk cycles, cosmetic 3D generators, winding order, back-face
  culling: do not apply.

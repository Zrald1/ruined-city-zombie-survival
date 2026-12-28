---
name: indie-game-studio
description: Use for every request to build, recreate, or improve a playable game (any genre, 2D or 3D) from a text brief and/or reference images. Runs the session like a small game studio on whatever time budget the task gives: a measured art bible and level beat sheet, specialists in parallel (art, type/UI) while the lead builds the core, a playable capture early, then scored critic-and-fix rounds on captured frames until quality plateaus, so the slice reads as a cohesive, animated, polished indie game.
---

# Indie game studio

Goal: a slice a player seeing it cold takes for a polished indie demo: one art direction held everywhere, a
world that reads as a real place, a level with designed pacing, controls that feel good, and fonts, UI, light
and effects that match the theme. The bar is "a real indie studio's demo build", not AAA and not "good for
AI". Programmer art, static sprites sliding around, mixed art styles or pixel densities, the engine's default
font, overflowing UI text, flat-colored 3D primitives, flat backgrounds, floating platforms and generic effects
are the defects this skill removes. Numbers in this skill are starting points to tune against the captured
frames, not settings to copy.

## This pack

This file is the pack entry: read it first, then the adapter and the modules your job needs. The planning doc has one name everywhere: `NOTES.md`.

## Modules: read the part your job needs

This skill is a folder: this file is the lead's playbook, and specialist knowledge lives in modules beside it,
with readable helper scripts in `tools/`. Copy this pack's folder to `./skill/` in the workspace first
(the paths below assume it); if `./skill/` already holds this pack, use it as it is. Read modules and run tools from `./skill/`; never copy tools or module text into `game/`.

| Module | Read by | Covers | Tools |
|---|---|---|---|
| `art-2d.md` | art specialist (2D) | readable, cohesive generated art; animation sheets; seamless surfaces; parallax | `art_tools.gd` |
| `art-3d.md` | models specialist (3D); art specialist (3D textures) | built meshes in a named style, materials, lighting, exposure | `texprep.gd`, `framestats.gd` |
| `type-ui.md` | ui specialist | themed lettering and logos, in-game HUD, layouts that never overflow, screens | `glyph_font.gd`, `key_image.gd`, `font_specimen.py`, `ui_audit.py` |
| `vfx.md` | fx specialist; lead (sections on feel and directing the capture) | effect design, juice by tier, smooth motion, transitions, capture direction | `fxlab/`, `fx_strip.py`, `fx_schedule.py` |
| `level-design.md` | lead | place-first world building, beats and pacing, genre table, checked level data | `levelcheck.py` |
| `critic.md` | critics | rubric, defect checklist, how to report fixes | |

During the opening, read `level-design.md` and the feel and capture sections of `vfx.md` yourself. If a module is
missing, continue with the rules in this file. Each module carries a `Scope` line saying when it
applies; read only the modules whose Scope covers this game.

## Survival rules (read first; they override everything below)

1. **Engine isolation.** The engine never runs on `game/` itself: follow the adapter's isolation
   rule and its exact procedure (test on a copy, grep the log as your compiler, remove engine
   metadata before finishing).
2. **Preview it as a player would see it.** Capture through the adapter's preview procedure, build the
   grid of frames from it, and open it.
3. **Capture gate.** By about 30% of the budget: a short recorded run with placeholder art.
   Copy the project to `/tmp/slice-good-1`. No presentation work starts before this exists. After each later
   verified pass, copy again (`/tmp/slice-good-N`); restore the last good copy if a change breaks start-up.
4. **Time is the budget, not tool calls.** Read the budget and start time from the task (when the task gives one) and use all of it: finishing the checklist early means more improvement rounds (section 11),
   not stopping. Turns are slow, so batch work: write whole files, chain shell commands, prefix them with
   `date;` (never spend a call on `date` alone). Wrap every long-running call in `timeout`.
5. **Final capture starts at about 90% of the budget** under the adapter's determinism rules: record it
   twice and treat any frame that differs as a determinism defect to fix. Every
   particle node needs a fixed seed from your cosmetic RNG before it emits.
6. **The request and its reference images are the spec.** Match their camera, scale, palette, density, HUD
   language, named art style and every named mechanic. Visible evidence of every named mechanic and screen
   comes before extra polish. Judge only real frames you opened, never code that compiles. Never paste
   an input image as a backdrop, billboard or full-screen texture unless the request asks for it: rebuild
   the picture as geometry in the scene.
7. **Use asset tools permitted by the task and runtime.** Blender may be used to author and render
   3D assets when the task and runtime permit it; use a Blender skill from the index first. Export to a format
   the engine supports and verify the exported asset in actual gameplay. Use native mesh builders
   when Blender is unavailable or the task requires native geometry. A task's explicit tool or asset
   restrictions still apply. Use supplied assets or assets authored for this game; do not fetch
   third-party meshes or textures without authorization. Keep editable asset sources outside `game/`
   and package every runtime dependency inside the delivered project.

## 3D scene integrity, terrain support and camera framing

### 1. Follow the seed's design before applying defaults

The original seed prompt is the primary expression of the player's intent. Apply the requirements below as defaults unless that prompt explicitly specifies another design. Use the GDD and reference images consistently with the prompt. If they contradict an explicit requirement in the original prompt, preserve that requirement and record the interpretation in `NOTES.md`.

These requirements concern unintended defects. They must not prevent intentional floating roads, tracks in space, floating islands, hovering vehicles, suspended structures, abstract arenas, miniature worlds, stylized landscapes, non-colliding scenery or alternative camera modes. A racing game in space does not need a mountain or terrain beneath its road. A deliberately floating island does not need a foundation extending to the planet below. A first-person game does not need to show its player character.

Before constructing the scene, identify which elements are intended to be grounded, supported by another structure, suspended, floating, hovering or moving. Identify the camera mode and the intended world boundaries. Record design exceptions with the seed requirement that justifies them. Do not invent supports, terrain, thrusters, extra assets or gameplay features merely to satisfy a default. Preserve intentional design choices while eliminating accidental gaps, clipping, detached surfaces and unreadable framing.

### 2. Ground scenery on the final visible surface

Objects intended to be grounded must visibly rest on the final terrain or supporting structure. Place them using the surface that is actually rendered and used for gameplay, rather than an earlier terrain version, a nominal height, an object's parent origin or an approximate height function that no longer matches the mesh.

Account for each asset's scale, orientation, local pivot, base offset and transformed geometry. A model's origin is not necessarily at its lowest point. Moving its origin to the terrain height can leave it floating or bury much of it. Inspect the asset's actual base and place the intended contact points against the support surface.

For grounded trees, the trunk or root base must meet the terrain. For rocks and plants, the intended base may be slightly embedded to make contact convincing, but large portions must not be accidentally buried. For crates, vehicles at rest, furniture and other supported props, check the actual feet, wheels or base appropriate to the object. Floating or hovering objects explicitly requested by the seed are exempt from ground-contact checks.

Use a shared final surface query or query the generated mesh directly. If terrain is represented by triangles, account for its actual interpolation rather than assuming a smooth analytical height matches every point. Use the same coordinates and units across imported models, terrain, road generation and collision. Choose and document a small contact tolerance appropriate to the game's scale.

After changing terrain resolution, elevation, object scale or placement, repeat the contact checks. Previously correct placements may become incorrect after those changes.

### Match actor orientation to its movement and support

**Choose the support model from the design.** The original seed prompt determines how the controlled actor should move and orient. Apply the defaults below only where that prompt, its GDD and consistent references leave the behavior unspecified. Identify whether the actor is grounded, upright, surface-following, suspended, floating, airborne or supported by another moving object. Record the intended behavior and any design exceptions in `NOTES.md` before implementing its controller and visual transform. Do not infer that every actor should tilt simply because the game has uneven terrain.

**Distinguish contact from orientation.** A correct position at the center of the road does not establish that a vehicle is resting on it. A correct body angle does not establish that its wheels touch it. Solve position, orientation and the intended contacts as related parts of the same support problem. Use the final rendered support surface in the same coordinates as the actor. An approximate height function is insufficient when it differs from the generated road mesh, banked cross-section, bridge deck or collision surface. Recheck support after changing mesh resolution, elevations, road width, banking, model scale or controller settings.

**Use the contacts appropriate to the actor.** For a grounded car, evaluate the surface at the four actual wheel contact locations, not just the chassis origin or a point on the centerline. Account for wheelbase, track width, wheel radius, suspension position, imported model axes, local pivots, scale and ride height. For another surface-following actor, choose its actual support points or support footprint. Do not copy a car's contact layout into a sled, tracked vehicle, rolling ball or articulated creature. Use the support arrangement specified by the design and implemented geometry.

**Follow both slope and banking.** A grounded car's body should pitch with longitudinal elevation and roll with road cross-slope or banking. Derive those changes from the support surface beneath its current contacts, together with the actor's heading. A horizontal body over an uphill road, a downhill body pitched in the wrong direction, or a car that ignores a banked corner is a defect unless the seed explicitly requests that behavior. On a conventional road, steering changes the heading relative to the support surface; it must not erase the solved pitch and roll.

**Keep coordinate conventions consistent.** Confirm the imported asset's forward and up axes before applying orientation. Distinguish local model coordinates, parent coordinates and world coordinates. Compose the heading and support orientation in the correct order; blindly assigning independent Euler angles can reverse a slope, swap pitch and roll or produce an incorrect result after a turn. Use a stable orthonormal basis, quaternion or equivalent transform appropriate to the engine, and verify its handedness and signs in real uphill, downhill and banked views. Account for parent transforms and model offsets rather than compensating with unexplained rotations that work only at the starting pose.

**Allow a physically coherent contact solution.** Four terrain samples are not necessarily coplanar, especially at a crest or dip. Do not assume one rigid support plane can make every wheel contact arbitrary terrain exactly. Use a stable support estimate together with suspension or another contact model appropriate to the game. Keep wheel displacement within the intended travel and choose a documented contact tolerance in the game's units. If terrain curvature exceeds what the vehicle can follow, handle it as the design requires: suspension extension, a genuine loss of contact, an appropriate route profile or an explicitly stylized contact solution. Do not conceal a failed solution by burying the chassis or stretching the car mesh.

**Separate support, animation and motion responsibilities.** Keep the chassis support transform distinct from wheel steering and spin, cosmetic body motion, and the movement or collision representation. Wheel animation must operate relative to the correctly oriented body and its wheel pivots. Acceleration squat, braking dive, cornering lean and other requested effects may modulate the pose, but must not create persistent wheel gaps or penetration. If visual and collision representations differ, keep their relationship explicit and consistent with the intended gameplay. A contact shadow is useful presentation, but does not replace valid geometric contact.

**Handle terrain changes without detaching the actor.** Use frame-rate-independent updates and stable surface queries. Ordinary uphill, downhill, crests, dips, bridge entries and bank transitions must not make the car float above the road, sink its tires or snap between incompatible orientations. Smoothing should remove noise while preserving contact; an orientation or height filter that visibly lags behind the road is not a valid fix. Check low speed and braking as well as fast travel, since a scripted high-speed view can hide gaps that become obvious when the actor stops on a slope.

**Treat airborne movement deliberately.** A grounded support rule applies only while the actor is meant to be supported. During a jump, fall or genuine loss of contact, use the design's airborne motion and orientation rules rather than gluing the actor to the road underneath. On landing, recover the intended contact and suspension behavior without an unexplained teleport or persistent penetration. Hover vehicles and deliberately floating actors follow their specified clearance and pose rules. Do not ground them automatically or invent hovering as an excuse for a car whose wheels fail to meet the road.

**Keep conventional upright characters upright.** For a human or similar character in an ordinary walking game, preserve the intended world or gravity up direction for the body. Adjust root height, support checks and, where the design and implementation support it, foot or leg pose to meet the surface. Do not rotate the entire body to every ground normal merely to make the feet touch a hill. Preserve the character's requested locomotion and animation, including authored leaning or other pose changes. Support contact and a body remaining upright should be verified independently.

**Respect other locomotion and gravity modes.** Crawling, climbing, wall walking, rolling, swimming, boats, aircraft, custom gravity and movement on rotating platforms each require their specified support and orientation behavior. An upright character under custom gravity aligns to that gravity's intended up direction, which may differ from the world's fixed vertical axis. A boat may follow a water surface; an aircraft may bank independently of terrain. Preserve these deliberate modes and their transitions. Do not impose car or conventional human defaults across all game types.

**Validate contact with measurements and frames.** Record the chosen support points, asset dimensions, ride height or clearance, suspension limits where applicable, and tolerances in `NOTES.md`. For a grounded car, sample actual wheel-to-surface gaps or penetration at representative route positions. Include uphill and downhill grades, left and right banking, crests, dips, a stopped pose on a slope, structural transitions, and start, restart or respawn. Report the locations and magnitudes of violations. Measure the finished transformed geometry rather than only the controller's intended target values.

Inspect rendered views that reveal the contacts and body angle, in addition to the normal gameplay camera. Confirm the signs of uphill pitch, downhill pitch and banking; check wheel bottoms, chassis clearance and relative wheel animation. For upright characters, confirm the body remains upright while intended contacts meet the surface. Use normal controls for movement checks and inspect the relevant airborne or special modes when the design includes them. Repeat affected checks after changes. Do not claim support or orientation correctness solely because a controller compiles or a video exists; document intentional exceptions and fix unintended gaps, penetration, wrong-axis rotation and sudden pose changes before completion.

### 3. Support the whole building footprint

Checking a house's center point is insufficient. A building can touch the ground at its center while its uphill wall is buried and its downhill corners float.

For a grounded building, inspect its footprint, corners and relevant base edges against the final surface. Choose a sufficiently level location, grade a local pad, or provide foundations consistent with the requested design. The support must cover the entire intended base, with no visible unsupported gaps. A platform or bridge can serve as the support when that is what the design specifies.

Limit grading to the footprint and an appropriate surrounding transition. Blend the pad into nearby terrain instead of flattening the whole landscape. Maintain the requested hills, slopes and scenery. Avoid abrupt rectangular cuts, exposed terrain shelves or foundations protruding through the building interior.

Apply the same reasoning to large scenery, walls and structural supports. A suspended or floating building explicitly specified by the seed is a valid exception; match its intended appearance instead of grounding it automatically.

### 4. Keep terrain and scenery clear of gameplay surfaces

Where a road, path, ramp or other traversable surface meets terrain, derive their positions and elevations from shared spatial data. For a road, use a common centerline, elevation profile, cross-section and shoulder definition. Update the road and adjoining terrain together when those inputs change.

Terrain must not protrude through the playable surface. Scenery clearance must account for an object's full transformed bounds or footprint and an appropriate margin, not just its placement point. A tree trunk outside the road can still place its canopy or roots across the lane; a house center outside the corridor can still leave a wall in it.

Check the entire route, including inside bends, hairpins, steep grades, junctions, bridges, tunnels and transitions. Test clearance against all relevant nearby route segments. Local placement rules can fail where one part of the route approaches another.

Respect legitimate vertical arrangements: a bridge may pass over terrain, an overpass may cross another road, and a tunnel may have a ceiling. Check three-dimensional clearance instead of rejecting every overlap in a top-down projection. For floating roads or space tracks, validate the track, barriers and surrounding objects against their intended empty-space layout; do not add terrain beneath them.

Keep visible gameplay surfaces and their collision aligned wherever collision is intended. Preserve explicitly requested pass-through and non-colliding elements. Check mesh winding and normals as well as placement: correct geometry can still render incorrectly when faces point the wrong way.

### 5. Make terrain read as a continuous landmass

When the design calls for natural terrain, it must read as a connected landscape rather than a thin sheet or a collection of detached elevated patches. Mountains and high roads should descend into surrounding ground, a valley, shoreline or seabed appropriate to the setting.

Do not let a mountain stop at an arbitrary bounding rectangle with sky visible beneath its cut-off slope. Close exposed mesh boundaries with connected side geometry, terrain skirts or a properly modeled continuation. A skirt must connect to the terrain edge and reach a suitable lower surface; it should not become another visibly floating wall.

For coastal scenes, extend mountain bases and shore terrain below the ocean surface where appropriate. Continue ground or water far enough that normal gameplay cameras cannot expose unfinished landscape boundaries. Use coherent surrounding terrain and distant geometry to support the requested horizon. Fog may soften a distant transition, but the visible landscape must already be structurally complete.

Intentional floating islands, suspended tracks and space environments may show empty space beneath them. Finish their visible edges and undersides according to the seed's art direction. Do not classify deliberate empty space as missing terrain. Avoid unintended holes, exposed mesh interiors or inconsistent boundary treatment.

Inspect terrain from elevated roads, downhill sections, sharp turns, bridges and any viewpoint that looks toward its sides or underside. A plausible opening view is not sufficient evidence that the whole landscape is complete.

### 6. Frame the player using measurable screen size

For a 3D camera mode showing a visible primary player character or vehicle, default to approximately **15–25% of viewport height** during normal gameplay unless the seed prompt, GDD or references specify different framing. At 960×540, this corresponds to roughly 81–135 pixels in height. Treat this as a default readability target, not a universal rule for every genre or camera.

Tune camera distance, field of view and aim offset together. A fixed world-space distance is insufficient because character sizes, vehicle dimensions and scene scales differ. Measure the actor's projected height in actual rendered frames, using consistent visible body bounds rather than a bounding box inflated by particles, shadows or unrelated effects.

For a conventional chase camera, keep the actor near the lower center and preserve enough view ahead for upcoming turns, hazards and interactions. Getting closer must not hide the route or turn the actor into a large obstruction. Maintain the intended sense of speed and the player's ability to anticipate what comes next.

Respect first-person, overhead, fixed, cinematic, multiplayer, tactical and other requested camera modes. Do not force a close chase camera, a visible avatar or the same framing percentage where the game's design calls for another composition.

### 7. Follow predictably through movement and elevation

For follow cameras, use smooth, frame-rate-independent movement with limited, intentional lag. The camera must track the controlled actor predictably through acceleration, braking, turns, slopes, jumps and landings as applicable to the game. It must not drift so far away that the actor becomes small, lag behind a corner so badly that the route disappears, or oscillate after ordinary movement.

Use an appropriate look-ahead and aim target. Maintain readable framing when the actor changes elevation or orientation. Prevent unintended camera intersections with terrain, buildings, barriers and other geometry. Use collision-aware camera placement when needed, with a smooth return after an obstruction clears.

Avoid abrupt zoom, aim or position changes during normal play. Handle start, restart, checkpoint reset and camera-mode transitions deliberately. If the seed requests abrupt cuts, extreme zooms, fixed views or other unusual camera behavior, preserve those choices and validate them against the requested experience.

### Keep lighting within the renderer's usable range

**Use actual engine output as the reference.** Tune lighting against captures from the engine, renderer, resolution and material configuration used for the delivered game. A Blender asset preview or generated reference image does not establish how those materials will render in the game. Preserve the seed's intended time of day, mood, palette and art direction while keeping the actor, scenery silhouettes, materials and gameplay surfaces readable. Apply these defaults unless the original seed explicitly asks for unusual exposure or another visual treatment.

**Consider the full lighting contribution.** Direct light, ambient fill, sky illumination, environment intensity, exposure, emissive materials, fog and post effects can all contribute to a washed-out frame. Identify which contributions the selected renderer actually uses. Pale car paint, white houses, light rocks and pastel foliage usually need less combined energy than dark materials. Reducing one sun light may leave the scene overbright if sky or ambient fill still dominates. Begin with conservative settings and add only the contributions needed to achieve the intended appearance.

**Check geometry and materials before compensating with light.** Incorrect normals, reversed faces, inappropriate material settings or a wrong color-space conversion can make surfaces look black, milky or inconsistent. Verify those causes before increasing illumination. Retain the supplied asset geometry and intended materials unless the task authorizes changes. Do not replace authored materials, make the whole world unshaded or add excessive fill merely to conceal a faulty import or surface orientation. Use the renderer's supported options; do not rely on effects or exposure controls that are unavailable in the delivery renderer.

**Measure representative regions.** Inspect sun-facing and shaded sides of the actor, road, foliage, buildings and rocks, together with sky, water and reflective surfaces where present. Use the available frame statistics helper or equivalent image measurements to identify clipped highlights, lifted dark values and lost material separation. Consider the gameplay region separately from the HUD, bright text, sun disc or intentionally emissive accents. A legitimate bright sky or small highlight should not be mistaken for broad overexposure across the playable world, and a dark HUD should not conceal washed-out scene geometry in whole-frame statistics.

**Reduce the contribution causing the defect.** When pale materials lose their colors or facets, reduce excessive direct, ambient or sky energy according to the measurements and visible cause. When fog flattens the view, reduce its strength or adjust its intended range rather than darkening every object. When large surfaces bloom, reduce the excessive effect or emission. Keep useful shadow contrast and detail; an arbitrarily dark scene is not a successful correction for an overbright one. Preserve readable road boundaries, window glass, vegetation shading and material differences across the gameplay area.

**Validate across the playable slice.** Capture representative opening, middle and late gameplay views, including sections with different surface orientations, sky coverage or lighting conditions. Compare the actor and key material regions at those points instead of approving a single favorable camera angle. Check the final delivered project after lighting changes, since a preview made with different settings is not evidence for the final capture. Record the settings, measurements and inspected frames actually used. Do not claim an exposure check that was not performed.

Bright emissive accents, glare, stylized high-key imagery and intentionally overexposed presentation remain valid when the original seed requests them. Preserve those design choices and explain the exception in `NOTES.md`. Distinguish intentional treatment from accidental loss of the player, terrain boundaries or material readability; judge success against the requested experience and its supported gameplay.

### 8. Validate the whole playable scene before completion

Perform both geometry checks and visual checks on the finished scene. Compilation, a successful import or the existence of a video file does not establish correct grounding, terrain continuity or camera behavior.

Geometry checks should cover intended ground contact, building footprints, object bounds, gameplay-corridor clearance, terrain boundaries and alignment between visible surfaces and collision. Evaluate the final transformed geometry. Report the locations of violations and the tolerance used so fixes can be verified.

Capture actual gameplay at representative points across the playable area. Include straight movement, sharp turns, elevation changes, elevated viewpoints, structural transitions and the end of the route where relevant. Exercise normal controls, resets and camera behavior; do not rely solely on a scripted opening shot. Inspect frames for floating or buried objects, terrain clipping, exposed cut-off slopes, unintended camera obstruction, undersized actors and sudden framing changes.

Record intentional exceptions in `NOTES.md` with the corresponding seed requirement. Fix unintended defects and repeat the affected checks after changes. Do not declare the build complete while applicable checks still fail, and do not claim checks that were not performed. The acceptance criterion is a coherent, playable scene matching the original seed's intended design, including its deliberate exceptions.

## 1. Opening sequence and clock

The opening steps are fixed, in this order, before any game code:
1. Look at every input image at full size (one `read_file` per image) and list the workspace; if `./skill/` is
   missing, stage it. If `skill/CAPABILITIES.md` exists, read it too: it lists the capabilities composed into
   this pack, says who reads each one and overrides section 3.
2. **Choose and read the capabilities** (when `CAPABILITIES.md` exists), before you write anything: compare each
   capability's Scope line with the original seed prompt and the GDD, and for each one this game needs open its
   `skill.md` now, one `read_file {"path": "skill/<name>/skill.md"}` each. A capability marked
   `(replaces …)`, or listed by a Skill router section, is always needed. Read the other files each one lists
   when you start that part. With a team, also put each one in the brief of the role it covers (section 3).
3. Write `NOTES.md` (section 2) in one `write_file`, starting with its `## Capabilities` section (item 8) when
   the pack has capabilities; in the same response read `skill/level-design.md`.
4. Start the art: if a `workflow` tool is offered, launch the team (section 3) now. Otherwise, if an
   `image_generation` tool is offered, generate the hero pose sheet and the walkable kit (`art-2d.md` or `art-3d.md`) now.
5. Start the core build right after step 4, in the same turn: a launch doesn't end your turn, so
   you don't need to bundle other work beside the `workflow` call, and you shouldn't stop to wait for it. Art and fonts arrive while you
   build; you integrate them after the capture gate.

Write the clock times for this plan into `NOTES.md` from the task's budget:

| Share of budget | Work |
|---|---|
| first ~10% | Opening sequence. |
| to ~30% | Core: project settings, `Game` autoload, player controller with tuned feel, camera, level loader that builds the beat sheet's rooms from data, the capture route, all three stages blocked out and traversable. Capture gate. |
| ~30-60% | Integrate deliveries as they appear, in this order: hero and characters, environment, fonts/Theme/HUD/screens, effects, enemies and props; copy each delivery in and run survival rule 1 in the same call; generate any missing piece yourself. Final-quality pass on stage 1, then 2, then 3. Preview, look, fix. |
| ~60-90% | Improvement rounds (section 11), as many as fit; each fixes a ranked list in one batch. |
| last ~10% | Final capture of the exact delivered project; clean log; engine metadata removed (see adapter); stop. |

## 2. `NOTES.md`: a spec with numbers (60-100 lines, one write)

Long planning documents make games worse; this one is short and numeric.

1. **Reference read.** Camera (side, top-down, 3/4, 3D chase); hero height as % of frame height; 8-14 palette
   hexes grouped as background / play plane / accent / UI; which plane is darkest and lightest; outline rule;
   light direction and color temperature; texture style (pixel art with an N px grid, painted, flat vector,
   low poly); HUD layout and type style; props per screen; mood in five words.
2. **Fidelity list.** Every noun and verb in the request (characters, enemies, items, mechanics, HUD elements,
   stage names, screens). Each must be visible at one of the recorded moments (section 9).
3. **Learn from the best.** Name the 1-3 shipped games closest to the request and write 6-10 concrete
   techniques they use that this slice copies: how levels are built (for example Katana ZERO and Hotline Miami
   use grounded interiors: floors, walls, doors, stairs, rooms), camera behavior, hit and death presentation,
   screen transitions, UI style. Note the genre conventions you must not break (`level-design.md`).
4. **Art bible.** Track (2D or 3D, from the request's camera and style, else the genre's convention); base
   resolution (pixel art: 480x270 or 320x180, integer-scaled to 960x540; otherwise 960x540); asset sizes in base
   pixels or world units; palette with roles; one light direction; outline rule; the style (a named style from
   `art-3d.md` or `art-2d.md`); fonts (`type-ui.md`); UI motif (frame shape, corner cut, line weight);
   per-stage accent shift; and the **style line**: medium + palette + light + outline only, never a subject,
   camera or the word "screenshot". Dimensionality: the request declares 2D, 2.5D, or 3D; follow it.
   When silent, build 3D and note the assumption in `NOTES.md`.
5. **Interfaces.** Tile size, level legend, file format, controller constants (run speed, jump velocity,
   gravity), asset paths and sizes the code will load. Specialists build against these.
6. **Systems list.** P0: core verbs, signature mechanics, win/fail/restart, three stages. P1: the
   presentation systems that sell this genre (dialogue, slow-mo, parry, decals, transitions, lighting). P2:
   extras. Each line says what the player sees when it works.
7. **Beat sheet** (`level-design.md`) and **capture plan** (section 9).
8. **Capabilities** (only when the pack has `skill/CAPABILITIES.md`), written **first** in `NOTES.md`: the
   choice you made in opening step 2. Under a `## Capabilities` heading, one line per listed capability, named by
   its folder: `- <name>: use; "<the words of the seed prompt or GDD that call for it>"`, or
   `- <name>: use; default: <reason>` when the design does not name it, or
   `- <name>: skip; "<the words of the seed prompt or GDD that rule it out>"`. A skip always quotes the design;
   a capability marked `(replaces …)` is always `use`. For example, one per line:
   `- anim-3d: skip; "2D pixel-art platformer"` and `- ui: use; default: replaces type-ui.md`.

## 3. The team: specialists in parallel, the lead integrates

When a `workflow` tool is offered, the team is the default: it produces generated art and fonts while you
build the core, which a single agent cannot do alone in the time. Launch it as opening step 4, then keep building
in the same turn; never end your turn to wait. Its completion arrives as a message; until then check for
`DONE.json` with `ls` inside your other shell commands and integrate files as they appear. At about 55% of the budget stop
waiting. Without a workflow tool, do the art yourself right away (opening step 4)
and the fonts after the capture gate. These are the only two kinds of delegation: the team, once, at the
opening; and the critics, once per improvement round after the team has finished (section 11). One workflow
runs at a time; children never delegate further.

You own the project settings, all scripts, the levels, the lighting and post look, and integration. Each specialist
writes only its output directory plus a scratch directory `work/<role>/`, never runs the engine on `game/`, and writes
`<output dir>/DONE.json` last. Team by track: **2D**: art, ui, fx. **3D**: models, art (textures, sky and
backdrop art, billboard sprites, logo), ui, fx. A 3D modeler alone rarely makes textures; the art role is what
gives 3D games their surfaces.

| Role | Reads | Output dir | Delivers |
|---|---|---|---|
| art (2D) | `skill/art-2d.md` | `game/assets/art/` | Animated hero and enemies, environment surfaces and kit, layered backgrounds per stage, props, pickups; `MANIFEST.md` with each file's size, anchor, frames and use |
| art (3D) | `skill/art-3d.md` (materials and textures parts) | `game/assets/art/` | Seamless tileable textures per surface, sky/backdrop panels, billboard sprites if the style uses them; `MANIFEST.md` |
| models (3D) | `skill/art-3d.md` | `game/models/` | Mesh builders for hero, enemies, props and kit with procedural animation, materials using the art role's textures, style shader; `MANIFEST.md` |
| ui | `skill/type-ui.md` | `game/assets/fonts/`, `game/ui/` | Themed display lettering and logo, body font, Theme, in-game HUD, title, banner, win and fail screens |
| fx | `skill/vfx.md` | `game/fx/` | An effects library with a callable API for this game's verbs, pop-ups and transitions; `MANIFEST.md` |

Call the team through the `workflow` tool once, at opening step 4, with the logic below passed inline
(never saved in the workspace or copied into the game). Who does what, when:

- The lead calls one team named `team`, with about 45% of the budget in minutes and one brief per role.
  Each brief is plain text: first the files to read fully before anything else, which are the role's module
  and then the `skill.md` of each used capability it covers (a capability that replaces that module goes
  first instead of it; helpers are in `skill/tools/` and `skill/tools/<name>/`); then the palette, the
  style line, whether the art is pixel art, the exact title text, every file name with its size and
  anchor, and the interfaces from `NOTES.md`. Never summarize a module into a brief: the child reads it
  itself.
- The roles fan out in parallel at high effort, one labelled call per role. Each child first reads
  `NOTES.md` and views every image in `inputs/`, writes only inside its output directory and
  `work/<its role>/`, never runs the engine on `game/`, delivers a usable first version by half of its
  minutes and keeps improving until they run out (prefix shell commands with the date), and writes
  `DONE.json` in its output directory last.
- Each child returns an object with its status, the files it wrote, and a one-line summary; never name
  a return field `notes` (reserved; the child call fails). The lead collects a JSON summary mapping
  each role to its data or error.

Example call: a team named `team` with about 34 minutes and briefs for `art`, `ui` and `fx`.

## 4. Assets, type, world and feel: what the lead enforces

- **Build in dependency order.** Camera, hero, surfaces, background, lights: match the input's view
  before anything else; grow the hero until it reads at gameplay distance; texture every large surface;
  fill the view to the horizon; keep the subject brightest.
- **Readable first.** At a small size, in grayscale, you can point to the player, every threat and
  every walkable surface: actors separate from the background by value, not just hue; backgrounds are calmer
  and lower in contrast than the play plane; the hero is never tiny.
- **A style the team can keep cohesive.** Prefer stylized, lower-detail looks (painterly, cut-paper, flat vector,
  toon, low-poly, clay...) over high-resolution pixel art or photographic detail; use pixel art only when the
  request or reference calls for it, and then with one canvas and integer scaling. One style, density and
  light for every asset; game world and UI may differ but each stays internally consistent.
- **Art:** `art-2d.md` or `art-3d.md`. Characters animate; anything that repeats is seamless; no bare primitives.
- **Type and UI:** `type-ui.md`. Themed lettering and logo on the title and carried into the in-game HUD;
  `python3 skill/tools/ui_audit.py game --times <moments you chose>` reports no ERROR lines; every glyph used exists in its font.
- **Level:** `level-design.md`; its checker passes on the level data.
- **Feel and effects:** `vfx.md`. Nothing snaps (turning, camera); juice scales with the event; every stage
  change has a transition; the signature effect lands on recorded frames (its section on directing the capture,
  checked with `skill/tools/fx_schedule.py`).
- **Cost limits.** Software rendering is a CPU rasteriser: stay inside the adapter's render budget with
  zero errors and warnings. If the first capture takes more than about 4 minutes, cut render cost
  before adding features.

## 9. Record a short run yourself

Record a fresh build being played, then look at frames spread across the whole run; that's the evidence you fix from. Plan the route in `NOTES.md` so the recording covers what the request names:
- **Every requested screen appears.** The title as an animated overlay on live gameplay rather than a static menu, a fail beat if the request has one, and the ending. Don't let the route finish early and loop.
- **Every signature mechanic shows visible evidence** in the world, not only in the HUD. Requested meters carry readable labels.
- Transitions stay brief, sit in the top third and are translucent.
- Between beats, something new keeps appearing: a space, enemy, mechanic or effect.
- Frame the action: hero 10-15% of frame height in side view, 8-12% in top-down, never lost in the background or covered by the HUD.
- Drive it through the real input functions. No teleports, hidden skips, or anything that plays for the player; confirm in the log that each input changes something.

## 11. Critic rounds: score, fix, repeat, stop

After the first full-slice preview with final assets, run critics who did not build it. With a `workflow` tool
and after the team has finished, launch two parallel critics (effort "high", schema with `scores` and `fixes`)
and keep fixing known issues while they work. Each brief starts with "Read skill/critic.md fully first", then
lists frames spread across the recording, the reference
images, the request and `NOTES.md`; one critic covers art, the other design. Without a workflow tool, read
`critic.md` and score it yourself in `REVIEW.md` before reading any code.

Fix the whole list in one batch, biggest visual impact first; a fix changes the treatment, not just a number.
Then preview again and start the next round. Log each round's scores in `REVIEW.md`. Stop the rounds when every
axis is at least 8 and the mean at least 9, when two consecutive rounds raise the mean by less than half a
point, or when the final-capture time arrives; revert any change that lowered a score.

## 12. Engine notes

All engine notes live in the bundle's `adapters/` file: read it fully before the opening sequence.
Nothing engine-specific belongs in this file.

## 13. Done means

- Clean import and a fresh short recording with no error lines; engine metadata removed (see adapter).
- Frames spread across the recording show live gameplay or a requested screen, and the route never loops.
- No default font anywhere; HUD, title and banners share the themed type and frames; `ui_audit.py` shows no ERROR.
- In grayscale at small size the player, threats and walkable surfaces are clear in every sample.
- Characters animate; one style and density across every asset; no bare 3D primitives.
- Every stage has layered, lit, dressed environment art in one style; no unexplained floating geometry.
- Every item on the fidelity list is visible in the capture; known gaps written in `REVIEW.md`.
- Win and fail both work; restart resets fully so the same seed replays the same run; the run reaches
  the result with a non-zero score.

# Module: world and level design (lead)

One-shot games fail here in the same ways every time: one flat floor line across every screen with slabs
floating above it; a level that is a single corridor; an open plane with props sprinkled at random; every
element crammed into the first two screens; three stages with the same layout in a new tint; a background
picture that has nothing to do with the ground; a void or a colored bar under the floor. This module replaces
that with a designed place, a paced path through it, level data that is checked by a script, and a capture
route that shows the level off. Do the steps in order; each ends with something you can look at.

Scope: read this when the request describes a place, stages, or a progression; skip it only for
single-screen toys with no traversal.

## 1. Design the place before the level

- **Name the site and its anatomy.** Write in `NOTES.md` what the place physically is and what holds it
  up: "a row of tenement rooftops at different heights joined by fire escapes and a sagging cable bridge,
  with a maintenance hatch down into the sewer", not "neon level". List each stage's spaces by function
  (entrance yard, hall, bridge, shaft, arena) and what connects them (door, stair, ladder, gate, elevator,
  tunnel, ramp).
- **Draw the section or the plan first.** Side view: a cross-section where every walkable surface is the top
  of something built or natural (roof, floor, ledge, girder, pipe on brackets, root, rock shelf) and that
  thing continues down to the bottom of the frame or to visible water, a pit, or its own supports. Top-down
  and 3D: a floor plan of rooms of different size and shape joined by doors and short corridors, walls with
  thickness, and an outside boundary that is part of the fiction (cliff, palisade, water, building shell).
  Racing: a closed course with named sections. Floating platforms only where the fiction makes things float
  (and then with undersides and a reason); if the reference genre has none, use none.
- **Silhouette and verticality.** The line of the walkable surface rises and falls with the architecture:
  steps, rooftops at different heights, a drop into an interior, a low ceiling that presses down, a tall
  shaft. A frame whose ground is one straight line from edge to edge is a defect unless the reference genre
  does exactly that. Top-down: rooms differ in scale (a tight antechamber before a big hall), and the route
  turns corners; 3D: give the space elevation (stairs, ramps, ledges, a raised altar) and cover.
- **Open space, more than one line.** A good screen offers choices: an upper and a lower route that split
  and rejoin, a building interior with several floors, a catwalk above the street, air to jump around in
  above the path. A single line the player can only follow (flat or rising and falling) reads as a
  corridor even when it is grounded. Supported tiers inside a structure (floors, scaffolds, shelves,
  balconies) are not floating platforms; slabs hanging in the sky are.
- **The background is the same place, further away.** Behind the play plane, 2-4 layers continue its
  architecture: the buildings you stand on recede into a skyline; the cave you walk in recedes into darker
  caves; the outpost's palisade gives way to mountains. Values separate the layers (far layers are lower
  contrast and closer to the sky color; the play plane has the strongest contrast and outlines). Nothing in
  the play band behind the player may look like a ledge. Every screen has a foreground accent (one or two
  occluders per stage: pillar, hanging cable, foliage, never over the path), the play plane, and a
  background. Write one line per stage for the art specialist naming each layer far to near, what it
  depicts and its value, so the backgrounds are painted for this place rather than as generic wallpaper.
- **Clusters, not scatter.** Props, pillars, plants, crates and enemies sit in deliberate groups that say
  something (a market stall cluster, a collapsed shelf, a guard post) with empty floor between groups. A
  regular grid or an even sprinkle of identical objects reads as generated; use it only where the
  architecture is regular (a colonnade, a warehouse rack). Vary the size of building blocks and kit pieces
  (a wide slab beside a narrow pillar, big and small crates) so the world does not snap to one cell size.
- **Life in the world.** Each stage gets two or three small details that act on their own and give it
  character: rivals revving at the start line, steam bursting from a vent, a flickering sign, birds lifting
  off as the hero passes, a ghost crying in a corner, a crane swinging in the background. Place them along
  the route where a player will pass them.
- **Landmarks and leading lines.** Each stage has one large landmark (tower, giant sign, great tree, the
  boss's lair, the beacon) placed so it is visible before the player reaches it, and the goal is seen before
  it is reached. Lights, rails, arrows, cables, coin trails and the shape of the architecture point along
  the critical path. One color is reserved for "interactive / the way forward" (doors, switches, exits,
  climbable edges) and one for danger, in every stage. Light sources drawn in the art become light pools in
  the engine.
- **Each stage is a different kind of space** inside one world: open versus cramped, horizontal versus
  vertical, outside versus inside, calm versus hostile, with its own accent color, light color, props and
  weather. Any single frame should tell which stage it is. Prefer one continuous world whose sections are the
  stages, joined by a visible threshold (a hatch down, a gate, an elevator, a bridge); cut to a new map only
  when the request names separate levels or duels.
- **Transitions are part of the level.** Players notice when they "just suddenly go from one to the next".
  The route walks through the threshold on screen (drops down the hatch, rides the elevator, the gate grinds
  open), with a short themed transition (a wipe, iris or fade of about half a second, plus the area name).

## 2. Lay the critical path and the beats

- **Beats.** A beat is one idea the player meets: a new verb, enemy, hazard, mechanic, or a set-piece view.
  Inside each stage follow introduce, develop, twist, conclude: meet the element alone and safe, then with
  mild danger, then combined with an earlier element or in a new context, then a payoff (reward, view,
  exit). Rule of threes: show a new element three times (easiest, a variation, a twist) before it is a real
  test. At most three new elements per stage; reuse each at least twice. Plan backwards from the set pieces
  (the boss arena, the big jump, the collapsing bridge): place them first, then the quieter beats that teach
  what they need, then the calm space around them.
- **Intensity is a sawtooth.** Each peak higher than the last, each rest a little higher than the previous
  rest, and a breather (a vista, a checkpoint, a pickup cache) right before the hardest beat; the peak is in
  the last third. Write intensity 0-5 per beat and check the sequence rises with dips.
- **Room to breathe, never empty.** Every screen has something to engage with (an enemy group, a traversal
  challenge, a pickup line), but one idea at a time: one threat group per screen, at most 3-4 threats on
  screen, one new element per screen, and a short calm stretch after each encounter. Pickups are
  breadcrumbs that trace the intended line and reward the optional route (arcs over gaps, a trail up to the
  high road), never a sprinkle. Leave negative space where the action happens and dress the edges instead.
- **Size the level from speed and time, not from habit.** Length of a stretch = travel speed x the seconds
  you want it to last. Treat each beat as a few seconds of play; compute each stage's critical-path length from the route's average speed (fights, waits
  and climbs slow it). Within its length the first stage needs several
  visibly different sub-spaces (street-level roof, fire-escape climb, cable bridge, water-tower roof), not
  one long stretch of the same thing: variety comes from changing the space, not from adding length. That
  is the spine; the world around it can be bigger than the path: side rooms, upper and lower routes, a
  secret, scenery the path passes. Human players move several times slower than
  the route, so the same spine plus optional space makes a proper level for play.
- **Size discipline.** A level a player can't finish is worse than a smaller one they clear. Never let the
  critical path grow past the computed length; put extra richness into height, side space and dressing.
  Build in this order: stage 1 geometry, its route, capture; then stage 2; then stage 3; all three routed
  by the capture gate. When the route breaks, fix the route (or simplify the geometry) before adding any
  more level content. Level design is part of the core window, not a project of its own: after the capture
  gate, change the level only to fix what the captured frames show, and stop level work entirely when the
  final-capture time nears.
- **Beat sheet in `NOTES.md`, one line per beat**, with time and place:
  `S1.B2 | teach: dash over a gap | space: rooftop to rooftop, 1 screen | threat 0/5 | landmark: water tower`

## 3. Genre conventions (what "a level" is)

| Genre | The level is | Get right |
|---|---|---|
| Side platformer / action | a cross-section of a place | open space with an upper and a lower route most of the way; enemy groups and pickup lines on every screen; jumps from the controller metrics; checkpoints before hard parts; elevation changes every screen or two; interiors with floors, walls, doors, stairs where the reference has them (Katana ZERO, Hotline Miami style action is grounded rooms, never floating slabs) |
| Top-down action / adventure | a plan of rooms joined by doors | rooms of different size and purpose; locks seen before keys; the critical path turns; loops back to earlier rooms when possible; camera limits per room |
| 3D action arena | a few connected areas, each an open arena | mostly open floor with a boundary that belongs to the fiction (palisade, cliff, cave wall) and a few pieces of cover and elevation inside; never a maze of grid walls; a gate or choke between areas; landmark at the far end, visible over the walls; arena size fits the enemy count and the camera; a low chase camera that sees the horizon and the landmark |
| Shoot-'em-up | a scrolling terrain map plus a wave timeline | the terrain is a designed long map that reads as a place (coastline, islands with beaches and towns, ships with wakes, a carrier deck), not colored blobs; waves enter from edges in readable patterns, one pattern at a time, with a breather after each; bullet patterns have gaps the eye can find and contrast with the ground; screen never filled edge to edge with bullets except the bomb moment |
| Racing | a closed course with sections | a clear road edge (barriers, buoys, curbs, walls) and gates or arches that frame the way ahead; a mix of straights, sweepers and one tight turn; landmarks visible from far down the course; width shrinks in the hard section; a start-line moment (grid, revving, countdown); each section a different enclosure (open flats, walled canyon, dark tunnel) so the frames differ; for the capture, the lap at race pace fits the stage times (check the section seconds `track` prints) so the finish and results screen are shown; the camera sees the road ahead |
| Puzzle / maze | a set of small boards, one idea each | not a plan of rooms: the board is the puzzle, a route that snakes with tempting dead ends (`topdown --board`); the first board teaches with almost nothing else; later boards combine ideas and visibly change shape, not only color; a solver script proves every board solvable and that the move count rises |
| Card / turn-based | an encounter in a staged place | each duel's arena is a different location with its own props and light; each rival shows a new mechanic; the board layout keeps hand, field and HUD apart |
| Tower defense | a path with build spots | the path is long and turns near the build spots; waves get a quiet build phase between them |

## 4. Levels as data, checked by a script

- **Data, not hand-placed coordinates.** Each stage is a file under `game/levels/` that the game loads and
  the checker reads: an ASCII grid for side-view, top-down and grid-based 3D levels (digits as floor heights
  for 3D), a control-point list `x z width section` for tracks, a time-ordered wave list for shmups, a
  board grid for puzzles. Write it in two passes: structure first (the architecture alone, which must read
  as a place), then entities. Legend in `NOTES.md`; the tool's default legend is `#` solid, `=` one-way,
  `H` ladder, `|` non-colliding support (pillar, chain, bracket), `^` spikes, `~` liquid, `S` spring, `D`
  door, `k`/`L` key and lock, `P` start, `X` exit, `C` checkpoint, `o` pickup, other letters = entities.
  The builder turns solid runs into wall faces and lit top lips, and `|` into visible pillars or chains.
- **Run the checker** `skill/tools/levelcheck.py` (staged with this skill; never copy it into `game/`). Run it
  on every level file after every edit (`python3 skill/tools/levelcheck.py --help` lists the modes and flags) and open the PNG it writes with
  `read_file`:
  - `side`: flags floating pieces (structure not connected to the bottom row, or the ceiling with
    `--ceiling`), simulates jumps from your controller constants at 85% strength and reports whether the
    exit, checkpoints and pickups are reachable, prints a per-screen table (path height range, tiers of
    reachable standing heights, threats, hazards, pickups, new glyphs) and flags long flat stretches,
    single-line screens with no second route, and crowded screens.
  - `topdown`: lists rooms and their shapes, checks keys before locks and that the exit and every room can
    be reached, and flags corridor-only, all-rectangle, same-size-room and evenly scattered layouts;
    `--board` judges mazes and puzzle boards by how the solution winds instead.
  - `track`: checks the loop does not overlap itself, reports corner radii versus your speed and grip,
    corner variety, and each section's length in seconds at race pace.
  - `timeline`: for wave-based games (shmups, wave arenas, tower defense) reads `start duration kind
    count` lines and prints waves, spawns and new kinds per time window you choose, flagging overlaps,
    missing breathers and too few wave kinds.
  - `--route FILE` (side and topdown) writes a demo-route skeleton the checker proved: side view as
    position-triggered actions (`x y jump right -> landing x y`), top-down as waypoints to steer toward,
    with keys picked up before their locks. Build the capture route from it and regenerate it after every
    level edit.
  Read the per-screen table against your beat sheet: one new glyph per screen, a quiet screen after each
  crowded one, the path height changing. For genres the tool does not cover, write the same kind of check
  yourself in a few lines (a puzzle BFS solver, a card-duel simulation that plays the scripted turns).
- **Blockout gate.** Before any art lands, capture the blockout and open the frame grid: with flat colors
  only, the frames must already read as the named place (building silhouettes, room walls, the track edge)
  and the route must play cleanly. Dressing will not rescue a bad layout; fix the layout first.
- **A route that survives edits.** Drive the demo by position, not by the clock: "when x passes 1424,
  press jump", "steer toward the next waypoint", "attack when an enemy is within reach". Timed key lists
  break every time the geometry or the controller changes; position triggers adapt. The route still goes
  through the real input functions. Forgiving controls (coyote time, jump buffering, landing zones a little
  wider than needed) feel better for players and keep the route from failing on a one-frame miss. The most
  common failure in testing: a good level whose demo died or stalled in stage 2, so the recording showed
  neither the climax nor the win screen. Watch every preview for `STUCK` and fix that first.
- **In-engine proof.** In capture mode the game prints one line when the player enters each beat region
  (`BEAT S1.B2 t=3.4`), when a stage starts, and `STUCK` when the player has made no progress for a second
  or dies outside the planned fail beat. Compare those times with the beat sheet; move geometry, not the clock, when they drift. The capture route clearing every stage through real
  inputs is the final proof; if it needs frame-perfect input, loosen the level.

## 5. Make the capture show the level

- **Camera.** Frame so the structure reads: look ahead in the travel direction, keep the ground under the
  hero and some of what is above in view, and size the beats so one fits on screen at the hero scale the
  skill asks for (hero about 10-15% of frame height in side view); never zoom out further to fit more level
  in, since a tiny hero reads as an empty frame. Bound the camera to the level or room so it never shows
  past the world's edge or the empty space under the floor. 3D: the camera sees the path ahead and the landmark; avoid looking at a
  wall or straight down at the floor.
- **Route.** Start from the checker's route skeleton, then take the most scenic line, not the shortest: it climbs and drops so consecutive
  frames sit at different heights or in different rooms, passes each landmark, and shows each new element
  alone before it is used. Frames spread across the recording should each show a different space or element, and the best moments should land on each stage's set piece.
- **Establishing shot.** The first ~1.5 s (under the title overlay) shows the start of stage 1 framed wide
  enough to see the place and its landmark; the win card sits over the climax arena, not over a blank floor.
- **Check it with your eyes.** Open the frame grid and ask of each frame: is the ground the top of
  something? does it differ from the previous frame? is there one clear focal element with space around it?
  could a stranger tell which stage it is?

# Task — build the hackathon presentation PDF generator

Create `Tools/build_ruined_city_presentation.py`, a self-contained Python generator that produces a polished widescreen PDF deck for this project at:

`Presentation/Ruined_City_Hackathon_Presentation.pdf`

You may write only that Python file. Do not modify gameplay code, content, or assets. The lead will run the script, inspect the rendered PDF, and resume you with errors if needed.

## Required output behavior

- Use ReportLab (installed, version 4.5.1) and PIL/Pillow (installed) to generate a real vector/text PDF, not a folder of flat page screenshots. Images may be embedded raster assets, but titles/body/diagrams should be PDF text/vector drawing.
- Custom widescreen page size: 960 x 540 pt (16:9).
- Embed these project fonts (all verified loadable by ReportLab):
  - display: `Fonts/files/blackops.ttf`
  - body: `Fonts/files/quantico.ttf`
  - numbers/labels: `Fonts/files/barlow-condensed-bold.ttf`
- Generate compressed intermediate JPEGs in `Presentation/assets/` from the source images so the final PDF stays far below the 50 MB upload cap.
- Implement `--verify`: after writing the PDF, use PyMuPDF (`fitz`, installed) to rasterize every page into `Presentation/verify/page_01.png` etc. and write `Presentation/verify/contact_sheet.png`; also print page count, PDF byte size, whether it is under 50 MB, and extracted-title presence for every expected slide.
- Running `python Tools/build_ruined_city_presentation.py --verify` must create the PDF and verification images without requiring Unreal, network access, or manual input.
- Use explicit UTF-8/binary-safe file handling. Do not use PowerShell or shell-specific commands inside the script.

## Visual direction

Use the game's established art bible: cold overcast concrete/asphalt, tactical HUD minimalism, emergency-flare red accents, sodium amber, electric cyan. Recommended palette:

- background: #081017 / panels #121c26 / panels-2 #182635
- text: #dce5ec / muted #8294a4
- flare red: #ff3b30 / amber #f59e0b / cyan #38bdf8 / teal #14b8a6

Design language: dark full-bleed slides, thin tactical frames, small uppercase section labels, large condensed numerals, red/orange lens-flare-like accent lines, image cards with thin cyan/red borders, generous negative space. Avoid paragraphs. Use small caps/uppercase labels and very concise bullets. Add a consistent footer: `RUINED CITY // AI GAME HACKATHON` plus page number.

## Source images and truthful labels

Use these project images:

- `concept/sheet-city.png` — AI-generated art-direction keyframe, city street. Label as concept direction, not gameplay.
- `concept/sheet-horde.png` — AI-generated horde/plaza art direction. Label as concept direction.
- `concept/sheet-armory.png` — AI-generated armory interior art direction. Label as concept direction.
- `concept/sheet-squad.png` — AI-generated survivor lineup concept. If used, make clear it is unused/future squad direction, not active gameplay. Prefer not to feature it prominently because companions are disabled in the current build.
- `Intermediate/tower_ground.png` — real in-engine/in-game capture: first-person rifle view in the ruined city with the large landmark tower.
- `Intermediate/tower_air.png` — real in-engine aerial capture showing the city and tower.
- `Intermediate/game_visual_check.png` — real in-engine first-person city view with rifle/shadow.
- `Intermediate/reference_layout_preview.png` — generated top-down layout proof map.
- `Saved/Screenshots/WindowsEditor/RCSlot_knife.png` — real weapon-slot verification capture.
- `Saved/Screenshots/WindowsEditor/RCSlot_grenade.png` — real weapon-slot verification capture; it is dark, so use only small/cropped or skip it if it weakens the deck.

## Accurate game facts to use

Title: `RUINED CITY`. Subtitle: `Hardcore first-person zombie escape // built with AI in Unreal Engine 5.9`.

Current player fantasy: a lone survivor crashes inside a ruined city, crosses a horde-controlled plaza and commercial canyon, survives the river-gate holdout, and exfiltrates through the fortified river gate.

Current objective chain from `Content/RuinedCity/Data/Objectives.csv`:
1. Reach the plaza west rim
2. Clear the stadium horde (10 kills)
3. Cross the commercial canyon
4. Trigger the canyon breaker
5. Hold the river approach causeway (60 seconds)
6. Exfiltrate through the river gate

Core gameplay facts:
- first-person movement: walk/sprint/crouch/jump, interact, aim, reload
- noise-aware stealth: crouch/walk/sprint emit different noise radii; loud actions pull zombies
- weapon slots: 1 rifle, 2 knife, 3 grenade; Q quick-swap; auto knife behavior when dry; LMB use, RMB aim, R reload, F flashlight
- zombies drop one pickup on death: 90% ammo magazine, 10% grenade
- grenade explosions can blast zombies into chunks; rifle hits leave persistent bullet-hole decals; yellow traveling tracers + warm muzzle-flash light
- day/night cycle and gun-mounted flashlight change visibility/readability
- zombie roster: Runner, Walker, Brute, Wolf; wolf is fast/frail and outruns sprint
- zombie brain finite states: Wander, Investigate, Chase, Attack, Return; hearing/sight/noise propagation and chase-any-distance behavior
- seven trap types exist in data/classes: collapsing floor, broken glass alarm, gas pocket, electrified channel, sniper exposure, tripwire bomb, falling crane
- current runtime is solo: `RCSpawnDirector.cpp` explicitly disables the companion squad. Do not present companions as active gameplay.

World/engineering facts:
- 360 x 240 m city grid, 24 districts (A1-F4)
- generated/layout data includes 61 road rows, 279 wall rows, 7 horde rows, 7 trap rows
- 98 C++ source/header files, about 21,214 lines in `Source/MyProject`
- 38 editor automation Python scripts in `Content/Python`
- 35 runtime WAV files in `SourceAssets/RuinedCity/Audio`
- `Content/Python/gen_ruined_city.py` generates the level actors/layout; validators include `Content/Python/validate_layout.py` and `Intermediate/validate_wall_solidity.py` (the latter exists in Intermediate; do not rely on editing it)
- scripted smoke proof from `playtest.md`: final Stage 5 build passed 20/20 scripted playthrough checks; zero RC errors/warnings in a 914+ frame live AI soak
- build system: UE 5.9 C++ project, Enhanced Input, Behavior Tree/custom FSM hybrid, AIPerception hearing/sight, custom noise rings, checkpoint/save subsystem, UMG/HUD-in-code, generated city layout, Python editor automation
- assets: Tripo-generated/textured building shells and zombie meshes; user-supplied `ruined_skyscraper.glb` landmark; CC0/licensed weapon/wolf/animation sources; Blender-authored first-person arms/grenade throw pipeline; ElevenLabs voice/SFX generation
- ElevenLabs specifics: `SourceAssets/RuinedCity/Audio/generate.sh` uses ElevenLabs `eleven_v4` text-to-speech with the "Harry - Fierce Warrior" voice for player effort/pain/combat lines, plus text-to-sound-effects for rifle loop, reload, dry fire, footsteps, bite, zombie growls/attack/death, and city ambience.
- coding AI specifics: Devin AI coding agent as lead implementer/verifier, DeepSeek (`deepseek/deepseek-v4.1-flash-1214` through AIML API) as implementation sub-agent for important coding slices. The workflow is research first, delegated implementation, then build/test/screenshot verification.

## Required deck structure (10 slides)

1. **Cover** — big `RUINED CITY`, subtitle, one strong full-bleed city visual, small `IN-GAME CAPTURE` or `AI ART DIRECTION` label as appropriate, no clutter.
2. **The pitch** — fantasy + core loop (`move quiet -> read the city -> fight or evade -> scavenge -> push the route`) with a visual and 3 concise value props.
3. **How a run plays** — objective-chain timeline (6 steps above), controls strip, use the layout map or city imagery.
4. **Moment-to-moment combat** — rifle/knife/grenade slots, pickups, tracers/decals/gibs, real captures including tower/weapon screenshots.
5. **A city built as a system** — 360x240 m, districts/roads/walls/hordes/traps metrics, use `reference_layout_preview.png` prominently; show landmark tower inset.
6. **Enemies that listen** — zombie roster + FSM diagram Wander/Investigate/Chase/Attack/Return, hearing/sight/noise propagation, wolf/runner/brute distinctions.
7. **Traps, stealth, pressure** — 7 trap tiles with names/counters, noise/stealth loop, day/night flashlight; concise.
8. **AI across the whole build** — pipeline diagram/table: DeepSeek/Devin code, Tripo 3D assets, ElevenLabs VO/SFX, AI concept imagery, Blender/Python automation. Explicitly say what each tool did.
9. **How it is engineered** — architecture diagram: input/player/weapon, AI/perception/noise, objective/spawn/day-night/traps, CSV data + Python level generation + asset import/validation. Include code metrics.
10. **Proof + close** — validation evidence (20/20 scripted smoke, validators, screenshot probes, asset/audio counts), why it maps to judging criteria, closing line `One city. One route out. Every sound matters.`

You may adjust wording slightly for layout, but keep the meaning accurate. Do not invent team names, project names, awards, performance numbers, multiplayer, companions, open-world features, or AI runtime behaviors not listed above.

## Quality bar

- The deck must look intentionally designed, not like default PowerPoint.
- No lorem ipsum, no tiny walls of text, no orphan/clipped text, no overlapping images/text.
- Every slide gets a clear headline and visual anchor.
- Use at least 5 real in-game/in-engine captures across the deck if they can be laid out legibly.
- Label concept art vs in-game capture honestly.
- Final PDF target: 10 pages, under 20 MB if practical.

# Direction — Ruined City Level 1: HTML → Unreal 5.9 conversion

## Brief

Port the playable Three.js hardcore FPS "Level 1: Ruined City" (single-file build
`level_1_ruined_city_hardcore_mode_pro_3d_edition (4).html`, 7.86 MB, Three r128)
into this Unreal Engine 5.9 FirstPerson project so it plays better: realistic ruined
city, full systems, thriller pacing. The project already has the default first-person
hands/feet character running; add 4 AI companions at the same quality bar. Organize
the background game plus every feature and function from the HTML. Implementation
must be backed by current web research so the zombie game truly works and is fun.

Source inventory (verified on disk):
- HTML reference: `C:\Users\Zrald\Downloads\level_1_ruined_city_hardcore_mode_pro_3d_edition (4).html`
  (40+ JS functions: emitSound, createCompanions, populateHordes, spawnZombie,
  killZombie, firePistol, startReload, doInteract, doJump, updateHUD, drawMinimap,
  buildApartment/GasShop/MallWing/Townhouse/Warehouse, loadEmbeddedZombieGLB,
  makeProHand, buildProLeg, 7 traps, objectives, checkpoint).
- Spec: `C:\Users\Zrald\Downloads\level1_ruined_city_ai_spec.md` — A1–F4 grid
  (60 m tiles, 360 x 240 m), OBJ1 Power Key (B1) → OBJ2 Armory Vault (C2) →
  OBJ3 Gate Fuse (C4) → Checkpoint Metro Bunker (D2) → OBJ4 Exit Switch (E2) →
  Blast Door Exit (F2); 5-survivor squad; sound rings; 7 sure-kill traps
  (collapsing floor A2, glass alarms B3, gas crater B1, electrified canal C4,
  sniper overpass C1–D1, tripwires D3, crane E3); cover zones; hardcore reset.
- Project: `MyProject.uproject` (EngineAssociation 5.9, plugins:
  ModelingToolsEditorMode, GameplayStateTree, ControlRig, FullBodyIK).
  Content: FirstPerson template (BP_FirstPersonCharacter/GameMode/PlayerController,
  Lvl_FirstPerson), full Manny/Quinn mannequins + Unarmed/Pistol/Rifle/Death anims,
  LevelPrototyping pack, Enhanced Input actions.

Target: UE 5.9 C++ + Blueprints + UMG, realistic look (Lumen, Nanite where it pays),
Behavior Tree zombie hordes (Wander/Investigate/Chase/Attack/Return + hearing/sight),
4 companion squad AI (wedge follow, crouch sync, cover freeze, health/casualty),
objective state machine, all 7 traps with telegraphs, checkpoint/hardcore rules,
HUD + tactical minimap + noise meter, procedural/WebAudio-equivalent SFX via UE audio.

Engine is FIXED by the user (Unreal 5.9) and dimension is fixed (3D realistic FPS),
so no engine/dimension comparison is run. Direction children compare options
*within* that frame (UX flows, art styles).

## Probe results (setup, no spawn/image spent)

- Spawn + image tools available: PASS (subagent_spawn, workflow, image_generation).
- Drive browser or engine after one install attempt: PASS. No install needed —
  engine found via project log at `C:\Users\Zrald\Epic Games\UE_5.9`
  (UnrealEditor.exe + UnrealEditor-Cmd.exe both present, engine 5.9.0-61469031 ran
  today 12/23/26 per `Saved/Logs/MyProject.log`). Visual Studio present for C++.
  Machine: Windows 11 10.0.26200, Ryzen 5 3600, 1280x720.
- One asset download works: PASS (web fetch 282 KB page, HTTP 200).
- Stated time covers budget: PASS (no limit stated; budget 4 h below).

## Time limit / budget

No user time limit. Full-mode budget: 4 hours by complexity (city + squad + horde
+ traps + HUD). Clock checked at every wave; a spent budget with failing gates
gets a new estimate, never a quiet cut.

## Mode

FULL mode. All probes pass; no solo/quick/small request; no failed probe.

## Waivers

- Waivers: none at direction start. Engine/dimension comparison skipped because the
  user fixed the stack (Unreal 5.9) and dimension (3D FPS) — allowed by the skill,
  not a waiver.
- Font install (`fonts.py suggest/install` from materialized
  `skill-gds-run-playtest-fix/tools/ui/`) runs after direction, once identity and
  engine are recorded here.
- Fonts: `fonts.py install` hung twice with zero output (killed on user request to
  unlock); specimen skipped (no Godot binary — allowed by the guide). Deferred to
  S5: retry install once, else Route C (styled engine default + license-verified
  system stencil face). Pick stands: blackops display / quantico body /
  barlow-condensed-bold numbers.

## Technique skills slated (read when each trigger applies)

- Unreal: scenario-unreal-expert first, then scenario-unreal-gameplay (characters,
  enemy AI, Enhanced Input, UMG, saves), scenario-unreal-world-building (World
  Partition, PCG, streaming), scenario-unreal-animation (IK/retarget/Control Rig),
  scenario-unreal-vfx (Niagara + Chaos traps), scenario-unreal-lighting-rendering
  (Lumen, fog, exposure), scenario-unreal-materials, scenario-unreal-performance,
  scenario-unreal-pipeline-automation (Editor Python import/validate/cook).
- Engine-neutral: agds-fps-shooter, agds-game-ai + agds-ai-behavior-trees-utility-ai,
  gds-combat-enemy-ai, agds-game-feel + gds-core-game-feel, agds-camera-systems,
  agds-input-systems, agds-game-ui-ux, gds-level-design, agds-level-design,
  gds-run-playtest-fix (+ typography already read), gds-3d-character-controller,
  gds-scene-3d, agds-save-systems, agds-audio-design.
- Sourcing/prd/quality/build/evidence/critics/gates/delivery references per trigger.

## Next

1. Direction pair (exactly two children): UX/onboarding + art direction.
2. Parent (me) while they run: research/crawl, PRD, fun audit — no scouts, no code.
3. Engine recorded (UE 5.9, user-fixed), fonts installed, stages + todos, build waves.

## Direction outcome (both children returned)

- Engine: UE 5.9 (user-fixed, feasible — editor + Cmd verified on this machine).
- Art: Option A "Overcast Flare-Punctuated Photoreal" (faithful to reference,
  fairest telegraphs, lightest perf). Rain-night reserved post-ship. Full report:
  direction/art-direction.md. Reference zombie GLB excluded (Tripo/NoAI) —
  licensed replacement required.
- UX: Approach B+ — drip-feed coach triggers (H1–H22, every hint KEY + CAUSE) +
  ungated A4 Ready-Line + Death School/bestiary. Stealth chip to foveal center,
  shape+HP squad bar, zombies hidden on minimap. Full report:
  direction/ux-onboarding.md.
- Technique picks now binding: C++ systems + UMG-in-code + AIPerception hearing/
  sight + custom noise rings + Chaos/Niagara traps + World Partition city +
  SaveGame checkpoint (see PRD.md + research/direction-crawl.md).

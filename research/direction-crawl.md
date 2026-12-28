# Direction crawl — systems, sources, picks (UE 5.9, user-fixed stack)

Crawled by parent during direction. Terms checked before use; Final picks bind once
rights check out. Full asset ledger goes in ASSETS.md at integration time.

## System manifest (source + fallback)

- FPS controller: UE FirstPerson template in project (BP_FirstPersonCharacter,
  Enhanced Input) + CharacterMovement (sprint/crouch/jump/stamina). Source: in-project.
  Fallback: C++ ACharacter subclass. Numbers from HTML: walk ~4.2, sprint 5.8,
  crouch 2.0 m/s; HP 100; noise radii walk 10 / crouch 3 / sprint 28 / pistol 90.
- Zombie horde AI: Behavior Tree + Blackboard + AIController + AIPerception
  (sight 18 m/70°, hearing per emitSound radii, damage sense).
  States: Wander 1.1 → Investigate 2.2 → Chase 3.1 → Attack 25dmg/1.2s/<1.8m → Return 8s.
  Sources: [BT patrol/chase guide](https://uhiyama-lab.com/en/notes/ue/behavior-tree-enemy-ai-guide/),
  [Subakono zombie BT + senses](https://prouser.me/subakono-zombie-game-unreal-engine-5-by-sandra-duricin/),
  [SwarmZ horde behaviors](https://www.fab.com/listings/b4f706c9-125d-493a-9620-db5b0b0ee980) (reference).
  Fallback: StateTree (plugin already enabled) or C++ FSM.
- Companion squad AI (x4): AIController + BT (Follow wedge 2.5–5 m, crouch sync,
  cover freeze, regroup, revive-less hardcore casualty). Distinct jackets/callsigns.
  Sources: [companion follow BT](https://www.toolify.ai/ai-news/discover-the-power-of-unreal-engines-companion-ai-394334),
  [BT core workflow UE5.8](https://www.skillopedia.ai/skills/unreal-behavior-trees),
  [wolf companion BT 5.3](https://www.youtube.com/watch?v=6dZxx0ohRuQ).
  Fallback: EQS formation slots + MoveTo.
- Sound/stealth: UAIPerception hearing + custom noise events (UAISense_Hearing
  ReportNoiseEvent) + cover volumes (noise 0.15x, sight 18→5 m, HIDDEN vignette).
  Visual sound rings: decal/Niagara expanding rings + minimap blips.
  Source: UE senses docs + HTML emitSound contract. Fallback: custom radius broadcast.
- Objectives: C++ UObjectiveManager state machine (Spawn→Key→Armory→Fuse→
  Checkpoint→Switch→Exit) + interact [E] + vault alarm ring 35 m + exit siren 6 s.
  Source: in-project code. Fallback: Blueprint state machine.
- Traps x7: trigger volumes + telegraphs + lethal logic + reset:
  collapsing floor (Chaos Geometry Collection + Master Field),
  glass alarms (110 m ring), gas crater (Niagara fireball, 18 m kill),
  electrified canal (timed pulses), sniper overpass (exposure timer),
  tripwires (crouch/disarm), crane (Chaos girder drop).
  Sources: [Chaos+Niagara tutorial](https://cghow.com/chaos-niagara-in-ue5-tutorial/),
  [UE5 explosion tutorial](https://www.youtube.com/watch?v=yuqFvsPJMTA),
  [Niagara Destruction Driver OSS](https://github.com/eanticev/niagara-destruction-driver) (perf option).
  Fallback: scripted movers + Niagara without Chaos.
- HUD/minimap: UMG (objective tracker, squad dots, HP/stamina/noise, ammo,
 Interact prompt, toasts) + canvas minimap (A1–F4 sectors, player/squad/horde/traps).
  Sources: [objective markers](https://www.takasuki.com/guides/unreal-engine-waypoint-objective-markers.html),
  [UMG minimap wiki](https://unrealcommunity.wiki/umg-mini-map-d8ivprjo),
  [canvas render-texture minimap](https://forums.unrealengine.com/t/umg-dynamically-updating-a-minimap-as-objects-are-placed-in-world-using-canvas-render-textures-very-optimized/1887648),
  [stealth HUD lesson](https://www.gamineai.com/courses/build-3d-stealth-vertical-slice-unreal-5-5/lessons/lesson-10-ui-and-player-feedback).
  Fallback: edge-clamped markers only, no full minimap.
- Audio: UE audio (attenuation, concurrency) + synthesized SFX + adaptive
  stingers; alarm/siren/horde cues. Sources: in-engine + Freesound (terms per file).
  Fallback: procedural synth only.
- City world: World Partition 360x240 m, greybox (ModelingToolsEditorMode +
  LevelPrototyping pack in project) → kitbashed sourced props (10+ distinct per
  environment, 3+ silhouette families). Lumen overcast + flare accents, fog.
  Sources: Fab (terms per listing), Poly Haven, ambientCG, Quaternius/KayKit.
- Animation: Manny/Quinn + ControlRig/FullBodyIK (plugins on); zombie clips via
  retargeted CC0 packs (Quaternius/KayKit) or sourced rigged zombies.
- Fonts: materialized `skill-gds-run-playtest-fix/tools/ui/fonts.py` (Route A).
- Save/checkpoint: SaveGame slot at D2 (squad count, inventory, flags); hardcore
  full reset to A4 before D2, one-time D2 respawn after.

## Crawl quotas status

- Systems: every class has source + fallback above. Asset candidates (3+ per visual
  class with screenshots) get fetched by stage-1 acquisition before building.
- Reference games: see `research/reference-games/fun-brief.md`.

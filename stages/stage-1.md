# Stage 1 — Core module, player, stealth backbone, city data, level generator, feel

Goal: compilable UE 5.9 C++ game module + data-driven ruined-city greybox generator
+ player/stealth/feel backbone. No zombies/companions/traps/objectives/HUD widgets
yet (later stages); their interfaces are frozen here.

## Frozen interfaces (all stages obey)

- Module `MyProject` (runtime). Class prefix `RC`. UE 5.9 API only — verify every
  engine call with current web search/docs (user requires web-backed implementation).
- `URCNoiseSubsystem : UWorldSubsystem` — `EmitNoise(FVector Origin, float Radius,
  float Intensity /*0-1*/, ERCNoiseSource Source)` (Radius in METERS; enum {Player,Trap,Alarm,Ambient} in RCNoiseTypes.h); broadcasts to AI hearing
  (UAISense_Hearing::ReportNoiseEvent) + visual ring pool + minimap feed.
  Radii: crouch 3 / walk 10 / sprint 24-28 / pistol 72-90 / glass 92-110 /
  vault alarm 38 / siren 65 (tunable via URCBalanceData).
- `IRCInteractable` (UInterface): `FText InteractPrompt()`, `OnInteract(ARCPlayerCharacter*)`.
- `ARCCoverZone : ATriggerVolume-ish AActor`: overlap + crouch = HIDDEN
  (noise x0.25, AI sight 18→5.5 m). Exposes `IsHiddenFor(AActor*)`.
- `URCBalanceData` (plain C++ struct + CSV loader, no binary assets): all speeds,
  radii, damage, timings from PRD/html-extract.
- Layout data: `Content/RuinedCity/Layout/*.csv` (districts, walls, covers,
  spawns, trap/objective placements from research/html-extract.md). UE mapping:
  UE_X = three_Z (south+), UE_Y = three_X (east+), cm units (x100).
- Input: runtime-built `UInputMappingContext` (no .uasset): WASD/Mouse (reuse
  project IMC), add Shift sprint, C toggle-crouch + Ctrl hold-crouch, Space jump,
  E interact, R reload, F flashlight, Q watch, M map/manual, LMB/RMB.
- Feel: `ARCCameraManager` (A-prefix: base is APlayerCameraManager) trauma shake + sprint FOV +6 (toggleable); footstep
  timing events; stamina model (EXHAUSTED 15 s slow).

## Wave (6 builders, disjoint files, read-only agents return full file text)

Cite this file in briefs. Each agent: open workspace first, read direction.md,
PRD.md, research/html-extract.md, this file; web-verify UE 5.9 APIs; return
COMPLETE file contents (no stubs), no writes (parent integrates).

1. scaffold: Source/MyProject/*.Target.cs, MyProject.Build.cs, module .h/.cpp,
   RCGameMode/RCGameState/RCPlayerController shells, RC.h pch-ish includes.
2. player: RCPlayerCharacter (.h/.cpp): movement tuning, stamina/exhaust, crouch
   (toggle+hold), noise emission hooks, HP/damage/death→death-school payload,
   interact trace + E.
3. stealth: URCNoiseSubsystem, RCNoiseRingPool (decal/Niagara-lite debug rings),
   ARCCoverZone, URCBalanceData + CSV loader, HIDDEN/LOUD state calc.
4. layout: all Layout/*.csv (districts A1-F4 walls/roads from spec footprints,
   cover zones, PlayerStarts A4, trap/objective/companion/horde markers) + schema doc.
5. levelgen: Content/Python/gen_ruined_city.py — builds Lvl_RuinedCity from CSVs
   using in-project LevelPrototyping meshes: floors/walls/props, NavMeshBoundsVolume,
   PlayerStarts, cover/trap/objective marker actors, overcast sky+fog+lights
   (art Option A values), World Partition grid note; + validate pass (counts log).
6. feel: ARCCameraManager, runtime input context builder, footstep/audio-hook
   events, flashlight/watch component shells (S4/S5 fill behavior).

## Research already bound (crawl first was done in direction)

research/direction-crawl.md (systems manifest), fun-brief.md, html-extract.md.
Stage scouts: none extra — builders web-verify their own APIs.

## Exit gate (fresh critics, ≥8/10 overall)

Critics review the integrated S1 tree (code + CSVs + py): compiles-plausible
UE 5.9 C++ (headers/symbols/API use), interface conformance, PRD coverage,
no stubs. Below 8: fix + re-verify + re-score in-stage. Compile proof comes at
S5 headless build; S1 records exact file hash in playtest.md.

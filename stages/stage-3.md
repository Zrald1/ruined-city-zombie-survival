# Stage 3 — Companions, objectives, checkpoint, coach triggers

Goal: 4 companion squad AI at player quality, gated objective chain, D2
checkpoint + SaveGame, H1-H22 coach trigger data. Depends on S2 gate ≥8/10.

## Frozen interfaces (S3 additions; S1/S2 frozen still binding)

- `ARCCompanionCharacter : ACharacter` (Manny/Quinn greybox mesh, jacket color var
  per callsign, HP 100, crouch, TakeDamage intake, permadeath-in-run flag).
- `ARCCompanionAIController : AAIController` + follow brain: wedge slots 2.5-5 m
  (from balance), auto crouch-sync with player, cover freeze (hold when player
  HIDDEN), vault-over runnable, regroup-on-demand, never pull hordes while player
  hidden (LOAD-BEARING: companions emit no noise above crouch 3 m while hidden).
- Callsigns/colors: VANCE blue 0x3b82f6, MAYA amber 0xf59e0b, ROOK teal 0x14b8a6,
  ELENA rose 0xf43f5e (concept sheet-squad.png binding).
- `URCObjectiveManager : UWorldSubsystem`: states Spawn→Key→Armory→Fuse→
  Checkpoint→Switch→Exit (Objectives.csv: id/label/district/cx/cz/interact_r/
  prereq/effect); interact [E] via IRCInteractable; vault alarm ring 38 m on OBJ2;
  exit siren 6 s + final wave hook on OBJ4; win at F2 (summary payload struct).
- `ARCObjectiveMarker : AActor` (native class levelgen spawns by path; id label +
  prompt + radius; S3 behavior binds here).
- `URCCheckpointSave : USaveGame` + `URCSaveSubsystem`: D2 save (squad alive,
  inventory flags, objective index, elapsed); pre-D2 death = full reset to A4;
  post-D2 = one-time D2 respawn (consumes flag); SaveGame slot "RC_L1".
- Coach data `Content/RuinedCity/Layout/Coach.csv` (id H1-H22, trigger, text with
  KEY+CAUSE, priority, cooldown, once-per-profile) + `URCCoachDirector` subsystem
  shell (priority queue, 1 toast + 1 mark, 4 s spacing; S5 renders).
- Spawn transforms from Spawns.csv (player + 4 offsets + D2 respawn).

## Wave (6 builders; briefs cite this file + stage-1/2 + PRD + html-extract)

1. companion-core: RCCompanionCharacter.h/.cpp (body/HP/crouch/death/jacket var).
2. companion-brain: RCCompanionAIController.h/.cpp + follow/cover-freeze logic.
3. objectives: RCObjectiveManager.h/.cpp + RCObjectiveMarker.h/.cpp + win payload.
4. checkpoint: RCCheckpointSave.h/.cpp (SaveGame) + RCSaveSubsystem.h/.cpp.
5. coach: Coach.csv (H1-H22 per direction/ux-onboarding.md) + RCCoachDirector.h/.cpp.
6. spawns-wiring: player/companion spawn placement from Spawns.csv at BeginPlay
   (RCSpawnDirector.h/.cpp) + D2 respawn flow + casualty toasts data.

All code agents: UE 5.9 API only, web-verify every engine call, return COMPLETE
file contents as result text (no writes, no stubs, ASCII only). Disjoint as listed.

## Exit gate (fresh critics, ≥8/10)

Code + data review; companion no-pull rule red-teamed; save/load round-trip
logic traced; coach table vs UX report cross-checked. Below 8: fix + re-score.
Compile proof stays at S5; S3 records hash in playtest.md.

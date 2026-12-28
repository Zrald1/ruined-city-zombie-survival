# Stage 2 — Zombie horde AI, spawners, concept art, asset sourcing

Goal: complete C++ zombie horde (FSM + AIPerception + spawners from Hordes.csv),
greybox zombie visual (final mesh via documented licensed import), 4 concept
sheets, and acquisition shortlists with license terms. Depends on S1 gate ≥8/10.

## Frozen interfaces (S2 additions; S1 frozen still binding)

- `ARCZombieCharacter : ACharacter` (speeds/HP/damage from URCBalanceData; HP 50
  base, kinds 42/50/65; melee <1.8 m, 25 dmg, 1.2 s cd; death → ragdoll + persist
  option + kill credit for HUD/end-screen).
- `ARCZombieAIController : AAIController` + `URCZombieBrain : UObject` FSM:
  Wander 1.1 → Investigate 2.2 → Chase 3.1 → Attack → Return 8 s. Senses:
  AIPerception sight (18 m/70°, cover 5.5 m via ARCCoverZone::GetSightRangeCm) +
  hearing (URCNoiseSubsystem OnNoiseEmitted + ReportNoiseEvent feed) + damage.
  Alert spreads to horde-mates within the noise ring; investigation points;
  anti-stuck steering; zombie deaths to S4 traps via TakeDamage (no special case).
- `ARCHordeMarker : AActor` (native class levelgen already spawns by path;
  exposes home cell + radius + count; S2 spawner reads Hordes.csv rows).
- `URCZombieSpawner` (world subsystem or GameMode-owned): spawns Hordes.csv
  populations at BeginPlay, distance-pools, exposes alive count for HUD/objectives.
- Greybox visual: mannequin-based placeholder mesh + district dust tint (final
  licensed zombie mesh imported user-side per sourcing plan; mesh swap = 1 var).
- Concept quota: 4 sheets under concept/ (city vista keyframe, C3 horde,
  companion lineup, C2 armory) + art-bible conformance note each.
- Acquisition quota: 3+ inspected candidates per class (rigged zombie, city PBR)
  with URL + license + pick/reject; downloads land in assets/incoming/ by parent.

## Wave (6 builders; briefs cite this file + stage-1.md + PRD + html-extract)

1. zombie-core: RCZombieCharacter.h/.cpp (+ damage/death/ragdoll/persist/kinds).
2. zombie-brain: RCZombieAIController.h/.cpp + RCZombieBrain.h/.cpp (FSM + senses).
3. spawner: RCHordeMarker.h/.cpp + RCZombieSpawner.h/.cpp (Hordes.csv reader).
4. senses-sync: cover-aware sight service, hearing tuning, alert spread/decay,
   anti-stuck, trap-vulnerability hooks (RCSenseUtil.h/.cpp + tests notes).
5. concept-art (SOLE writer): 4 concept/*.png via image generation + concept/log.md
   (prompt, art-bible check, verdict). No other files.
6. acquisition (read-only): candidate lists + license lines + exact download
   commands + retarget/import steps for the zombie pick (Manny-skeleton family).
   Parent downloads + records ASSETS.md.

All code agents: UE 5.9 API only, web-verify every engine call, return COMPLETE
file contents as result text (no writes, no stubs). Disjoint ownership as listed.

## Exit gate (fresh critics, ≥8/10)

Code + data + concept review; concept sheets judged vs art bible; sourcing terms
re-verified (NoAI/unclear excluded). Below 8: fix + re-verify + re-score in-stage.
Compile proof stays at S5 headless build; S2 records hash in playtest.md.

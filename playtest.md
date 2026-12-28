# Playtest + integration log — Ruined City UE 5.9 port

Build hash: sha256 over each shipped file's relative path + NUL + contents,
paths sorted. Recorded per stage; recomputed before the final answer.

## S1 (core module, player, stealth, layout, levelgen, feel) — integrated

Files landed (6 agents, read-only, parent-integrated with seam fixes):
- Source/: 2 Target.cs + Build.cs + module h/cpp + RC.h + GameMode/State/PC
  (12 scaffold) + player (RCInteractable.h, RCPlayerCharacter.h/.cpp)
  + stealth (RCNoiseTypes, URCBalanceData h/.cpp, RCNoiseSubsystem h/.cpp,
  RCNoiseRingPool h/.cpp, RCCoverZone h/.cpp) + feel (ARCCameraManager,
  RCInputBuilder, RCFootstepComponent, RCFlashlightComponent, RCWatchComponent).
- Content/RuinedCity/Layout/: Schema.md + 9 CSVs (Balance rewritten to loader keys).
- Content/Python/: gen_ruined_city.py (792 lines + _normalize + ymin) +
  validate_layout.py.
- MyProject.uproject: + Modules entry (Blueprint-only → C++ project).

Seam fixes applied: ShakeTime advance; OnRep_SurvivorsAlive stray broadcast;
player→stealth enum (Player), URCBalanceData mapping, meters (not cm) radius;
ARCCameraManager naming; cover 0.25x/5.5 m + vault 38 m measured-wins (PRD updated);
InteractRangeM 4.8; 60 m TILE frame binding (HTML TILE=36 rejected, fractional
args transfer).

Validation: py_compile(gen) + validate_layout.py (counts/coords/keys) — see S1 gate.
Compile proof: S5 headless UBT build. Hands-on play: UNVERIFIED until editor run.

S1 critic notes parked for S5: audible radius = Radius x Intensity (balance
against products, e.g. walk 5 m / crouch 0.75 m effective, not raw radii);
verify MapKey-after-AddMappingContext takes effect in the remap pass; retune
stamina 9 s vs plaza-60 m in playtest; SkyLight/accents + bUnbound PPV owed.

## S1 hash (post-fix, post-sanitize)

`e2d5dd362b4a0747fcb62497525fd40b26e95cc91674188b7c84319620afbb09` (47 files:
Source/** + Content/RuinedCity/** + Content/Python/*.py)

Process note: artifact extractions MUST use Get-Content -Encoding utf8, and all
authored code stays ASCII-only (MSVC C4819); fix_mojibake.py repaired S1 once.

## Gate card S1 (2026-12-23, both exit critics 8/10 — PASS, S2 released)

1. quality per axis: PASS (code 8, data 8; all majors + minors fixed in-stage)
2. research first: PASS (direction crawl binding; builders web-verified APIs)
3. spine is systems: PASS (C++ systems + data + gen script, no art yet)
4. concept quota: DEFERRED to S2 wave (4 sheets: city/horde/squad/armory)
5. distinct identity: PASS (Option A overcast + flare; squad colors kept)
6. todo list only grows: PASS (S1 closed with evidence, S2 opened)
7. self-scores void: PASS (two fresh critics scored the integrated tree)
8. clock: PASS (no hard limit; budget 4 h running)
9. art-director role: PASS (Option A enforced on levelgen values)
10. no final below bar: PASS (stage gate, not ship; play UNVERIFIED to S5)

## S2 hash + gate card (solo re-score 8/10 — PASS, S3 released)

`9a353ca7bdc5cbcd92579121183184d07e2a1ec3dce6c46e8aaca2e71e687949` (61 files)
- Exit critics: code 6/10 FAIL → fixed in-stage → re-score 7/10 → fixed → solo
  pass 2 scored 8/10 (critics/s2-rescore2-solo.md); art 9/10 (4/4 sheets, terms live).
- All blockers/majors closed with grep/read re-verification each round.

## Solo rule (user request, from S2 close onward)

No subagent waves: parent authors every file one by one with per-step
verification; all remaining gates use written solo passes (freshness waived).

## S3 hash + gate card (solo exit 8/10 — PASS, S4 released)

`95f785ddb11d24538d67b4da760774ab5dbf58ee11bd82136dd44058e7be0caf` (80 files)
- Solo-authored units: companion char + wedge brain, objectives CSV/manager/
  marker, checkpoint save/subsystem/trigger, coach CSV/director, spawn director,
  game-mode wiring (managers + START_A4/D2_BUNKER + death route).
- 8/8 cross-file contracts grep-verified; 3 self-caught bugs fixed in authoring;
  CSV columns machine-validated; ASCII 0 hits on 19 files (critics/s3-solo.md).
- S4 trap-anchor contract frozen in RCCoachDirector.h (wire/crane/slab/canal/
  gas/glass layout-meters anchors).

## S4 hash + gate card (solo exit 8/10 — PASS, S5 gameplay-proof released)

`079be3291842a44c569b1dc6f2c30e1dd05fff6842ad1c2488d86aca426d7825` (92 files)
- Solo-authored: trap base + 4 subclasses, 7-trap game-mode placement,
  procedural audio synth (13 cues, call-ins landed), zombie-vocal attribution
  parked. Critics/s4-solo.md.
- USER CALL: voice/sounds fully deferred to a post-gameplay pass; death-school
  CSV + bestiary count ride with it. S5 = compile + gen + scripted smoke.

## S5 hash + gate card (GAMEPLAY PROOF 20/20 — PASS)

`420817a0019b069be6f83cd26fa98646c5d52d7f4846ef0a9cee7ee1e27ea9e0` (96 files)
- UBT Result: Succeeded (fixed 9 compile errors + AudioExtensions link).
- Scripted playthrough SMOKE RESULT PASS 20/20 on the final build: boot 9/9,
  reach/kill/vault/alarm/hold/jump/finish chain, glass 110 m, death-respawn
  at 0.0 m with objective restored (Saved/Logs/MyProject.log).
- Soak 914+ frames live AI: zero RC errors/warnings, zero fatals.
- Proof-fixed: CSV runtime parsing (cullEmpty shift), Manny mesh path,
  lazy kill-feed binding, squad-only trap trips, default map/mode, nav Dynamic.
- Critics/s5-solo.md. Hands-on human play now UNBLOCKED (open Lvl_RuinedCity).
- Remaining before ship: UMG HUD + minimap + fonts + balance + deferred audio.

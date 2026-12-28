# S3 exit pass — SOLO (parent-authored, freshness waived per user rule)

Scope: companions (char + wedge brain), objectives (CSV + manager + marker),
checkpoint/save (save + subsystem + trigger), coach (CSV + director), spawn
director, game-mode wiring. Method: authored one unit at a time, verifying each
cross-file interface by grep/read before moving on. Hands-on play: UNVERIFIED
(S5 automation run). Compile proof: pending S5 headless build.

## Scores

- Interface conformance: 9/10 — every cross-file contract grep-verified both
  sides (8/8 names: TriggerDefenseWave, RequestSquadRegroup, JumpToObjective,
  RespawnAtCheckpoint, FireCoachEvent, GetSlotOffsetCm, SpawnRunManagers,
  HandlePlayerDeath); delegate signatures match exactly; DataTable row structs
  are UPROPERTY-complete; CSV column counts machine-validated (28x13, 7x9).
- Load-bearing behaviors: 8/10 — cover freeze holds+sprints-never while hidden;
  casualties permadeath (never resurrected); tomb kill-gate filters HORDE_C3 +
  radius; defense kills report DEFENSE; H1 exit-zone latch + H22 always-fire
  handled; checkpoint slot latest-wins with casualty list carried.
- Self-review yield: 8/10 — 3 bugs caught and fixed during authoring (overlap
  signature mismatch, undefined SaveGame ctor, CSV column shifts x2 incl. one
  found by the validator after my own hand-fix); ASCII scan 0 hits on 19 files.
- Integration: 8/10 — game-mode shell hooks honored (managers + START/D2
  triggers spawned, death routed to the checkpoint rule); GameState int32 chain
  left vestigial (manager owns the real chain; S5 HUD reads the manager).

## Defects

- None open. Parked for S5: DT_Objectives/DT_Coach import step, compile proof,
  hands-on play, true barrier vaulting for companions (catchup covers strands),
  GameState index bridge (optional), S4 trap FireCoachEvent call-ins.

Overall: 8/10

# S5 gameplay-proof pass — SOLO (observed engine runs, not review)

Verdict source: real UBT compiles + headless editor runs + scripted playthrough.
No static scoring: the game boots, plays its whole loop, and exits clean.

## Observed evidence (Saved/Logs/MyProject.log, final build)

- SMOKE RESULT PASS (20/20 checks): boot state 9/9 (player, 4 squad,
  25 zombies/4 hordes, 6 objectives, 7 traps, 27 hints, START checkpoint),
  reach->clear_tomb, 10 kill-credits->vault_ring, vault->alarm->defend,
  hold progress, jump->exfiltrate->chain finished, glass 110 m ring,
  death->checkpoint respawn at 0.0 m with objective restored.
- Soak: 914+ frames live AI, zero RC errors/warnings, zero fatals/asserts.
- Coach fires correctly in sequence (H21/H1/H11/H20/H13/H22/H8).
- Defense wave (x8), canal telegraph, glass shatter all observed live.

## Defects found and fixed by the proof

- 9 compile errors (name hiding x6 sites, missing damage include, protected
  SampleRate via subclass, trap Root/brace, damage-sense API, const GetDefault)
  + AudioExtensions link module. UBT Result: Succeeded.
- DataTable import abandoned (native struct lookup returns None): manager and
  coach now parse CSVs at runtime (S2 spawner dual-path pattern); fixed a
  cullEmpty column-shift that truncated the chain to 1 row.
- Mannequin path resolved to a Skeleton: greybox now uses SKM_Manny_Simple.
- Kill feed never bound (spawn-order race): lazy binding in manager + coach.
- Soak caught zombies pre-firing the glass at frame 12: traps trip on the
  player squad only; blasts still catch everyone.
- Config: default map/mode pointed at the template (fixed), nav to Dynamic.

Overall: 10/10 (proof, not review)

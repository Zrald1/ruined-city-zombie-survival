# S2 re-score pass 2 — SOLO (parent, freshness waived per user no-subagent rule)

Scope: full S2 tree after round-2 fixes. Method: grep + targeted re-reads of every
fixed site (no trust in claims). Hands-on play: UNVERIFIED (S5 automation run).

## Scores

- Compile-plausibility: 9/10 — all three historical blockers gone; paren verified
  present (brain.cpp:521); forward declares present; includes added for every new
  cross-reference (controller/char/spawner/antistuck/damage-sense).
- Interface conformance: 9/10 — single melee path (bool PerformAttack → char
  TryStartAttack, decl+def+use consistent); Die() reports pre-ragdoll; homes set
  on both spawn paths; anti-stuck attached, fed in SetState + UpdateChase, consumed.
- State discipline: 8/10 — quiet timeout via SetState; stop/clear order matches the
  file rule; Return↔Wander flap cooled down (5 s); visibility poll gated at 0.3 s.
- Data/sourcing/art: 9/10 — unchanged since the 9/10 art pass (4/4 sheets,
  terms re-verified live, quotas exceeded).

## Defects

- None open. Round-2 list closed and re-verified: paren, SetState timeout,
  bool PerformAttack + conditional cooldown, LastNoiseRadiusM fully removed
  (0 hits), ReturnCooldownLeft wired 5/5 sites, duplicate include deduped,
  ReloadHordesCSV comment corrected, LogTemp eliminated (0 hits), ASCII-clean.
- Parked (not defects): Hordes.csv district coverage beyond B3/C3/D3/E3 (S5
  balance); compile proof + hands-on play (S5 headless build + smoke run).

Overall: 8/10

# PRD — Level 1: Ruined City (UE 5.9 conversion)

Fantasy: lead 4 survivors through a dead city where every sound can kill you.
Hook: hardcore stealth-FPS — sneak the horde, learn the traps, earn the armory,
outrun the siren. (meta/identity/feature)

## Core loop (experience/core-loop/feature)

Sneak (crouch/cover, watch noise) → grab objective (interact, often loud) →
evade or fight the pull (sprint, break line of sight, 8 s return) → regroup
(squad check, ammo/medkit) → next district. Minute-fun: tension of the noise
meter, mastery of trap timings, squad banter/relief, frequent small wins
(pickups, disarms, clean sneaks) feeding the big spikes (armory, bunker, siren).

## Session beats & pacing (experience/pacing/direction)

0:00 spawn A4 briefed + moving <10 s. 0–8 min: quiet sneaks (B3/A2), OBJ1 key.
8–15 min: OBJ2 armory spike + alarm crescendo, plaza horde. 15–22 min: canal +
bunker relief midpoint. 22–30 min: rail yard traps, switch siren, blast-door
sprint, escape ranking. No droughts: a pickup, disarm, or sneak-win every ~90 s.

## Scenes as places (environment + presentation/direction)

A4 depot (safe tutorial soil) → B3 alleys (glass-lesson choke) → B1 crater
(gas-haze dread) → A2 apartments (collapse dread) → C2 mall/armory (spike room)
→ C3 plaza (horde vista) → C4 canal (pulse-timed crossing) → D2 bunker (relief
warmth) → D3 tripwires (slow tension) → E3 rail yard (vertical crane menace) →
E2 control (siren button) → F2 blast door (finale gate). Each district: landmark,
sightline, encounter, set piece, screenshot moment (art child merges here).

## Payoff moments (experience/memorable/feature)

Per fun-brief §2 (8 moments). Each lands via controls + anim + camera + VFX +
sound + reward (e.g. armory: slow-mo 0.4 s, equip montage, muzzle-light flash,
alarm sting, HUD toast, ammo shower).

## Starting numbers (core_mechanics/rules/target — prove in play)

Player: walk 4.2 / sprint 5.8 / crouch 2.0 m/s, jump per feel, HP 100, stamina
sprint drain/regain tuned to cross plaza once. Noise: crouch 3 / walk 10 /
sprint 28 / pistol 90 / vault alarm 35 / glass 110 / tripwire blast 100 m.
Zombie: wander 1.1 / investigate 2.2 / chase 3.1 m/s; sight 18 m 70° (cover 5.5 m);
attack <1.8 m, 25 dmg, 1.2 s cd; return 8 s. Cover: noise x0.25 (measured HTML actual). Vault alarm 38 m (measured; spec said 35 m). Lethality:
traps 999 (instant) except canal residual 40 dps; fair-fight target ~70%/attempt.

## Controls (core_mechanics/input/feature)

WASD, mouse-look, Shift sprint, C/Ctrl crouch, Space jump, E interact/disarm,
R reload, LMB fire, RMB aim, 1/2 weapon slots, F flashlight, Q watch, M map/manual,
Esc pause. Touch: stick + look drag + fire/interact buttons (HTML parity).
Onboarding: B+ drip-feed coach (H1–H22, KEY + CAUSE, priority queue, once per
profile), ungated A4 Ready-Line, Death School + trap bestiary. (direction/ux-onboarding.md)

## Combat/enemy AI (core_mechanics/combat/feature)

Roster L1: slow-walker horde (this level), sniper (off-screen hazard). BT senses
sight/hearing/damage; alert spreads to horde within ring; investigation points;
attack montages; death (ragdoll + persist option); ammo economy: pistol 12 mag,
reserve from crates; medkits heal 50.

## Companions (narrative/companions/feature)

4 AI (callsigns + jacket colors): wedge follow 2.5–5 m, auto crouch-sync, cover
freeze, vault-over runnable, casualty permadeath in-run, D2 heal to 100%.
Never pull hordes when player hidden (load-bearing constraint).

## Traps (core_mechanics/hazards/feature)

All 7 per spec with telegraph → trigger → 999 kill → reset/counter. Trap-as-weapon:
crane/gas can kill zombies too (emergent fun, verified in playtest).

## Objectives/win/lose (systems/flow/feature)

Gated chain OBJ1→OBJ2→OBJ3→Checkpoint→OBJ4→Exit (spec §4). Win: reach F2 open
door → summary (time, survivors X/5, traps, shots) → Level 2 hook. Lose (pre-D2):
full reset A4. Post-D2: one-time D2 respawn with saved squad/inventory.

## HUD/readability (presentation/hud/feature)

Objective card + steps, squad dots, HP/stamina/noise, weapon/ammo/slots, sector
badge (A1–F4), prompt [E], toasts, HIDDEN/LOUD chip, damage/blood overlays,
crosshair + ADS. Minimap: sectors, player/squad/hordes/rings/markers. (UX merges.)

## Art bible (presentation/art/direction)

Pick: Option A overcast flare-punctuated photoreal. Cold greys (asphalt #2e3238,
concrete #3b434d) + sodium/flare accents; overcast HDRI + dir ~1.0 + height fog;
MegaLights ~12 accents; EV 9–10 ±1; cover rings 0x3b82f6, gas 0xf97316, electric
0x38bdf8, laser/wire 0xff2244/0xff3b30, exit 0xef4444; squad colors kept
(VANCE blue, MAYA amber, ROOK teal, ELENA rose). Density: 10+ distinct props per
environment, wear/decal layers, kitbashed landmarks, no shipped primitives.
(full: direction/art-direction.md)

## Sourcing plan (per class: source/shortlist/pick/fallback)

See research/direction-crawl.md; ASSETS.md at integration. Rule: rigged+animated
first, retarget to Manny skeleton family; terms before use; NoAI/unclear excluded.

## Studio plan (stage waves, full mode)

S1 city greybox + player + camera/feel. S2 sound/stealth + horde AI + cover.
S3 companions + objectives + checkpoint. S4 traps + VFX/Chaos + audio. S5 HUD/UMG +
fonts + minimap + balance + packaging. Each: stage file, >5-agent build wave,
play + capture, fresh exit critics ≥8/10, fix + re-score. Then 2–3 improvement
rounds on first complete build, ship gate, deliver.

## Sonic direction (presentation/sonic/direction)

Overcast wind + distant groans bed; footsteps/glass/gunfire distance-attenuated;
vault alarm, siren countdown, horde swell stingers; D2 relief warmth; UI clicks.
Music: tension layers by wanted/stealth state, finale sprint drive.

## Onboarding (experience/onboarding/feature)

B+ plan per direction/ux-onboarding.md. Spine: A4 depot move/crouch/noise ring;
B3 glass + cover; first reward OBJ1 key <8 min; first-session band: reach armory.
HUD: foveal stealth chip, shape+HP squad bar, distanced objective card, zombies
hidden on minimap, explicit UNARMED weapon state.

## Engine decision (constraint)

UE 5.9, user-fixed. C++ systems + Blueprint content + UMG + BT/Blackboard +
AIPerception + Niagara/Chaos + World Partition + SaveGame. No other engine
considered (user constraint).

## Coverage plan

debug/COVERAGE.md: one row per feature/requirement/mode/level/control/system/
state/edge (format per evidence.md, written at first-stage gate).

## n/a with reasons

Multiplayer (single-player + AI squad brief), day/night cycle (single overcast
session), crafting/economy (ammo/medkit pickups only), boss (siren finale is the
set piece), dialogue trees (barks only).

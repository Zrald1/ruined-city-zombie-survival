# UX / onboarding (child report, condensed — full text in session artifacts)

Source: direction-ux child, read-only. Reference ground truths verified from HTML:
WASD/Shift/C/Space/LMB/RMB/E/F/Q/R; HTML sound actuals sprint 24, pistol 72,
glass 92, armory alarm 38, exit siren 65 (spec: walk 10/crouch 3/sprint 28/pistol
90/glass 110); states HIDDEN IN COVER (noise x0.25, vision 18→5.5 m), LOUD >0.6,
CROUCHING/STANDING/EXHAUSTED (15 s slow); squad VANCE/MAYA/ROOK/ELENA wedge +
crouch-sync + freeze; minimap hides zombies deliberately; death screen + retry.

## Decision: Approach B+ — drip-feed coach + ungated Ready-Line + Death School

- B (contextual just-in-time coach marks) is the spine; A contributes an UNGATED
  60 s Ready-Line at A4 (no hard gates anywhere — hardcore resets forbid them);
  C contributes Death School (every death teaches cause + missed telegraph +
  counterplay) + trap bestiary that fills as traps are seen.
- Rules: every control hint names KEY + CAUSE; priority
  lethal > objective > stealth > controls > flavor; max 1 toast + 1 coach mark;
  4 s minimum between non-lethal toasts; companion callouts voice lethal warnings
  (diegetic) + toast text for audio-off parity; hints once-per-profile, re-armed
  only after related death.

## HUD layout (UMG 1280x720, HTML-faithful + fixes)

Top-left objective card (steps, distance + compass tick) + squad bar (shape+color+
initial, HP micro-bars, dead/bleeding states). Top-center single toast slot.
Top-right sector badge + clock + minimap (grid, traps as red squares + letters,
cover blue, D2 green, F2 red→green, rings, squad diamonds, objective edge-arrow;
zombies hidden). Center: crosshair (pistol) / dot (unarmed), [E] prompt at 62%,
HIDDEN/LOUD chip MOVED to foveal center + vignettes. Bottom-left HP/stamina/noise
bars. Bottom-center empty coach-mark lane. Bottom-right weapon card with explicit
UNARMED state ("UNARMED — pistol at C2"), ammo, [R]/[1/2]/[F]/[Q].

## First-5-minutes beats (7 literacy goals)

0:00 wake in depot (move + follow VANCE) → 0:30 Ready-Line (crouch 10 m→3 m,
squad freeze demo) → 1:10 gate sprint (speed vs 28 m ring) → 1:45 first cover
(HIDDEN grammar) → 2:30 B1 rim warning (no-LMB gas rule, E key) → 3:15 OBJ1 +
minimap lesson (M) → 4:00 B3 glass approach (110 m rule) → 4:45 C2 vault
(weapon block: LMB/R/RMB all-cause) → 5:00+ manual hook (bestiary).

## Hint table H1–H22 (triggers + key+cause text + priority/cooldown)

H1 leave spawn (WASD follow VANCE) · H2 Ready-Line (C 10→3 m) · H3 first sprint
(Shift trade-off) · H4 stamina <25% r30 s (EXHAUSTED) · H5 first HIDDEN
(cover blinds 18→5 m) · H6 first LOUD r10 s (C + break LOS) · H7 B1 rim 15 m
(no LMB, rim crouch, E key) · H8 OBJ1 (M route pulse) · H9 B3 glass 20 m
(110 m rule) · H10 glass trip r20 s (run/hide) · H11 vault open (LMB 90 m
choice, R 12 mag, RMB ADS) · H12 empty click r15 s (R behind cover) · H13 canal
15 m (pulse timing/blocks) · H14 overpass 12 m uncovered r5 s (1.5 s rule,
cover-to-cover) · H15 wire 6 m (E disarm or C under) · H16 crane 12 m
(0.6 s Shift/bait) · H17 slab 10 m (0.35 s, wall beams) · H18 first casualty
(push to D2) · H19 D2 entry (one-time respawn rule) · H20 E2 siren (6 s run,
don't fight) · H21 sector change x6 (red squares = known traps) · H22 death
screen every death (cause + telegraph + counterplay + bestiary+1).

## Accessibility (7 musts)

No color-only channels (shape/text twins); audio-off parity (visual twin +
caption + direction tick for every audio telegraph); full remap + toggle/hold
options; toast ≥16 px, lethal 4 s + dismiss; comfort sliders (FOV kick, shake,
flash, vignette); hardcore-safe assists default off (telegraph highlight after
death, 0.3 s loud-grace); manual pauses world, entries link sectors.

# Art direction (child report, saved verbatim-summary)

Source: direction-art child, read-only (workspace shared). Full text preserved in
session artifacts; key decisions below. Parent merges into PRD after UX returns.

## Reference ground truth (sampled from HTML, not assumed)

- Sky/fog: background #19212c, FogExp2 #19212c density 0.0135 — dark blue-grey overcast.
- Lights: Hemisphere #bfd4ea/#3a312c 0.72, Directional #ffecd9 1.05, warm points
  (#ffd2a1, #fde68a), per-district lamp accents (cyan/amber/green/red), red exit
  light + beacon, spotlight flashlight, muzzle flash cone + point.
- Materials: procedural CanvasTexture ground/road/facade/brick/hazard; concrete
  0x3b434d; facade accents ochre/clinic/olive/terra/sand/teal/charcoal; hazard
  stripes; glass 0x7dd3fc translucent.
- Squad: VANCE blue 0x3b82f6, MAYA amber 0xf59e0b, ROOK teal 0x14b8a6, ELENA rose
  0xf43f5e + floating name sprites.
- Zombies: embedded ZOMBIE_GLB_B64 tagged "Tripo" (AI-generated, Mixamo rig) —
  EXCLUDED from reuse (NoAI/unclear terms). Licensed replacement required.
- Traps: gas disc orange 0xf97316, electric ring cyan 0x38bdf8, sniper laser red
  0xff2244, tripwire red 0xff3b30, hazard-material crane, collapse slab, glass glints.

## Options compared

- A "Overcast Flare-Punctuated Photoreal" (faithful evolution) — RECOMMENDED.
  Cold greys + warm accents, overcast HDRI + dir 1.0 + height fog, MegaLights ~12,
  EV 9–10. Best telegraph fairness, all 4 companion colors pop as-is, lightest perf.
- B "Dusk Ember-Noir" — most cinematic stills, but gas-haze/ember palette collision
  is a gameplay-safety defect; MAYA recolor needed; alleys need fill lights.
- C "Rain-Soaked Night" — peak horror, heaviest perf, worst far readability and
  wayfinding risk, biggest rework. Reserve for post-ship L2 mood/nightmare mutator.

## District look table (Option A) + hero assets (~18) + sourcing plan

Per child report: 13-row district table (base look, accent/landmark, light/fog note),
18 hero assets (A2 slab kit … sewer/metro tile kit), sourcing policy Fab/Bridge/CC0
with per-asset license lines, greybox-only primitives. Full detail in artifacts.

## Performance posture (Option A, UE 5.9)

Nanite statics (not skinned/Chaos/water); World Partition A1–F4 grid + HLOD;
1 directional VSM 150 m + flashlight/exit/bunker/trap shadow locals, rest
non-shadow MegaLights; Lumen software GI baseline, HWRT optional; volumetrics
only C4/D2 accents.

## Bottom line

Ship Option A. Revisit C only post-ship, never as the base port.

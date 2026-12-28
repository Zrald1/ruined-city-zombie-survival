# HTML reference extract — layout math + traps (measured, not assumed)

## Grid math

Spec: 60 m tiles, A1 top-left origin (0,0,0), F4 bottom-right (360,0,240).
HTML traps use `sectorPos(col,row,fx,fz)` = `((col+fx)*60, (row+fz)*60)` in (x,z),
verified: sectorPos(0,1,0.5,0.5) = (30,90) = A2 center per spec.

## Traps (exact from HTML source)

| # | Type | Name | sectorPos args | World (x,z) m | r (m) | Extra state |
|---|------|------|----------------|---------------|-------|-------------|
| 1 | collapse | Collapsing Floor (A2) | (0,1,0.5,0.5) | (30, 90) | 3.4 | active, 0.35 s delay |
| 2 | glass | Broken Glass Alarm (B3) | (1,2,0.5,0.52) | (90, 151.2) | 4.0 | cd 3.5 s, needs moving + !crouch |
| 3 | gas | Explosive Gas Crater (B1) | (1,0,0.66,0.52) | (99.6, 31.2) | 6.5 | 0.1 s detonation, 18 m kill |
| 4 | electric | Electrified Canal (C4) | (2,3,0.5,0.5) | (150, 210) | 6.8 | pulse cycle 2.5 s |
| 5 | sniper | Sniper Overpass (C1-D1) | (2.5,0,0.5,0.5) | (180, 30) | 8.5 | exposure >1.5 s, decays 1.5x |
| 6 | tripwire | Tripwire Bomb (D3) | (3,2,0.52,0.5) | (211.2, 150) | 3.0 | prompt <4.2 m, kill <r-0.8 |
| 7 | crane | Falling Crane (E3) | (4,2,0.5,0.5) | (270, 150) | 4.2 | 0.6 s screech delay, blocks lane |

Telegraph colors (measured): gas 0xf97316, electric 0x38bdf8, sniper laser
0xff2244, tripwire 0xff3b30, cover rings 0x3b82f6, exit ring 0xef4444.

## Objectives (partial; armory confirmed)

- OBJ2 armory: sectorPos(2,1,0.5,0.62) = (150, 97.2). Remaining objective coords
  + companion spawn offsets + horde home cells: extract in stage 3 (same method).
- Movement/noise baselines (HTML + spec): walk ~4.2–6.6 / sprint 10.5 (arcade) —
  UE retune to walk 4.2 / sprint 5.8 / crouch 2.0 per PRD feel targets; noise
  crouch 3 / walk 10 / sprint 28 / pistol 90 / glass 110 m.

## UE coordinate decision (for stage 1)

Three.js (x right/east, z down-screen/south) → UE (X forward, Y right, Z up).
Adopt: UE_X = three_Z (south+), UE_Y = three_X (east+), origin A1 corner.
Minimap keeps north-up = -UE_X. Confirm on greybox before content lock.

# Layout data schema -- Ruined City reference-image reconfiguration

Canonical source: the user-supplied annotated solo-survival map reference. The
CSV files in this directory are the load-bearing layout data; `Intermediate/
generate_reference_layout.py` is only a convenience for regenerating them.

## 1. Coordinate frame + UE mapping (frozen)

- CSVs store layout meters: `x` east+, `z` south+, origin at the map's north-west
  corner. World footprint: 360 x 240 m (six 60 m columns A-F, four 60 m rows 1-4).
- Levelgen converts: `UE_X_cm = z * 100` (south+), `UE_Y_cm = x * 100` (east+),
  `UE_Z_cm = height_m * 100` (up).
- Therefore north on the reference image is negative UE X, south is positive UE X,
  east is positive UE Y, and west is negative UE Y.
- `rot_deg` is UE yaw. For a segment whose layout direction is measured as theta
  from east toward south, use `rot_deg = -theta`; horizontal east-west segments are
  0 deg and vertical north-south segments are +/-90 deg (180-degree equivalents are
  interchangeable for rectangular geometry).

## 2. Reference-image structure implemented by the CSVs

- **PLAYER START (bottom centre):** crash-site basement safe zone at `(180,222)`,
  with partial roof, aircraft debris, companion offsets, checkpoint trigger, and
  safe-zone beacon. The escape lane leaves northwards.
- **SINGLE CORRECT ROUTE (WEST of the plaza):** crash site -> plaza west rim
  -> commercial skyscraper canyon -> north-west river approach -> fortified
  river gate. The physical route is the `MAIN_*` polyline in Roads.csv, exactly
  (180,222) (180,173) (164,173) (164,161) (142,161) (142,65) (179,63) (179,30)
  (216,30) (216,12), 8 m wide, with no tall ground collision within 1.5 m of
  its edge. It is not painted green in gameplay. The former east route is now
  ordinary side streets (`EAST_STREET_*`) that dead-end in the north-east
  zombie nest, and rubble seals (`GATE_SEAL_*`) close every other approach to
  the river gate.
- **FORTIFIED RIVER GATE (top centre):** river strip, towers, causeway barriers,
  and split blast-door panels at `(216,10)`. The center opening remains passable
  and the exit marker is `(216,12)`. The green safe-zone beacon (spawned at
  runtime by `ARCPlayerCharacter`) sits just beyond the gate at `(216,7)` on
  the river side; zombies cannot target a pawn inside it (see RCSafeZone.cpp).
- **OPEN PLAZA + STADIUM (centre):** exposed oval stadium/plaza around `(185,110)`,
  radial crossing roads, pillar cover, central fountain/crater, and the largest
  horde.
- **COMMERCIAL DISTRICT (west/north-west of plaza):** skyscraper ruins and narrow
  canyon-like streets around x 55-150, z 35-130. The main route's canyon lane
  runs north-south at x=142, clear of `COM_RUIN_6`, `COM_BLOCK_8`,
  `COM_SHARD_9` and `COM_RUBBLE_3` by >= 1.5 m.
- **SUBWAY + SEWER NETWORK (south-west/west):** dense parallel tunnel corridors,
  roof slabs, support pillars, collapses, and dead ends around x 35-150, z 135-225.
- **INDUSTRIAL WAREHOUSE MAZE (east/north-east):** warehouse blocks, boxcars,
  tanks, crane trap, and dead-end lanes around x 235-345, z 35-130.
- **COLLAPSED HIGHWAY OVERPASS (east-middle):** three raised diagonal deck spans
  and supports crossing roughly `(210,160) -> (348,126)`.
- **RESIDENTIAL APARTMENT RUINS (south-east):** mid-rise apartment maze, glass and
  tripwire traps, and infested side streets around x 232-345, z 150-230.
- **ZOMBIE NESTS / INFESTED ZONES:** seven horde anchors including the north-west
  overrun ruins, subway, commercial blocks, plaza/stadium, industrial maze,
  residential ruins, and south-east nest.
- **RED DEAD-ENDS / OVERRUN AREAS:** represented as physical side streets, short
  spurs, blocked maze branches, rubble, and horde overlap. They are not painted red.

## 3. File schemas

### Districts.csv
`id,col,row,min_x,min_z,max_x,max_z,center_x,center_z,role`

Twenty-four uniform district tiles. `role` is the reference-image district label
or gameplay role.

### Walls.csv
`id,district,kind,cx,cz,sx,sz,h,ymin,rot_deg,notes`

- Box/cylinder centered at `(cx,cz)`, footprint `(sx,sz)` m before yaw, height `h`
  m from `ymin` m.
- `sx` is the east-west length at yaw 0; `sz` is the north-south thickness/length.
- kind: perimeter | building | fence | bunker | barrier | blastdoor | boxcar |
  pillar | prop | overhead | ruin | rubble | cylinder.
- `overhead` rows float at `ymin` and represent tunnel roofs/canopies/overpasses.
- `ruin`/`rubble` use the chamfered prototyping mesh; `cylinder` uses the cylinder
  mesh and can be squashed into oval floor pads.

### Roads.csv
`id,axis,center_c,width,from_c,to_c,cx,cz,length,rot_deg,notes`

Preferred form is direct centerline geometry:

- `cx,cz`: center in layout meters.
- `length`: centerline length in meters.
- `width`: road width in meters.
- `rot_deg`: yaw as defined above.

The legacy axis/endpoints columns remain for compatibility. `MAIN_*` rows are the
single correct escape route; all other rows are side streets, maze branches, or
dead ends.

### Covers.csv
`id,district,cx,cz,hx,hz,r,notes`

Cover-zone box/circle metadata. Cover props are separate `ROUTE_BAR_*` or district
wall rows; cover positions must sit beside rather than on the correct-route
centerline (~4 m lateral from the 8 m lane). Route covers: `COV_START`
(174,206), `COV_PLAZA_W` (170,177), `COV_COM_LINK` (153,156), `COV_COM_CANYON`
(136,118), `COV_COM_EXIT` (160,58), `COV_RIVER_APPROACH` (185,47),
`COV_RIVER_GATE` (205,26); `COV_SUBWAY` stays in the subway dead end.

### Spawns.csv
`id,role,name,cx,cz,yaw_deg,color,notes`

- role: player | companion | checkpoint_respawn.
- player start is `(180,222)`, yaw 180 (faces north/up-image).
- checkpoint respawn is the west plaza shelter at `(153,157)` (also the
  `PLAZA_SHELTER` trigger in `RCGameMode.cpp`).

### Traps.csv
`id,type,name,district,cx,cz,r,params`

Seven traps. Runtime trap anchors in `RCGameMode.cpp` must match these positions:
collapse `(100,85)`, glass `(285,185)`, gas `(292,72)`, electric `(85,175)`,
sniper `(270,135)`, tripwire `(276,168)`, crane `(300,105)`.

### Objectives.csv
`id,label,district,cx,cz,interact_r,prereq,effect`

High-level marker chain used by levelgen. Runtime objective chain is separately
stored in `Content/RuinedCity/Data/Objectives.csv` and follows the same west
route: plaza west rim -> stadium horde -> commercial canyon -> canyon breaker
-> river-approach hold -> exit.

### Hordes.csv
`id,district,home_cx,home_cz,wander_r,count,notes`

Seven hordes, total baseline count 40 before difficulty scaling (start area
kept clear: plaza/stadium 14, commercial 7, others 3-4).

### Balance.csv
`key,value,unit,source,notes`

Unchanged gameplay-balance table consumed by `URCBalanceData`.

## 4. Data-authoring rules

- Do not place tall (`h >= 1.2`) ground collision on the `MAIN_*` centerline. Low
  cover belongs beside the lane, normally 3-5 m laterally offset.
- The river gate may look fortified, but the winning route must remain physically
  passable or the exit trigger must be reachable before the blocker.
- Overpass decks and subway roofs use `ymin > 0`; do not count them as ground
  blockers, but keep support pillars out of the correct route.
- `RCGameMode.cpp` spawns the plaza checkpoint at `(153,157)` and the coach
  proximity hints in `Content/RuinedCity/Data/Coach.csv` are zone rows whose
  centers sit on the route points; keep both in sync with this file.
- After editing any CSV run `python Content/Python/validate_layout.py`.
- After structural edits regenerate the level with `Content/Python/gen_ruined_city.py`
  and inspect a real top-down capture, not only this schema or the CSV rows.

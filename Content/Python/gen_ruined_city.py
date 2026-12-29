"""
gen_ruined_city.py -- Stage 1 level generator: Lvl_RuinedCity greybox.

Builds the data-driven ruined-city greybox for "Level 1: Ruined City" from
layout CSVs, using ONLY in-project assets (Content/LevelPrototyping meshes /
materials) plus engine actors. Run inside the UE 5.9 editor:

    File > Execute Python Script > Content/Python/gen_ruined_city.py
    (or: py "C:/.../MyProject/Content/Python/gen_ruined_city.py" in the
    editor's Python console via exec(open(path, encoding="utf-8").read()))

Inputs (owned by the S1 layout agent; read tolerantly with DictReader):
    Content/RuinedCity/Layout/districts.csv   id,col,row,min_x,min_z,max_x,max_z,center_x,center_z,role
    Content/RuinedCity/Layout/walls.csv       id,district,kind,cx,cz,sx,sz,h,ymin,notes
    Content/RuinedCity/Layout/roads.csv       id,axis,center_c,width,from_c,to_c,notes
    Content/RuinedCity/Layout/covers.csv      id,district,cx,cz,hx,hz,r,notes
    Content/RuinedCity/Layout/spawns.csv      id,role,name,cx,cz,yaw_deg,color,notes        (role: player|companion|checkpoint_respawn)
    Content/RuinedCity/Layout/traps.csv       id,type,name,district,cx,cz,r,params
    Content/RuinedCity/Layout/objectives.csv  id,label,district,cx,cz,interact_r,prereq,effect
    Content/RuinedCity/Layout/hordes.csv      id,district,home_cx,home_cz,wander_r,count,notes
    Content/RuinedCity/Layout/balance.csv     key,value  (informational here)

Coordinate frame (frozen, stages/stage-1.md + research/html-extract.md):
    UE_X = three_Z (south+) * 100, UE_Y = three_X (east+) * 100, cm units.
    Map spans UE X 0..24000 (240 m), UE Y 0..36000 (360 m).

Conventions:
    direction.md / PRD.md / stages/stage-1.md / research/html-extract.md.
    Art values: direction/art-direction.md Option A (overcast, dir ~1.0,
    fog #19212c, EV 9-10, Lumen defaults). The ART block below overrides
    those with a physically-based warm late-afternoon setup: sun in lux
    (~3000), light warm haze, and auto exposure LOCKED to a fixed EV100
    (auto_exposure_min/max_brightness are EV100 since UE 5.1).
    UE 5.9 APIs: EditorActorSubsystem + LevelEditorSubsystem via
    unreal.get_editor_subsystem (EditorLevelLibrary deprecated since 5.7).

Idempotent: all generated actors live under outliner folder "RC_Gen" and are
deleted on re-run before rebuilding. Ends with validate() logging counts.
"""

import csv
import json
import math
import os
import traceback

import unreal

# ----------------------------------------------------------------------------
# Constants
# ----------------------------------------------------------------------------

MAP_PACKAGE = "/Game/RuinedCity/Maps/Lvl_RuinedCity"
LAYOUT_DIR = os.path.join(
    unreal.Paths.project_content_dir(), "RuinedCity", "Layout"
)

GEN_FOLDER = "RC_Gen"
TAG_GENERATED = "RC_Generated"

# City extents in meters (three.js frame: x east 0..360, z south 0..240).
CITY_W_M = 360.0
CITY_H_M = 240.0
# A building row whose footprint comes within this distance of the map edge
# counts as a city-edge wall (the rows a player walks up to); those are
# rebuilt as solid boxes instead of hollow imported shells.
CITY_EDGE_BAND_M = 3.0
# Kinds whose whole job is to stop the player: always solid box geometry,
# always blocking, never the hollow imported building shells.
BLOCKING_WALL_KINDS = ("perimeter", "bunker", "barrier", "fence", "blastdoor")
# Kinds that are NEVER replaced by a prototype box: every one of these is a
# structure/dressing row that must come from the user's own 3D models (the
# Tripo shells under Buildings/, the landmark skyscraper, or nothing at all).
# When no imported mesh fits the row, the row is DROPPED (counted in the build
# report so the CSV-vs-built tally still matches) and logged as
# "Boxes: removed N rows".
NO_BOX_KINDS = ("building", "ruin", "rubble", "pillar", "column", "cylinder",
                "tank", "overhead", "boxcar", "prop")
# ...except the fortified river-gate set pieces, which must stay readable as
# solid geometry even without a model (GATE_TOWER_W/E and the gate walls).
KEEP_BOX_ID_PREFIXES = ("GATE_",)
# Minimum real-world thickness (m) for a blocking wall piece.
MIN_BLOCKING_THICKNESS_M = 0.6

# In-project prototype assets (all under Content/LevelPrototyping).
MESH_CUBE = "/Game/LevelPrototyping/Meshes/SM_Cube.SM_Cube"
MESH_PLANE = "/Game/LevelPrototyping/Meshes/SM_Plane.SM_Plane"
MESH_CYLINDER = "/Game/LevelPrototyping/Meshes/SM_Cylinder.SM_Cylinder"
MESH_RAMP = "/Game/LevelPrototyping/Meshes/SM_Ramp.SM_Ramp"
MESH_CHAMFER = "/Game/LevelPrototyping/Meshes/SM_ChamferCube.SM_ChamferCube"
MAT_GROUND = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark.MI_PrototypeGrid_TopDark"
MAT_GREY = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray.MI_PrototypeGrid_Gray"
MAT_GREY2 = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02.MI_PrototypeGrid_Gray_02"

# Imported ruined-city building static meshes (Content/Python/
# import_ruined_buildings.py). Optional: when an asset is missing the row
# falls back to the greybox cube.
BUILDING_DIR = "/Game/RuinedCity/Buildings"
PROPS_DIR = "/Game/RuinedCity/Props"
BUILDING_MESHES = (
    "Skyscraper", "Office", "Apartment", "Warehouse", "Shops", "Collapsed",
    "Townhouse", "Hotel",
)
# Imported prop static meshes (Car / Bus / Tree / Rubble; optional).
PROP_MESHES = ("Car", "Bus", "Tree", "Rubble")

# Enterable structures (import_enterable_buildings.py): CC0 "Unfinished
# Buildings" construction frames with REAL walkable interiors and per-poly
# (complex-as-simple) collision, all sharing M_UnfinishedAtlas.
# A 'building' row whose footprint + height fit one of these is rebuilt as the
# enterable mesh instead of the hollow Tripo shell or the solid greybox box.
# City-edge rows and the river-gate towers stay solid boxes (skyline backdrop).
ENTERABLE_DIR = BUILDING_DIR + "/Enterable"
ENTERABLE_PREFIX = "SM_Struct_"
ENTERABLE_COUNT = 10
# Clearance kept between the structure footprint and its row footprint, per
# side, so no wall of an enterable building ever sits exactly on a row edge.
ENTERABLE_MARGIN_M = 0.4
# Uniform scale window for fitting a measured structure into a row footprint.
# Up to 1.3x as agreed; a small down-scale (0.85x) is allowed because the pack
# ships no per-structure metadata, so before the first measurement a 12 m frame
# has to be able to sit in an 11 m row. Builds stay proportional because the
# scale is UNIFORM (x = y = z) - a non-uniform squash would break the walkable
# interior proportions.
ENTERABLE_MIN_SCALE = 0.85
ENTERABLE_MAX_SCALE = 1.3
# Upper bound on how many rows become enterable (the rest keep the shell/box).
ENTERABLE_MAX_ROWS = 16
# A structure may poke this far above its row's declared height (metres).
ENTERABLE_HEIGHT_SLACK_M = 1.5
# ...and must reach at least this fraction of the row height, so a 30 m tower
# row never becomes a 9 m stump that changes the canyon silhouette.
ENTERABLE_MIN_HEIGHT_FRACTION = 0.5
# Import measurement report (written by import_enterable_buildings.py). Used to
# cross-check the live mesh bounds and to feed the log; when the file is
# missing the generator measures the loaded meshes itself.
ENTERABLE_REPORT = os.path.join(
    unreal.Paths.project_dir(), "Intermediate",
    "enterable_buildings_report.json")

# ---------------------------------------------------------------------------
# LANDMARK: the user's ruined skyscraper, placed as ONE BIG building.
# ---------------------------------------------------------------------------
# Imported by Content/Python/import_ruined_skyscraper.py (glTF via Interchange,
# complex-as-simple collision so the broken openings stay solid per triangle).
# It is placed as ONE BIG building at a grid-searched site whose footprint
# (~41.5 x 35.5 m, 80 m tall) touches no road, escape-route point, spawn,
# objective, cover or trap; the site nearest the player spawn (but >= 20 m
# away) wins. Any row the footprint covers is skipped at build time ("just
# clear some buildings") EXCEPT the containment kinds and GATE_/START_ rows.
LANDMARK_DIR = BUILDING_DIR + "/Landmark"
LANDMARK_NAME = "SM_RuinedSkyscraper"          # tower 1 (kept: existing logs)
LANDMARK_ASSET = "%s/%s.%s" % (LANDMARK_DIR, LANDMARK_NAME, LANDMARK_NAME)
# Where the second tower's asset lives (import_ruined_skyscraper.py).
LANDMARK2_NAME = "SM_AbandonedSkyscraper"
LANDMARK2_ASSET = "%s/%s.%s" % (LANDMARK_DIR, LANDMARK2_NAME, LANDMARK2_NAME)
# Third landmark: the user's abandoned gas station. Placed BESIDE the escape
# route 25-60 m ahead of the player spawn, fronting a road like a real
# station, UNIFORM scale, per-poly collision so the player can walk in.
# NOTE the scale is uniform, so the 8 m target height also drives the
# footprint: the source mesh measures 1.0 x 0.82 x 0.39 (x, z, height), so
# scale = 800/39 ~ 20.5 -> a ~20.5 x 16.8 m forecourt, 8 m tall. That is why
# the road-proximity limit below is measured centre-to-centreline and is
# generous: the lane itself (plus clearance) is still kept clear.
LANDMARK3_NAME = "SM_AbandonedGasStation"
LANDMARK3_ASSET = "%s/%s.%s" % (LANDMARK_DIR, LANDMARK3_NAME, LANDMARK3_NAME)
LANDMARK3_TARGET_HEIGHT_M = 8.0
# "ahead of the player spawn" window, measured along ESCAPE_ROUTE from the
# spawn polyline start (layout metres of route walked).
LANDMARK3_MIN_AHEAD_M = 25.0
LANDMARK3_MAX_AHEAD_M = 60.0
LANDMARK3_IDEAL_AHEAD_M = 0.5 * (LANDMARK3_MIN_AHEAD_M +
                                 LANDMARK3_MAX_AHEAD_M)
# A real station sits on a forecourt beside a road: the site centre must be
# within this distance of some road CENTERLINE (the lane itself is still kept
# clear by LANDMARK_ROAD_CLEARANCE_M). Sized for the uniform-scale footprint:
# with a ~10 m half extent the centre can never be closer than ~16 m to a
# centreline, so 26 m is "fronting the road" for this mesh.
LANDMARK3_ROAD_NEAR_M = 26.0
# Minimum gap to the two towers' footprints so the station never clips them.
LANDMARK3_TOWER_GAP_M = 4.0
# Which side of the station mesh is the open forecourt side, as a yaw offset
# from local +X (0 = the open side faces the road when yaw points +X at it).
LANDMARK3_OPENING_OFFSET_DEG = 0.0
# Fourth landmark: the user's dilapidated building (imported by
# import_ruined_skyscraper.py as SM_DilapidatedBuilding). ONE mesh, ONE node,
# nearly SQUARE plan: the glTF bounds are min=(-0.406, 0, -0.424)
# max=(0.406, 1.0, 0.424), i.e. a ~0.81 x 0.85 m footprint and 1.0 m tall.
# glTF is metres and Unreal is centimetres, so the importer lands it at
# ~81 x 85 x 100 cm; a UNIFORM scale derived from the measured bounds height
# to a 40 m target therefore puts it on a ~33 x 34 m footprint - exactly ONE
# city block, i.e. between the enterable structures and the two towers.
# It REPLACES the building rows under its footprint (see landmark_site4) -
# the user asked for the new building to stand on top of what is already
# there, so no empty lot is required.
LANDMARK4_NAME = "SM_DilapidatedBuilding"
LANDMARK4_ASSET = "%s/%s.%s" % (LANDMARK_DIR, LANDMARK4_NAME, LANDMARK4_NAME)
LANDMARK4_TARGET_HEIGHT_M = 40.0
# Height ladder (mid-rise), applied only when the full height cannot be
# narrowed into a legal site - same shape as LANDMARK2_HEIGHT_STEPS_M.
LANDMARK4_HEIGHT_STEPS_M = (45.0, 40.0, 35.0)
# Minimum footprint gap (m) to EVERY earlier landmark (tower 1, tower 2, gas
# station) so the fourth landmark never clips another landmark.
LANDMARK4_MIN_GAP_T1_M = 25.0
LANDMARK4_MIN_GAP_T2_M = 25.0
LANDMARK4_MIN_GAP_T3_M = 25.0
# Fifth landmark: the user's corner market (imported by
# import_ruined_skyscraper.py as SM_CornerMarket). Single mesh / single node,
# ~1.0 x 0.77 m footprint and 1.0 m tall in the source (~100 x 77 x 100 cm
# after import). A market hall, not a tower: the height ladder tops out at
# 18 m so the footprint stays ~18 x 14 m - one city block.
LANDMARK5_NAME = "SM_CornerMarket"
LANDMARK5_ASSET = "%s/%s.%s" % (LANDMARK_DIR, LANDMARK5_NAME, LANDMARK5_NAME)
LANDMARK5_TARGET_HEIGHT_M = 15.0
LANDMARK5_HEIGHT_STEPS_M = (18.0, 15.0, 12.0)
# Minimum footprint gap (m) to EVERY earlier landmark (towers 1-2, gas
# station, dilapidated building).
LANDMARK5_MIN_GAP_T1_M = 25.0
LANDMARK5_MIN_GAP_T2_M = 25.0
LANDMARK5_MIN_GAP_T3_M = 25.0
LANDMARK5_MIN_GAP_T4_M = 25.0
# The pool of the USER'S OWN GLB building models that dress the generic
# 'building' rows (landmark_site* placements keep priority). Order is
# irrelevant - the row->mesh pick is a stable hash.
#
# UNIQUE LANDMARKS: the user's rule is "make sure to not and never duplicate
# any existing glb buildings". The four landmark meshes SM_RuinedSkyscraper,
# SM_AbandonedSkyscraper, SM_DilapidatedBuilding and SM_CornerMarket therefore
# appear EXACTLY ONCE in the city - as their landmark placement - and are NOT
# in this pool. Putting them here as well meant scaled-down copies of the same
# distinctive towers stood in 157 filler rows and read as duplicate landmarks.
#
# Only the NON-landmark meshes stay in the pool (SM_CityBlockA, SM_CityTowerB
# and SM_WarehouseRuin, imported from warehouse_lod1.glb by
# import_ruined_skyscraper.py). Repetition of these is intended: modular filler
# repeats while each landmark is a one-off. user_glb_pool_names() below ALSO
# drops any name that is a LANDMARK_TOWERS entry with a warn(), so this pool can
# never duplicate a landmark again even if either list is edited later.
USER_GLB_POOL_NAMES = (
    "SM_CityBlockA", "SM_CityTowerB", "SM_WarehouseRuin",
)
# --- Filler-pool distortion cap (the "melted building" fix) ---------------
# Fitting a mesh to a row box with an UNBOUNDED per-axis scale turns a long or
# tall row into a skewed slab whose roof becomes a long shallow ramp. UE's
# WalkableFloorAngle defaults to ~45 deg, so such a roof is WALKABLE and
# zombies/wolves simply walk up the melted building. The filler path therefore
# caps the per-axis distortion: no axis may differ from the others by more
# than FILLER_MAX_AXIS_DISTORTION (25%). A row that cannot be filled inside
# that ratio keeps a smaller, naturally proportioned building centred in the
# row (an empty lot is preferable to a melted one).
FILLER_MAX_AXIS_DISTORTION = 1.25
# Footprint aspect (long side / short side) above which a row that ALSO needs
# more than the distortion cap is dropped outright instead of squeezed.
FILLER_ASPECT_DROP = 2.2
# Per-row yaw variety: a 90 degree quarter turn (the fit already accounts for
# orientation) plus a small random yaw jitter so identical pool meshes never
# line up exactly.
FILLER_YAW_JITTER_DEG = 8.0
# Existing per-row horizontal scale jitter (+/-15%), applied AFTER the clamp so
# it can never reintroduce a melted shape.
FILLER_XY_JITTER = 0.15
# Target height in metres of tower 1. The Z scale is DERIVED from the measured
# mesh bounds (never from an assumed pivot or unit convention):
#     scale_z = LANDMARK_TARGET_HEIGHT_M * 100 / (bounds_max_z - bounds_min_z)
LANDMARK_TARGET_HEIGHT_M = 80.0
# Horizontal scale: metres of city per CENTIMETRE of source mesh. The imported
# mesh measures 69.2 x 59.2 cm, so 0.60 puts it on a 41.5 x 35.5 m footprint -
# big, but still able to stand in a city block (XY scale 60.0 in UE units).
# The scale is deliberately NOT uniform: one factor cannot make a 1 m source
# mesh both 80 m tall and ~40 m wide.
LANDMARK_HORIZONTAL_M_PER_CM = 0.60
# The landmark towers, in placement order. Each entry:
#   name           asset name under Landmark/
#   asset          full object path
#   height_m       target height
#   scale_xy       fixed horizontal scale (metres of city per mesh cm), or None
#                  to derive a uniform scale from the target height and then
#                  narrow it (see LANDMARK2_XY_NARROW_MAX) only when needed
#   uniform_first  True -> try a UNIFORM scale first (height drives XY too) and
#                  narrow XY (down to LANDMARK2_XY_NARROW_MAX of it) before
#                  giving up; False -> fixed scale_xy
#   min_gap_t1     minimum gap (m) to tower 1's footprint (None for tower 1)
#   prefer_empty   True -> prefer a lot with no Tripo shell row; only remove
#                  rows when no empty lot exists
#   opposite_route True -> must sit on the opposite side of the escape route
#   face_route     True -> turn the wide side (yaw 0/90) towards the route
LANDMARK_TOWERS = (
    {"name": LANDMARK_NAME, "asset": LANDMARK_ASSET, "height_m": 80.0,
     "scale_xy": LANDMARK_HORIZONTAL_M_PER_CM * 100.0, "uniform_first": False,
     "min_gap_t1": None, "prefer_empty": False, "opposite_route": False,
     "face_route": False},
    {"name": LANDMARK2_NAME, "asset": LANDMARK2_ASSET, "height_m": 65.0,
     "scale_xy": None, "uniform_first": True, "min_gap_t1": 70.0,
     "prefer_empty": True, "opposite_route": True, "face_route": True},
    # Station: uniform scale to 8 m, beside the route 25-60 m ahead of the
    # spawn, fronting a road (see landmark_site3).
    {"name": LANDMARK3_NAME, "asset": LANDMARK3_ASSET,
     "height_m": LANDMARK3_TARGET_HEIGHT_M, "scale_xy": None,
     "uniform_first": True, "min_gap_t1": None, "prefer_empty": True,
     "opposite_route": False, "face_route": True},
    # Fourth landmark: the user's dilapidated building. prefer_empty is False
    # ON PURPOSE - the building must REPLACE the rows under its footprint
    # (those rows land in site["removed"] and are skipped at build time),
    # which is the requested "replace existing there".
    {"name": LANDMARK4_NAME, "asset": LANDMARK4_ASSET,
     "height_m": LANDMARK4_TARGET_HEIGHT_M, "scale_xy": None,
     "uniform_first": True, "min_gap_t1": LANDMARK4_MIN_GAP_T1_M,
     "min_gap_t2": LANDMARK4_MIN_GAP_T2_M,
     "min_gap_t3": LANDMARK4_MIN_GAP_T3_M,
     "prefer_empty": False, "opposite_route": False, "face_route": False},
    # Fifth landmark: the user's corner market. Same replace-existing
    # semantics as the dilapidated building (prefer_empty False).
    {"name": LANDMARK5_NAME, "asset": LANDMARK5_ASSET,
     "height_m": LANDMARK5_TARGET_HEIGHT_M, "scale_xy": None,
     "uniform_first": True, "min_gap_t1": LANDMARK5_MIN_GAP_T1_M,
     "min_gap_t2": LANDMARK5_MIN_GAP_T2_M,
     "min_gap_t3": LANDMARK5_MIN_GAP_T3_M,
     "min_gap_t4": LANDMARK5_MIN_GAP_T4_M,
     "prefer_empty": False, "opposite_route": False, "face_route": False},
)


def landmark_mesh_names():
    """Asset names of every LANDMARK_TOWERS mesh (the one-off landmarks)."""
    return set(str(spec["name"]) for spec in LANDMARK_TOWERS)


def user_glb_pool_names():
    """Filler-pool mesh names, with landmarks removed (dedupe-by-construction).

    The landmark meshes must exist EXACTLY ONCE in the city (their landmark
    placement), so a landmark name may never also be a filler mesh. Rather than
    trusting USER_GLB_POOL_NAMES to stay clean, every name that is also a
    LANDMARK_TOWERS entry (or the gas station, which is a landmark too) is
    dropped here with a warning. Called at load time from Meshes().
    """
    landmarks = landmark_mesh_names() | set([LANDMARK3_NAME])
    keep = []
    for name in USER_GLB_POOL_NAMES:
        if name in landmarks:
            warn("user GLB pool: %s is a LANDMARK mesh and is dropped from "
                 "the filler pool (a landmark must exist exactly once, as its "
                 "landmark placement)" % name)
            continue
        keep.append(name)
    return tuple(keep)


# Tower 2: how far the horizontal scale may be narrowed below the uniform
# (height-derived) one before the height is lowered instead. Reused by the
# fourth landmark (landmark_site4), which follows the same uniform-first
# scale ladder.
LANDMARK2_XY_NARROW_MAX = 0.65
# Tower 2 height ladder, applied only when the full height cannot be narrowed
# into a legal site.
LANDMARK2_HEIGHT_STEPS_M = (65.0, 60.0, 55.0, 50.0)
# Report written by import_ruined_skyscraper.py (optional; the bounds are
# always re-measured from the loaded mesh, the report is only logged).
LANDMARK_REPORT = os.path.join(
    unreal.Paths.project_dir(), "Intermediate",
    "ruined_skyscraper_report.json")
# Hard cap on the footprint half-extents (m). If the imported mesh is more
# sprawling than this the landmark is skipped rather than dropped on a street.
LANDMARK_MAX_HALF_EXTENT_M = 40.0
# Clearances (m) around the landmark footprint, per side:
#   roads : lane half-width + this   (no lane gets pinched)
#   route : the MAIN_* polyline plus this (the verified escape route)
#   points: spawns / objectives / covers / traps keep-out
LANDMARK_ROAD_CLEARANCE_M = 1.5
LANDMARK_ROUTE_CLEARANCE_M = 2.0
LANDMARK_POINT_CLEARANCE_M = 2.0
# Other building rows whose footprint is closer than this to the landmark are
# removed (a sub-metre gap would leave a sliver nobody can walk through).
LANDMARK_OVERLAP_MARGIN_M = 1.0

# Interior lurkers WITHOUT touching Hordes.csv.
# validate_layout.py pins Hordes.csv to EXACTLY 7 rows and a total COUNT of 40,
# and that validator is not ours to edit, so interior zombies are produced by
# re-homing existing rows instead of adding new ones: the placed RCHordeMarker
# of each id below moves from its CSV home cell to the centre of an enterable
# building (URCZombieSpawner resolves a CSV row to its marker by HordeId, see
# RCHordeMarker.h, then spawns the row's whole population at the marker). The
# world total therefore stays exactly 40 - a dozen lurkers - and the CSV rows
# still describe the seven infested zones.
#   HORDE_COMMERCIAL (7) + HORDE_SUBWAY (4) = 11 interior lurkers
INTERIOR_HORDE_IDS = ("HORDE_COMMERCIAL", "HORDE_SUBWAY")
# Wander radius inside a building: a 14-18 m footprint cannot use the outdoor
# 18-20 m radius, and every scatter candidate is still nav-projected + capsule
# checked at runtime by ARCZombieCharacter::ValidateSpawnLocation.
INTERIOR_HORDE_WANDER_R = 8.0

# Procedural surface material instances (build_ruined_city_materials.py).
SURF_INST_DIR = "/Game/RuinedCity/Surfaces/Instances"
TINT_INST_DIR = "/Game/RuinedCity/Buildings/Tints"

# Per-actor building tint palette (subtle; multiplied onto the Tripo albedo).
BUILDING_TINT_PALETTE = (
    (1.04, 0.90, 0.80),   # warm brick
    (0.86, 1.02, 1.02),   # teal
    (1.06, 1.00, 0.82),   # mustard
    (0.88, 0.94, 1.06),   # faded blue
    (1.04, 1.02, 0.98),   # white-gray
)


def surf_path(name, kind):
    """Asset path of a generated surface instance (kind: Ground | Wall)."""
    inst = "MI_RC_Surf_%s_%s" % (str(name).capitalize(), kind)
    return "%s/%s.%s" % (SURF_INST_DIR, inst, inst)

# NOTE: LevelPrototyping SM_Cube/SM_Plane are 1 m (100 uu) but their pivot is
# at the MIN CORNER, not the centre: the editor probe measured
#   /Game/LevelPrototyping/Meshes/SM_Cube -> local bounds min(0,0,0) max(100,100,100)
#   /Engine/BasicShapes/Cube            -> local bounds min(-50,-50,-50) max(50,50,50)
# So every placement helper must offset the actor by (bounds centre -> pivot),
# see mesh_local_bounds() / spawn_box(). A scale of 1.0 per meter is still
# correct (the mesh is 100 uu = 1 m across).
METERS_TO_SCALE = 1.0  # 1 m geometry -> scale 1.0 per meter

# Centred-pivot cube used only when a caller explicitly wants an alternative;
# the level keeps the LevelPrototyping meshes + their materials, so the set is
# fixed by the pivot-offset math in spawn_box().
MESH_CUBE_CENTERED = "/Engine/BasicShapes/Cube.Cube"

# Frozen C++ marker classes (stage-1.md). Spawned by name; missing classes log
# a warning and fall back to a labelled StaticMeshActor placeholder (no crash).
CPP_CLASSES = {
    "cover": "/Script/MyProject.RCCoverZone",
    "trap": "/Script/MyProject.RCTrapVolume",
    "objective": "/Script/MyProject.RCObjectiveMarker",
    "horde": "/Script/MyProject.RCHordeMarker",
}

# Art: warm late-afternoon sun over a ruined city (golden light, warm haze).
# NOTE: UE directional lights are PHYSICAL: noon sun ~100k lux, clear sunset
# ~400 lux, so a late-afternoon sun belongs in the low thousands of lux.
# Exposure is LOCKED to a fixed EV100 (UE 5.1+ "extend default luminance
# range": auto_exposure_min/max_brightness ARE EV100 values, not the legacy
# brightness multipliers; 5.1+ defaults would leave exposure unclamped).
ART = {
    "dir_color": (255, 208, 162),   # warm late-afternoon sun
    "dir_intensity": 3000.0,        # lux: late afternoon (sunset ~400, noon ~100k)
    "dir_rotation": (-28.0, -42.0, 0.0),  # low sun, long soft shadows
    "sky_intensity": 0.6,           # real-time sky capture fill, below 1.0
    "fog_color": (198, 176, 152),   # warm afternoon haze (desaturated)
    "fog_density": 0.0015,          # light distant haze, streets stay clear
    "fog_start_distance_cm": 20000.0,  # 200 m: no haze in the near field
    "fog_height_falloff": 0.08,
    "exposure_bias": 0.0,           # EV100 stops of artistic trim
    # Locked exposure for 3000 lux: EV100 = log2(3000 / 2.5) ~ 10.2
    # (late-afternoon reference range 9-11; LOWER EV100 = brighter image).
    "exposure_ev100": 10.2,
    "fire_color": (255, 138, 52),   # warm fire-light point lights
    "fire_intensity": 600.0,        # candela-ish, shadowless
    "cover_ring": (59, 130, 246),   # 0x3b82f6
    "gas": (249, 115, 22),          # 0xf97316
    "electric": (56, 189, 248),     # 0x38bdf8
    "laser": (255, 34, 68),         # 0xff2244
    "wire": (255, 59, 48),          # 0xff3b30
    "exit": (239, 68, 68),          # 0xef4444
}

TRAP_COLORS = {
    "collapse": (160, 160, 170),
    "glass": (125, 211, 252),
    "gas": ART["gas"],
    "electric": ART["electric"],
    "sniper": ART["laser"],
    "tripwire": ART["wire"],
    "crane": (250, 204, 21),
}


# ----------------------------------------------------------------------------
# Small helpers
# ----------------------------------------------------------------------------

def log(msg):
    unreal.log("RC-Gen: " + str(msg))


def warn(msg):
    unreal.log_warning("RC-Gen: " + str(msg))


def err(msg):
    unreal.log_error("RC-Gen: " + str(msg))


def f(row, key, default=""):
    """Tolerant CSV field fetch (missing/blank -> default)."""
    try:
        v = row.get(key, default)
    except AttributeError:
        return default
    if v is None or (isinstance(v, str) and v.strip() == ""):
        return default
    return v


def f_float(row, key, default=0.0):
    try:
        return float(f(row, key, default))
    except (TypeError, ValueError):
        return default


def three_to_ue(x_m, z_m, z_cm=0.0):
    """Frozen mapping: UE_X = three_Z*100 (south+), UE_Y = three_X*100 (east+)."""
    return unreal.Vector(float(z_m) * 100.0, float(x_m) * 100.0, float(z_cm))


def city_center_ue():
    return unreal.Vector(CITY_H_M * 100.0 / 2.0, CITY_W_M * 100.0 / 2.0, 0.0)


def to_color01(rgb):
    return unreal.LinearColor(
        rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0, 1.0)


# ----------------------------------------------------------------------------
# Mesh pivots
# ----------------------------------------------------------------------------
# LevelPrototyping SM_Cube / SM_Plane have their pivot at the MIN CORNER
# (measured: SM_Cube local bounds min(0,0,0) max(100,100,100)). Placing an
# actor at the intended box centre therefore put every box half its size too
# far along +X (UE forward = layout south) and +Y (UE right = layout east) and
# floated its base at half its height. The helpers below return the measured
# local bounds and the pivot->bounds-centre offset, so spawn_box() can put the
# GEOMETRY where the layout says instead of putting the PIVOT there.
#
# Results are cached per mesh path: the probe is cheap but a rebuild spawns
# several hundred boxes.

_MESH_BOUNDS_CACHE = {}


def mesh_local_bounds(mesh):
    """Measured local-space AABB of a StaticMesh: (min3, max3) in cm.

    Returns None when the mesh is missing or does not expose get_bounds().
    Falls back to get_bounding_box() (the editor's local box including bounds
    extension) when get_bounds() is unavailable.
    """
    if mesh is None:
        return None
    key = None
    try:
        key = mesh.get_path_name()
    except Exception:
        key = None
    if key is not None and key in _MESH_BOUNDS_CACHE:
        return _MESH_BOUNDS_CACHE[key]
    bounds = None
    try:
        bb = mesh.get_bounds()
        o, e = bb.origin, bb.box_extent
        bounds = ((float(o.x) - float(e.x), float(o.y) - float(e.y),
                   float(o.z) - float(e.z)),
                  (float(o.x) + float(e.x), float(o.y) + float(e.y),
                   float(o.z) + float(e.z)))
    except Exception:
        bounds = None
    if bounds is None:
        try:
            box = mesh.get_bounding_box()
            mn, mx = box.min, box.max
            bounds = ((float(mn.x), float(mn.y), float(mn.z)),
                      (float(mx.x), float(mx.y), float(mx.z)))
        except Exception as exc:
            warn("mesh_local_bounds(%s) unavailable: %s" % (mesh, exc))
            bounds = None
    if key is not None:
        _MESH_BOUNDS_CACHE[key] = bounds
    return bounds


def mesh_bounds_center_local(mesh):
    """Local-space centre of the mesh AABB in cm, or (0,0,0) when unknown."""
    b = mesh_local_bounds(mesh)
    if b is None:
        return (0.0, 0.0, 0.0)
    mn, mx = b
    return ((mn[0] + mx[0]) / 2.0, (mn[1] + mx[1]) / 2.0,
            (mn[2] + mx[2]) / 2.0)


def actor_pivot_offset(mesh, scale3, yaw_deg=0.0):
    """World-space offset from an actor's pivot to its geometry AABB centre.

    A StaticMeshComponent scales and then rotates its local geometry about the
    actor pivot, so the offset from the pivot to the centre of the visible
    geometry is R_yaw * (center_local * scale). Subtracting this from the
    desired geometry centre yields the actor location.
    Returns (ox, oy, oz) in cm.
    """
    cx, cy, cz = mesh_bounds_center_local(mesh)
    sx, sy, sz = float(scale3[0]), float(scale3[1]), float(scale3[2])
    ox, oy = yaw_rotate(float(yaw_deg), cx * sx, cy * sy)
    return (ox, oy, cz * sz)


def locate_actor_for_center(center_loc, mesh, scale3, yaw_deg=0.0):
    """Actor location that lands the mesh's geometry box centre on center_loc."""
    ox, oy, oz = actor_pivot_offset(mesh, scale3, yaw_deg)
    return unreal.Vector(float(center_loc.x) - ox,
                         float(center_loc.y) - oy,
                         float(center_loc.z) - oz)


# ----------------------------------------------------------------------------
# Subsystems (UE 5.9: EditorActorSubsystem / LevelEditorSubsystem)
# ----------------------------------------------------------------------------

def get_subsystems():
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    return actor_sub, level_sub


def spawn_actor(actor_sub, cls, location, rotation=None, label=None):
    """Spawn via EditorActorSubsystem with legacy EditorLevelLibrary fallback."""
    rot = rotation or unreal.Rotator(0.0, 0.0, 0.0)
    actor = None
    try:
        actor = actor_sub.spawn_actor_from_class(cls, location, rot)
    except Exception:
        pass
    if actor is None:  # legacy fallback (pre-5.7 style API)
        try:
            actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
                cls, location, rot)
        except Exception:
            pass
    if actor is None:
        raise RuntimeError("spawn failed for %s at %s" % (cls, location))
    try:
        actor.set_folder_path(GEN_FOLDER)
    except Exception:
        pass
    try:
        actor.tags.append(TAG_GENERATED)
    except Exception:
        pass
    if label:
        try:
            actor.set_actor_label(label)
        except Exception:
            pass
    return actor


def load_class_by_name(path):
    """Load a (possibly not-yet-compiled) game class by name; None if missing."""
    for loader in (
        lambda: unreal.load_class(None, path),
        lambda: unreal.load_object(None, path),
    ):
        try:
            cls = loader()
        except Exception:
            cls = None
        if cls is not None:
            return cls
    return None


def load_asset(path):
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            warn("missing asset: %s" % path)
            return None
        return unreal.EditorAssetLibrary.load_asset(path)
    except Exception as exc:
        warn("load_asset %s failed: %s" % (path, exc))
        return None


def surf(meshes, key, fallback=None):
    """Surface instance by '<texture>_<ground|wall>' key (or fallback)."""
    mats = getattr(meshes, "surfaces", None) or {}
    m = mats.get(key)
    return m if m is not None else fallback


def load_asset_quiet(path):
    """load_asset without the missing-asset warning (optional asset scans)."""
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            return None
        return unreal.EditorAssetLibrary.load_asset(path)
    except Exception:
        return None


def mesh_triangle_count(mesh):
    """LOD0 triangle count of a StaticMesh, or None when unavailable."""
    try:
        return int(mesh.get_num_triangles(0))
    except Exception:
        return None


def enterable_collision_ok(mesh):
    """True when the mesh collides as its own render triangles (per-poly).

    An enterable building MUST be CTF_USE_COMPLEX_AS_SIMPLE: with simple-as-
    complex (or a generated hull) the doorway openings are sealed and the
    interior is unreachable. Unknown is treated as not-ok so a mesh whose flag
    cannot be read never silently replaces a solid box with an unenterable one.
    """
    want = None
    for cand in ("CTF_USE_COMPLEX_AS_SIMPLE",):
        try:
            want = getattr(unreal.CollisionTraceFlag, cand)
        except Exception:
            want = None
    got = None
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if sub is not None:
            got = sub.get_collision_complexity(mesh)
    except Exception:
        got = None
    if got is None:
        try:
            got = mesh.get_editor_property("collision_complexity")
        except Exception:
            got = None
    if got is None:
        try:
            setup = mesh.get_editor_property("body_setup")
            got = setup.get_editor_property("collision_trace_flag")
        except Exception:
            got = None
    if got is None:
        return False
    if want is not None:
        return got == want
    return "COMPLEX_AS_SIMPLE" in str(got).upper()


def mesh_complex_as_simple(mesh):
    """True when the mesh collides as its own render triangles (per-poly).

    Same read order the import scripts verify with, and a NAME check on the
    flag: `get_collision_complexity()` may hand back an int on some builds, and
    a strict enum comparison would then reject a perfectly good mesh (that is
    what silently blocked the landmark on the first run).
    """
    got = None
    setup = None
    try:
        setup = mesh.get_editor_property("body_setup")
    except Exception:
        setup = None
    if setup is not None:
        try:
            got = setup.get_editor_property("collision_trace_flag")
        except Exception:
            got = None
    if got is None:
        try:
            sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
            if sub is not None:
                got = sub.get_collision_complexity(mesh)
        except Exception:
            got = None
    if got is None:
        for prop in ("collision_trace_flag", "collision_complexity"):
            try:
                got = mesh.get_editor_property(prop)
                break
            except Exception:
                continue
    if got is None:
        return False
    name = str(getattr(got, "name", None) or got).upper()
    return "COMPLEX_AS_SIMPLE" in name


def load_enterable_report():
    """Import measurement report (may be absent; {} then)."""
    try:
        if not os.path.isfile(ENTERABLE_REPORT):
            return {}
        with open(ENTERABLE_REPORT, "r", encoding="utf-8") as fh:
            return json.load(fh)
    except Exception as exc:
        warn("enterable report unreadable (%s); using live mesh bounds"
             % exc)
        return {}


def wall_surface_key(kind, wid, district):
    """Pick a wall surface instance key from a Walls.csv row."""
    k = str(kind or "").strip().lower()
    w = str(wid or "").upper()
    if k in ("boxcar", "barrier", "pillar", "cylinder", "tank"):
        return "rust_wall"
    if k in ("ruin", "rubble", "chamfer"):
        return "concrete_gray_wall"
    if k == "blastdoor":
        return "rust_wall"
    if k in ("perimeter", "fence", "bunker", "overhead"):
        return "concrete_warm_wall" if w.startswith(("GATE", "START")) \
            else "concrete_gray_wall"
    if w.startswith("STADIUM_RING"):
        return "concrete_gray_wall"
    if w.startswith("SUB_"):
        return "concrete_teal_wall"
    if k == "building":
        # only reached for cube-fallback buildings
        return "brick_wall"
    d = str(district or "").strip().upper()
    if d.startswith("E") or d.startswith("F"):
        return "brick_wall"
    return "concrete_warm_wall" if (d in ("C1", "C4", "B4", "A4")) \
        else "concrete_gray_wall"


def make_building_tint_instance(meshes, mesh_name, tint_index):
    """Create/caches MI_RC_Tint_<Mesh>_<i> from the per-mesh Tripo instance.

    The imported MI_RC_<Mesh> (import_ruined_buildings.py) has a BaseColorTex
    and a Tint vector parameter (parent M_RC_TripoPBR). Cloning it per palette
    colour and overriding 'Tint' gives each building actor its own hue without
    touching the shared asset.
    """
    key = (mesh_name, tint_index)
    cache = getattr(meshes, "tint_cache", {})
    if key in cache:
        return cache[key]
    src_path = "%s/%s/MI_RC_%s.MI_RC_%s" % (
        BUILDING_DIR, mesh_name, mesh_name, mesh_name)
    src = load_asset(src_path)
    if src is None:
        # No per-mesh Tripo instance (import not re-run yet): the building
        # keeps whatever the mesh already uses.
        cache[key] = None
        meshes.tint_cache = cache
        return None
    palette = BUILDING_TINT_PALETTE
    tint = palette[tint_index % len(palette)]
    inst_name = "MI_RC_Tint_%s_%d" % (mesh_name, tint_index)
    inst_path = "%s/%s.%s" % (TINT_INST_DIR, inst_name, inst_name)
    try:
        unreal.EditorAssetLibrary.make_directory(TINT_INST_DIR)
        if unreal.EditorAssetLibrary.does_asset_exist(inst_path):
            mi = load_asset(inst_path)
        else:
            tools = unreal.AssetToolsHelpers.get_asset_tools()
            mi = tools.create_asset(
                inst_name, TINT_INST_DIR, unreal.MaterialInstanceConstant,
                unreal.MaterialInstanceConstantFactoryNew())
            if mi is not None:
                unreal.MaterialEditingLibrary.set_material_instance_parent(
                    mi, src)
        if mi is None:
            cache[key] = None
            return None
        mel = unreal.MaterialEditingLibrary
        try:
            mel.set_material_instance_vector_parameter_value(
                mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        except Exception as exc:
            warn("tint param %s failed: %s" % (inst_name, exc))
        try:
            mel.update_material_instance(mi)
        except Exception:
            pass
        try:
            unreal.EditorAssetLibrary.save_asset(inst_path.split(".")[0])
        except Exception:
            pass
    except Exception as exc:
        warn("tint instance %s failed: %s" % (inst_name, exc))
        cache[key] = None
        meshes.tint_cache = cache
        return None
    cache[key] = mi
    meshes.tint_cache = cache
    return mi


# ----------------------------------------------------------------------------
# CSV loading
# ----------------------------------------------------------------------------

def read_csv(name):
    path = os.path.join(LAYOUT_DIR, name)
    rows = []
    try:
        with open(path, "r", newline="", encoding="utf-8-sig") as fh:
            rows = list(csv.DictReader(fh))
    except FileNotFoundError:
        warn("layout CSV not found: %s (skipping section)" % path)
    except Exception as exc:
        err("failed reading %s: %s" % (path, exc))
    # Drop fully-blank rows (trailing newline artefacts).
    rows = [r for r in rows
            if any((v or "").strip() for v in r.values() if v is not None)]
    return rows


def load_layout():
    layout = {
        "districts": read_csv("districts.csv"),
        "walls": read_csv("walls.csv"),
        "roads": read_csv("roads.csv"),
        "covers": read_csv("covers.csv"),
        "spawns": read_csv("spawns.csv"),
        "traps": read_csv("traps.csv"),
        "objectives": read_csv("objectives.csv"),
        "hordes": read_csv("hordes.csv"),
        "balance": read_csv("balance.csv"),
    }
    return _normalize(layout)


def _num(v, default=0.0):
    try:
        s = str(v).strip() if v is not None else ""
        return float(s) if s != "" else default
    except (TypeError, ValueError):
        return default


def _normalize(layout):
    """Map layout-agent columns (Schema.md) to builder field names."""
    for d in layout["districts"]:
        d["center_x_m"] = _num(d.get("center_x"), CITY_W_M / 2.0)
        d["center_z_m"] = _num(d.get("center_z"), CITY_H_M / 2.0)
    for w in layout["walls"]:
        w["x_m"] = _num(w.get("cx"), CITY_W_M / 2.0)
        w["z_m"] = _num(w.get("cz"), CITY_H_M / 2.0)
        w["size_x_m"] = _num(w.get("sx"), 4.0)
        w["size_z_m"] = _num(w.get("sz"), 4.0)
        w["height_m"] = _num(w.get("h"), 3.0)
    for r in layout["roads"]:
        axis = str(r.get("axis", "V")).strip().upper()
        c = _num(r.get("center_c"), 0.0)
        wdt = _num(r.get("width"), 7.6)
        fc = _num(r.get("from_c"), 0.0)
        tc = _num(r.get("to_c"), 0.0)
        # Reference-layout rows may carry an exact center/length plus yaw for
        # diagonal or curved routes. Prefer those over the axis-endpoint form.
        has_direct = any(str(r.get(k, "")).strip() != ""
                         for k in ("cx", "cz", "length"))
        if has_direct:
            r["x_m"] = _num(r.get("cx"), (fc + tc) / 2.0)
            r["z_m"] = _num(r.get("cz"), c)
            r["size_x_m"] = _num(r.get("length"), max(tc - fc, wdt))
            r["size_z_m"] = wdt
        elif axis == "H":
            r["x_m"], r["z_m"] = (fc + tc) / 2.0, c
            r["size_x_m"], r["size_z_m"] = (tc - fc), wdt
        else:
            r["x_m"], r["z_m"] = c, (fc + tc) / 2.0
            r["size_x_m"], r["size_z_m"] = wdt, (tc - fc)
    for c in layout["covers"]:
        c["x_m"] = _num(c.get("cx"), CITY_W_M / 2.0)
        c["z_m"] = _num(c.get("cz"), CITY_H_M / 2.0)
        c["radius_m"] = _num(c.get("r"), 3.0)
    for s in layout["spawns"]:
        s["kind"] = str(s.get("role", "player")).strip().lower()
        s["x_m"] = _num(s.get("cx"), 180.0)
        s["z_m"] = _num(s.get("cz"), 222.0)
    for t in layout["traps"]:
        t["x_m"] = _num(t.get("cx"), CITY_W_M / 2.0)
        t["z_m"] = _num(t.get("cz"), CITY_H_M / 2.0)
        t["radius_m"] = _num(t.get("r"), 3.0)
    for o in layout["objectives"]:
        o["x_m"] = _num(o.get("cx"), CITY_W_M / 2.0)
        o["z_m"] = _num(o.get("cz"), CITY_H_M / 2.0)
    for hb in layout["hordes"]:
        hb["x_m"] = _num(hb.get("home_cx"), CITY_W_M / 2.0)
        hb["z_m"] = _num(hb.get("home_cz"), CITY_H_M / 2.0)
        hb["radius_m"] = _num(hb.get("wander_r"), 10.0)
    return layout


# ----------------------------------------------------------------------------
# Level setup
# ----------------------------------------------------------------------------

def get_or_create_level(level_sub):
    """Open MAP_PACKAGE if it exists, else create it; returns True on success."""
    exists = False
    try:
        exists = unreal.EditorAssetLibrary.does_asset_exist(
            MAP_PACKAGE + ".Lvl_RuinedCity")
    except Exception:
        pass
    if not exists:
        try:
            exists = unreal.EditorAssetLibrary.does_asset_exist(MAP_PACKAGE)
        except Exception:
            pass
    try:
        if exists:
            log("opening existing level %s" % MAP_PACKAGE)
            if not level_sub.load_level(MAP_PACKAGE):
                # Legacy fallback.
                unreal.EditorLevelLibrary.load_level(MAP_PACKAGE)
        else:
            log("creating new level %s" % MAP_PACKAGE)
            try:
                ok = level_sub.new_level(MAP_PACKAGE)
            except TypeError:
                ok = level_sub.new_level_from_template(
                    MAP_PACKAGE, "/Engine/Maps/Templates/Basic.Basic")
            if not ok:
                unreal.EditorLevelLibrary.new_level(MAP_PACKAGE)
    except Exception as exc:
        err("level setup failed: %s\n%s" % (exc, traceback.format_exc()))
        return False
    return True


def clear_generated(actor_sub):
    """Delete previous RC_Gen output for idempotent rebuilds."""
    removed = 0
    try:
        actors = actor_sub.get_all_level_actors()
    except Exception:
        try:
            actors = unreal.EditorLevelLibrary.get_all_level_actors()
        except Exception:
            warn("cannot enumerate level actors; skipping clear pass")
            return 0
    for a in actors:
        try:
            tags = list(a.tags)
            folder = a.get_folder_path()
        except Exception:
            continue
        if TAG_GENERATED in tags or str(folder).startswith(GEN_FOLDER):
            try:
                actor_sub.destroy_actor(a)
                removed += 1
            except Exception:
                try:
                    unreal.EditorLevelLibrary.destroy_actor(a)
                    removed += 1
                except Exception:
                    warn("could not delete stale actor %s" % a)
    log("cleared %d stale generated actors" % removed)
    return removed


# ----------------------------------------------------------------------------
# Builders
# ----------------------------------------------------------------------------

class Meshes(object):
    def __init__(self):
        self.cube = load_asset(MESH_CUBE)
        self.plane = load_asset(MESH_PLANE)
        self.cylinder = load_asset(MESH_CYLINDER)
        self.ramp = load_asset(MESH_RAMP)
        self.chamfer = load_asset(MESH_CHAMFER)
        self.ground_mat = load_asset(MAT_GROUND)
        self.grey_mat = load_asset(MAT_GREY)
        self.grey2_mat = load_asset(MAT_GREY2)
        # Procedural surface instances; any that are missing fall back to the
        # prototype grid material (logged once).
        self.surfaces = {}
        for sname, kind in (
                ("asphalt", "Ground"), ("dirt", "Ground"), ("grass", "Ground"),
                ("paving", "Ground"), ("water", "Ground"),
                ("brick", "Wall"), ("rust", "Wall"),
                ("concrete_gray", "Wall"), ("concrete_warm", "Wall"),
                ("concrete_teal", "Wall")):
            mat = load_asset(surf_path(sname, kind))
            if mat is not None:
                self.surfaces["%s_%s" % (sname, kind.lower())] = mat
        if self.surfaces:
            log("surface materials loaded: %d" % len(self.surfaces))
        else:
            warn("no RC surface materials found under %s; run "
                 "Content/Python/build_ruined_city_materials.py" % SURF_INST_DIR)
        # Building tint instances cloned from the imported per-mesh
        # MaterialInstanceConstant (see make_building_tint_instance).
        self.tint_cache = {}
        self.props = {}
        for name in PROP_MESHES:
            mesh = load_asset("%s/SM_RC_%s.SM_RC_%s" % (PROPS_DIR, name, name))
            if mesh is None:
                continue
            info = building_bounds(mesh)
            if info is None:
                continue
            info["mesh"] = mesh
            self.props[name] = info
        if self.props:
            log("prop meshes available: %s" % ", ".join(sorted(self.props)))
        else:
            warn("no imported prop meshes found under %s; decoration will "
                 "use prototype shapes" % PROPS_DIR)
        self.buildings = {}
        for name in BUILDING_MESHES:
            mesh = load_asset("%s/SM_RC_%s.SM_RC_%s" % (
                BUILDING_DIR, name, name))
            if mesh is None:
                continue
            info = building_bounds(mesh)
            if info is None:
                continue
            info["mesh"] = mesh
            self.buildings[name] = info
        if self.buildings:
            log("building meshes available: %s"
                % ", ".join(sorted(self.buildings)))
        else:
            warn("no imported building meshes found under %s; buildings fall "
                 "back to greybox cubes" % BUILDING_DIR)
        # Hollow-shell check that must stay true for the enterable set: a
        # structure is only usable when its own per-poly collision is on, so
        # check the asset flag at load time and drop any mesh that is not
        # complex-as-simple (an un-flagged mesh would collide as a box and seal
        # its own doorways).
        self.enterables = {}
        report = load_enterable_report()
        for index in range(1, ENTERABLE_COUNT + 1):
            name = "%s%d" % (ENTERABLE_PREFIX, index)
            mesh = load_asset_quiet("%s/%s.%s" % (ENTERABLE_DIR, name, name))
            if mesh is None:
                continue
            info = enterable_bounds(mesh)
            if info is None:
                continue
            info["name"] = name
            info["report"] = (report.get("structures", {}) or {}).get(name)
            info["triangles"] = mesh_triangle_count(mesh)
            if not enterable_collision_ok(mesh):
                warn("%s has no complex-as-simple collision; not used as an "
                     "enterable structure (re-run "
                     "Content/Python/import_enterable_buildings.py)" % name)
                continue
            self.enterables[name] = info
        # LANDMARKS: the user's two BIG skyscrapers
        # (import_ruined_skyscraper.py imports both). Optional: when an asset
        # is missing (or has no per-poly collision) that tower is simply not
        # placed and every other row keeps the ordinary treatment.
        self.landmark = None            # tower 1 (kept: existing code reads it)
        self.landmark2 = None           # tower 2
        self.landmark3 = None           # abandoned gas station
        self.landmark4 = None           # dilapidated building (4th landmark)
        self.landmark5 = None           # corner market (5th landmark)
        for attr, spec in (("landmark", LANDMARK_TOWERS[0]),
                           ("landmark2", LANDMARK_TOWERS[1]),
                           ("landmark3", LANDMARK_TOWERS[2]),
                           ("landmark4", LANDMARK_TOWERS[3]),
                           ("landmark5", LANDMARK_TOWERS[4])):
            lm_mesh = load_asset_quiet(spec["asset"])
            if lm_mesh is None:
                warn("landmark mesh %s missing; that tower is skipped (run "
                     "Content/Python/import_ruined_skyscraper.py)"
                     % spec["asset"])
                continue
            info = enterable_bounds(lm_mesh)
            if info is None or not mesh_complex_as_simple(lm_mesh):
                warn("%s has no complex-as-simple collision or no bounds; it "
                     "is NOT used as a landmark (re-run "
                     "Content/Python/import_ruined_skyscraper.py)"
                     % spec["asset"])
                continue
            info["mesh"] = lm_mesh
            info["name"] = spec["name"]
            info["triangles"] = mesh_triangle_count(lm_mesh)
            # spawn_building_mesh wants the bounds CENTRE as "origin"; the
            # enterable_bounds dict only carries min/max/size.
            info["origin"] = tuple((info["min"][i] + info["max"][i]) / 2.0
                                   for i in range(3))
            setattr(self, attr, info)
            log("landmark mesh available: %s (%.1f x %.1f x %.1f m, %s tris)"
                % (spec["asset"], info["size"][0] / 100.0,
                   info["size"][1] / 100.0, info["size"][2] / 100.0,
                   info["triangles"]))
        # USER-GLB POOL: the generic 'building' rows are dressed from the
        # user's own NON-LANDMARK GLB models (SM_CityBlockA, SM_CityTowerB,
        # SM_WarehouseRuin) - no Tripo shells, no CC0 enterable structures, no
        # greybox. The five landmark meshes are EXCLUDED BY CONSTRUCTION (their
        # assets are placed exactly once each, by their landmark site);
        # user_glb_pool_names() drops any landmark name that ever reappears in
        # USER_GLB_POOL_NAMES, with a warning.
        self.user_glb_pool = {}
        for pname in user_glb_pool_names():
            pm = load_asset_quiet("%s/%s.%s" % (LANDMARK_DIR, pname, pname))
            if pm is None:
                warn("user GLB pool mesh %s missing; it is skipped" % pname)
                continue
            pinfo = enterable_bounds(pm)
            if pinfo is None or not mesh_complex_as_simple(pm):
                warn("%s has no usable bounds/collision; skipped from the "
                     "user GLB pool" % pname)
                continue
            pinfo["mesh"] = pm
            pinfo["name"] = pname
            pinfo["origin"] = tuple((pinfo["min"][i] + pinfo["max"][i]) / 2.0
                                    for i in range(3))
            pinfo["triangles"] = mesh_triangle_count(pm)
            self.user_glb_pool[pname] = pinfo
        if self.user_glb_pool:
            log("user GLB building pool: %s"
                % ", ".join(sorted(self.user_glb_pool)))
        else:
            warn("user GLB pool is EMPTY; building rows keep the old "
                 "shell/enterable/box treatment")
        if self.enterables:
            log("enterable structures available: %s"
                % ", ".join(sorted(self.enterables)))
        else:
            warn("no enterable structures found under %s; every building row "
                 "stays a Tripo shell or a solid box (run "
                 "Content/Python/import_enterable_buildings.py)"
                 % ENTERABLE_DIR)
        if self.cube is None or self.plane is None:
            raise RuntimeError(
                "LevelPrototyping core meshes missing; aborting generation.")


def building_bounds(mesh):
    """Local bounding box of an imported building mesh in cm.

    Returns {"origin": (x, y, z), "size": (sx, sy, sz)} in the mesh's own
    frame (UE X forward, Y right, Z up), or None when unavailable.
    """
    try:
        bb = mesh.get_bounds()
        o = bb.origin
        e = bb.box_extent
        size = (max(float(e.x) * 2.0, 1.0), max(float(e.y) * 2.0, 1.0),
                max(float(e.z) * 2.0, 1.0))
        return {"origin": (float(o.x), float(o.y), float(o.z)), "size": size}
    except Exception as exc:
        warn("building bounds unavailable: %s" % exc)
        return None


def enterable_bounds(mesh):
    """Local AABB of an enterable structure mesh in cm: min, max, size.

    The min corner matters (not just the size): an enterable structure is
    placed so its GEOMETRY bottom sits on the ground and its footprint is
    centred on the row centre, so the mesh's own pivot can be anywhere.
    Returns None when the mesh does not expose bounds.
    """
    b = mesh_local_bounds(mesh)
    if b is None:
        return None
    mn, mx = b
    size = (max(mx[0] - mn[0], 1.0), max(mx[1] - mn[1], 1.0),
            max(mx[2] - mn[2], 1.0))
    return {"min": mn, "max": mx, "size": size, "mesh": mesh}


# ----------------------------------------------------------------------------
# Enterable structures: footprint fit + facing
# ----------------------------------------------------------------------------

def _closest_point_on_segments(px, pz, segs):
    """Nearest point on a list of road centerline segments (layout metres)."""
    best = None
    for seg in segs:
        vx, vz = px - seg["cx"], pz - seg["cz"]
        t = vx * seg["dx"] + vz * seg["dz"]
        half = seg["length"] / 2.0
        t = max(-half, min(half, t))
        qx = seg["cx"] + seg["dx"] * t
        qz = seg["cz"] + seg["dz"] * t
        d = math.hypot(px - qx, pz - qz)
        if best is None or d < best[0]:
            best = (d, qx, qz, seg)
    return best


def enterable_fit(info, sx, sz, h, yaw_deg, rot_deg=0.0):
    """Uniform fit of one structure into a row footprint at a given yaw.

    Returns {"scale": s, "ext_x": m, "ext_y": m, "height": m} or None.
    sx/sz/h are the row footprint (layout metres); yaw_deg is the structure's
    yaw (must be a multiple of 90 deg); rot_deg is the row's own rotation.

    The structure is placed AXIS-ALIGNED while the row box may be rotated, so
    the fit is checked against the rotated row volume rather than its AABB:

        h_east *|cos a| + h_south*|sin a| <= sx/2 - margin
        h_east *|sin a| + h_south*|cos a| <= sz/2 - margin

    (h_east/h_south = half extents along layout x / layout z). That keeps the
    new geometry strictly INSIDE the row volume the layout declared, so no
    route clearance or neighbouring footprint changes.
    """
    fmn, fmx = info["min"], info["max"]
    ue_x = (fmx[0] - fmn[0]) / 100.0   # UE X extent at yaw 0 = layout z (south)
    ue_y = (fmx[1] - fmn[1]) / 100.0   # UE Y extent at yaw 0 = layout x (east)
    hh = (fmx[2] - fmn[2]) / 100.0
    if ue_x <= 0.0 or ue_y <= 0.0 or hh <= 0.0:
        return None
    if int(round(float(yaw_deg))) % 180 != 0:
        ue_x, ue_y = ue_y, ue_x        # 90/270 swap the footprint axes
    e_east, e_south = ue_y, ue_x
    a = math.radians(float(rot_deg or 0.0))
    ca, sa = abs(math.cos(a)), abs(math.sin(a))
    room_x = sx - 2.0 * ENTERABLE_MARGIN_M   # along the row's own sx axis
    room_z = sz - 2.0 * ENTERABLE_MARGIN_M   # along the row's own sz axis
    if room_x <= 0.0 or room_z <= 0.0:
        return None
    # Extent of the axis-aligned structure projected onto the row's own axes.
    span_along_x = e_east * ca + e_south * sa
    span_along_z = e_east * sa + e_south * ca
    if span_along_x <= 0.0 or span_along_z <= 0.0:
        return None
    s = min(room_x / span_along_x, room_z / span_along_z)
    if s < ENTERABLE_MIN_SCALE:
        return None                   # would need shrinking: not allowed
    s = min(s, ENTERABLE_MAX_SCALE)
    # Height gate: never shrink, never overshoot the row silhouette (+1 m), and
    # never drop a tall row into a stump.
    if hh * s > h + ENTERABLE_HEIGHT_SLACK_M:
        s = (h + ENTERABLE_HEIGHT_SLACK_M) / hh
    if s < ENTERABLE_MIN_SCALE:
        return None
    if hh * s < h * ENTERABLE_MIN_HEIGHT_FRACTION:
        return None
    return {"scale": s, "ext_x": e_south * s, "ext_y": e_east * s,
            "height": hh * s}


def enterable_yaw_candidates():
    """Yaw options tried for a structure (90 degree steps only)."""
    return (0.0, 90.0, 180.0, 270.0)


# Which side of each structure carries the largest ground-floor opening, as a
# yaw offset from local +X (0 = the opening faces local +X). The pack ships no
# per-structure metadata, so the default assumes the opening is on +X; after the
# first capture the lead can flip any structure here (90/180/270) without
# touching the placement code, and the yaw picker will turn that side to the
# street instead.
ENTERABLE_OPENING_OFFSET_DEG = {}


def _yaw_toward(px, pz, qx, qz):
    """Yaw (deg, 0/90/180/270) pointing the structure's local +X at (qx, qz).

    Layout -> UE: UE_X = layout z, UE_Y = layout x, so the UE direction to the
    target is (qz - pz, qx - px). Local +X at yaw t points along
    (cos t, sin t) in UE XY.
    """
    dx = float(qz) - float(pz)
    dy = float(qx) - float(px)
    if abs(dx) < 1e-9 and abs(dy) < 1e-9:
        return 0.0
    ang = math.degrees(math.atan2(dy, dx))
    return (round(ang / 90.0) * 90.0) % 360.0


def plan_enterables(meshes, walls, roads):
    """Decide which 'building' rows become enterable structures.

    Returns {row_id: {"name", "info", "yaw_deg", "scale", "entry"}}.
    Priority: rows nearest the MAIN_* escape route first, then rows that front
    other streets. City-edge rows and the river-gate towers are excluded (they
    are the skyline backdrop and stay solid boxes). Facing: of the four 90 deg
    yaws the generator picks the one that points the structure's opening side
    (local +X) at the nearest road, so ground-floor openings face street space.
    """
    avail = getattr(meshes, "enterables", None) or {}
    if not avail:
        return {}
    segs = _road_geometry(roads or [])
    if not segs:
        return {}
    mains = [s for s in segs if s["main"]]

    ranked = []
    for i, w in enumerate(walls):
        kind = str(f(w, "kind", "")).strip().lower()
        if kind != "building":
            continue
        wid = str(f(w, "id", "wall_%d" % i)).strip()
        x = f_float(w, "x_m", CITY_W_M / 2.0)
        z = f_float(w, "z_m", CITY_H_M / 2.0)
        sx = f_float(w, "size_x_m", 4.0)
        sz = f_float(w, "size_z_m", 4.0)
        h = f_float(w, "height_m", 3.0)
        ymin = f_float(w, "ymin", 0.0)
        if wall_is_solid_box(wid, x, z, sx, sz):
            continue                      # skyline box / gate tower stays solid
        if ymin > 0.5:
            continue                      # no ground floor to walk into
        if h < 6.0 or h > 20.0:
            continue                      # too low to enter / tower backdrop
        near = _closest_point_on_segments(x, z, segs)
        if near is None:
            continue
        d_any, qx, qz, seg = near
        # The row must actually front a street, or its doorways would open into
        # a sealed gap between blocks.
        edge_gap = d_any - max(sx, sz) / 2.0
        if edge_gap > 14.0:
            continue
        if mains:
            d_main = _closest_point_on_segments(x, z, mains)[0]
        else:
            d_main = d_any
        ranked.append({
            "id": wid, "x": x, "z": z, "sx": sx, "sz": sz, "h": h,
            "rot": f_float(w, "rot_deg", 0.0),
            "district": str(f(w, "district", "")).strip(),
            "d_main": d_main, "d_any": d_any, "qx": qx, "qz": qz,
            "road": seg["id"],
        })
    # Route first, then street-fronting, then a stable id order for determinism.
    ranked.sort(key=lambda r: (round(r["d_main"], 3), round(r["d_any"], 3),
                               r["id"]))

    names = sorted(avail.keys())
    used = {}
    picked = {}
    last_name = None
    for row in ranked:
        if len(picked) >= ENTERABLE_MAX_ROWS:
            break
        best = None
        # Yaw of the structure that would point its opening side at the road.
        want = _yaw_toward(row["x"], row["z"], row["qx"], row["qz"])
        for name in names:
            info = avail[name]
            off = float(ENTERABLE_OPENING_OFFSET_DEG.get(name, 0.0))
            for yaw in enterable_yaw_candidates():
                fit = enterable_fit(info, row["sx"], row["sz"], row["h"], yaw,
                                    row["rot"])
                if fit is None:
                    continue
                # Prefer the yaw that points the opening at the nearest road,
                # then no back-to-back repeat, then the least-used structure,
                # then the largest fill (best use of the footprint).
                opened = (yaw + off) % 360.0
                facing = 0 if abs(((opened - want + 180.0) % 360.0)
                                  - 180.0) < 1.0 else 1
                repeat = 1 if name == last_name else 0
                key = (facing, repeat, used.get(name, 0), -fit["scale"], name)
                if best is None or key < best[0]:
                    best = (key, name, yaw, fit)
        if best is None:
            continue
        _key, name, yaw, fit = best
        picked[row["id"]] = {"name": name, "info": avail[name],
                             "yaw_deg": yaw, "scale": fit["scale"],
                             "entry": row, "fit": fit}
        used[name] = used.get(name, 0) + 1
        last_name = name
    if picked:
        log("enterable plan: %d rows -> %s"
            % (len(picked), ", ".join(
                "%s=%s@%.0f s=%.2f d_main=%.1f"
                % (k, picked[k]["name"], picked[k]["yaw_deg"],
                   picked[k]["scale"], picked[k]["entry"]["d_main"])
                for k in sorted(picked))))
    return picked


def spawn_enterable_mesh(actor_sub, label, x_m, z_m, yaw_deg, scale, info,
                         subfolder="Buildings/Enterable"):
    """Spawn one enterable structure: uniform scale, floor on the ground.

    The structure's footprint centre lands exactly on the row centre (x_m, z_m)
    and its geometry bottom on z = 0, whatever the mesh pivot is. Collision is
    the mesh's own per-poly collision (CTF_USE_COMPLEX_AS_SIMPLE set by
    import_enterable_buildings.py) so doorways stay open; the component still
    gets explicit BlockAll + nav-affecting settings.
    """
    mesh = info["mesh"]
    s = float(scale)
    height_cm = (info["max"][2] - info["min"][2]) * s
    target = unreal.Vector(float(z_m) * 100.0, float(x_m) * 100.0,
                           height_cm / 2.0)
    loc = locate_actor_for_center(target, mesh, (s, s, s), yaw_deg)
    actor = spawn_actor(actor_sub, unreal.StaticMeshActor, loc,
                        unreal.Rotator(0.0, float(yaw_deg), 0.0), label)
    try:
        actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    try:
        actor.set_actor_scale3d(unreal.Vector(s, s, s))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    force_block_all(actor)
    return actor


# ----------------------------------------------------------------------------
# LANDMARK: one BIG ruined skyscraper replacing exactly ONE building row
# ----------------------------------------------------------------------------

def landmark_scales(info):
    """(scale_xy, scale_z) in UE scale factors, derived from the mesh bounds.

    XY uses the fixed horizontal ratio LANDMARK_HORIZONTAL_M_PER_CM (0.60 m of
    city per mesh centimetre: the 69.2 x 59.2 cm mesh stands on a 41.5 x 35.5 m
    footprint). Z is whatever makes the MEASURED mesh height reach
    LANDMARK_TARGET_HEIGHT_M (80 m). Both come from the measured bounds, so the
    pivot and the source unit convention never enter the math; the scale is
    deliberately NOT uniform (a 100 cm source mesh cannot be both 80 m tall and
    ~40 m wide with one factor). Returns None when the mesh has no height.
    """
    fmn, fmx = info["min"], info["max"]
    height_cm = float(fmx[2]) - float(fmn[2])
    if height_cm <= 1.0:
        return None
    return (LANDMARK_HORIZONTAL_M_PER_CM * 100.0,
            (LANDMARK_TARGET_HEIGHT_M * 100.0) / height_cm)


def landmark_footprint(info, scale_xy, yaw_deg):
    """Landmark footprint half-extents in layout metres at a given yaw.

    Uses the HORIZONTAL scale only (the vertical scale never changes the
    footprint). Layout axes: x = east (UE Y), z = south (UE X). A 90/270 yaw
    swaps the mesh's own footprint axes, so the caller can turn the long side
    of the tower along the street it faces. Returns (half_east, half_south).
    """
    fmn, fmx = info["min"], info["max"]
    ue_x = (float(fmx[0]) - float(fmn[0])) * scale_xy / 100.0   # UE X = layout z
    ue_y = (float(fmx[1]) - float(fmn[1])) * scale_xy / 100.0   # UE Y = layout x
    if int(round(float(yaw_deg))) % 180 != 0:
        ue_x, ue_y = ue_y, ue_x
    return (ue_y / 2.0, ue_x / 2.0)


def _rect_rect_distance(ax, az, ahx, ahz, bx, bz, bhx, bhz):
    """Gap between two axis-aligned rectangles in the layout plane (m).

    <= 0 when they overlap; the value is then the (negative) clearance on the
    tighter axis, which is all the callers need ("is there room between").
    """
    dx = abs(float(ax) - float(bx)) - (float(ahx) + float(bhx))
    dz = abs(float(az) - float(bz)) - (float(ahz) + float(bhz))
    if dx > 0.0 or dz > 0.0:
        return math.hypot(max(dx, 0.0), max(dz, 0.0))
    return max(dx, dz)


def _route_clearance(px, pz, route):
    """Distance from a layout point to the escape-route polyline (m)."""
    best = None
    for (x1, z1), (x2, z2) in zip(route, route[1:]):
        seg = {"cx": (x1 + x2) / 2.0, "cz": (z1 + z2) / 2.0,
               "dx": x2 - x1, "dz": z2 - z1,
               "length": math.hypot(x2 - x1, z2 - z1)}
        if seg["length"] <= 1e-9:
            d = math.hypot(px - x1, pz - z1)
        else:
            seg["dx"] /= seg["length"]
            seg["dz"] /= seg["length"]
            d = _dist_point_segment(px, pz, seg)
        if best is None or d < best:
            best = d
    return best if best is not None else 1e9


# The verified escape route (Spawns.csv player spawn -> Objectives.csv EXIT),
# the same polyline validate_layout.py / validate_wall_solidity.py check.
ESCAPE_ROUTE = [(180.0, 222.0), (180.0, 173.0), (164.0, 173.0),
                (164.0, 161.0), (142.0, 161.0), (142.0, 65.0),
                (179.0, 63.0), (179.0, 30.0), (216.0, 30.0), (216.0, 12.0)]


def landmark_obstacles(layout):
    """Layout keep-outs the landmark footprint must never cover.

    Returns {"points": [(x, z, radius, label)], "spawn": (x, z)}.
    Spawns, objectives, covers and traps are point features; the radius is the
    feature's own reach, so the tower can never bury one.
    """
    pts = []
    for s in (layout or {}).get("spawns", []):
        pts.append((f_float(s, "x_m", 0.0), f_float(s, "z_m", 0.0), 3.0,
                    "spawn:%s" % f(s, "id", "?")))
    for o in (layout or {}).get("objectives", []):
        pts.append((f_float(o, "x_m", 0.0), f_float(o, "z_m", 0.0), 3.0,
                    "objective:%s" % f(o, "id", "?")))
    for c in (layout or {}).get("covers", []):
        pts.append((f_float(c, "x_m", 0.0), f_float(c, "z_m", 0.0),
                    max(f_float(c, "radius_m", 3.0), 1.0),
                    "cover:%s" % f(c, "id", "?")))
    for t in (layout or {}).get("traps", []):
        pts.append((f_float(t, "x_m", 0.0), f_float(t, "z_m", 0.0),
                    max(f_float(t, "radius_m", 1.0), 1.0),
                    "trap:%s" % f(t, "id", "?")))
    spawn = None
    for s in (layout or {}).get("spawns", []):
        if str(f(s, "kind", "")).strip().lower() == "player":
            spawn = (f_float(s, "x_m", CITY_W_M / 2.0),
                     f_float(s, "z_m", CITY_H_M / 2.0))
            break
    if spawn is None:
        spawn = (ESCAPE_ROUTE[0][0], ESCAPE_ROUTE[0][1])
    return {"points": pts, "spawn": spawn}


def _rect_rect_distance(ax, az, ahx, ahz, bx, bz, bhx, bhz):
    """Gap between two axis-aligned rectangles in the layout plane (m).

    <= 0 when they overlap; the value is then the (negative) clearance on the
    tighter axis, which is all the callers need ("is there room between").
    """
    dx = abs(float(ax) - float(bx)) - (float(ahx) + float(bhx))
    dz = abs(float(az) - float(bz)) - (float(ahz) + float(bhz))
    if dx > 0.0 or dz > 0.0:
        return math.hypot(max(dx, 0.0), max(dz, 0.0))
    return max(dx, dz)


def _rect_polyline_distance(x, z, hx, hz, route):
    """Smallest gap between an axis-aligned rectangle and a polyline (m).

    Sampled every 0.5 m: the route is ~200 m long, so this is exact enough for
    a 2 m clearance and needs no rectangle/segment clipping maths.
    """
    best = 1e9
    for (x1, z1), (x2, z2) in zip(route, route[1:]):
        length = math.hypot(x2 - x1, z2 - z1)
        n = max(1, int(length / 0.5))
        for i in range(n + 1):
            t = i / float(n)
            px = x1 + (x2 - x1) * t
            pz = z1 + (z2 - z1) * t
            d = _rect_rect_distance(x, z, hx, hz, px, pz, 0.0, 0.0)
            if d < best:
                best = d
    return best


def _landmark_clearance_ok(x, z, hx, hz, segs, obstacles):
    """(ok, reason): footprint keeps every lane, route point and marker clear."""
    for seg in segs:
        lane = seg["width"] / 2.0 + LANDMARK_ROAD_CLEARANCE_M
        # The road lane is a rotated rectangle; inflating its AABB by the lane
        # half-width is conservative only for axis-aligned lanes, so the exact
        # oriented test is used instead (see _dist_point_segment).
        d = _dist_rect_segment(x, z, hx, hz, seg)
        if d < lane:
            return False, "road:%s" % seg["id"]
    if _rect_polyline_distance(x, z, hx, hz, ESCAPE_ROUTE) < \
            LANDMARK_ROUTE_CLEARANCE_M:
        return False, "escape_route"
    for (px, pz, pr, label) in obstacles.get("points", []):
        reach = pr + LANDMARK_POINT_CLEARANCE_M
        if _rect_rect_distance(x, z, hx, hz, px, pz, reach, reach) < 0.0:
            return False, label
    return True, ""


def _dist_rect_segment(x, z, hx, hz, seg):
    """Distance from an axis-aligned rectangle to a road centerline segment."""
    half = seg["length"] / 2.0
    n = max(1, int(seg["length"] / 0.5))
    best = 1e9
    for i in range(n + 1):
        t = -half + (seg["length"] * i) / float(n)
        px = seg["cx"] + seg["dx"] * t
        pz = seg["cz"] + seg["dz"] * t
        d = _rect_rect_distance(x, z, hx, hz, px, pz, 0.0, 0.0)
        if d < best:
            best = d
    return best


# Site search grid (layout metres) and the raster resolution of the blocked
# map the footprint query uses (prefix-sum, so every candidate is O(1)).
LANDMARK_GRID_STEP_M = 2.0
LANDMARK_GRID_RES_M = 1.0
# The tower must not be dropped on top of the player spawn.
LANDMARK_MIN_SPAWN_GAP_M = 20.0


def _landmark_rows(walls):
    """Every Walls.csv row as a plain dict (layout metres)."""
    rows = []
    for i, w in enumerate(walls or []):
        rows.append({
            "id": str(f(w, "id", "wall_%d" % i)).strip(),
            "kind": str(f(w, "kind", "")).strip().lower(),
            "x": f_float(w, "x_m", CITY_W_M / 2.0),
            "z": f_float(w, "z_m", CITY_H_M / 2.0),
            "sx": f_float(w, "size_x_m", 4.0),
            "sz": f_float(w, "size_z_m", 4.0),
            "h": f_float(w, "height_m", 3.0),
            "rot": f_float(w, "rot_deg", 0.0),
            "ymin": f_float(w, "ymin", 0.0),
        })
    return rows


# Row kinds the landmark may NEVER remove ("just clear some buildings"):
# the containment barriers and the river-gate blast doors are what stop the
# player, so nothing the tower overlaps may take one of them out.
LANDMARK_KEEP_KINDS = ("perimeter", "bunker", "blastdoor", "barrier")
# ...and the ids that belong to the gate / crash-site set pieces.
LANDMARK_KEEP_ID_PREFIXES = ("GATE_", "START_")


def _landmark_removable_row(row):
    """True when the landmark may remove this row to make room for itself.

    The user's instruction: "just clear some buildings" - so every row is
    removable EXCEPT the containment/blocking kinds (perimeter, bunker,
    blastdoor, barrier) and the gate / crash-site rows (ids starting GATE_ or
    START_). Everything else (plain buildings, city-edge backdrop, ruins,
    rubble, overheads, pillars, boxcars, props) is skipped at build time when
    the tower's footprint covers it.
    """
    if row["kind"] in LANDMARK_KEEP_KINDS:
        return False
    if row["id"].upper().startswith(LANDMARK_KEEP_ID_PREFIXES):
        return False
    return True


def _landmark_blocked_grid(rows, segs, obstacles, extra_block_rows=None):
    """1 m raster of layout positions the tower footprint may NEVER cover.

    Blocked regions: every road lane (lane half-width + clearance), the escape
    route (+ clearance), every spawn / objective / cover / trap keep-out, every
    wall row that may not be removed, and every row in `extra_block_rows` (used
    to protect the enterable structures from the second tower).
    """
    res = LANDMARK_GRID_RES_M
    nx = int(round(CITY_W_M / res)) + 1
    nz = int(round(CITY_H_M / res)) + 1
    grid = [[0] * nz for _ in range(nx)]

    def mark_circle(cx, cz, radius):
        i0 = max(0, int(math.floor((cx - radius) / res)))
        i1 = min(nx - 1, int(math.ceil((cx + radius) / res)))
        j0 = max(0, int(math.floor((cz - radius) / res)))
        j1 = min(nz - 1, int(math.ceil((cz + radius) / res)))
        r2 = radius * radius
        for i in range(i0, i1 + 1):
            dx = i * res - cx
            col = grid[i]
            for j in range(j0, j1 + 1):
                dz = j * res - cz
                if dx * dx + dz * dz <= r2:
                    col[j] = 1

    def mark_segment(cx, cz, dx, dz, length, radius):
        half = length / 2.0
        ax, az = cx - dx * half, cz - dz * half
        bx, bz = cx + dx * half, cz + dz * half
        i0 = max(0, int(math.floor((min(ax, bx) - radius) / res)))
        i1 = min(nx - 1, int(math.ceil((max(ax, bx) + radius) / res)))
        j0 = max(0, int(math.floor((min(az, bz) - radius) / res)))
        j1 = min(nz - 1, int(math.ceil((max(az, bz) + radius) / res)))
        r2 = radius * radius
        for i in range(i0, i1 + 1):
            px = i * res
            col = grid[i]
            for j in range(j0, j1 + 1):
                pz = j * res
                t = (px - cx) * dx + (pz - cz) * dz
                t = max(-half, min(half, t))
                qx = cx + dx * t
                qz = cz + dz * t
                if (px - qx) ** 2 + (pz - qz) ** 2 <= r2:
                    col[j] = 1

    def mark_row(row):
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = math.cos(a), math.sin(a)
        hx, hz = row["sx"] / 2.0, row["sz"] / 2.0
        ex = abs(hx * ca) + abs(hz * sa)
        ez = abs(hx * sa) + abs(hz * ca)
        i0 = max(0, int(math.floor((row["x"] - ex) / res)))
        i1 = min(nx - 1, int(math.ceil((row["x"] + ex) / res)))
        j0 = max(0, int(math.floor((row["z"] - ez) / res)))
        j1 = min(nz - 1, int(math.ceil((row["z"] + ez) / res)))
        for i in range(i0, i1 + 1):
            dx = i * res - row["x"]
            col = grid[i]
            for j in range(j0, j1 + 1):
                dz = j * res - row["z"]
                lx = dx * ca + dz * sa
                lz = -dx * sa + dz * ca
                if abs(lx) <= hx and abs(lz) <= hz:
                    col[j] = 1

    for seg in segs:
        mark_segment(seg["cx"], seg["cz"], seg["dx"], seg["dz"],
                     seg["length"],
                     seg["width"] / 2.0 + LANDMARK_ROAD_CLEARANCE_M)
    for (x1, z1), (x2, z2) in zip(ESCAPE_ROUTE, ESCAPE_ROUTE[1:]):
        length = math.hypot(x2 - x1, z2 - z1)
        if length <= 1e-6:
            continue
        mark_segment((x1 + x2) / 2.0, (z1 + z2) / 2.0,
                     (x2 - x1) / length, (z2 - z1) / length, length,
                     LANDMARK_ROUTE_CLEARANCE_M)
    for (px, pz, pr, _label) in obstacles.get("points", []):
        mark_circle(px, pz, pr + LANDMARK_POINT_CLEARANCE_M)
    for row in rows:
        if not _landmark_removable_row(row):
            mark_row(row)
    for row in (extra_block_rows or []):
        mark_row(row)
    return grid, nx, nz


def _prefix_sum(grid, nx, nz):
    """2D prefix sum of the blocked grid (O(1) rectangle occupancy queries)."""
    ps = [[0] * (nz + 1) for _ in range(nx + 1)]
    for i in range(nx):
        run = 0
        gcol = grid[i]
        prev = ps[i]
        cur = ps[i + 1]
        for j in range(nz):
            run += gcol[j]
            cur[j + 1] = prev[j + 1] + run
    return ps


def _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
    """True when any blocked cell lies inside the footprint rectangle."""
    res = LANDMARK_GRID_RES_M
    i0 = int(math.floor((x - hx) / res))
    i1 = int(math.ceil((x + hx) / res))
    j0 = int(math.floor((z - hz) / res))
    j1 = int(math.ceil((z + hz) / res))
    if i0 < 0 or j0 < 0 or i1 >= nx or j1 >= nz:
        return True                      # outside the map
    total = (ps[i1 + 1][j1 + 1] - ps[i0][j1 + 1]
             - ps[i1 + 1][j0] + ps[i0][j0])
    return total > 0


def landmark_site(meshes, walls, roads, layout):
    """Grid-search the landmark site; None when nothing fits anywhere.

    The search covers EVERY position inside the map (2 m step), not just the
    existing row centres, and both axis-aligned yaws (0 / 90). The scale is
    fixed: XY from LANDMARK_HORIZONTAL_M_PER_CM, Z from the measured mesh
    height to LANDMARK_TARGET_HEIGHT_M, so the footprint is known up front and
    there is no height ladder.

    A position is legal when the footprint:
      * stays inside the map, out of the city-edge band;
      * touches no road lane (lane half-width + clearance), no point of the
        escape route, no spawn / objective / cover / trap keep-out;
      * touches no row that may not be removed (perimeter, bunker, blastdoor,
        barrier, and ids starting GATE_ / START_).
    Any number of removable rows the footprint covers are skipped at build
    time. Among legal sites the one nearest the player spawn wins, but never
    closer than LANDMARK_MIN_SPAWN_GAP_M so the tower cannot smother the spawn.

    Returns {"row_id", "x", "z", "yaw_deg", "scale_xy", "scale_z",
             "half_east", "half_south", "height", "removed", "score",
             "gap_to_spawn"}.
    """
    info = getattr(meshes, "landmark", None)
    if info is None:
        return None
    scales = landmark_scales(info)
    if scales is None:
        warn("landmark mesh has no usable height; skipped")
        return None
    scale_xy, scale_z = scales
    height_cm = float(info["max"][2]) - float(info["min"][2])
    segs = _road_geometry(roads or [])
    obstacles = landmark_obstacles(layout)
    spawn = obstacles["spawn"]
    rows = _landmark_rows(walls)
    grid, nx, nz = _landmark_blocked_grid(rows, segs, obstacles)
    ps = _prefix_sum(grid, nx, nz)

    step = LANDMARK_GRID_STEP_M
    band = CITY_EDGE_BAND_M + 2.0
    best = None
    for yaw in (0.0, 90.0):
        hx, hz = landmark_footprint(info, scale_xy, yaw)
        if max(hx, hz) > LANDMARK_MAX_HALF_EXTENT_M:
            continue
        x = band + hx + step
        while x <= CITY_W_M - band - hx:
            z = band + hz + step
            while z <= CITY_H_M - band - hz:
                gap = _rect_rect_distance(x, z, hx, hz,
                                          spawn[0], spawn[1], 0.0, 0.0)
                if gap >= LANDMARK_MIN_SPAWN_GAP_M and \
                        not _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
                    key = (round(gap, 3), yaw, x, z)
                    if best is None or key < best[0]:
                        best = (key, {
                            "x": x, "z": z, "yaw_deg": yaw,
                            "scale_xy": scale_xy, "scale_z": scale_z,
                            "half_east": hx, "half_south": hz,
                            "height": height_cm * scale_z / 100.0,
                            "score": key, "gap_to_spawn": gap})
                z += step
            x += step
    if best is None:
        warn("no landmark site fits anywhere in the map without pinching a "
             "road, the escape route or a marker")
        return None
    site = best[1]

    # Every removable row the footprint covers is skipped at build time; the
    # one nearest the tower's centre is reported as the row it replaced.
    covered = []
    removed = []
    for row in rows:
        if not _landmark_removable_row(row):
            continue
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        rhx = row["sx"] / 2.0 * ca + row["sz"] / 2.0 * sa
        rhz = row["sx"] / 2.0 * sa + row["sz"] / 2.0 * ca
        gap = _rect_rect_distance(row["x"], row["z"], rhx, rhz,
                                  site["x"], site["z"],
                                  site["half_east"], site["half_south"])
        if gap < LANDMARK_OVERLAP_MARGIN_M:
            removed.append(row["id"])
            covered.append((gap, row["id"]))
    covered.sort(key=lambda t: (round(t[0], 3), t[1]))
    site["row_id"] = covered[0][1] if covered else "LANDMARK"
    site["removed"] = sorted(r for r in removed if r != site["row_id"])
    return site


def landmark_route_side(x, z):
    """+1 / -1: which side of the escape route a layout point sits on.

    Uses the nearest route segment and the sign of the cross product, so two
    towers with opposite signs frame the route instead of stacking on one side.
    """
    best = None
    for (x1, z1), (x2, z2) in zip(ESCAPE_ROUTE, ESCAPE_ROUTE[1:]):
        vx, vz = x2 - x1, z2 - z1
        length2 = vx * vx + vz * vz
        if length2 <= 1e-9:
            continue
        t = ((x - x1) * vx + (z - z1) * vz) / length2
        t = max(0.0, min(1.0, t))
        qx, qz = x1 + vx * t, z1 + vz * t
        d = math.hypot(x - qx, z - qz)
        if best is None or d < best[0]:
            cross = vx * (z - z1) - vz * (x - x1)
            best = (d, 1 if cross >= 0.0 else -1)
    return best[1] if best is not None else 1


def landmark_site2(meshes, walls, roads, layout, spec, t1_site):
    """Site for the SECOND tower: "any location as long as it looks good".

    Differences from landmark_site (tower 1 is unchanged):
      * composition: >= spec["min_gap_t1"] from tower 1, on the OPPOSITE side
        of the escape route, north/ahead of the player spawn (smaller layout
        z) and facing its wide side at the route;
      * prefers an EMPTY lot (no Tripo shell row) and only clears rows when no
        empty lot exists;
      * scale: tries a UNIFORM scale derived from the target height first,
        narrows XY down to LANDMARK2_XY_NARROW_MAX of that if the full
        footprint has no legal site, and only then steps the height down
        through LANDMARK2_HEIGHT_STEPS_M.
    Returns a site dict like landmark_site(), or None.
    """
    info = getattr(meshes, "landmark2", None)
    if info is None:
        return None
    height_cm = float(info["max"][2]) - float(info["min"][2])
    if height_cm <= 1.0:
        warn("second landmark mesh has no usable height; skipped")
        return None
    segs = _road_geometry(roads or [])
    obstacles = landmark_obstacles(layout)
    spawn = obstacles["spawn"]
    rows = _landmark_rows(walls)
    # The CC0 enterable structures are already placed and must not be covered
    # by the second tower: block their row footprints outright.
    keep_rows = []
    for wid, plan in (getattr(meshes, "enterable_plan_hint", None)
                      or {}).items():
        e = plan.get("entry", {})
        if "x" in e and "z" in e:
            keep_rows.append({"id": wid, "kind": "building", "x": e["x"],
                              "z": e["z"], "sx": e.get("sx", 12.0),
                              "sz": e.get("sz", 12.0), "h": e.get("h", 10.0),
                              "rot": e.get("rot", 0.0), "ymin": 0.0})
    grid, nx, nz = _landmark_blocked_grid(rows, segs, obstacles, keep_rows)
    ps = _prefix_sum(grid, nx, nz)

    # Tower 1's footprint blocks too, and its route side sets "opposite".
    t1_side = 0
    if t1_site is not None:
        t1_side = landmark_route_side(t1_site["x"], t1_site["z"])
    step = LANDMARK_GRID_STEP_M
    band = CITY_EDGE_BAND_M + 2.0
    shell_rows = [r for r in rows if r["kind"] == "building"
                  and _landmark_removable_row(r)]

    # Candidate scale sets, in preference order: uniform -> narrowed XY (same
    # height) -> lower height.
    scale_sets = []
    for height in LANDMARK2_HEIGHT_STEPS_M:
        sz = (height * 100.0) / height_cm            # uniform: XY == Z
        xy_edge = sz                                  # metres per 100 mesh cm
        cand = [xy_edge]
        f = LANDMARK2_XY_NARROW_MAX
        while f < 0.999:
            cand.append(xy_edge * f)
            f += 0.05
        for sxy in cand:
            scale_sets.append({"height": height, "scale_xy": sxy,
                               "scale_z": sz})
    ue_x = float(info["max"][0]) - float(info["min"][0])
    ue_y = float(info["max"][1]) - float(info["min"][1])
    best = None
    # Pass 1 honours every composition rule (opposite route side, empty lot
    # first). Pass 2 relaxes ONLY the route-side rule, so tower 2 still keeps
    # its >= min_gap_t1 distance from tower 1 and never overlaps it, but a
    # crowded map can never leave the second tower unplaced.
    for strict_side in (True, False):
        best = None
        for scal in scale_sets:
            if best is not None:
                break
            for yaw in (0.0, 90.0):
                hx, hz = landmark_footprint(info, scal["scale_xy"], yaw)
                if max(hx, hz) > LANDMARK_MAX_HALF_EXTENT_M:
                    continue
                x = band + hx + step
                while x <= CITY_W_M - band - hx:
                    z = band + hz + step
                    while z <= CITY_H_M - band - hz:
                        gap_spawn = _rect_rect_distance(
                            x, z, hx, hz, spawn[0], spawn[1], 0.0, 0.0)
                        if gap_spawn < LANDMARK_MIN_SPAWN_GAP_M:
                            z += step
                            continue
                        if t1_site is not None:
                            gap_t1 = _rect_rect_distance(
                                x, z, hx, hz, t1_site["x"], t1_site["z"],
                                t1_site["half_east"], t1_site["half_south"])
                            if gap_t1 < spec.get("min_gap_t1", 70.0):
                                z += step
                                continue
                        else:
                            gap_t1 = 999.0
                        if _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
                            z += step
                            continue
                        # Opposite side of the escape route to tower 1 (hard
                        # when tower 1 exists; relaxed only by pass 2).
                        if strict_side and t1_site is not None:
                            if landmark_route_side(x, z) == t1_side:
                                z += step
                                continue
                        # Empty lot preferred: how many shell rows touch?
                        touching = 0
                        for r in shell_rows:
                            a = math.radians(-float(r["rot"] or 0.0))
                            ca, sa = abs(math.cos(a)), abs(math.sin(a))
                            rhx = r["sx"] / 2.0 * ca + r["sz"] / 2.0 * sa
                            rhz = r["sx"] / 2.0 * sa + r["sz"] / 2.0 * ca
                            if _rect_rect_distance(
                                    r["x"], r["z"], rhx, rhz, x, z, hx, hz) \
                                    < LANDMARK_OVERLAP_MARGIN_M:
                                touching += 1
                        # "Faces the route": wide side towards the nearest
                        # route point. Yaw 0 puts the mesh's UE-Y extent on
                        # layout x.
                        long_along_east = (ue_y >= ue_x) != (yaw == 90.0)
                        route_east = _route_nearest(x, z) - x
                        faces = 0 if ((route_east >= 0.0) == long_along_east) \
                            else 1
                        ahead = 0 if z < spawn[1] else 1
                        key = (0 if touching == 0 else 1, ahead, faces,
                               round(gap_spawn, 3), round(gap_t1, 3), yaw,
                               x, z)
                        if best is None or key < best[0]:
                            best = (key, {
                                "x": x, "z": z, "yaw_deg": yaw,
                                "scale_xy": scal["scale_xy"],
                                "scale_z": scal["scale_z"],
                                "half_east": hx, "half_south": hz,
                                "height": scal["height"], "score": key,
                                "gap_to_spawn": gap_spawn,
                                "gap_to_t1": gap_t1,
                                "touching_rows": touching})
                        z += step
                    x += step
        if best is not None:
            break
    if best is None:
        warn("no site for the second landmark tower (needs %.0f m from tower "
             "1, the opposite side of the route and a clear footprint)"
             % float(spec.get("min_gap_t1", 70.0)))
        return None
    site = best[1]
    covered = []
    removed = []
    for row in rows:
        if not _landmark_removable_row(row):
            continue
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        rhx = row["sx"] / 2.0 * ca + row["sz"] / 2.0 * sa
        rhz = row["sx"] / 2.0 * sa + row["sz"] / 2.0 * ca
        gap = _rect_rect_distance(row["x"], row["z"], rhx, rhz,
                                  site["x"], site["z"],
                                  site["half_east"], site["half_south"])
        if gap < LANDMARK_OVERLAP_MARGIN_M:
            removed.append(row["id"])
            covered.append((gap, row["id"]))
    covered.sort(key=lambda t: (round(t[0], 3), t[1]))
    site["row_id"] = covered[0][1] if covered else "LANDMARK2"
    site["removed"] = sorted(r for r in removed if r != site["row_id"])
    return site


def _route_projection(x, z):
    """(arc_m, dist_m, qx, qz): route projection of a layout point.

    arc_m is the distance WALKED along ESCAPE_ROUTE from its start (the player
    spawn end) to the nearest route point, so "ahead of the spawn" can be
    measured in metres of route.
    """
    best = None
    walked = 0.0
    for (x1, z1), (x2, z2) in zip(ESCAPE_ROUTE, ESCAPE_ROUTE[1:]):
        vx, vz = x2 - x1, z2 - z1
        seg_len = math.hypot(vx, vz)
        if seg_len <= 1e-9:
            continue
        t = ((x - x1) * vx + (z - z1) * vz) / (seg_len * seg_len)
        t = max(0.0, min(1.0, t))
        qx, qz = x1 + vx * t, z1 + vz * t
        d = math.hypot(x - qx, z - qz)
        if best is None or d < best[0]:
            best = (d, walked + seg_len * t, qx, qz)
        walked += seg_len
    if best is None:
        return (0.0, 1e9, x, z)
    return (best[1], best[0], best[2], best[3])


def landmark_site3(meshes, walls, roads, layout, t1_site, t2_site):
    """Site for the abandoned gas station (third landmark).

    Rules (from the brief, "placed BESIDE the escape route 25-60 m ahead of
    the player spawn, near a road like a real station, open side facing the
    road"):
      * UNIFORM scale derived from the measured mesh height to
        LANDMARK3_TARGET_HEIGHT_M (8 m);
      * the route projection of the site centre sits 25-60 m of walked route
        from the spawn end, and the footprint keeps the standard route / road
        / marker clearances (it never blocks the route or a lane);
      * the site centre is within LANDMARK3_ROAD_NEAR_M of a road centerline,
        and the station's open side (local +X, plus
        LANDMARK3_OPENING_OFFSET_DEG) is yawed at that road;
      * it keeps clear of both towers and of the enterable structures and
        prefers an empty lot; removable rows it covers are cleared.
    Returns a site dict like landmark_site(), or None.
    """
    info = getattr(meshes, "landmark3", None)
    if info is None:
        return None
    height_cm = float(info["max"][2]) - float(info["min"][2])
    if height_cm <= 1.0:
        warn("gas station mesh has no usable height; skipped")
        return None
    scale = (LANDMARK3_TARGET_HEIGHT_M * 100.0) / height_cm   # uniform XY==Z
    segs = _road_geometry(roads or [])
    obstacles = landmark_obstacles(layout)
    spawn = obstacles["spawn"]
    rows = _landmark_rows(walls)
    # Enterable structures and the two towers are already sited: block them.
    keep_rows = []
    for wid, plan in (getattr(meshes, "enterable_plan_hint", None)
                      or {}).items():
        e = plan.get("entry", {})
        if "x" in e and "z" in e:
            keep_rows.append({"id": wid, "kind": "building", "x": e["x"],
                              "z": e["z"], "sx": e.get("sx", 12.0),
                              "sz": e.get("sz", 12.0), "h": e.get("h", 10.0),
                              "rot": e.get("rot", 0.0), "ymin": 0.0})
    for tsite in (t1_site, t2_site):
        if tsite is None:
            continue
        keep_rows.append({
            "id": "TOWER", "kind": "perimeter", "x": tsite["x"],
            "z": tsite["z"],
            "sx": (tsite["half_east"] + LANDMARK3_TOWER_GAP_M) * 2.0,
            "sz": (tsite["half_south"] + LANDMARK3_TOWER_GAP_M) * 2.0,
            "h": tsite.get("height", 10.0), "rot": 0.0, "ymin": 0.0})
    grid, nx, nz = _landmark_blocked_grid(rows, segs, obstacles, keep_rows)
    ps = _prefix_sum(grid, nx, nz)
    ue_x = float(info["max"][0]) - float(info["min"][0])
    ue_y = float(info["max"][1]) - float(info["min"][1])
    step = LANDMARK_GRID_STEP_M
    band = CITY_EDGE_BAND_M + 2.0
    shell_rows = [r for r in rows if r["kind"] == "building"
                  and _landmark_removable_row(r)]
    best = None
    # Best-first passes: strict (25-60 m ahead, near a road), then relax the
    # road-distance limit, then widen the "ahead" window, so a tight layout
    # still gets its station. Route / road lane / marker clearances are NEVER
    # relaxed: the station may not block the route or a lane.
    passes = ((LANDMARK3_ROAD_NEAR_M, LANDMARK3_MIN_AHEAD_M,
               LANDMARK3_MAX_AHEAD_M),
              (1e9, LANDMARK3_MIN_AHEAD_M, LANDMARK3_MAX_AHEAD_M),
              (1e9, 18.0, 75.0))
    for road_limit, ahead_min, ahead_max in passes:
        best = None
        x = band
        while x <= CITY_W_M - band:
            z = band
            while z <= CITY_H_M - band:
                arc, rdist, _rq_x, _rq_z = _route_projection(x, z)
                if not (ahead_min <= arc <= ahead_max):
                    z += step
                    continue
                near = _closest_point_on_segments(x, z, segs) \
                    if segs else None
                if near is None:
                    z += step
                    continue
                d_road, rqx, rqz, _seg = near
                if d_road > road_limit:
                    z += step
                    continue
                gap_spawn = _rect_rect_distance(x, z, 1.0, 1.0,
                                                spawn[0], spawn[1], 0.0, 0.0)
                if gap_spawn < LANDMARK_MIN_SPAWN_GAP_M:
                    z += step
                    continue
                # Face the open side at the nearest road point (90 deg yaws).
                yaw = (_yaw_toward(x, z, rqx, rqz) +
                       LANDMARK3_OPENING_OFFSET_DEG) % 360.0
                hx, hz = landmark_footprint(info, scale, yaw)
                if max(hx, hz) > LANDMARK_MAX_HALF_EXTENT_M:
                    z += step
                    continue
                if x - hx < band or x + hx > CITY_W_M - band or \
                        z - hz < band or z + hz > CITY_H_M - band:
                    z += step
                    continue
                if _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
                    z += step
                    continue
                touching = 0
                for r in shell_rows:
                    a = math.radians(-float(r["rot"] or 0.0))
                    ca, sa = abs(math.cos(a)), abs(math.sin(a))
                    rhx = r["sx"] / 2.0 * ca + r["sz"] / 2.0 * sa
                    rhz = r["sx"] / 2.0 * sa + r["sz"] / 2.0 * ca
                    if _rect_rect_distance(
                            r["x"], r["z"], rhx, rhz, x, z, hx, hz) \
                            < LANDMARK_OVERLAP_MARGIN_M:
                        touching += 1
                # Empty lot first, then as close BESIDE the route as possible
                # (small lateral gap rdist), then the ideal ahead-distance,
                # then the shortest forecourt walk to the road.
                key = (0 if touching == 0 else 1,
                       round(rdist, 2),
                       round(abs(arc - LANDMARK3_IDEAL_AHEAD_M), 2),
                       round(d_road, 2), yaw, x, z)
                if best is None or key < best[0]:
                    best = (key, {
                        "x": x, "z": z, "yaw_deg": yaw,
                        "scale_xy": scale, "scale_z": scale,
                        "half_east": hx, "half_south": hz,
                        "height": height_cm * scale / 100.0,
                        "score": key, "gap_to_spawn": gap_spawn,
                        "ahead_m": arc, "road_gap_m": d_road,
                        "touching_rows": touching})
                z += step
            x += step
        if best is not None:
            break
    if best is None:
        warn("no site for the abandoned gas station (needs a %.0f m footprint "
             "beside the escape route %.0f-%.0f m ahead of the spawn)"
             % (max(ue_x, ue_y) * scale / 100.0, LANDMARK3_MIN_AHEAD_M,
                LANDMARK3_MAX_AHEAD_M))
        return None
    site = best[1]
    covered = []
    removed = []
    for row in rows:
        if not _landmark_removable_row(row):
            continue
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        rhx = row["sx"] / 2.0 * ca + row["sz"] / 2.0 * sa
        rhz = row["sx"] / 2.0 * sa + row["sz"] / 2.0 * ca
        gap = _rect_rect_distance(row["x"], row["z"], rhx, rhz,
                                  site["x"], site["z"],
                                  site["half_east"], site["half_south"])
        if gap < LANDMARK_OVERLAP_MARGIN_M:
            removed.append(row["id"])
            covered.append((gap, row["id"]))
    covered.sort(key=lambda t: (round(t[0], 3), t[1]))
    site["row_id"] = covered[0][1] if covered else "GAS_STATION"
    site["removed"] = sorted(r for r in removed if r != site["row_id"])
    return site


def landmark_site4(meshes, walls, roads, layout, spec, prior_sites):
    """Site for the FOURTH landmark: the user's dilapidated building.

    Modeled on landmark_site2 (same blocked grid + prefix-sum query, same
    uniform-first scale ladder, same 0/90 yaw candidates), with the
    differences the brief asks for:
      * UNIFORM scale derived from the measured mesh height: the source mesh
        is ~0.81 x 0.85 m wide and 1.0 m tall, so a 40 m target height also
        sets a ~32 x 34 m footprint (one city block). XY may be narrowed down
        to LANDMARK2_XY_NARROW_MAX of the uniform scale, and the height is
        stepped through LANDMARK4_HEIGHT_STEPS_M, only when no legal site
        exists at the full footprint.
      * prefer_empty is False: the footprint is EXPECTED to cover existing
        removable building rows - the building "replaces what is there". The
        search therefore never requires an empty lot; covered rows land in
        site["removed"] and are skipped at build time. Among legal sites it
        prefers one whose centre stands on a removable building row, then one
        beside the escape route corridor, then one facing the nearest road.
      * gap checks against EVERY earlier landmark (tower 1, tower 2, gas
        station) with _rect_rect_distance using each site's half extents, so
        the fourth landmark can never clip one of them.
      * keeps the spawn gap, road / route / marker clearances, the city-edge
        band, the CC0 enterable rows (never covered) and the removable-row
        filter, and the LANDMARK_MAX_HALF_EXTENT_M cap.

    prior_sites: [(site_or_None, min_gap_m), ...] for the landmarks already
    sited (None entries are ignored).
    Returns a site dict like landmark_site(), or None.
    """
    info = getattr(meshes, "landmark4", None)
    if info is None:
        return None
    height_cm = float(info["max"][2]) - float(info["min"][2])
    if height_cm <= 1.0:
        warn("fourth landmark mesh has no usable height; skipped")
        return None
    segs = _road_geometry(roads or [])
    obstacles = landmark_obstacles(layout)
    spawn = obstacles["spawn"]
    rows = _landmark_rows(walls)
    # The CC0 enterable structures are already placed and must not be covered
    # by the fourth landmark either: block their row footprints outright.
    keep_rows = []
    for wid, plan in (getattr(meshes, "enterable_plan_hint", None)
                      or {}).items():
        e = plan.get("entry", {})
        if "x" in e and "z" in e:
            keep_rows.append({"id": wid, "kind": "building", "x": e["x"],
                              "z": e["z"], "sx": e.get("sx", 12.0),
                              "sz": e.get("sz", 12.0), "h": e.get("h", 10.0),
                              "rot": e.get("rot", 0.0), "ymin": 0.0})
    grid, nx, nz = _landmark_blocked_grid(rows, segs, obstacles, keep_rows)
    ps = _prefix_sum(grid, nx, nz)
    # Removable building rows, pre-flattened to axis-aligned half extents: a
    # candidate whose centre falls INSIDE one of them literally replaces that
    # building, which is what "replace existing there" means.
    shell_rows = []
    for r in rows:
        if r["kind"] != "building" or not _landmark_removable_row(r):
            continue
        a = math.radians(-float(r["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        shell_rows.append((
            r["x"], r["z"],
            r["sx"] / 2.0 * ca + r["sz"] / 2.0 * sa,
            r["sx"] / 2.0 * sa + r["sz"] / 2.0 * ca))

    def _replaces_row(px, pz):
        """True when the candidate centre stands on an existing building."""
        for (rx, rz, rhx, rhz) in shell_rows:
            if abs(px - rx) <= rhx and abs(pz - rz) <= rhz:
                return True
        return False

    # Height ladder: the spec's target height FIRST, then the remaining
    # LANDMARK4_HEIGHT_STEPS_M entries as fallbacks. For every height the
    # UNIFORM scale (height drives the footprint too) is tried before XY is
    # narrowed, so the building keeps its proportions whenever it fits.
    heights = [float(spec.get("height_m") or LANDMARK4_TARGET_HEIGHT_M)]
    for h in LANDMARK4_HEIGHT_STEPS_M:
        if abs(float(h) - heights[0]) > 1e-6:
            heights.append(float(h))
    scale_sets = []
    for height in heights:
        sz = (height * 100.0) / height_cm            # uniform: XY == Z
        cand = [sz]
        f = LANDMARK2_XY_NARROW_MAX
        while f < 0.999:
            cand.append(sz * f)
            f += 0.05
        for sxy in cand:
            scale_sets.append({"height": height, "scale_xy": sxy,
                               "scale_z": sz})
    ue_x = float(info["max"][0]) - float(info["min"][0])
    ue_y = float(info["max"][1]) - float(info["min"][1])
    priors = [(psite, float(gap)) for (psite, gap) in (prior_sites or ())
              if psite is not None]
    step = LANDMARK_GRID_STEP_M
    band = CITY_EDGE_BAND_M + 2.0
    best = None
    for scal in scale_sets:
        if best is not None:
            break
        for yaw in (0.0, 90.0):
            hx, hz = landmark_footprint(info, scal["scale_xy"], yaw)
            if max(hx, hz) > LANDMARK_MAX_HALF_EXTENT_M:
                continue
            x = band + hx + step
            while x <= CITY_W_M - band - hx:
                z = band + hz + step
                while z <= CITY_H_M - band - hz:
                    gap_spawn = _rect_rect_distance(
                        x, z, hx, hz, spawn[0], spawn[1], 0.0, 0.0)
                    if gap_spawn < LANDMARK_MIN_SPAWN_GAP_M:
                        z += step
                        continue
                    # Every earlier landmark (tower 1, tower 2, gas station)
                    # keeps its own minimum gap: the footprints never touch.
                    gap_prior = 999.0
                    blocked = False
                    for psite, need in priors:
                        g = _rect_rect_distance(
                            x, z, hx, hz, psite["x"], psite["z"],
                            psite["half_east"], psite["half_south"])
                        if g < need:
                            blocked = True
                            break
                        if g < gap_prior:
                            gap_prior = g
                    if blocked:
                        z += step
                        continue
                    if _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
                        z += step
                        continue
                    # Composition: stand on an existing building row (replace
                    # it), stay as close to the escape route corridor as the
                    # clearances allow, and face the wide side at the route
                    # (same rule as landmark_site2). The nearest road is only
                    # a late tie-break.
                    _arc, rdist, _rqx, _rqz = _route_projection(x, z)
                    near = _closest_point_on_segments(x, z, segs) \
                        if segs else None
                    d_road = near[0] if near is not None else 1e9
                    long_along_east = (ue_y >= ue_x) != (yaw == 90.0)
                    route_east = _route_nearest(x, z) - x
                    faces = 0 if ((route_east >= 0.0) == long_along_east) \
                        else 1
                    key = (0 if _replaces_row(x, z) else 1,
                           round(rdist, 2), faces, round(d_road, 2),
                           round(gap_spawn, 3), yaw, x, z)
                    if best is None or key < best[0]:
                        best = (key, {
                            "x": x, "z": z, "yaw_deg": yaw,
                            "scale_xy": scal["scale_xy"],
                            "scale_z": scal["scale_z"],
                            "half_east": hx, "half_south": hz,
                            "height": scal["height"], "score": key,
                            "gap_to_spawn": gap_spawn,
                            "gap_to_prior_m": gap_prior,
                            "route_lateral_m": rdist,
                            "road_gap_m": d_road})
                    z += step
                x += step
    if best is None:
        warn("no site for the fourth landmark (%s); it needs a free "
             "footprint >= %.0f m from every other landmark"
             % (spec.get("name") or LANDMARK4_NAME,
                float(spec.get("min_gap_t1") or LANDMARK4_MIN_GAP_T1_M)))
        return None
    site = best[1]
    covered = []
    removed = []
    for row in rows:
        if not _landmark_removable_row(row):
            continue
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        rhx = row["sx"] / 2.0 * ca + row["sz"] / 2.0 * sa
        rhz = row["sx"] / 2.0 * sa + row["sz"] / 2.0 * ca
        gap = _rect_rect_distance(row["x"], row["z"], rhx, rhz,
                                  site["x"], site["z"],
                                  site["half_east"], site["half_south"])
        if gap < LANDMARK_OVERLAP_MARGIN_M:
            removed.append(row["id"])
            covered.append((gap, row["id"]))
    covered.sort(key=lambda t: (round(t[0], 3), t[1]))
    site["row_id"] = covered[0][1] if covered else "LANDMARK4"
    site["removed"] = sorted(r for r in removed if r != site["row_id"])
    return site


def landmark_site5(meshes, walls, roads, layout, spec, prior_sites):
    """Site for the FIFTH landmark: the user's corner market.

    Identical search to landmark_site4 (blocked grid, uniform-first scale
    ladder through LANDMARK5_HEIGHT_STEPS_M, yaw 0/90, replace-existing
    rows), reading meshes.landmark5 and the LANDMARK5_* constants, and
    keeping clear of ALL earlier landmarks via prior_sites.
    """
    info = getattr(meshes, "landmark5", None)
    if info is None:
        return None
    height_cm = float(info["max"][2]) - float(info["min"][2])
    if height_cm <= 1.0:
        warn("fifth landmark mesh has no usable height; skipped")
        return None
    segs = _road_geometry(roads or [])
    obstacles = landmark_obstacles(layout)
    spawn = obstacles["spawn"]
    rows = _landmark_rows(walls)
    keep_rows = []
    for wid, plan in (getattr(meshes, "enterable_plan_hint", None)
                      or {}).items():
        e = plan.get("entry", {})
        if "x" in e and "z" in e:
            keep_rows.append({"id": wid, "kind": "building", "x": e["x"],
                              "z": e["z"], "sx": e.get("sx", 12.0),
                              "sz": e.get("sz", 12.0), "h": e.get("h", 10.0),
                              "rot": e.get("rot", 0.0), "ymin": 0.0})
    grid, nx, nz = _landmark_blocked_grid(rows, segs, obstacles, keep_rows)
    ps = _prefix_sum(grid, nx, nz)
    shell_rows = []
    for r in rows:
        if r["kind"] != "building" or not _landmark_removable_row(r):
            continue
        a = math.radians(-float(r["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        shell_rows.append((
            r["x"], r["z"],
            r["sx"] / 2.0 * ca + r["sz"] / 2.0 * sa,
            r["sx"] / 2.0 * sa + r["sz"] / 2.0 * ca))

    def _replaces_row(px, pz):
        for (rx, rz, rhx, rhz) in shell_rows:
            if abs(px - rx) <= rhx and abs(pz - rz) <= rhz:
                return True
        return False

    heights = [float(spec.get("height_m") or LANDMARK5_TARGET_HEIGHT_M)]
    for h in LANDMARK5_HEIGHT_STEPS_M:
        if abs(float(h) - heights[0]) > 1e-6:
            heights.append(float(h))
    scale_sets = []
    for height in heights:
        sz = (height * 100.0) / height_cm
        cand = [sz]
        f = LANDMARK2_XY_NARROW_MAX
        while f < 0.999:
            cand.append(sz * f)
            f += 0.05
        for sxy in cand:
            scale_sets.append({"height": height, "scale_xy": sxy,
                               "scale_z": sz})
    ue_x = float(info["max"][0]) - float(info["min"][0])
    ue_y = float(info["max"][1]) - float(info["min"][1])
    priors = [(psite, float(gap)) for (psite, gap) in (prior_sites or ())
              if psite is not None]
    step = LANDMARK_GRID_STEP_M
    band = CITY_EDGE_BAND_M + 2.0
    best = None
    for scal in scale_sets:
        if best is not None:
            break
        for yaw in (0.0, 90.0):
            hx, hz = landmark_footprint(info, scal["scale_xy"], yaw)
            if max(hx, hz) > LANDMARK_MAX_HALF_EXTENT_M:
                continue
            x = band + hx + step
            while x <= CITY_W_M - band - hx:
                z = band + hz + step
                while z <= CITY_H_M - band - hz:
                    gap_spawn = _rect_rect_distance(
                        x, z, hx, hz, spawn[0], spawn[1], 0.0, 0.0)
                    if gap_spawn < LANDMARK_MIN_SPAWN_GAP_M:
                        z += step
                        continue
                    gap_prior = 999.0
                    blocked = False
                    for psite, need in priors:
                        g = _rect_rect_distance(
                            x, z, hx, hz, psite["x"], psite["z"],
                            psite["half_east"], psite["half_south"])
                        if g < need:
                            blocked = True
                            break
                        if g < gap_prior:
                            gap_prior = g
                    if blocked:
                        z += step
                        continue
                    if _grid_rect_blocked(ps, nx, nz, x, z, hx, hz):
                        z += step
                        continue
                    _arc, rdist, _rqx, _rqz = _route_projection(x, z)
                    near = _closest_point_on_segments(x, z, segs) \
                        if segs else None
                    d_road = near[0] if near is not None else 1e9
                    long_along_east = (ue_y >= ue_x) != (yaw == 90.0)
                    route_east = _route_nearest(x, z) - x
                    faces = 0 if ((route_east >= 0.0) == long_along_east) \
                        else 1
                    key = (0 if _replaces_row(x, z) else 1,
                           round(rdist, 2), faces, round(d_road, 2),
                           round(gap_spawn, 3), yaw, x, z)
                    if best is None or key < best[0]:
                        best = (key, {
                            "x": x, "z": z, "yaw_deg": yaw,
                            "scale_xy": scal["scale_xy"],
                            "scale_z": scal["scale_z"],
                            "half_east": hx, "half_south": hz,
                            "height": scal["height"], "score": key,
                            "gap_to_spawn": gap_spawn,
                            "gap_to_prior_m": gap_prior,
                            "route_lateral_m": rdist,
                            "road_gap_m": d_road})
                    z += step
                x += step
    if best is None:
        warn("no site for the fifth landmark (%s); it needs a free "
             "footprint >= %.0f m from every other landmark"
             % (spec.get("name") or LANDMARK5_NAME,
                float(spec.get("min_gap_t1") or LANDMARK5_MIN_GAP_T1_M)))
        return None
    site = best[1]
    covered = []
    removed = []
    for row in rows:
        if not _landmark_removable_row(row):
            continue
        a = math.radians(-float(row["rot"] or 0.0))
        ca, sa = abs(math.cos(a)), abs(math.sin(a))
        rhx = row["sx"] / 2.0 * ca + row["sz"] / 2.0 * sa
        rhz = row["sx"] / 2.0 * sa + row["sz"] / 2.0 * ca
        gap = _rect_rect_distance(row["x"], row["z"], rhx, rhz,
                                  site["x"], site["z"],
                                  site["half_east"], site["half_south"])
        if gap < LANDMARK_OVERLAP_MARGIN_M:
            removed.append(row["id"])
            covered.append((gap, row["id"]))
    covered.sort(key=lambda t: (round(t[0], 3), t[1]))
    site["row_id"] = covered[0][1] if covered else "LANDMARK5"
    site["removed"] = sorted(r for r in removed if r != site["row_id"])
    return site


def _gas_row_id(site, t1_site, t2_site):
    """row id that still exists in the level: "GAS_STATION" is NOT in Walls.csv.

    If the gas station's own row id collides with a tower row or is the
    synthetic "GAS_STATION" (it never is - no row has that id), the row keeps
    that id, so every landmark's row id can key landmark_by_row uniquely.
    """
    rid = str(site.get("row_id") or "GAS_STATION")
    for tsite in (t1_site, t2_site):
        if tsite is not None and str(tsite.get("row_id")) == rid:
            rid = "GAS_STATION"
    return rid


def _route_nearest(x, z):
    """Layout x of the point on the escape route nearest to (x, z)."""
    best = None
    for (x1, z1), (x2, z2) in zip(ESCAPE_ROUTE, ESCAPE_ROUTE[1:]):
        vx, vz = x2 - x1, z2 - z1
        length2 = vx * vx + vz * vz
        if length2 <= 1e-9:
            continue
        t = ((x - x1) * vx + (z - z1) * vz) / length2
        t = max(0.0, min(1.0, t))
        qx, qz = x1 + vx * t, z1 + vz * t
        d = math.hypot(x - qx, z - qz)
        if best is None or d < best[0]:
            best = (d, qx)
    return best[1] if best is not None else x


def _yaw_rotator(yaw_deg):
    """Rotator with ONLY a yaw (turn about Z), built with keyword args.

    The positional Rotator(roll, pitch, yaw) order is a trap: passing the yaw
    as the SECOND positional argument sets PITCH, which tips the mesh onto its
    side. The gas station (yaw 270) then had its local X extent vertical and
    landed at base_z_cm = -832.4 (= -(mesh max_x) * scale) instead of 0. Both
    towers happened to be at yaw 0, which is why only the station fell through
    the ground. Keywords are order-proof; the positional fallback uses the
    (roll, pitch, yaw) order.
    """
    yaw = float(yaw_deg)
    for kwargs in ({"roll": 0.0, "pitch": 0.0, "yaw": yaw},
                   {"pitch": 0.0, "yaw": yaw, "roll": 0.0},
                   {"yaw": yaw}):
        try:
            return unreal.Rotator(**kwargs)
        except Exception:
            continue
    return unreal.Rotator(0.0, 0.0, yaw)


def spawn_landmark_mesh(actor_sub, site, info):
    """Spawn a landmark mesh: XY scale + Z scale, base exactly on z = 0.

    scale_xy / scale_z come from the site (towers: fixed 0.60 m of city per
    mesh cm horizontally + a Z scale to their target height; gas station: one
    UNIFORM scale). The actor is placed through locate_actor_for_center() with
    the SAME scale3 it is given and a pure-YAW rotator (see _yaw_rotator), so
    the mesh's GEOMETRY bottom sits on the ground whatever the import pivot is.
    """
    mesh = info["mesh"]
    sxy = float(site["scale_xy"])
    sz = float(site["scale_z"])
    height_cm = (float(info["max"][2]) - float(info["min"][2])) * sz
    target = unreal.Vector(float(site["z"]) * 100.0, float(site["x"]) * 100.0,
                           height_cm / 2.0)
    loc = locate_actor_for_center(target, mesh, (sxy, sxy, sz),
                                  site["yaw_deg"])
    actor = spawn_actor(actor_sub, unreal.StaticMeshActor, loc,
                        _yaw_rotator(site["yaw_deg"]),
                        "RC_Landmark_%s" % site["row_id"])
    try:
        actor.set_folder_path("%s/Buildings/Landmark" % GEN_FOLDER)
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    try:
        actor.set_actor_scale3d(unreal.Vector(sxy, sxy, sz))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    force_block_all(actor)
    return actor


def landmark_base_z(actor):
    """Measured world base Z (cm) of a placed actor's geometry box."""
    try:
        origin, extent = actor.get_actor_bounds(False)
        return float(origin.z) - float(extent.z)
    except Exception:
        return None


def plan_landmark(meshes, walls, roads, layout):
    """Resolve + log BOTH landmark tower sites once per build.

    Returns {"tower": site, "tower2": site2} with either value None when that
    tower's asset is missing or no legal site exists. Tower 1 keeps its
    original search; tower 2 is composed around tower 1 (>= 70 m away, the
    opposite side of the escape route, ahead of the spawn, wide side facing
    the route, empty lot preferred).
    """
    plans = {}
    if getattr(meshes, "landmark", None) is None:
        warn("Landmark: tower 1 (%s) NOT spawned: the mesh asset %s is not "
             "available (re-run Content/Python/import_ruined_skyscraper.py)"
             % (LANDMARK_NAME, LANDMARK_ASSET))
    site1 = landmark_site(meshes, walls, roads, layout)
    if site1 is not None:
        site1["name"] = LANDMARK_NAME
        plans["tower"] = site1
    elif getattr(meshes, "landmark", None) is not None:
        warn("Landmark: tower 1 (%s) NOT spawned: no legal site"
             % LANDMARK_NAME)
    if getattr(meshes, "landmark2", None) is None:
        warn("Landmark: tower 2 (%s) NOT spawned: the mesh asset %s is not "
             "available (re-run Content/Python/import_ruined_skyscraper.py)"
             % (LANDMARK2_NAME, LANDMARK2_ASSET))
    site2 = landmark_site2(meshes, walls, roads, layout, LANDMARK_TOWERS[1],
                           site1)
    if site2 is not None:
        site2["name"] = LANDMARK2_NAME
        # With no tower 1 there is no gap to report: landmark_site2 leaves
        # gap_to_t1 at its 999 m sentinel in that case.
        site2["t1_present"] = site1 is not None
        plans["tower2"] = site2
    elif getattr(meshes, "landmark2", None) is not None:
        warn("Landmark: tower 2 (%s) NOT spawned: no legal site"
             % LANDMARK2_NAME)
    if getattr(meshes, "landmark3", None) is None:
        warn("Landmark: gas station (%s) NOT spawned: the mesh asset %s is "
             "not available (re-run Content/Python/"
             "import_ruined_skyscraper.py)" % (LANDMARK3_NAME,
                                               LANDMARK3_ASSET))
    site3 = landmark_site3(meshes, walls, roads, layout, site1, site2)
    if site3 is not None:
        site3["name"] = LANDMARK3_NAME
        site3["t1_present"] = False
        site3["row_id"] = _gas_row_id(site3, site1, site2)
        plans["station"] = site3
    elif getattr(meshes, "landmark3", None) is not None:
        warn("Landmark: gas station (%s) NOT spawned: no legal site"
             % LANDMARK3_NAME)
    # Fourth landmark: the user's dilapidated building. It keeps clear of every
    # landmark already sited (tower 1, tower 2, gas station) and REPLACES the
    # building rows under its footprint (see landmark_site4).
    if getattr(meshes, "landmark4", None) is None:
        warn("Landmark: dilapidated building (%s) NOT spawned: the mesh asset "
             "%s is not available (re-run Content/Python/"
             "import_ruined_skyscraper.py)" % (LANDMARK4_NAME,
                                               LANDMARK4_ASSET))
    site4 = landmark_site4(
        meshes, walls, roads, layout, LANDMARK_TOWERS[3],
        ((site1, LANDMARK4_MIN_GAP_T1_M),
         (site2, LANDMARK4_MIN_GAP_T2_M),
         (site3, LANDMARK4_MIN_GAP_T3_M)))
    if site4 is not None:
        site4["name"] = LANDMARK4_NAME
        site4["t1_present"] = site1 is not None
        # Reported through the existing "gap_to_tower1_m" log field: it is the
        # smallest gap to ANY earlier landmark (towers and station).
        if "gap_to_prior_m" in site4:
            site4["gap_to_t1"] = site4["gap_to_prior_m"]
        plans["tower4"] = site4
    elif getattr(meshes, "landmark4", None) is not None:
        warn("Landmark: dilapidated building (%s) NOT spawned: no legal site"
             % LANDMARK4_NAME)
    # Fifth landmark: the user's corner market. Same replace-existing
    # semantics as landmark 4, keeps clear of all four earlier landmarks.
    if getattr(meshes, "landmark5", None) is None:
        warn("Landmark: corner market (%s) NOT spawned: the mesh asset "
             "%s is not available (re-run Content/Python/"
             "import_ruined_skyscraper.py)" % (LANDMARK5_NAME,
                                               LANDMARK5_ASSET))
    site5 = landmark_site5(
        meshes, walls, roads, layout, LANDMARK_TOWERS[4],
        ((site1, LANDMARK5_MIN_GAP_T1_M),
         (site2, LANDMARK5_MIN_GAP_T2_M),
         (site3, LANDMARK5_MIN_GAP_T3_M),
         (site4, LANDMARK5_MIN_GAP_T4_M)))
    if site5 is not None:
        site5["name"] = LANDMARK5_NAME
        site5["t1_present"] = site1 is not None
        if "gap_to_prior_m" in site5:
            site5["gap_to_t1"] = site5["gap_to_prior_m"]
        plans["tower5"] = site5
    elif getattr(meshes, "landmark5", None) is not None:
        warn("Landmark: corner market (%s) NOT spawned: no legal site"
             % LANDMARK5_NAME)
    for which, site in sorted(plans.items()):
        extra = ""
        if site.get("t1_present") and "gap_to_t1" in site:
            extra += " gap_to_tower1_m=%.1f" % site["gap_to_t1"]
        if site.get("ahead_m") is not None:
            extra += " ahead_of_spawn_m=%.1f road_gap_m=%.1f" % (
                site["ahead_m"], site.get("road_gap_m", 0.0))
        log("Landmark: %s row=%s height_m=%.1f world_centre_cm=(x=%.0f, "
            "y=%.0f) world_size_m=(%.1f east x %.1f south x %.1f tall) "
            "base_z_cm=0.0 scale_xy=%.2f scale_z=%.2f yaw=%.0f "
            "gap_to_spawn_m=%.1f%s"
            % (site["name"], site["row_id"], site["height"],
               site["z"] * 100.0, site["x"] * 100.0,
               site["half_east"] * 2.0, site["half_south"] * 2.0,
               site["height"], site["scale_xy"], site["scale_z"],
               site["yaw_deg"], site["gap_to_spawn"], extra))
        if site["removed"]:
            log("Landmark: %s skipped %d overlapping row(s): %s"
                % (site["name"], len(site["removed"]),
                   ", ".join(site["removed"])))
    return plans


def _hash01(text):
    """Deterministic 0..1 hash of a string (stable across processes)."""
    h = 2166136261
    for ch in str(text).encode("utf-8"):
        h = ((h ^ ch) * 16777619) & 0xFFFFFFFF
    return (h & 0xFFFFFF) / float(0x1000000)


def choose_building_mesh(meshes, wid, district, height_m):
    """Deterministic mesh choice for a 'building' row (None -> cube fallback).

    District character first (commercial -> towers, industrial -> warehouses,
    residential -> apartments), then height, then a stable per-id jitter so a
    block mix stays varied between rebuilds.
    """
    avail = getattr(meshes, "buildings", None) or {}
    if not avail:
        return None
    dist = str(district or "").strip().upper()
    jitter = _hash01(wid)
    if dist in ("C1", "B1", "B2", "C2", "D1"):
        prefs = ["Skyscraper", "Office", "Shops", "Hotel", "Collapsed"]
    elif dist in ("E1", "E2", "F1", "F2"):
        prefs = ["Warehouse", "Shops", "Collapsed", "Hotel"]
    elif dist in ("E3", "F3", "E4", "F4", "D3", "D4"):
        prefs = ["Apartment", "Townhouse", "Shops", "Hotel", "Collapsed"]
    elif dist in ("A1", "A2", "A3", "A4", "B3", "B4", "C3", "C4", "D2"):
        prefs = ["Shops", "Apartment", "Townhouse", "Collapsed", "Office"]
    elif dist.startswith("SKY"):
        prefs = ["Skyscraper", "Office", "Apartment", "Hotel"]
    else:
        prefs = ["Skyscraper", "Office", "Apartment", "Townhouse", "Hotel",
                 "Warehouse", "Shops", "Collapsed"]
    if height_m >= 22.0:
        prefs = ["Skyscraper", "Office", "Hotel"] + prefs
    elif height_m <= 7.5:
        prefs = ["Warehouse", "Shops", "Townhouse", "Collapsed"] + prefs
        if dist in ("E3", "F3", "E4", "F4"):
            prefs = ["Apartment", "Townhouse"] + prefs
    # Rotate the preference list by the stable hash for variety, except when
    # the height strongly prefers one mesh (then keep it first).
    if 7.5 < height_m < 22.0:
        k = int(jitter * len(prefs)) % len(prefs)
        prefs = prefs[k:] + prefs[:k]
    for name in prefs:
        if name in avail:
            return name
    return None


def yaw_rotate(yaw_deg, vx, vy):
    """Rotate a 2D (X, Y) vector by UE yaw: local X -> (cos, sin)."""
    a = math.radians(float(yaw_deg))
    ca, sa = math.cos(a), math.sin(a)
    return (vx * ca - vy * sa, vx * sa + vy * ca)


def building_fit_scales(info, size_m, quarter_turn_deg=0.0):
    """Uncapped per-axis fit of `info`'s mesh into a row box.

    Returns (raw_scale, extra_deg, (target_x, target_y, target_z)) in UE cm.
    target_x/target_y are the UE X (layout z, north-south) and UE Y (layout x,
    east-west) extents the mesh is fitted to; extra_deg is the 90 degree yaw
    added so the mesh's LONG horizontal axis lines up with the footprint's long
    axis (keeps the silhouette less distorted).

    quarter_turn_deg is an optional extra 90 deg rotation chosen by the caller
    (filler variety). It is folded into the same axis-alignment test, so the
    footprint fit always accounts for the final orientation: a 90 degree turn
    swaps the target extents, never the mesh's need to fill them.
    """
    sx, sz, h = (max(float(size_m[0]), 0.01), max(float(size_m[1]), 0.01),
                 max(float(size_m[2]), 0.01))
    msize = info["size"]          # cm, mesh local axes (X fwd, Y right, Z up)
    mesh_long_x = msize[0] >= msize[1]
    foot_long_x = sz >= sx
    extra = 90.0 if (mesh_long_x != foot_long_x) else 0.0
    quarter = (float(quarter_turn_deg) % 180.0)
    if (extra + quarter) % 180.0 == 0.0:
        target_x, target_y = sz * 100.0, sx * 100.0
    else:
        target_x, target_y = sx * 100.0, sz * 100.0
    target_z = h * 100.0
    raw = (target_x / msize[0], target_y / msize[1], target_z / msize[2])
    return raw, extra, (target_x, target_y, target_z)


def cap_fit_scale(raw, cap):
    """Downward-only distortion cap on a per-axis fit scale triple.

    Guarantees max(scale)/min(scale) <= max(cap, 1.0) while ONLY ever shrinking
    an axis: no axis is stretched past what the exact fit asked for, so the
    mesh can never end up poking outside its row box.

      1. the larger horizontal axis is shrunk so it is at most cap x the
         smaller one (an elongated footprint stops squashing the building);
      2. Z is shrunk so it is at most cap x the horizontal mean (a tall row
         stops stretching the building into a skyscraper);
      3. if Z is nevertheless far BELOW the horizontal mean (a low, wide row),
         both horizontals are shrunk to cap x Z, so the building cannot be
         flattened into a slab either.

    The result is the mesh's own proportions within +/-cap; whatever is left
    uncovered is empty row space around the building, which is the intended
    trade (a smaller natural building instead of a melted one).
    """
    sx, sy, sz = float(raw[0]), float(raw[1]), float(raw[2])
    cap = max(float(cap), 1.0)
    lo = min(sx, sy)
    if lo > 0.0:
        sx = min(sx, lo * cap)
        sy = min(sy, lo * cap)
    mean_xy = math.sqrt(sx * sy)
    sz = min(sz, mean_xy * cap)
    if sz > 0.0:
        sx = min(sx, sz * cap)
        sy = min(sy, sz * cap)
    return (sx, sy, sz)


def spawn_building_mesh(actor_sub, label, center_loc, size_m, yaw_deg, info,
                        subfolder="Buildings", material=None, xy_jitter=None,
                        max_distortion=None, quarter_turn_deg=0.0):
    """Spawn one imported building mesh filling an exact footprint + height.

    center_loc: unreal.Vector of the target box centre (UE cm).
    size_m: (sx, sz, h) target box size in layout meters; sx is the layout
        x (east-west) extent, sz the layout z (north-south) extent.
    The mesh bounds (origin + size) drive a non-uniform scale plus a location
    offset so the mesh bounding box fills the row box exactly even when the
    asset pivot/origin is off-centre, honouring rot_deg.

    xy_jitter: optional (fx, fy) multipliers applied to the HORIZONTAL scale
        only, so repeated filler meshes are not pixel-identical clones. The Z
        scale is never touched (the row height must still be filled exactly),
        and the bbox-centre offset uses the jittered scale so the geometry stays
        centred on the row. Default None = exact fit (landmark / shell path).

    max_distortion: optional cap (e.g. FILLER_MAX_AXIS_DISTORTION) that clamps
    the per-axis scale so the mesh keeps its own proportions (see
    cap_fit_scale). Default None = exact box fit, which is what the landmark
    and shell callers want. When a cap is active the mesh no longer fills the
    row: it is centred on the row footprint and its base still sits on the row
    ground plane, leaving empty row space around it.

    quarter_turn_deg: optional extra yaw (90 degree steps) for variety; the
    footprint fit accounts for it (see building_fit_scales).

    NOTE: uses the real measured bounds centre, so an asset whose pivot is at
    its min corner (as SM_Cube/SM_Plane are) lands correctly too.
    """
    raw, extra, _target = building_fit_scales(info, size_m, quarter_turn_deg)
    msize = info["size"]          # cm, mesh local axes (X fwd, Y right, Z up)
    morigin = info["origin"]      # cm, mesh local axes: bounds CENTRE
    scale = raw
    if max_distortion is not None:
        scale = cap_fit_scale(scale, max_distortion)
    if xy_jitter is not None:
        # Horizontal-only per-row scale jitter (filler variety): Z untouched.
        # Applied AFTER the cap, then re-capped, so the jitter can never
        # reintroduce a melted axis.
        scale = (scale[0] * float(xy_jitter[0]),
                 scale[1] * float(xy_jitter[1]), scale[2])
        if max_distortion is not None:
            scale = cap_fit_scale(scale, max_distortion)
    total_yaw = float(yaw_deg) + extra + (float(quarter_turn_deg) % 360.0)
    # Offset the mesh bbox centre back onto the target box centre.
    cx_local = morigin[0] * scale[0]
    cy_local = morigin[1] * scale[1]
    # Vertical: keep the mesh BASE on the row's ground plane (row box bottom)
    # so a clamped, smaller building still stands on the ground instead of
    # floating. For an exact fit this is identical to centring the bbox.
    #   row box bottom   = center_loc.z - h*100/2
    #   local bbox min z = morigin[2] - msize[2]/2   (morigin is the bounds
    #                      CENTRE, so the min corner is centre - size/2)
    # Local Z is unaffected by yaw, so this needs no rotation.
    h_cm = max(float(size_m[2]), 0.01) * 100.0
    row_base_z = center_loc.z - h_cm / 2.0
    cz_local = row_base_z - (morigin[2] - msize[2] / 2.0) * scale[2]
    rx, ry = yaw_rotate(total_yaw, cx_local, cy_local)
    actor_loc = unreal.Vector(center_loc.x - rx, center_loc.y - ry, cz_local)
    actor = spawn_actor(
        actor_sub, unreal.StaticMeshActor, actor_loc,
        unreal.Rotator(0.0, total_yaw, 0.0), label)
    try:
        actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(info["mesh"])
    if material is not None:
        # Per-actor tint instance overrides every slot of the imported mesh.
        n_slots = 1
        try:
            n_slots = max(1, len(info["mesh"].get_editor_property(
                "static_materials")))
        except Exception:
            n_slots = 1
        for slot in range(n_slots):
            try:
                comp.set_material(slot, material)
            except Exception as exc:
                if slot == 0:
                    warn("material override failed on %s: %s" % (label, exc))
                break
    try:
        actor.set_actor_scale3d(unreal.Vector(scale[0], scale[1], scale[2]))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    force_block_all(actor)
    return actor


def force_block_all(actor, nav=True):
    """Make a spawned wall piece block Pawn + Visibility + physics + navmesh.

    Collision per kind could not be inspected from script (no RHI in the
    commandlet), so every blocking wall actor gets an explicit runtime
    guarantee here instead of relying on the mesh asset default:
      * collision profile 'BlockAll' (blocks Pawn, Visibility, Camera,
        PhysicsBody, WorldStatic/Dynamic),
      * collision enabled QUERY_AND_PHYSICS,
      * explicit per-channel BLOCK on Pawn/Visibility/WorldStatic/Camera,
      * bCanEverAffectNavigation so the navmesh is carved by the wall.
    Returns True when at least one blocking setting was applied.
    """
    comp = None
    try:
        comp = actor.static_mesh_component
    except Exception:
        return False
    if comp is None:
        return False
    ok = False
    for setter in (
            lambda: comp.set_collision_profile_name("BlockAll"),
            lambda: comp.set_editor_property("collision_profile_name",
                                             "BlockAll")):
        try:
            setter()
            ok = True
            break
        except Exception:
            pass
    try:
        comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
        ok = True
    except Exception:
        pass
    resp_block = None
    for enum_name in ("CollisionResponse", "CollisionResponseType"):
        enum = getattr(unreal, enum_name, None)
        if enum is not None and hasattr(enum, "ECR_BLOCK"):
            resp_block = enum.ECR_BLOCK
            break
    chan_enum = getattr(unreal, "CollisionChannel", None)
    if resp_block is not None and chan_enum is not None:
        for chan_name in ("ECC_PAWN", "ECC_VISIBILITY", "ECC_WORLD_STATIC",
                          "ECC_CAMERA", "ECC_PHYSICS_BODY"):
            chan = getattr(chan_enum, chan_name, None)
            if chan is None:
                continue
            try:
                comp.set_collision_response_to_channel(chan, resp_block)
                ok = True
            except Exception:
                pass
    if nav:
        for setter in (
                lambda: comp.set_can_ever_affect_navigation(True),
                lambda: comp.set_editor_property("can_ever_affect_navigation",
                                                 True)):
            try:
                setter()
                break
            except Exception:
                pass
        try:
            comp.set_editor_property("affect_navigation_when_hidden", True)
        except Exception:
            pass
    return ok


def wall_on_city_edge(x, z, sx, sz):
    """True when a row's footprint sits within the city-edge band.

    Imported Tripo buildings are hollow low-poly shells (one ~8k-tri mesh for a
    whole tower, window/bay openings modelled as real holes in the geometry).
    A player at the city edge walks right up against these: at 15 x 15 x 55 m
    they read as dark thin vertical frames with gaps, and their
    complex-as-simple collision lets pawns through the same holes. Rows inside
    CITY_EDGE_BAND_M of the map boundary are therefore rebuilt as SOLID box
    geometry (exact same footprint, so no route/collision volume changes).
    """
    band = CITY_EDGE_BAND_M
    hx, hz = abs(float(sx)) / 2.0, abs(float(sz)) / 2.0
    x, z = float(x), float(z)
    return (x - hx < band or x + hx > CITY_W_M - band
            or z - hz < band or z + hz > CITY_H_M - band)


# Rows that must be solid box geometry even though their kind is 'building':
# the river-gate flanking towers are 6 x 6 x 8.5 m blocks the player runs
# right past, so a hollow shell with window holes would be see-through there.
FORCE_SOLID_BOX_IDS = ("GATE_TOWER_W", "GATE_TOWER_E")


def wall_is_solid_box(wid, x, z, sx, sz):
    """True when a 'building' row must be rebuilt as a SOLID greybox box."""
    if str(wid or "").strip().upper() in FORCE_SOLID_BOX_IDS:
        return True
    return wall_on_city_edge(x, z, sx, sz)


def spawn_box(actor_sub, meshes, label, loc, size_m, yaw_deg=0.0,
              mesh=None, mat=None, subfolder="Blocks", block=False):
    """Spawn a box whose GEOMETRY box is centred exactly on `loc`.

    `loc` is the intended centre of the solid geometry (cm). The
    LevelPrototyping SM_Cube has a MIN-CORNER pivot, so the actor is placed at
    locate_actor_for_center(loc, ...): the measured pivot->AABB-centre offset,
    scaled and rotated with the actor, is subtracted. For a centred mesh the
    offset is zero and this degenerates to placing the actor at `loc`.
    """
    use_mesh = mesh or meshes.cube
    sx, sy, sz = (max(float(size_m[0]), 0.01) * METERS_TO_SCALE,
                  max(float(size_m[1]), 0.01) * METERS_TO_SCALE,
                  max(float(size_m[2]), 0.01) * METERS_TO_SCALE)
    # UE box axes: X = south (three z), Y = east (three x).
    scale3 = (sy, sx, sz)
    actor_loc = locate_actor_for_center(loc, use_mesh, scale3, yaw_deg)
    actor = spawn_actor(
        actor_sub, unreal.StaticMeshActor, actor_loc,
        unreal.Rotator(0.0, float(yaw_deg), 0.0), label)
    try:
        actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(use_mesh)
    if mat is not None:
        try:
            comp.set_material(0, mat)
        except Exception:
            pass
    try:
        actor.set_actor_scale3d(unreal.Vector(scale3[0], scale3[1], scale3[2]))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    if block:
        force_block_all(actor)
    return actor


def build_ground(actor_sub, meshes):
    """Ground slab centred on the city, apron on all four sides.

    SM_Plane also carries a MIN-CORNER pivot (same pack as SM_Cube), so the
    actor is placed through locate_actor_for_center(): without that correction
    the plane grew from the city centre towards +X/+Y only and left the north
    and west quadrants with no ground at all.
    """
    center = city_center_ue()
    scale3 = ((CITY_H_M + 120.0) * METERS_TO_SCALE,
              (CITY_W_M + 120.0) * METERS_TO_SCALE, 1.0)
    target = unreal.Vector(center.x, center.y, -2.0)
    actor_loc = locate_actor_for_center(target, meshes.plane, scale3, 0.0)
    actor = spawn_actor(actor_sub, unreal.StaticMeshActor, actor_loc,
                        label="RC_Ground")
    comp = actor.static_mesh_component
    comp.set_static_mesh(meshes.plane)
    gm = surf(meshes, "dirt_ground", meshes.ground_mat)
    if gm is not None:
        try:
            comp.set_material(0, gm)
        except Exception as exc:
            warn("ground material assign failed: %s" % exc)
    # Plane geometry spans 1 m; scale to full 240 x 360 m + margin apron.
    try:
        actor.set_actor_scale3d(unreal.Vector(scale3[0], scale3[1], scale3[2]))
    except Exception:
        pass
    b = mesh_local_bounds(meshes.plane)
    log("ground plane %.0fx%.0f m + apron (plane local bounds %s)"
        % (CITY_H_M, CITY_W_M, "n/a" if b is None else
           "min(%.0f,%.0f,%.0f) max(%.0f,%.0f,%.0f)" % (b[0][0], b[0][1],
                                                        b[0][2], b[1][0],
                                                        b[1][1], b[1][2])))
    return actor


def build_roads(actor_sub, meshes, roads):
    count = 0
    for i, r in enumerate(roads):
        x = f_float(r, "x_m", CITY_W_M / 2.0)
        z = f_float(r, "z_m", CITY_H_M / 2.0)
        sx = f_float(r, "size_x_m", 8.0)
        sz = f_float(r, "size_z_m", 8.0)
        name = f(r, "name", f(r, "id", "road_%d" % i))
        loc = three_to_ue(x, z, 5.0)  # thin slab just above ground
        mat = surf(meshes, "asphalt_ground", meshes.grey2_mat)
        spawn_box(actor_sub, meshes, "RC_Road_%s" % name, loc,
                  (sx, sz, 0.1), f_float(r, "rot_deg", 0.0),
                  mesh=meshes.cube, mat=mat, subfolder="Roads")
        count += 1
    log("roads: %d" % count)
    return count


def build_walls(actor_sub, meshes, walls, roads=None, layout=None):
    count = 0
    n_mesh = 0
    n_enterable = 0
    n_user_glb = 0
    n_landmark = 0
    n_landmark_removed = 0
    n_cube_fallback = 0
    edge_fallback = 0
    n_block = 0
    n_no_model = 0
    # Filler rows dropped because their footprint needs more per-axis scale
    # distortion than FILLER_MAX_AXIS_DISTORTION (see cap_fit_scale). An empty
    # lot beats a melted, walkable-roof building.
    n_distortion_dropped = 0
    distortion_dropped_ids = []
    # Cross-row state for the filler pool: the mesh names of the two most
    # recently placed filler rows, so the mesh pick can refuse to repeat one
    # of them side by side.
    filler_prev_names = []
    used = {}
    # Which 'building' rows become enterable structures (needs the imported
    # SM_Struct_* set and the road graph for facing). Empty when the assets are
    # missing: every row then keeps its current shell/box treatment.
    # Enterable SM_Struct_* placements are OFF when the user GLB pool is
    # active: the user asked for EVERY building to be one of their own GLBs.
    # The plan still feeds meshes.enterable_plan_hint only when non-empty.
    if getattr(meshes, "user_glb_pool", None):
        enterable = {}
        log("enterable structures replaced by user GLB pool")
    else:
        enterable = plan_enterables(meshes, walls, roads or [])
    # Published BEFORE the landmark search so the second tower can block the
    # enterable structures' footprints (they are already placed and must not
    # be covered by it).
    meshes.enterable_plan_hint = enterable
    # LANDMARK: the one BIG ruined skyscraper. It claims ONE site (logged as
    # "Landmark:" on every build) and any other removable row its footprint
    # would overlap is skipped. None only when the mesh asset is missing.
    landmark_plans = plan_landmark(meshes, walls, roads or [], layout or {})
    meshes.landmark_plan = landmark_plans
    # row_id -> (site, info) for every tower that has a site this build.
    landmark_by_row = {}
    for which, info_attr in (("tower", "landmark"),
                             ("tower2", "landmark2"),
                             ("station", "landmark3"),
                             ("tower4", "landmark4"),
                             ("tower5", "landmark5")):
        site = landmark_plans.get(which)
        if site is None:
            continue
        landmark_by_row[site["row_id"]] = (site, getattr(meshes, info_attr))
    landmark_removed = set()
    for _s in landmark_plans.values():
        landmark_removed.update(_s["removed"])
    landmark_removed -= set(landmark_by_row)
    wall_ids = set(str(f(w, "id", "wall_%d" % i)).strip()
                   for i, w in enumerate(walls))
    # Landmarks whose site covers NO Walls.csv row (e.g. the gas station on an
    # empty lot) cannot be spawned from inside the row loop, so they are
    # placed here instead. Same helper, same log line.
    for _rid, (_site, _info) in sorted(landmark_by_row.items()):
        if _rid in wall_ids or _info is None:
            continue
        actor = spawn_landmark_mesh(actor_sub, _site, _info)
        base_z = landmark_base_z(actor)
        log("Landmark: placed %s row=%s world_centre_cm=(x=%.0f, y=%.0f) "
            "world_size_m=(%.1f east x %.1f south x %.1f tall) "
            "base_z_cm=%s scale_xy=%.2f scale_z=%.2f yaw=%.0f actor=%s"
            % (_site["name"], _site["row_id"], _site["z"] * 100.0,
               _site["x"] * 100.0, _site["half_east"] * 2.0,
               _site["half_south"] * 2.0, _site["height"],
               "n/a" if base_z is None else "%.1f" % base_z,
               _site["scale_xy"], _site["scale_z"], _site["yaw_deg"],
               actor.get_name()))
        used[_site["name"]] = used.get(_site["name"], 0) + 1
        # n_landmark is tallied once, below, for every non-row landmark.
    for i, w in enumerate(walls):
        x = f_float(w, "x_m", CITY_W_M / 2.0)
        z = f_float(w, "z_m", CITY_H_M / 2.0)
        sx = f_float(w, "size_x_m", 4.0)
        sz = f_float(w, "size_z_m", 4.0)
        h = f_float(w, "height_m", 3.0)
        yaw = f_float(w, "rot_deg", 0.0)
        ymin = f_float(w, "ymin", 0.0)
        kind = str(f(w, "kind", "block")).strip().lower()
        wid = f(w, "id", "wall_%d" % i)
        district = str(f(w, "district", "")).strip()
        # Row kinds that must read as a continuous solid barrier and always
        # block pawns. Anything else (ruin / rubble / pillar / overhead ...)
        # stays as-is.
        blocking = kind in BLOCKING_WALL_KINDS
        if blocking:
            # No sliver walls: a 1 m-thick wall cannot be read from 20 m away
            # and thin box collision can be tunnelled past a fast pawn.
            if sx < MIN_BLOCKING_THICKNESS_M:
                sx = MIN_BLOCKING_THICKNESS_M
            if sz < MIN_BLOCKING_THICKNESS_M:
                sz = MIN_BLOCKING_THICKNESS_M
        # Box centre: base sits at ymin (overhead kinds float: canopy/deck/roof).
        loc = three_to_ue(x, z, ymin * 100.0 + h * 100.0 / 2.0)
        # The imported Tripo building meshes are hollow low-poly shells whose
        # window/bay openings are real holes in the geometry. Scaled up to a
        # 15 x 15 x 55 m backdrop they render as dark thin vertical frames
        # with gaps, and their complex-as-simple collision lets pawns through
        # those holes. Every building row on the city edge (the "skyline ring
        # backdrop" fill rows a player actually walks up to) is therefore
        # rebuilt as SOLID greybox box geometry, and every building row gets
        # explicit BlockAll collision.
        # Enterable structures first: a row that fits a real-interior structure
        # becomes that structure (walkable ground floor, per-poly collision,
        # openings turned towards the nearest road). The city-edge skyline and
        # the gate towers were excluded from the plan, so they stay solid boxes.
        # Any row the landmark tower would overlap is skipped entirely ("just
        # clear some buildings"): the removable kinds only, so the walls, the
        # escape route and the gate set pieces can never be removed.
        if str(wid).strip() in landmark_removed:
            # Counted as built: the row was processed and deliberately removed
            # (cleared for the landmark tower), so the CSV-vs-built tally in
            # validate() stays exact.
            n_landmark_removed += 1
            count += 1
            continue
        # A landmark row: one of the two BIG skyscrapers, footprint centred on
        # its site, base on the ground, height / scale from its own spec.
        lm = landmark_by_row.get(str(wid).strip())
        if lm is not None:
            lm_site, lm_info = lm
            actor = spawn_landmark_mesh(actor_sub, lm_site, lm_info)
            base_z = landmark_base_z(actor)
            log("Landmark: placed %s row=%s world_centre_cm=(x=%.0f, y=%.0f) "
                "world_size_m=(%.1f east x %.1f south x %.1f tall) "
                "base_z_cm=%s scale_xy=%.2f scale_z=%.2f yaw=%.0f actor=%s"
                % (lm_site["name"], lm_site["row_id"],
                   lm_site["z"] * 100.0, lm_site["x"] * 100.0,
                   lm_site["half_east"] * 2.0, lm_site["half_south"] * 2.0,
                   lm_site["height"],
                   "n/a" if base_z is None else "%.1f" % base_z,
                   lm_site["scale_xy"], lm_site["scale_z"],
                   lm_site["yaw_deg"], actor.get_name()))
            used[lm_site["name"]] = used.get(lm_site["name"], 0) + 1
            n_landmark += 1
            count += 1
            continue
        # USER-GLB POOL: when the user's own building GLBs are available every
        # 'building' row becomes one of them (no Tripo shells, no enterable
        # SM_Struct_*, no greybox). Deterministic per row id so regeneration
        # is stable. Landmark rows and GATE_/START_ set pieces keep priority.
        pool = getattr(meshes, "user_glb_pool", None) or {}
        if (kind == "building" and pool
                and not str(wid).upper().startswith(("GATE_", "START_"))
                and str(wid).strip().upper() not in FORCE_SOLID_BOX_IDS):
            pool_names = sorted(pool)
            # ANTI-ADJACENCY mesh pick (deterministic, no counter state):
            # the flat hash picks a base index; if that mesh is the SAME as
            # one of the two most recently placed FILLER rows, the pick is
            # re-rolled by a stride derived from the row's OWN hash plus the
            # number of consecutive collisions, so identical clones never
            # stand side by side and regeneration stays bit-stable.
            base_idx = int(_hash01(str(wid) + "|glb") *
                           len(pool_names)) % len(pool_names)
            # The re-roll is (base + number of consecutive collisions) mod
            # pool size: both terms are deterministic (the row's own hash and
            # the already-placed neighbours), never a running RNG.
            chain_total = 0
            pname = pool_names[base_idx]
            for _attempt in range(len(pool_names)):
                pname = pool_names[(base_idx + chain_total) % len(pool_names)]
                if pname not in filler_prev_names:
                    break
                chain_total += 1
            pinfo = pool[pname]
            # MELT GUARD: the raw per-axis fit needed by this row, measured in
            # its BEST orientation (quarter turn 0 = long axis on long axis).
            # When the footprint is also strongly elongated AND the fit would
            # need more than the distortion cap, the row is DROPPED (nothing
            # spawned, counted) - an empty lot reads better than a melted
            # building whose roof becomes a walkable ramp (UE WalkableFloorAngle
            # ~45 deg turns any shallow roof slope into a hill zombies climb).
            raw_scale, _extra, _targets = building_fit_scales(
                pinfo, (sx, sz, h), 0.0)
            _smax, _smin = max(raw_scale), min(raw_scale)
            need_ratio = (_smax / _smin) if _smin > 0.0 else 1.0
            aspect = max(sx, sz) / max(min(sx, sz), 0.01)
            if (aspect > FILLER_ASPECT_DROP
                    and need_ratio > FILLER_MAX_AXIS_DISTORTION):
                n_distortion_dropped += 1
                distortion_dropped_ids.append(str(wid))
                # Counted as a processed row so the CSV-vs-built tally in
                # validate() still matches exactly one built row per CSV row.
                count += 1
                continue
            # Remember this row as one of the two most recent filler rows (only
            # rows that actually SPAWN a building occupy a slot).
            filler_prev_names = ([pname] + filler_prev_names)[:2]
            # FILLER VARIETY without new meshes: the pool is only three
            # non-landmark GLBs, so 157 rows would otherwise be identical
            # clones.
            #   * quarter turn in 90 degree steps (the fit accounts for it) and
            #     a +/-8 deg yaw jitter, so no two neighbours share a heading;
            #   * an independent horizontal scale jitter in [0.85, 1.15] per
            #     axis, applied AFTER the distortion cap and re-capped, so the
            #     jitter can never reintroduce a melted shape;
            #   * the distortion cap itself (spawn_building_mesh
            #     max_distortion) so the mesh keeps its own proportions; the
            #     row simply keeps a smaller building centred in it.
            # Landmark placements never go through here (they keep their exact
            # scale_xy / scale_z).
            quarter = 90.0 * (int(_hash01(str(wid) + "|qtr") * 4.0) % 4)
            yaw_jitter = (2.0 * _hash01(str(wid) + "|yjit") - 1.0) * \
                FILLER_YAW_JITTER_DEG
            jx = (1.0 - FILLER_XY_JITTER) + \
                (2.0 * FILLER_XY_JITTER) * _hash01(str(wid) + "|sjx")
            jy = (1.0 - FILLER_XY_JITTER) + \
                (2.0 * FILLER_XY_JITTER) * _hash01(str(wid) + "|sjy")
            spawn_building_mesh(actor_sub, "RC_Building_%s" % wid,
                                loc, (sx, sz, h), yaw + yaw_jitter, pinfo,
                                subfolder="Buildings/UserGLB",
                                xy_jitter=(jx, jy),
                                max_distortion=FILLER_MAX_AXIS_DISTORTION,
                                quarter_turn_deg=quarter)
            used["GLB:" + pname] = used.get("GLB:" + pname, 0) + 1
            n_user_glb += 1
            count += 1
            continue
        plan = enterable.get(str(wid).strip())
        if kind == "building" and plan is not None:
            spawn_enterable_mesh(actor_sub, "RC_Enterable_%s" % wid,
                                 x, z, plan["yaw_deg"], plan["scale"],
                                 plan["info"])
            used[plan["name"]] = used.get(plan["name"], 0) + 1
            n_enterable += 1
            count += 1
            continue
        if kind == "building" and not wall_is_solid_box(wid, x, z, sx, sz):
            name = choose_building_mesh(meshes, wid, district, h)
            info = getattr(meshes, "buildings", {}).get(name) if name else None
            if info is not None:
                tint_idx = int(_hash01(wid + "|tint") *
                               len(BUILDING_TINT_PALETTE))
                tint_mat = make_building_tint_instance(meshes, name,
                                                       tint_idx)
                spawn_building_mesh(actor_sub, "RC_Building_%s" % wid,
                                    loc, (sx, sz, h), yaw, info,
                                    material=tint_mat)
                used[name] = used.get(name, 0) + 1
                n_mesh += 1
                count += 1
                continue
            # No Tripo shell for this building row: the row is DROPPED (see
            # the NO_BOX_KINDS gate below), never filled with a greybox cube.
            n_cube_fallback += 1
            n_no_model += 1
            count += 1
            continue
        elif kind == "building":
            # City-edge / skyline backdrop / gate-tower row with no Tripo mesh
            # chain: dropped too when it is not a keep-box set piece.
            n_cube_fallback += 1
            edge_fallback += 1
        # --- NO prototype boxes for model-only kinds -----------------------
        # The user is replacing the greybox city with their own 3D models, so
        # a row of kind building / ruin / rubble / pillar / overhead / cylinder
        # / boxcar / prop that got no imported mesh spawns NOTHING at all
        # (it is counted as an intentionally removed row). Only the structural
        # barrier kinds (perimeter / bunker / blastdoor / barrier / fence) and
        # the GATE_ set pieces may still be prototype boxes.
        if kind in NO_BOX_KINDS and not str(wid).upper().startswith(
                KEEP_BOX_ID_PREFIXES):
            n_no_model += 1
            count += 1
            continue
        mesh = meshes.cube
        if kind in ("ramp", "stairs"):
            mesh = meshes.ramp or meshes.cube
        elif kind in ("pillar", "column", "cylinder", "tank"):
            mesh = meshes.cylinder or meshes.cube
        elif kind in ("chamfer", "ruin", "rubble"):
            mesh = meshes.chamfer or meshes.cube
        # --- surface material by id / kind -------------------------------
        fallback = meshes.grey_mat if (count % 2 == 0) else meshes.grey2_mat
        if wid.upper() == "STADIUM_FLOOR":
            mat = surf(meshes, "paving_ground", fallback)
        elif wid.upper() == "RIVER_BED":
            mat = surf(meshes, "water_ground", fallback)
        elif wid.upper() == "START_PAD":
            mat = surf(meshes, "asphalt_ground", fallback)
        else:
            mat = surf(meshes, wall_surface_key(kind, wid, district), fallback)
        spawn_box(actor_sub, meshes, "RC_Wall_%s" % wid, loc,
                  (sx, sz, h), yaw, mesh=mesh, mat=mat,
                  subfolder="Walls",
                  block=(blocking or kind == "building"))
        if blocking:
            n_block += 1
        count += 1
    # Intentionally removed rows (landmark overlap + rows with no imported
    # model) still count as BUILT for the CSV-vs-built tally in validate():
    # they were processed and deliberately dropped, not lost.
    meshes.walls_removed = n_no_model
    meshes.walls_landmark_removed = n_landmark_removed
    # Rows that no longer exist in the level (cleared for a landmark tower or
    # occupied by one), so later passes (interior hordes) never target a
    # vanished building.
    meshes.landmark_rows_gone = sorted(
        set(landmark_removed) | set(landmark_by_row))
    # Landmark sites that cover NO Walls.csv row were already placed above;
    # count them so the "landmark: N" tally matches what is in the level.
    n_landmark += sum(1 for _rid, (_s, _i) in landmark_by_row.items()
                      if _rid not in wall_ids and _i is not None)
    log("Boxes: removed %d rows (no imported model - no greybox stand-in)"
        % n_no_model)
    log("walls/blocks: %d (landmark: %d, landmark-overlap rows: %d, "
        "rows with no model removed: %d, enterable structures: %d, "
        "user GLB pool: %d, filler rows dropped for distortion: %d, "
        "shell meshes: %d, cube fallback: %d, "
        "explicitly blocking: %d)"
        % (count, n_landmark, n_landmark_removed, n_no_model, n_enterable,
           n_user_glb, n_distortion_dropped, n_mesh, n_cube_fallback, n_block))
    # Distortion cap report: which filler rows were left EMPTY rather than
    # stretched past FILLER_MAX_AXIS_DISTORTION, and confirmation that the
    # landmark placements are untouched by the filler-path changes.
    log("filler distortion cap: max axis ratio %.2f, aspect drop > %.2f; "
        "dropped %d row(s)%s; landmark placements unchanged (still %d)"
        % (FILLER_MAX_AXIS_DISTORTION, FILLER_ASPECT_DROP,
           n_distortion_dropped,
           (": " + ", ".join(distortion_dropped_ids))
           if distortion_dropped_ids else "",
           n_landmark))
    if used:
        log("building mesh mix: %s" % ", ".join(
            "%s=%d" % (k, used[k]) for k in sorted(used)))
    if enterable:
        log("enterable rows (%d): %s"
            % (len(enterable), ", ".join(
                "%s=%s/yaw%.0f/s%.2f" % (wid, p["name"], p["yaw_deg"],
                                         p["scale"])
                for wid, p in sorted(enterable.items()))))
    # Kept for the interior-horde pass (and the final report), which needs the
    # enterable rows' centres after the walls have been placed.
    meshes.enterable_plan = enterable
    return count


def build_navmesh(actor_sub):
    """NavMeshBoundsVolume covering the full 360x240 m city."""
    center = city_center_ue()
    loc = unreal.Vector(center.x, center.y, 400.0)
    actor = spawn_actor(actor_sub, unreal.NavMeshBoundsVolume, loc,
                        label="RC_NavMesh_City")
    # Default brush is 200x200x200 uu; scale to cover city + margin, 8 m tall.
    try:
        actor.set_actor_scale3d(unreal.Vector(
            (CITY_H_M * 100.0 + 2000.0) / 200.0,
            (CITY_W_M * 100.0 + 2000.0) / 200.0,
            800.0 / 200.0))
    except Exception as exc:
        warn("navmesh scale failed: %s" % exc)
    log("navmesh bounds covering %.0fx%.0f m" % (CITY_W_M, CITY_H_M))
    return actor


def build_spawns(actor_sub, spawns):
    count = {"player": 0, "marker": 0}
    if not spawns:  # A4 Ready-Line fallback: spec A4 depot soil.
        warn("spawns.csv empty; using crash-site fallback spawn")
        spawns = [{"id": "P1", "kind": "player", "x_m": "180",
                   "z_m": "222", "yaw_deg": "180"}]
    for i, s in enumerate(spawns):
        kind = str(f(s, "kind", "player")).strip().lower()
        x = f_float(s, "x_m", 180.0)
        z = f_float(s, "z_m", 222.0)
        yaw = f_float(s, "yaw_deg", 0.0)
        sid = f(s, "id", "%s_%d" % (kind, i))
        loc = three_to_ue(x, z, 100.0)
        if kind == "player":
            # Only real PlayerStarts: companions/checkpoint are markers so the
            # player can never spawn at D2 (S1 exit-critic major).
            actor = spawn_actor(actor_sub, unreal.PlayerStart, loc,
                                unreal.Rotator(0.0, yaw, 0.0),
                                "RC_Spawn_%s" % sid)
            try:
                actor.set_folder_path("%s/Spawns" % GEN_FOLDER)
            except Exception:
                pass
            count["player"] += 1
        else:
            # Companion/checkpoint markers: S3 reads Spawns.csv for transforms.
            try:
                actor = spawn_actor(actor_sub, unreal.TextRenderActor, loc,
                                    unreal.Rotator(0.0, 0.0, 0.0),
                                    "RC_Marker_%s" % sid)
                actor.set_folder_path("%s/Spawns" % GEN_FOLDER)
                comp = actor.text_render
                comp.text = unreal.Text(str(sid))
                comp.world_size = 220.0
            except Exception as exc:
                warn("spawn marker %s failed: %s" % (sid, exc))
            count["marker"] += 1
    log("spawns: %s" % count)
    return count


def spawn_marker(actor_sub, meshes, cpp_key, fallback_kind, label, loc,
                 size_m, yaw_deg=0.0, tint=None, subfolder="Markers"):
    """Spawn a C++ marker class by name; placeholder + warning if missing."""
    cls_path = CPP_CLASSES[cpp_key]
    cls = load_class_by_name(cls_path)
    if cls is not None:
        actor = spawn_actor(actor_sub, cls, loc,
                            unreal.Rotator(0.0, float(yaw_deg), 0.0), label)
        try:
            actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
        except Exception:
            pass
        return actor, True
    warn("class %s not compiled yet; placeholder StaticMeshActor for %s"
         % (cls_path, label))
    actor = spawn_box(actor_sub, meshes, label + "_PLACEHOLDER", loc, size_m,
                      yaw_deg, mesh=meshes.cylinder,
                      mat=surf(meshes, "paving_ground", meshes.grey2_mat),
                      subfolder=subfolder)
    try:
        actor.tags.append("RC_MISSING_" + cls_path.rsplit(".", 1)[-1])
    except Exception:
        pass
    return actor, False


def build_covers(actor_sub, meshes, covers):
    n, n_real = 0, 0
    for i, c in enumerate(covers):
        x = f_float(c, "x_m", CITY_W_M / 2.0)
        z = f_float(c, "z_m", CITY_H_M / 2.0)
        r = max(f_float(c, "radius_m", 3.0), 0.5)
        hx = f_float(c, "hx", 0.0)
        hz = f_float(c, "hz", 0.0)
        ex = hx * 2.0 if hx > 0.0 else r * 2.0
        ez = hz * 2.0 if hz > 0.0 else r * 2.0
        h = max(f_float(c, "height_m", 1.4), 0.5)
        cid = f(c, "id", "cover_%d" % i)
        loc = three_to_ue(x, z, h * 100.0 / 2.0)
        _, real = spawn_marker(
            actor_sub, meshes, "cover", "cover", "RC_Cover_%s" % cid, loc,
            (ex, ez, h), 0.0, ART["cover_ring"], "Covers")
        n += 1
        n_real += 1 if real else 0
    log("covers: %d (%d native)" % (n, n_real))
    return n, n_real


def build_traps(actor_sub, meshes, traps):
    n, n_real = 0, 0
    for i, t in enumerate(traps):
        ttype = str(f(t, "type", "custom")).strip().lower()
        x = f_float(t, "x_m", CITY_W_M / 2.0)
        z = f_float(t, "z_m", CITY_H_M / 2.0)
        r = max(f_float(t, "radius_m", 3.0), 0.5)
        tid = f(t, "id", "trap_%d" % i)
        loc = three_to_ue(x, z, 50.0)
        _, real = spawn_marker(
            actor_sub, meshes, "trap", "trap",
            "RC_Trap_%s_%s" % (ttype, tid), loc, (r * 2.0, r * 2.0, 1.0),
            0.0, TRAP_COLORS.get(ttype, (255, 255, 255)), "Traps")
        n += 1
        n_real += 1 if real else 0
    log("traps: %d (%d native)" % (n, n_real))
    return n, n_real


def build_objectives(actor_sub, meshes, objectives):
    n, n_real = 0, 0
    for i, o in enumerate(objectives):
        x = f_float(o, "x_m", CITY_W_M / 2.0)
        z = f_float(o, "z_m", CITY_H_M / 2.0)
        oid = f(o, "id", "obj_%d" % i)
        loc = three_to_ue(x, z, 150.0)
        _, real = spawn_marker(
            actor_sub, meshes, "objective", "objective",
            "RC_Objective_%s" % oid, loc, (2.0, 2.0, 3.0),
            0.0, ART["exit"], "Objectives")
        n += 1
        n_real += 1 if real else 0
    log("objectives: %d (%d native)" % (n, n_real))
    return n, n_real


def interior_horde_targets(meshes, hordes):
    """Pick, per interior horde id, ONE enterable row to move its marker into.

    Hordes.csv is pinned by validate_layout.py (exactly 7 rows, total count 40),
    so interior zombies are NOT new CSV rows: the generator moves the placed
    RCHordeMarker of an existing horde id to the centre of an enterable
    building, and URCZombieSpawner resolves that CSV row to its marker by
    HordeId (see RCHordeMarker.h and ResolveHordeHomes pass 1) and spawns the
    row's whole population at the marker. World total stays exactly 40.

    The building chosen is the enterable row nearest that horde's original home
    cell, so its zombies stay in their own district; two different horde ids
    never share a building.
    """
    plan = getattr(meshes, "enterable_plan", None) or {}
    if not plan or not hordes:
        return []
    # Rows the landmark cleared are GONE from the level: never re-home a horde
    # into a building that no longer exists (it would leave the zombies in
    # mid-air with no navmesh). Such a horde simply stays on its CSV home cell,
    # which is a sensible ground position.
    gone = set(getattr(meshes, "landmark_rows_gone", None) or [])
    by_id = {}
    for hb in hordes:
        hid = str(f(hb, "id", "")).strip()
        if hid:
            by_id[hid] = hb
    targets = []
    taken = set()
    for hid in INTERIOR_HORDE_IDS:
        row = by_id.get(hid)
        if row is None:
            warn("interior horde %s not in Hordes.csv; skipped" % hid)
            continue
        hx = f_float(row, "x_m", CITY_W_M / 2.0)
        hz = f_float(row, "z_m", CITY_H_M / 2.0)
        cand = []
        for wid, p in plan.items():
            if wid in taken or wid in gone:
                continue
            e = p.get("entry", {})
            cand.append((math.hypot(e.get("x", hx) - hx,
                                    e.get("z", hz) - hz), wid, p))
        if not cand:
            continue
        cand.sort(key=lambda t: (round(t[0], 3), t[1]))
        _d, wid, p = cand[0]
        taken.add(wid)
        targets.append({"horde_id": hid, "row_id": wid, "plan": p})
    return targets


def build_hordes(actor_sub, meshes, hordes):
    n, n_real = 0, 0
    # Interior lurkers: one horde's placed marker moves indoors (see
    # interior_horde_targets). The other hordes stay on their CSV home cells.
    interior = interior_horde_targets(meshes, hordes)
    moved = {}
    for tgt in interior:
        moved.setdefault(tgt["horde_id"], tgt)
    for i, hb in enumerate(hordes):
        x = f_float(hb, "x_m", CITY_W_M / 2.0)
        z = f_float(hb, "z_m", CITY_H_M / 2.0)
        r = max(f_float(hb, "radius_m", 10.0), 1.0)
        hid = f(hb, "id", "horde_%d" % i)
        into = moved.get(str(hid).strip())
        if into is not None:
            e = into["plan"].get("entry", {})
            x = e.get("x", x)
            z = e.get("z", z)
            r = min(r, INTERIOR_HORDE_WANDER_R)
        loc = three_to_ue(x, z, 100.0)
        actor, real = spawn_marker(
            actor_sub, meshes, "horde", "horde", "RC_Horde_%s" % hid, loc,
            (r * 2.0, r * 2.0, 2.0), 0.0, None, "Hordes")
        if into is not None and real:
            # Marker-side fields mirror the CSV row so the spawner's IdMatch
            # path (ResolveHordeHomes pass 1) takes the row's own Count and the
            # interior transform as the home cell: without pinning Count the
            # marker's default 6 would silently change the world total (the CSV
            # total of 40 is pinned by validate_layout.py).
            row_count = int(f_float(hb, "count", 0.0))
            for prop, val in (("horde_id", str(hid).strip()),
                              ("wander_radius", float(r)),
                              ("count", row_count),
                              ("notes", "interior lurker in %s"
                               % into["row_id"])):
                try:
                    actor.set_editor_property(prop, val)
                except Exception as exc:
                    warn("horde marker %s: %s=%s failed (%s)"
                         % (hid, prop, val, exc))
            # bUsePlacedTransformAsHome defaults to true, which is exactly what
            # we need: the marker's placed (interior) transform becomes the
            # horde home. Set it explicitly anyway so a designer's saved default
            # cannot silently move the pack back outside.
            for prop in ("use_placed_transform_as_home",
                         "b_use_placed_transform_as_home"):
                try:
                    actor.set_editor_property(prop, True)
                    break
                except Exception:
                    continue
        n += 1
        n_real += 1 if real else 0
    log("horde markers: %d (%d native), interior re-homed: %s"
        % (n, n_real, ", ".join("%s->%s" % (k, v["row_id"])
                                for k, v in sorted(moved.items())) or "none"))
    return n, n_real


def build_sector_labels(actor_sub, districts):
    """Floating TextRenderActor per district (editor-readable sector badge)."""
    n = 0
    for d in districts:
        name = f(d, "name", f(d, "id", "??"))
        x = f_float(d, "center_x_m", f_float(d, "x_m", CITY_W_M / 2.0))
        z = f_float(d, "center_z_m", f_float(d, "z_m", CITY_H_M / 2.0))
        loc = three_to_ue(x, z, 2200.0)  # 22 m up, visible over greybox
        try:
            actor = spawn_actor(actor_sub, unreal.TextRenderActor, loc,
                                unreal.Rotator(0.0, 0.0, 0.0),
                                "RC_Label_%s" % name)
        except Exception as exc:
            warn("label %s failed: %s" % (name, exc))
            continue
        try:
            actor.set_folder_path("%s/Labels" % GEN_FOLDER)
            comp = actor.text_render
            comp.text = unreal.Text(str(name))
            comp.world_size = 600.0
            comp.horizontal_alignment = unreal.HorizTextAligment.CENTER
        except Exception as exc:
            warn("label styling %s failed: %s" % (name, exc))
        n += 1
    log("sector labels: %d" % n)
    return n


def build_atmosphere(actor_sub):
    """Warm late-afternoon sun + sky + warm haze fog + Lumen post process."""
    center = city_center_ue()
    # Locked exposure (EV100) from the physical sun intensity: EV100 =
    # log2(lux / 2.5). Lower EV100 = brighter image; late afternoon ~9-11.
    ev100 = ART["exposure_ev100"]
    try:
        ev100 = round(math.log(max(ART["dir_intensity"], 0.01) / 2.5, 2.0), 1)
    except Exception:
        pass

    # DirectionalLight: warm late-afternoon sun, low elevation, soft shadows.
    sun = spawn_actor(actor_sub, unreal.DirectionalLight,
                      unreal.Vector(center.x, center.y, 5000.0),
                      unreal.Rotator(*ART["dir_rotation"]), "RC_Sun_Afternoon")
    try:
        lc = None
        for getter in (lambda: sun.light_component,
                       lambda: sun.get_component_by_class(
                           unreal.DirectionalLightComponent)):
            try:
                lc = getter()
            except Exception:
                lc = None
            if lc is not None:
                break
        if lc is None:
            raise RuntimeError("no light component")
        # Movable so RCDayNightCycle can rotate/dim the sun at runtime
        # (progress-driven sunset); a Stationary light ignores runtime rotation.
        for mob_getter in (lambda: lc.set_mobility(
                unreal.ComponentMobility.MOVABLE),
                lambda: sun.root_component.set_mobility(
                    unreal.ComponentMobility.MOVABLE),
                lambda: sun.set_editor_property(
                    "mobility", unreal.ComponentMobility.MOVABLE)):
            try:
                mob_getter()
            except Exception:
                pass
        lc.set_intensity(ART["dir_intensity"])   # lux, scene-native units
        lc.set_light_color(to_color01(ART["dir_color"]))
        # Warmth without blowing out the scene.
        for prop, val in (("light_source_angle", 2.2),
                          ("cast_shadows", True),
                          ("dynamic_shadow_distance_movable_light", 20000.0)):
            try:
                lc.set_editor_property(prop, val)
            except Exception:
                pass
    except Exception as exc:
        warn("sun tuning failed: %s" % exc)

    # SkyAtmosphere: the Python class is unreal.SkyAtmosphere.
    for cls_name in ("SkyAtmosphere", "SkyAtmosphereActor"):
        cls = getattr(unreal, cls_name, None)
        if cls is None:
            continue
        try:
            spawn_actor(actor_sub, cls, unreal.Vector(center.x, center.y, 0.0),
                        label="RC_Sky")
            break
        except Exception as exc:
            warn("SkyAtmosphere spawn via %s failed: %s" % (cls_name, exc))

    # SkyLight: real-time capture so the sky actually lights the city (warm
    # ambient bounce instead of black shadows).
    try:
        sky_light = spawn_actor(actor_sub, unreal.SkyLight,
                                unreal.Vector(center.x, center.y, 3000.0),
                                label="RC_SkyLight")
        sc = None
        for getter in (lambda: sky_light.get_component_by_class(
                unreal.SkyLightComponent),
                lambda: sky_light.light_component):
            try:
                sc = getter()
            except Exception:
                sc = None
            if sc is not None:
                break
        if sc is not None:
            # Movable so RCDayNightCycle can dim the real-time sky capture.
            for mob_getter in (lambda: sc.set_mobility(
                    unreal.ComponentMobility.MOVABLE),
                    lambda: sky_light.root_component.set_mobility(
                        unreal.ComponentMobility.MOVABLE)):
                try:
                    mob_getter()
                except Exception:
                    pass
            for prop, val in (("real_time_capture", True),
                              ("intensity", ART["sky_intensity"]),
                              ("source_type",
                               unreal.SkyLightSourceType.SLS_CAPTURED_SCENE)):
                try:
                    sc.set_editor_property(prop, val)
                except Exception:
                    pass
            try:
                sc.set_intensity(ART["sky_intensity"])
            except Exception:
                pass
    except Exception as exc:
        warn("skylight spawn failed: %s" % exc)

    # ExponentialHeightFog: the component is exposed as 'component' in 5.9
    # (there is no .fog_component python attribute).
    try:
        fog = spawn_actor(actor_sub, unreal.ExponentialHeightFog,
                          unreal.Vector(center.x, center.y, 0.0),
                          label="RC_Fog_Haze")
        fc = None
        for getter in (lambda: fog.get_editor_property("component"),
                       lambda: fog.get_component_by_class(
                           unreal.ExponentialHeightFogComponent)):
            try:
                fc = getter()
            except Exception:
                fc = None
            if fc is not None:
                break
        if fc is None:
            raise RuntimeError("fog component not found")
        # fog_density is per-cm scale, start_distance is in CM: 20000 cm = 200 m
        # so nearby streets stay clear and only the distance hazes over.
        for prop, val in (("fog_density", ART["fog_density"]),
                          ("fog_height_falloff",
                           ART["fog_height_falloff"]),
                          ("start_distance",
                           ART["fog_start_distance_cm"])):
            try:
                fc.set_editor_property(prop, val)
            except Exception:
                pass
        try:
            fc.set_start_distance(ART["fog_start_distance_cm"])
        except Exception:
            pass
        for prop in ("fog_inscattering_color", "fog_color"):
            try:
                fc.set_editor_property(prop, to_color01(ART["fog_color"]))
                break
            except Exception:
                continue
    except Exception as exc:
        warn("fog spawn failed: %s" % exc)

    # PostProcessVolume: unbound, exposure LOCKED to a fixed EV100 (~10.2 for
    # a 3000 lux late-afternoon sun), Lumen GI + reflections.
    try:
        ppv = spawn_actor(actor_sub, unreal.PostProcessVolume,
                          unreal.Vector(center.x, center.y, 0.0),
                          label="RC_PostProcess")
        try:
            ppv.set_actor_scale3d(unreal.Vector(400.0, 400.0, 100.0))
        except Exception:
            pass
        settings = None
        try:
            settings = ppv.get_editor_property("settings")
        except Exception as exc:
            warn("postprocess settings read failed: %s" % exc)
        if settings is not None:
            # LOCK exposure. In UE 5.1+ (extend default luminance range ON)
            # auto_exposure_min/max_brightness are EV100 values, not the old
            # brightness multipliers; min == max pins the exposure. Lower
            # EV100 = brighter image. 10.2 EV100 matches a 3000 lux sun.
            for prop, val in (
                ("auto_exposure_bias", ART["exposure_bias"]),
                ("auto_exposure_min_brightness", ev100),
                ("auto_exposure_max_brightness", ev100),
                ("override_auto_exposure_bias", True),
                ("override_auto_exposure_min_brightness", True),
                ("override_auto_exposure_max_brightness", True),
                ("auto_exposure_method",
                 unreal.AutoExposureMethod.AEM_HISTOGRAM),
                ("override_auto_exposure_method", True),
                ("global_illumination_method",
                 unreal.DynamicGlobalIlluminationMethod.LUMEN),
                ("reflection_method",
                 unreal.ReflectionMethod.LUMEN),
            ):
                try:
                    settings.set_editor_property(prop, val)
                except Exception as exc:
                    warn("postprocess %s not set: %s" % (prop, exc))
            try:
                ppv.set_editor_property("settings", settings)
            except Exception:
                pass
        # Unbound + highest priority so it applies everywhere in the city.
        for prop, val in (("unbound", True), ("priority", 100.0)):
            try:
                ppv.set_editor_property(prop, val)
            except Exception:
                pass
    except Exception as exc:
        warn("postprocess spawn failed: %s" % exc)

    log("atmosphere: sun %.0f lux (EV100=log2(lux/2.5) -> %.1f), exposure "
        "LOCKED min=max=%.1f EV100 (bias %.1f), sky %.2f, fog density %.4f "
        "start %.0f cm" % (ART["dir_intensity"], ev100, ev100,
                           ART["exposure_bias"], ART["sky_intensity"],
                           ART["fog_density"],
                           ART["fog_start_distance_cm"]))


# ----------------------------------------------------------------------------
# Deterministic decoration (trees, grass, wrecks, rubble, fire lights)
# ----------------------------------------------------------------------------

class Rng(object):
    """Tiny deterministic LCG so rebuilds produce identical decoration."""

    def __init__(self, seed):
        self.s = (int(seed) * 2654435761) & 0xFFFFFFFF or 1

    def next(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return self.s / float(0x100000000)

    def uniform(self, a, b):
        return a + (b - a) * self.next()

    def choice(self, seq):
        return seq[int(self.next() * len(seq)) % len(seq)]


def _road_geometry(roads):
    """Normalised road rows -> centerline segments in layout metres."""
    segs = []
    for i, r in enumerate(roads):
        rid = str(f(r, "id", "road_%d" % i))
        length = f_float(r, "size_x_m", 8.0)
        width = f_float(r, "size_z_m", 8.0)
        rot_raw = f(r, "rot_deg", "")
        if str(rot_raw).strip() == "" and \
                str(f(r, "axis", "H")).strip().upper() == "V":
            length, width = width, length
            dx, dz = 0.0, 1.0
            rot = 0.0
        else:
            rot = f_float(r, "rot_deg", 0.0)
            a = math.radians(-rot)   # direction angle from east toward south
            dx, dz = math.cos(a), math.sin(a)
        segs.append({
            "id": rid, "cx": f_float(r, "x_m", CITY_W_M / 2.0),
            "cz": f_float(r, "z_m", CITY_H_M / 2.0), "dx": dx, "dz": dz,
            "length": max(length, 1.0), "width": max(width, 1.0),
            "rot": rot, "main": rid.upper().startswith("MAIN_"),
        })
    return segs


def _dist_point_segment(px, pz, seg):
    """Distance from a layout point to a road centerline segment."""
    vx, vz = px - seg["cx"], pz - seg["cz"]
    t = vx * seg["dx"] + vz * seg["dz"]
    half = seg["length"] / 2.0
    if t < -half:
        t = -half
    elif t > half:
        t = half
    qx = seg["cx"] + seg["dx"] * t
    qz = seg["cz"] + seg["dz"] * t
    return math.hypot(px - qx, pz - qz)


class KeepOut(object):
    """Everything decoration must stay away from (layout metres)."""

    def __init__(self, layout):
        self.roads = _road_geometry(layout.get("roads", []))
        self.objectives = [(f_float(o, "x_m"), f_float(o, "z_m"))
                           for o in layout.get("objectives", [])]
        self.spawns = [(f_float(s, "x_m"), f_float(s, "z_m"))
                       for s in layout.get("spawns", [])]
        self.covers = [(f_float(c, "x_m"), f_float(c, "z_m"),
                        f_float(c, "radius_m", 3.0))
                       for c in layout.get("covers", [])]
        self.traps = [(f_float(t, "x_m"), f_float(t, "z_m"),
                       f_float(t, "radius_m", 3.0))
                      for t in layout.get("traps", [])]
        self.blocks = []
        for w in layout.get("walls", []):
            self.blocks.append((f_float(w, "x_m"), f_float(w, "z_m"),
                                f_float(w, "size_x_m", 4.0) / 2.0,
                                f_float(w, "size_z_m", 4.0) / 2.0,
                                f_float(w, "rot_deg", 0.0),
                                f_float(w, "height_m", 3.0)))

    def _in_block(self, px, pz, margin):
        for (bx, bz, hx, hz, rot, h) in self.blocks:
            if h <= 0.4:
                continue
            vx, vz = px - bx, pz - bz
            if rot:
                a = math.radians(-rot)
                ca, sa = math.cos(a), math.sin(a)
                vx, vz = vx * ca + vz * sa, -vx * sa + vz * ca
            if abs(vx) < hx + margin and abs(vz) < hz + margin:
                return True
        return False

    def free(self, px, pz, radius, ignore_road=None):
        """True when a decorative object of `radius` may sit at px,pz."""
        if not (4.0 <= px <= CITY_W_M - 4.0 and 4.0 <= pz <= CITY_H_M - 4.0):
            return False
        for seg in self.roads:
            if ignore_road is not None and seg["id"] == ignore_road:
                continue
            # MAIN_*: keep the full 8 m lane plus 1.5 m edge clearance.
            if seg["main"]:
                clear = seg["width"] / 2.0 + 1.5 + radius
            else:
                clear = 1.2 + radius
            if _dist_point_segment(px, pz, seg) < clear:
                return False
        for (ox, oz) in self.objectives:
            if math.hypot(px - ox, pz - oz) < 3.2 + radius:
                return False
        for (sx, sz) in self.spawns:
            if math.hypot(px - sx, pz - sz) < 3.5 + radius:
                return False
        for (cx, cz, cr) in self.covers:
            if math.hypot(px - cx, pz - cz) < cr + radius + 0.5:
                return False
        for (tx, tz, tr) in self.traps:
            if math.hypot(px - tx, pz - tz) < tr + radius + 0.5:
                return False
        if self._in_block(px, pz, radius + 0.3):
            return False
        return True


def spawn_prop(actor_sub, meshes, label, x_m, z_m, yaw_deg, target_m,
               which, fallback_mesh, fallback_mat, subfolder="Decor"):
    """Spawn one imported prop (uniformly scaled) or a prototype fallback.

    yaw_deg follows the spawn_box / layout convention (long axis of a box
    whose local X extent is the "length"), and is corrected for the imported
    mesh's own long axis (UE X vs UE Y) so wrecks lie along their road.
    """
    info = (getattr(meshes, "props", {}) or {}).get(which)
    if info is not None:
        size = info["size"]
        origin = info["origin"]
        biggest = max(size[0], size[1], size[2], 1.0)
        s = (float(target_m) * 100.0) / biggest
        yaw = float(yaw_deg)
        # spawn_box maps the "length" onto UE Y before yaw; a mesh whose long
        # axis is UE X needs an extra +90 deg to line up the same way.
        if size[0] > size[1]:
            yaw += 90.0
        # Desired GEOMETRY centre: footprint centre on the layout point and the
        # lowest vertex of the mesh sitting on the ground (z = 0 cm). The
        # mesh's own pivot offset is removed by locate_actor_for_center(), so
        # origin[2] must NOT be subtracted here as well.
        target = three_to_ue(x_m, z_m, (size[2] / 2.0) * s)
        loc = locate_actor_for_center(target, info["mesh"], (s, s, s), yaw)
        try:
            actor = spawn_actor(actor_sub, unreal.StaticMeshActor, loc,
                                unreal.Rotator(0.0, yaw, 0.0), label)
            actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
            comp = actor.static_mesh_component
            comp.set_static_mesh(info["mesh"])
            actor.set_actor_scale3d(unreal.Vector(s, s, s))
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            return actor, True
        except Exception as exc:
            warn("prop %s spawn failed (%s); using fallback" % (which, exc))
    # NO prototype box stand-in: the city is being rebuilt from the user's own
    # models, so a decoration that has no imported prop mesh is simply skipped.
    return None, False


def spawn_fire_light(actor_sub, x_m, z_m, z_cm=140.0):
    """Warm, shadowless point light standing in for a burning wreck."""
    loc = three_to_ue(x_m, z_m, z_cm)
    actor = spawn_actor(actor_sub, unreal.PointLight, loc,
                        unreal.Rotator(0.0, 0.0, 0.0), "RC_Fire")
    try:
        actor.set_folder_path("%s/Fires" % GEN_FOLDER)
    except Exception:
        pass
    comp = None
    for getter in (lambda: actor.get_component_by_class(
            unreal.PointLightComponent), lambda: actor.point_light_component):
        try:
            comp = getter()
        except Exception:
            comp = None
        if comp is not None:
            break
    if comp is not None:
        try:
            comp.set_editor_property("intensity", float(ART["fire_intensity"]))
        except Exception:
            pass
        try:
            comp.set_editor_property("cast_shadows", False)
        except Exception:
            pass
        try:
            comp.set_editor_property("attenuation_radius", 1500.0)
        except Exception:
            pass
        try:
            comp.set_light_color(to_color01(ART["fire_color"]))
        except Exception:
            pass
        for prop, val in (("use_temperature", True),
                          ("temperature", 2100.0)):
            try:
                comp.set_editor_property(prop, val)
            except Exception:
                pass
    return actor


def decorate(actor_sub, meshes, layout, built):
    """Deterministic trees, grass patches, wrecks, rubble and fire lights.

    Nothing here may block the MAIN_* route, a road centre, an objective, a
    spawn, a cover zone or a trap (see KeepOut).
    """
    keep = KeepOut(layout)
    roads = _road_geometry(layout.get("roads", []))
    rng = Rng(20240917)
    counts = {"trees": 0, "grass": 0, "wrecks": 0, "buses": 0, "rubble": 0,
              "fires": 0, "claimed": 0}
    grass_mat = surf(meshes, "grass_ground", meshes.ground_mat)
    dirt_mat = surf(meshes, "dirt_ground", meshes.ground_mat)
    concrete_mat = surf(meshes, "concrete_gray_wall", meshes.grey_mat)
    rust_mat = surf(meshes, "rust_wall", meshes.grey2_mat)
    if meshes.props:
        counts["claimed"] = len(meshes.props)

    def claim(px, pz, radius, ignore_road=None):
        return keep.free(px, pz, radius, ignore_road=ignore_road)

    # ---- grass patches (thin slabs, world-XY tiled grass texture) --------
    grass_spots = []
    # plaza / stadium green and "parks" in the overrun districts
    zones = [
        ("plaza", 152.0, 84.0, 226.0, 148.0, 26),
        ("park_nw", 12.0, 12.0, 70.0, 60.0, 10),
        ("park_w", 8.0, 120.0, 56.0, 176.0, 8),
        ("park_res", 250.0, 150.0, 340.0, 200.0, 10),
        ("park_s", 70.0, 190.0, 150.0, 236.0, 8),
    ]
    for zname, x0, z0, x1, z1, want in zones:
        placed = 0
        tries = 0
        while placed < want and tries < want * 30:
            tries += 1
            px = rng.uniform(x0, x1)
            pz = rng.uniform(z0, z1)
            # irregular, free-form patches (wide range of aspect ratios)
            hx = rng.uniform(1.6, 7.0)
            hz = rng.uniform(1.4, 4.5) * rng.uniform(0.5, 1.6)
            if not claim(px, pz, max(hx, hz)):
                continue
            actor = spawn_box(
                actor_sub, meshes, "RC_Grass_%s_%02d" % (zname, placed),
                three_to_ue(px, pz, 1.0), (hx * 2.0, hz * 2.0, 0.02),
                rng.uniform(0.0, 360.0), mesh=meshes.plane,
                mat=grass_mat, subfolder="Decor/Grass")
            # Wispy ground cover: no collision, no shadow casting.
            try:
                comp = actor.static_mesh_component
                comp.set_collision_enabled(
                    unreal.CollisionEnabled.NO_COLLISION)
            except Exception:
                pass
            try:
                actor.static_mesh_component.set_editor_property(
                    "cast_shadow", False)
            except Exception:
                pass
            counts["grass"] += 1
            grass_spots.append((px, pz, max(hx, hz) * 0.7))
            placed += 1

    # ---- trees: on grass, in parks and along side-street kerbs -----------
    tree_rng = Rng(771)
    for (px, pz, gr) in grass_spots:
        if tree_rng.next() < 0.55:
            jx = px + tree_rng.uniform(-gr * 0.5, gr * 0.5)
            jz = pz + tree_rng.uniform(-gr * 0.5, gr * 0.5)
            if claim(jx, jz, 1.0):
                spawn_prop(actor_sub, meshes, "RC_Tree_%03d" % counts["trees"],
                           jx, jz, tree_rng.uniform(0.0, 360.0),
                           tree_rng.uniform(4.5, 7.5), "Tree",
                           meshes.cylinder, dirt_mat, subfolder="Decor/Trees")
                counts["trees"] += 1
    for seg in roads:
        if seg["main"] or seg["length"] < 16.0:
            continue
        n = int(seg["length"] // 13.0)
        for k in range(n):
            if tree_rng.next() < 0.45:
                continue
            t = -seg["length"] / 2.0 + 5.0 + k * 13.0
            lat = (seg["width"] / 2.0 + 2.4) * (1 if k % 2 else -1)
            px = seg["cx"] + seg["dx"] * t - seg["dz"] * lat
            pz = seg["cz"] + seg["dz"] * t + seg["dx"] * lat
            if claim(px, pz, 1.2, ignore_road=seg["id"]):
                spawn_prop(actor_sub, meshes,
                           "RC_Tree_%03d" % counts["trees"], px, pz,
                           tree_rng.uniform(0.0, 360.0),
                           tree_rng.uniform(4.0, 6.5), "Tree",
                           meshes.cylinder, dirt_mat, subfolder="Decor/Trees")
                counts["trees"] += 1

    # ---- wrecked cars / buses on SIDE streets ----------------------------
    wreck_rng = Rng(4242)
    wreck_spots = []
    for seg in roads:
        # only real streets (>= 6.5 m): wrecks must never plug a narrow
        # subway/sewer tunnel or a dead-end lane's only passage.
        if seg["main"] or seg["length"] < 14.0 or seg["width"] < 6.5:
            continue
        # kerb-side parking offset inside the carriageway, but always leaving
        # the road centre line (>= 2.6 m clear of any vehicle body) open.
        lateral = max(2.6, min(seg["width"] * 0.32, 3.1))
        n = max(1, int(seg["length"] // 16.0))
        for k in range(n):
            roll = wreck_rng.next()
            if roll > 0.62:
                continue
            bus = roll < 0.12 and seg["width"] >= 8.0
            is_len = 9.0 if bus else 4.4
            # footprint radius used for the keep-out checks (buses sit
            # parallel to the kerb, so only their half-width matters).
            radius = 2.2 if bus else 1.4
            t = -seg["length"] / 2.0 + 6.0 + k * 16.0 + \
                wreck_rng.uniform(-2.0, 2.0)
            t = max(-seg["length"] / 2.0 + is_len / 2.0,
                    min(seg["length"] / 2.0 - is_len / 2.0, t))
            side = 1 if (k % 2 == 0) else -1
            lat = side * lateral
            px = seg["cx"] + seg["dx"] * t - seg["dz"] * lat
            pz = seg["cz"] + seg["dz"] * t + seg["dx"] * lat
            if abs(lat) < 2.2:
                continue
            if not claim(px, pz, radius, ignore_road=seg["id"]):
                continue
            yaw = seg["rot"] + wreck_rng.uniform(-22.0, 22.0)
            if bus:
                yaw = seg["rot"] + wreck_rng.uniform(-8.0, 8.0)
            label = "RC_Bus_%03d" % counts["buses"] if bus else \
                "RC_Car_%03d" % counts["wrecks"]
            spawn_prop(actor_sub, meshes, label, px, pz, yaw,
                       is_len, "Bus" if bus else "Car",
                       meshes.chamfer or meshes.cube,
                       rust_mat if bus else concrete_mat,
                       subfolder="Decor/Wrecks")
            if bus:
                counts["buses"] += 1
            else:
                counts["wrecks"] += 1
            wreck_spots.append((px, pz, bus))

    # ---- rubble piles: dead ends, GATE_SEAL_* and perimeter walls --------
    rubble_rng = Rng(9091)
    rubble_spots = []   # (x, z, radius) of placed piles (fire-light fallback)
    # (a) dead-end road ends
    for seg in roads:
        if "DEAD" not in seg["id"].upper():
            continue
        t = seg["length"] / 2.0 - 1.6
        px = seg["cx"] + seg["dx"] * t
        pz = seg["cz"] + seg["dz"] * t
        if not claim(px, pz, 2.4, ignore_road=seg["id"]):
            continue
        spawn_prop(actor_sub, meshes, "RC_Rubble_DE_%s" % seg["id"],
                   px, pz, rubble_rng.uniform(0.0, 360.0),
                   rubble_rng.uniform(2.4, 3.6), "Rubble",
                   meshes.chamfer or meshes.cube, concrete_mat,
                   subfolder="Decor/Rubble")
        counts["rubble"] += 1
        rubble_spots.append((px, pz, 2.4))
    # (b) long bare walls: GATE_SEAL_* rubble seals, the perimeter walls and
    #     the long subway tunnel roofs / overpass decks to break their faces.
    for w in layout.get("walls", []):
        wid = str(f(w, "id", ""))
        kind = str(f(w, "kind", "")).strip().lower()
        long_deck = kind in ("overhead",) and \
            max(f_float(w, "size_x_m", 0.0), f_float(w, "size_z_m", 0.0)) >= 30.0
        if not (wid.upper().startswith("GATE_SEAL")
                or kind == "perimeter" or long_deck):
            continue
        wx = f_float(w, "x_m", 0.0)
        wz = f_float(w, "z_m", 0.0)
        sx = f_float(w, "size_x_m", 4.0)
        sz = f_float(w, "size_z_m", 4.0)
        rot = f_float(w, "rot_deg", 0.0)
        a = math.radians(-rot)
        ux, uz = math.cos(a), math.sin(a)     # along the wall
        nx, nz = -uz, ux                      # wall normal
        # choose the side that faces the city centre
        tox, toz = CITY_W_M / 2.0 - wx, CITY_H_M / 2.0 - wz
        if tox * nx + toz * nz < 0.0:
            nx, nz = -nx, -nz
        long_axis_x = sx >= sz
        length = sx if long_axis_x else sz
        thick = sz if long_axis_x else sx
        step = 9.0
        n = max(1, int(length // step))
        for k in range(n):
            if rubble_rng.next() < 0.15:
                continue
            t = -length / 2.0 + step * 0.5 + k * step + \
                rubble_rng.uniform(-2.0, 2.0)
            off = thick / 2.0 + rubble_rng.uniform(1.6, 3.4)
            px = wx + ux * t + nx * off
            pz = wz + uz * t + nz * off
            rad = rubble_rng.uniform(1.6, 2.8)
            if not claim(px, pz, rad):
                continue
            spawn_prop(actor_sub, meshes,
                       "RC_Rubble_%s_%02d" % (wid, k), px, pz,
                       rubble_rng.uniform(0.0, 360.0), rad * 2.2, "Rubble",
                       meshes.chamfer or meshes.cube, concrete_mat,
                       subfolder="Decor/Rubble")
            counts["rubble"] += 1
            rubble_spots.append((px, pz, rad))

    # ---- 30 warm flickerless point lights as fires near wrecks -----------
    fires = 0
    want_fires = 30
    lit = []
    if wreck_spots:
        step = max(1, len(wreck_spots) // want_fires)
        for i in range(0, len(wreck_spots), step):
            if fires >= want_fires:
                break
            px, pz, bus = wreck_spots[i]
            ox = (1.2 if bus else 0.7) * (1 if fires % 2 else -1)
            try:
                spawn_fire_light(actor_sub, px + ox, pz + (0.5 if bus else 0.3),
                                 z_cm=150.0 if bus else 110.0)
                fires += 1
                lit.append((px, pz))
            except Exception as exc:
                warn("fire light spawn failed: %s" % exc)
    # Top up to ~30 fire lights at rubble piles if few wrecks fit the streets.
    if fires < want_fires:
        for (px, pz, rad) in rubble_spots:
            if fires >= want_fires:
                break
            try:
                spawn_fire_light(actor_sub, px + 0.8, pz - 0.6, z_cm=120.0)
                fires += 1
                lit.append((px, pz))
            except Exception as exc:
                warn("fire light spawn failed: %s" % exc)
                break
    counts["fires"] = fires

    log("decoration: %s" % ", ".join("%s=%d" % (k, counts[k])
                                     for k in sorted(counts)))
    return counts


# ----------------------------------------------------------------------------
# Validate + main
# ----------------------------------------------------------------------------

def validate(layout, built):
    """Log per-CSV expected-vs-built counts; error on hard mismatches."""
    ok = True
    rows = [
        ("districts(labels)", len(layout["districts"]), built.get("labels", 0)),
        # Walls.csv rows are all PROCESSED: a row that the generator
        # intentionally dropped (cleared for the landmark tower, or a row of a
        # kind that gets no prototype box and had no imported model) still
        # counts here, so the CSV-vs-built tally stays exact.
        ("walls", len(layout["walls"]), built.get("walls", 0)),
        ("roads", len(layout["roads"]), built.get("roads", 0)),
        ("covers", len(layout["covers"]), built.get("covers", 0)),
        ("spawns", len(layout["spawns"]), sum(built.get("spawns", {}).values())
         if isinstance(built.get("spawns"), dict) else built.get("spawns", 0)),
        ("traps", len(layout["traps"]), built.get("traps", 0)),
        ("objectives", len(layout["objectives"]), built.get("objectives", 0)),
        ("hordes", len(layout["hordes"]), built.get("hordes", 0)),
    ]
    log("=== RC-Gen validate ===")
    for name, expected, got in rows:
        line = "%-18s csv=%-4d built=%-4d" % (name, expected, got)
        if expected != got and not (name == "spawns" and expected == 0):
            # Empty spawns.csv intentionally falls back to the A4 spawn.
            err("MISMATCH " + line)
            ok = False
        else:
            log("OK " + line)
    natives = built.get("natives", {})
    if natives:
        log("native C++ markers: %s (0 = class not compiled yet, "
            "placeholders used)" % natives)
    enterable = built.get("enterable") or {}
    if enterable:
        log("enterable structures placed: %d -> %s"
            % (len(enterable), ", ".join(
                "%s=%s" % (k, v) for k, v in sorted(enterable.items()))))
    if built.get("interior_hordes"):
        log("interior hordes (re-homed markers, CSV unchanged): %s"
            % built["interior_hordes"])
    decor = built.get("decor") or {}
    if decor:
        log("decor (all outside MAIN_* fairway, road centres, objectives, "
            "spawns, covers, traps): %s"
            % ", ".join("%s=%d" % (k, decor[k]) for k in sorted(decor)))
        if not decor.get("trees"):
            warn("no trees placed (prop meshes missing or keep-out too tight)")
        if not decor.get("fires"):
            warn("no fire lights placed (no wrecks?)")
    log("validate: %s" % ("PASS" if ok else "FAIL"))
    return ok


def save_level(level_sub):
    try:
        if level_sub.save_current_level():
            log("level saved: %s" % MAP_PACKAGE)
            return True
    except Exception:
        pass
    try:
        unreal.EditorLevelLibrary.save_current_level()
        log("level saved (legacy path): %s" % MAP_PACKAGE)
        return True
    except Exception as exc:
        err("save failed: %s" % exc)
        return False


def main():
    log("=== RuinedCity generation start (S1, Option A) ===")
    actor_sub, level_sub = get_subsystems()
    if not get_or_create_level(level_sub):
        return False
    clear_generated(actor_sub)
    try:
        meshes = Meshes()
    except RuntimeError as exc:
        err(str(exc))
        return False

    layout = load_layout()
    built = {}

    build_ground(actor_sub, meshes)
    built["roads"] = build_roads(actor_sub, meshes, layout["roads"])
    built["walls"] = build_walls(actor_sub, meshes, layout["walls"],
                                 layout["roads"], layout)
    build_navmesh(actor_sub)
    built["spawns"] = build_spawns(actor_sub, layout["spawns"])
    n, n_real = build_covers(actor_sub, meshes, layout["covers"])
    built["covers"], natives = n, {"cover": n_real}
    n, n_real = build_traps(actor_sub, meshes, layout["traps"])
    built["traps"], natives["trap"] = n, n_real
    n, n_real = build_objectives(actor_sub, meshes, layout["objectives"])
    built["objectives"], natives["objective"] = n, n_real
    n, n_real = build_hordes(actor_sub, meshes, layout["hordes"])
    built["hordes"], natives["horde"] = n, n_real
    built["natives"] = natives
    built["enterable"] = {
        wid: p["name"] for wid, p in
        (getattr(meshes, "enterable_plan", None) or {}).items()}
    try:
        built["interior_hordes"] = [
            "%s->%s" % (t["horde_id"], t["row_id"])
            for t in interior_horde_targets(meshes, layout["hordes"])]
    except Exception as exc:
        warn("interior horde summary failed: %s" % exc)
    built["labels"] = build_sector_labels(actor_sub, layout["districts"])
    try:
        built["decor"] = decorate(actor_sub, meshes, layout, built)
    except Exception as exc:
        err("decoration pass failed: %s\n%s" % (exc, traceback.format_exc()))
        built["decor"] = {}
    build_atmosphere(actor_sub)

    ok = validate(layout, built)
    save_level(level_sub)
    log("=== RuinedCity generation %s ===" % ("done" if ok else
                                              "done WITH MISMATCHES"))
    # World Partition note: Lvl_RuinedCity stays a single grid map in S1;
    # DDC/HLOD + streaming-cell split happens at S5 packaging per PRD.
    return ok


if __name__ == "__main__" or True:
    try:
        main()
    except Exception:
        err("unhandled exception:\n%s" % traceback.format_exc())


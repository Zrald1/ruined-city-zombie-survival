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
    fog #19212c, EV 9-10, Lumen defaults).
    UE 5.9 APIs: EditorActorSubsystem + LevelEditorSubsystem via
    unreal.get_editor_subsystem (EditorLevelLibrary deprecated since 5.7).

Idempotent: all generated actors live under outliner folder "RC_Gen" and are
deleted on re-run before rebuilding. Ends with validate() logging counts.
"""

import csv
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
BUILDING_MESHES = (
    "Skyscraper", "Office", "Apartment", "Warehouse", "Shops", "Collapsed",
)

# NOTE: LevelPrototyping SM_Cube/SM_Plane are 1 m (100 uu) with centered pivot;
# scales below assume that. If the pack ever changes, adjust METERS_TO_SCALE.
METERS_TO_SCALE = 1.0  # 1 m geometry -> scale 1.0 per meter

# Frozen C++ marker classes (stage-1.md). Spawned by name; missing classes log
# a warning and fall back to a labelled StaticMeshActor placeholder (no crash).
CPP_CLASSES = {
    "cover": "/Script/MyProject.RCCoverZone",
    "trap": "/Script/MyProject.RCTrapVolume",
    "objective": "/Script/MyProject.RCObjectiveMarker",
    "horde": "/Script/MyProject.RCHordeMarker",
}

# Art Option A (direction/art-direction.md): overcast flare-punctuated photoreal.
ART = {
    "dir_color": (255, 236, 217),   # #ffecd9, intensity ~1.0
    "dir_intensity": 1.0,
    "dir_rotation": (-55.0, -35.0, 0.0),  # low overcast sun, soft shadows
    "fog_color": (25, 33, 44),      # #19212c FogExp2 0.0135 in reference
    "fog_density": 0.0045,          # height-fog equivalent readability
    "exposure_bias": 0.0,           # EV 9-10 via auto exposure limits below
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
        prefs = ["Skyscraper", "Office", "Shops", "Collapsed"]
    elif dist in ("E1", "E2", "F1", "F2"):
        prefs = ["Warehouse", "Shops", "Collapsed"]
    elif dist in ("E3", "F3", "E4", "F4", "D3", "D4"):
        prefs = ["Apartment", "Shops", "Collapsed"]
    elif dist in ("A1", "A2", "A3", "A4", "B3", "B4", "C3", "C4", "D2"):
        prefs = ["Shops", "Apartment", "Collapsed", "Office"]
    elif dist.startswith("SKY"):
        prefs = ["Skyscraper", "Office", "Apartment"]
    else:
        prefs = ["Skyscraper", "Office", "Apartment", "Warehouse", "Shops",
                 "Collapsed"]
    if height_m >= 22.0:
        prefs = ["Skyscraper"] + prefs
    elif height_m <= 7.5:
        prefs = ["Warehouse", "Shops", "Collapsed"] + prefs
        if dist in ("E3", "F3", "E4", "F4"):
            prefs = ["Apartment"] + prefs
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


def spawn_building_mesh(actor_sub, label, center_loc, size_m, yaw_deg, info,
                        subfolder="Buildings"):
    """Spawn one imported building mesh filling an exact footprint + height.

    center_loc: unreal.Vector of the target box centre (UE cm).
    size_m: (sx, sz, h) target box size in layout meters; sx is the layout
        x (east-west) extent, sz the layout z (north-south) extent.
    The mesh bounds (origin + size) drive a non-uniform scale plus a location
    offset so the mesh bounding box fills the row box exactly even when the
    asset pivot/origin is off-centre, honouring rot_deg.
    """
    sx, sz, h = (max(float(size_m[0]), 0.01), max(float(size_m[1]), 0.01),
                 max(float(size_m[2]), 0.01))
    msize = info["size"]          # cm, mesh local axes (X fwd, Y right, Z up)
    morigin = info["origin"]      # cm, mesh local axes
    # Layout -> UE: UE X = layout z (north-south), UE Y = layout x (east-west).
    # Add a 90 deg yaw when the mesh's long horizontal axis does not match the
    # footprint's long axis, which keeps the silhouette less distorted.
    mesh_long_x = msize[0] >= msize[1]
    foot_long_x = sz >= sx
    extra = 90.0 if (mesh_long_x != foot_long_x) else 0.0
    if extra == 0.0:
        target_x, target_y = sz * 100.0, sx * 100.0
    else:
        target_x, target_y = sx * 100.0, sz * 100.0
    target_z = h * 100.0
    scale = (target_x / msize[0], target_y / msize[1], target_z / msize[2])
    total_yaw = float(yaw_deg) + extra
    # Offset the mesh bbox centre back onto the target box centre.
    cx_local = morigin[0] * scale[0]
    cy_local = morigin[1] * scale[1]
    cz_local = morigin[2] * scale[2]
    rx, ry = yaw_rotate(total_yaw, cx_local, cy_local)
    actor_loc = unreal.Vector(center_loc.x - rx, center_loc.y - ry,
                              center_loc.z - cz_local)
    actor = spawn_actor(
        actor_sub, unreal.StaticMeshActor, actor_loc,
        unreal.Rotator(0.0, total_yaw, 0.0), label)
    try:
        actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(info["mesh"])
    try:
        actor.set_actor_scale3d(unreal.Vector(scale[0], scale[1], scale[2]))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    return actor


def spawn_box(actor_sub, meshes, label, loc, size_m, yaw_deg=0.0,
              mesh=None, mat=None, subfolder="Blocks"):
    actor = spawn_actor(
        actor_sub, unreal.StaticMeshActor, loc,
        unreal.Rotator(0.0, float(yaw_deg), 0.0), label)
    try:
        actor.set_folder_path("%s/%s" % (GEN_FOLDER, subfolder))
    except Exception:
        pass
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh or meshes.cube)
    if mat is not None:
        try:
            comp.set_material(0, mat)
        except Exception:
            pass
    sx, sy, sz = (max(float(size_m[0]), 0.01) * METERS_TO_SCALE,
                  max(float(size_m[1]), 0.01) * METERS_TO_SCALE,
                  max(float(size_m[2]), 0.01) * METERS_TO_SCALE)
    # UE box axes: X = south (three z), Y = east (three x).
    try:
        actor.set_actor_scale3d(unreal.Vector(sy, sx, sz))
    except Exception:
        pass
    try:
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    except Exception:
        pass
    return actor


def build_ground(actor_sub, meshes):
    center = city_center_ue()
    actor = spawn_actor(actor_sub, unreal.StaticMeshActor,
                        unreal.Vector(center.x, center.y, -2.0),
                        label="RC_Ground")
    comp = actor.static_mesh_component
    comp.set_static_mesh(meshes.plane)
    if meshes.ground_mat is not None:
        try:
            comp.set_material(0, meshes.ground_mat)
        except Exception:
            pass
    # Plane geometry spans 1 m; scale to full 240 x 360 m + margin apron.
    try:
        actor.set_actor_scale3d(unreal.Vector(
            (CITY_H_M + 120.0) * METERS_TO_SCALE,
            (CITY_W_M + 120.0) * METERS_TO_SCALE, 1.0))
    except Exception:
        pass
    log("ground plane %.0fx%.0f m + apron" % (CITY_H_M, CITY_W_M))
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
        spawn_box(actor_sub, meshes, "RC_Road_%s" % name, loc,
                  (sx, sz, 0.1), f_float(r, "rot_deg", 0.0),
                  mesh=meshes.cube, mat=meshes.grey2_mat, subfolder="Roads")
        count += 1
    log("roads: %d" % count)
    return count


def build_walls(actor_sub, meshes, walls):
    count = 0
    n_mesh = 0
    n_cube_fallback = 0
    used = {}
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
        # Box centre: base sits at ymin (overhead kinds float: canopy/deck/roof).
        loc = three_to_ue(x, z, ymin * 100.0 + h * 100.0 / 2.0)
        if kind == "building":
            name = choose_building_mesh(meshes, wid, district, h)
            info = getattr(meshes, "buildings", {}).get(name) if name else None
            if info is not None:
                spawn_building_mesh(actor_sub, "RC_Building_%s" % wid,
                                    loc, (sx, sz, h), yaw, info)
                used[name] = used.get(name, 0) + 1
                n_mesh += 1
                count += 1
                continue
            # Asset set missing -> keep the greybox cube so the row still
            # occupies its exact collision volume.
            n_cube_fallback += 1
        mesh = meshes.cube
        if kind in ("ramp", "stairs"):
            mesh = meshes.ramp or meshes.cube
        elif kind in ("pillar", "column", "cylinder", "tank"):
            mesh = meshes.cylinder or meshes.cube
        elif kind in ("chamfer", "ruin", "rubble"):
            mesh = meshes.chamfer or meshes.cube
        mat = meshes.grey_mat if (count % 2 == 0) else meshes.grey2_mat
        spawn_box(actor_sub, meshes, "RC_Wall_%s" % wid, loc,
                  (sx, sz, h), yaw, mesh=mesh, mat=mat,
                  subfolder="Walls")
        count += 1
    log("walls/blocks: %d (building meshes: %d, cube fallback: %d)"
        % (count, n_mesh, n_cube_fallback))
    if used:
        log("building mesh mix: %s" % ", ".join(
            "%s=%d" % (k, used[k]) for k in sorted(used)))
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
                      yaw_deg, mesh=meshes.cylinder, mat=meshes.grey2_mat,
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


def build_hordes(actor_sub, meshes, hordes):
    n, n_real = 0, 0
    for i, hb in enumerate(hordes):
        x = f_float(hb, "x_m", CITY_W_M / 2.0)
        z = f_float(hb, "z_m", CITY_H_M / 2.0)
        r = max(f_float(hb, "radius_m", 10.0), 1.0)
        hid = f(hb, "id", "horde_%d" % i)
        loc = three_to_ue(x, z, 100.0)
        _, real = spawn_marker(
            actor_sub, meshes, "horde", "horde", "RC_Horde_%s" % hid, loc,
            (r * 2.0, r * 2.0, 2.0), 0.0, None, "Hordes")
        n += 1
        n_real += 1 if real else 0
    log("horde markers: %d (%d native)" % (n, n_real))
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
    """Overcast art Option A: directional + sky + fog + Lumen post process."""
    center = city_center_ue()

    # DirectionalLight: #ffecd9 @ 1.0, overcast angle, VSM-friendly.
    sun = spawn_actor(actor_sub, unreal.DirectionalLight,
                      unreal.Vector(center.x, center.y, 5000.0),
                      unreal.Rotator(*ART["dir_rotation"]), "RC_Sun_Overcast")
    try:
        lc = sun.light_component
        lc.set_intensity(ART["dir_intensity"])
        lc.set_light_color(to_color01(ART["dir_color"]))
    except Exception as exc:
        warn("sun tuning failed: %s" % exc)

    # SkyAtmosphere.
    try:
        spawn_actor(actor_sub, unreal.SkyAtmosphereActor,
                    unreal.Vector(center.x, center.y, 0.0),
                    label="RC_Sky")
    except Exception as exc:
        warn("SkyAtmosphere spawn failed: %s" % exc)

    # ExponentialHeightFog tinted to reference #19212c.
    try:
        fog = spawn_actor(actor_sub, unreal.ExponentialHeightFog,
                          unreal.Vector(center.x, center.y, 0.0),
                          label="RC_Fog_Overcast")
        fc = fog.fog_component
        try:
            fc.set_editor_property("fog_density", ART["fog_density"])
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

    # PostProcessVolume: unbound, EV 9-10 window, Lumen GI + reflections.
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
            for prop, val in (
                ("auto_exposure_bias", ART["exposure_bias"]),
                ("auto_exposure_min_brightness", 0.35),   # ~EV 10
                ("auto_exposure_max_brightness", 1.4),    # ~EV 9
                ("global_illumination_method",
                 unreal.DynamicGlobalIlluminationMethod.LUMEN),
                ("reflection_method",
                 unreal.ReflectionMethod.LUMEN),
            ):
                try:
                    settings.set_editor_property(prop, val)
                except Exception:
                    pass  # property shape varies; Lumen stays project default
    except Exception as exc:
        warn("postprocess spawn failed: %s" % exc)

    log("atmosphere: sun %.2f + sky + fog + postprocess (Option A)" %
        ART["dir_intensity"])


# ----------------------------------------------------------------------------
# Validate + main
# ----------------------------------------------------------------------------

def validate(layout, built):
    """Log per-CSV expected-vs-built counts; error on hard mismatches."""
    ok = True
    rows = [
        ("districts(labels)", len(layout["districts"]), built.get("labels", 0)),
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
    built["walls"] = build_walls(actor_sub, meshes, layout["walls"])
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
    built["labels"] = build_sector_labels(actor_sub, layout["districts"])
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


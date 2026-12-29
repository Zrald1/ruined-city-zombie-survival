"""import_ruined_skyscraper.py -- import the landmark GLBs.

Sources : SourceAssets/RuinedCity/Buildings/ruined_skyscraper.glb
          SourceAssets/RuinedCity/Buildings/abandoned_skyscraper.glb
          SourceAssets/RuinedCity/Buildings/abandoned_gas_station.glb
          SourceAssets/RuinedCity/Buildings/dilapidated_building.glb
          SourceAssets/RuinedCity/Buildings/corner_market.glb
          SourceAssets/RuinedCity/Buildings/tripo_building_a.glb
          SourceAssets/RuinedCity/Buildings/tripo_building_b.glb
          SourceAssets/RuinedCity/Buildings/warehouse_lod1.glb
          (1 mesh each, ~22-24k tris for the towers, 3 textures, glTF Y-up,
          base at y = 0; the dilapidated building measures ~0.81 x 0.85 m
          footprint and 1.0 m tall in the source, i.e. ~81 x 85 x 100 cm
          after the glTF-metres -> UE-centimetres import conversion)
Targets : /Game/RuinedCity/Buildings/Landmark/SM_RuinedSkyscraper
          /Game/RuinedCity/Buildings/Landmark/SM_AbandonedSkyscraper
          /Game/RuinedCity/Buildings/Landmark/SM_AbandonedGasStation
          /Game/RuinedCity/Buildings/Landmark/SM_DilapidatedBuilding
          /Game/RuinedCity/Buildings/Landmark/SM_CornerMarket
          /Game/RuinedCity/Buildings/Landmark/SM_CityBlockA
          /Game/RuinedCity/Buildings/Landmark/SM_CityTowerB
          /Game/RuinedCity/Buildings/Landmark/SM_WarehouseRuin
          (+ the materials / textures Interchange extracts next to each one)

All landmark models are imported by the same code path (SOURCES below); one
failing model is reported without aborting the others.

UNIQUE-LANDMARK CONTRACT (gen_ruined_city.py enforces it too)
------------------------------------------------------------
The four landmark meshes SM_RuinedSkyscraper, SM_AbandonedSkyscraper,
SM_DilapidatedBuilding and SM_CornerMarket are placed EXACTLY ONCE each, as
their landmark site, and are NEVER members of the filler pool that dresses the
157 generic 'building' rows. The filler pool is only the non-landmark models:
SM_CityBlockA, SM_CityTowerB and SM_WarehouseRuin (warehouse_lod1.glb, added
so the pool still has three meshes after the landmarks were pulled out of it).
gen_ruined_city.py drops any pool name that is a landmark with a warning, so
this file may import everything in one pass without ever duplicating a
landmark across the city.

Run headless:

    UnrealEditor-Cmd.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_ruined_skyscraper.py" -unattended -nop4 -nullrhi -stdout

Why this script looks the way it does
-------------------------------------
* GLB goes through Interchange. It does NOT reliably leave a StaticMesh at
  <dest>/<name>: it commonly drops the mesh inside a sub-folder
  (<dest>/ruined_skyscraper/StaticMeshes/<part>) and returns an unrelated
  object list. So the ONLY success test is LOAD-AFTER-SAVE of the final
  package path (unreal.EditorAssetLibrary.load_asset + isinstance check),
  and a promotion pass renames/duplicates the biggest StaticMesh the import
  produced onto the fixed runtime name. Same contract as
  import_weapon_expansion.py / import_flashlight_mesh.py.
* Idempotent: an existing SM_RuinedSkyscraper that already loads as a
  StaticMesh with complex-as-simple collision is reused (re-measured and
  reported) instead of re-imported; otherwise everything this script owns
  under Landmark/ is deleted first and the import is redone.
* Collision: CTF_USE_COMPLEX_AS_SIMPLE (per-poly). The mesh is the ruined
  landmark tower the player walks past and into, so the render triangles ARE
  the collision: no generated convex/box hull may seal the broken openings.
  The flag lives on the mesh's BodySetup (`collision_trace_flag`) -- writing
  it through `mesh.collision_complexity` does not exist in UE5 Python -- and
  it is verified from the asset ON DISK after a save, never from the import
  in memory.

Report : Intermediate/ruined_skyscraper_report.json
    asset path, state, bounds min/max/size (cm), footprint + height (m),
    triangles, material slots, collision trace flag (on disk), list of
    materials/textures the import produced, failures.
gen_ruined_city.py reads this file (optional) and always re-measures the
loaded mesh itself, so the level never trusts a stale report.
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Buildings/Landmark"
SOURCE_DIR = "/Game/RuinedCity/Buildings/Landmark"   # Interchange sub-folders live here
NAME = "SM_RuinedSkyscraper"                         # tower 1 (kept for reference)
ASSET_PATH = "%s/%s" % (DEST, NAME)
OBJECT_PATH = "%s.%s" % (ASSET_PATH, NAME)

PROJECT_DIR = os.path.abspath(
    unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SRC_GLB = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity", "Buildings",
                       "ruined_skyscraper.glb")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "ruined_skyscraper_report.json")

# Every GLB the level generator uses, as
# (source GLB file name, destination asset name): the five landmark towers
# (one-off placements) plus the three non-landmark filler-pool meshes
# (SM_CityBlockA / SM_CityTowerB / SM_WarehouseRuin). All are imported the same
# way; a failure on one is reported without stopping the others (the generator
# simply skips a tower whose asset is missing, and a missing filler mesh is
# dropped from the pool with a warning).
SOURCES = [
    ("ruined_skyscraper.glb", "SM_RuinedSkyscraper"),
    ("abandoned_skyscraper.glb", "SM_AbandonedSkyscraper"),
    ("abandoned_gas_station.glb", "SM_AbandonedGasStation"),
    # 4th landmark: the user's dilapidated building (single mesh, single node,
    # 3 embedded textures, nearly square ~0.81 x 0.85 m footprint, 1.0 m tall).
    ("dilapidated_building.glb", "SM_DilapidatedBuilding"),
    # 5th landmark + generic-building pool members: the user's corner market
    # (~1.0 x 0.77 m footprint, 1.0 m tall) and two more Tripo buildings
    # (tripo_building_a ~cubic block, tripo_building_b slim ~0.41 x 0.55 m
    # tower footprint). All single mesh / single node / 3 textures.
    # NOTE: SM_CornerMarket is a LANDMARK (used once, by landmark 5); only
    # SM_CityBlockA / SM_CityTowerB are filler-pool meshes.
    ("corner_market_stairs.glb", "SM_CornerMarket"),
    ("tripo_building_a.glb", "SM_CityBlockA"),
    ("tripo_building_b.glb", "SM_CityTowerB"),
    # Filler-pool warehouse ruin: the third NON-LANDMARK filler mesh. The user
    # asked that no existing GLB building is ever duplicated, so the four
    # landmark GLBs were pulled out of the filler pool; this GLB (already in
    # SourceAssets/RuinedCity/Buildings/, never imported until now) keeps the
    # pool at three meshes for the 157 generic 'building' rows. It is never
    # placed as a landmark, so its copies in the city are the legitimate
    # repeated filler (modular filler repeats; landmarks are one-offs).
    ("warehouse_lod1.glb", "SM_WarehouseRuin"),
]


def log(msg):
    unreal.log("RC-Landmark: " + str(msg))
    try:
        print("RC-Landmark: " + str(msg))
    except Exception:
        pass


def warn(msg):
    unreal.log_warning("RC-Landmark: " + str(msg))
    try:
        print("RC-Landmark WARN: " + str(msg))
    except Exception:
        pass


def err(msg):
    unreal.log_error("RC-Landmark: " + str(msg))
    try:
        print("RC-Landmark ERROR: " + str(msg))
    except Exception:
        pass


def _set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception:
        return False


def _load(path):
    """load_asset by object path; None when missing or unloadable."""
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            return None
        return unreal.EditorAssetLibrary.load_asset(path)
    except Exception as exc:  # noqa: BLE001
        log("load_asset(%s) failed: %s" % (path, exc))
        return None


def _save(asset_path):
    """save_asset, but ONLY for an asset that exists in the Asset Registry.

    Calling save_asset on a package that is not registered (e.g. right after a
    GLB import that landed in an Interchange sub-folder instead of at the
    target name) made the engine log
        SaveAsset failed: ... could not be found in the Asset Registry
    and exited the commandlet non-zero even though the import itself worked.
    So: does_asset_exist is checked first; a missing asset returns False and
    the caller's load-after-save verification reports the real state.
    """
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            return False
    except Exception:
        return False
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(asset_path, False))
    except TypeError:
        try:
            return bool(unreal.EditorAssetLibrary.save_asset(asset_path))
        except Exception:
            return False
    except Exception:
        return False


def _list_assets(folder, recursive=True):
    try:
        return list(unreal.EditorAssetLibrary.list_assets(
            folder, recursive=recursive, include_folder=False))
    except Exception as exc:  # noqa: BLE001
        warn("list_assets(%s) failed: %s" % (folder, exc))
        return []


def _listed_assets():
    """{package_path: object_path} for every asset under DEST.

    Everything this script owns lives under DEST, so one listing answers
    "does this asset exist in the Asset Registry?" WITHOUT calling
    find_asset_data()/delete_asset() on a missing path: those log
    'FindAssetData failed' / 'DeleteAsset failed' at Error level, and the
    headless commandlet then exits non-zero even though the import worked.
    """
    out = {}
    for path in _list_assets(DEST, recursive=True):
        out[str(path).split(".")[0]] = str(path)
    return out


def _delete(path):
    """Delete the asset at `path`; True when something was removed.

    Gated on the Asset Registry (via list_assets of DEST): delete_asset() on a
    path that does not exist logs an engine Error, which fails the commandlet.
    """
    asset = str(path).split(".")[0]
    obj_path = _listed_assets().get(asset)
    if obj_path is None:
        return False
    try:
        return bool(unreal.EditorAssetLibrary.delete_asset(asset))
    except Exception as exc:  # noqa: BLE001
        warn("could not delete %s: %s" % (asset, exc))
        return False


def _asset_class_name(path):
    """Registry class name of an asset under DEST, "" when it does not exist.

    Looked up through list_assets() so a missing asset never reaches
    find_asset_data() (which would log 'FindAssetData failed' at Error level).
    """
    obj_path = _listed_assets().get(str(path).split(".")[0])
    if obj_path is None:
        return ""
    try:
        data = unreal.EditorAssetLibrary.find_asset_data(obj_path)
        return str(data.asset_class_path.asset_name)
    except Exception:
        return ""


def stage_dir(name):
    """Per-MODEL staging folder: /Game/.../Landmark/_src_<name>/.

    Interchange writes its own sub-folders (StaticMeshes/, Materials/,
    Textures/) under the destination it is given. Giving every model its OWN
    destination is the only way to guarantee the promotion pass can never see
    - let alone rename - another model's mesh (renaming another model's
    StaticMesh is what turned SM_RuinedSkyscraper into an ObjectRedirector).
    """
    return "%s/_src_%s" % (DEST, name)


def _is_redirector(path):
    """True when the asset at `path` is an ObjectRedirector (not a mesh).

    A redirector appears when a StaticMesh is renamed away and the old package
    is left pointing at the new one; `load_asset` follows it, so an
    isinstance(StaticMesh) check alone would wrongly accept a redirector.
    """
    cls = _asset_class_name(path)
    return "Redirector" in cls


def _valid_static_mesh(object_path):
    """The StaticMesh at `object_path`, or None if missing/redirector/wrong."""
    asset_path = object_path.split(".")[0]
    try:
        exists = unreal.EditorAssetLibrary.does_asset_exist(asset_path)
    except Exception:
        exists = False
    if not exists:
        # A redirector is sometimes invisible to does_asset_exist; try a load.
        if not _is_redirector(asset_path):
            return None
    if _is_redirector(asset_path):
        warn("%s is an ObjectRedirector, not a mesh - it will be replaced"
             % asset_path)
        return None
    obj = _load(object_path)
    if not isinstance(obj, unreal.StaticMesh):
        return None
    cls = _asset_class_name(asset_path)
    if cls and "StaticMesh" not in cls:
        # e.g. the registry still reports the redirector class.
        warn("%s reports class %s, not a StaticMesh - rejecting"
             % (asset_path, cls))
        return None
    return obj


def _delete_everything_under(folder):
    """Delete every asset under `folder` (recursively), deepest first.

    Safe for /Game/RuinedCity/Buildings/Landmark: everything in that folder is
    generated from the two source GLBs by this script.
    """
    removed = 0
    for path in sorted(_list_assets(folder, recursive=True), reverse=True):
        asset = path.split(".")[0]
        try:
            if unreal.EditorAssetLibrary.delete_asset(asset):
                removed += 1
            else:
                # delete_asset returns False for redirectors / already gone.
                _delete(asset)
        except Exception as exc:  # noqa: BLE001
            warn("could not delete %s: %s" % (asset, exc))
    return removed


def clear_destination():
    """Wipe the whole Landmark folder before importing both models.

    The two models share material/texture names (both ship 3 textures with the
    same generated names), and a promotion from an earlier run can leave an
    ObjectRedirector behind. Re-importing the folder from scratch is the only
    state that is provably clean, and the source GLBs make it deterministic.
    """
    removed = _delete_everything_under(DEST)
    # Named targets: a redirector left at one of these names may be invisible
    # to list_assets(), so each is deleted explicitly (twice: some builds only
    # clear the redirector after the referenced package is gone).
    for target in list_targets():
        for _attempt in range(2):
            if not _delete(target) and not _is_redirector(target):
                break
            removed += 1
    log("cleared %d existing asset(s) under %s" % (removed, DEST))


def list_targets():
    """The final runtime asset paths this script owns."""
    return ["%s/%s" % (DEST, n) for _s, n in SOURCES]


# ---------------------------------------------------------------------------
# Collision (complex-as-simple, verified from disk)
# ---------------------------------------------------------------------------

def _body_setup(mesh):
    """The mesh's BodySetup -- the object that OWNS collision_trace_flag."""
    for getter in (lambda: mesh.get_editor_property("body_setup"),
                   lambda: mesh.get_body_setup()):
        try:
            setup = getter()
        except Exception:
            setup = None
        if setup is not None:
            return setup
    return None


def _flag_name(value):
    if value is None:
        return None
    for attr in ("name", "get_name"):
        try:
            got = getattr(value, attr)
            if got is not None:
                return str(got() if callable(got) else got)
        except Exception:
            pass
    return str(value).split(".")[-1]


def _is_complex_as_simple(value):
    """True when a trace flag (enum, int or str) means per-poly collision.

    Name check only for the fallback: enum ordinals of ECollisionTraceFlag are
    not stable across engine versions, and '...COMPLEX_AS_SIMPLE' vs
    '...SIMPLE_AS_COMPLEX' is unambiguous.
    """
    if value is None:
        return False
    try:
        if value == unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
            return True
    except Exception:
        pass
    return "COMPLEX_AS_SIMPLE" in str(_flag_name(value)).upper()


def collision_state(mesh):
    """Measured collision state (BodySetup first, then subsystem, then mesh)."""
    state = {"trace_flag": None, "complex_as_simple": False,
             "complex_collision": False, "simple_collision_count": None,
             "flag_source": None}
    setup = _body_setup(mesh)
    if setup is not None:
        try:
            got = setup.get_editor_property("collision_trace_flag")
            state["trace_flag"] = _flag_name(got)
            state["complex_as_simple"] = _is_complex_as_simple(got)
            state["flag_source"] = "body_setup.collision_trace_flag"
        except Exception as exc:  # noqa: BLE001
            warn("body_setup readback failed: %s" % exc)
        try:
            agg = setup.get_editor_property("agg_geom")
            total = 0
            for field in ("box_elems", "convex_elems", "sphere_elems",
                          "sphyl_elems"):
                try:
                    total += len(agg.get_editor_property(field))
                except Exception:
                    pass
            state["simple_collision_count"] = total
        except Exception:
            pass
    if state["trace_flag"] is None:
        try:
            sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        except Exception:
            sub = None
        if sub is not None:
            try:
                got = sub.get_collision_complexity(mesh)
                state["trace_flag"] = _flag_name(got)
                state["complex_as_simple"] = _is_complex_as_simple(got)
                state["flag_source"] = "subsystem.get_collision_complexity"
            except Exception:
                pass
    if state["trace_flag"] is None:
        for prop in ("collision_trace_flag", "collision_complexity"):
            try:
                got = mesh.get_editor_property(prop)
            except Exception:
                continue
            if got is None:
                continue
            state["trace_flag"] = _flag_name(got)
            state["complex_as_simple"] = _is_complex_as_simple(got)
            state["flag_source"] = "mesh.%s" % prop
            break
    try:
        state["complex_collision"] = bool(
            mesh.get_editor_property("complex_collision_mesh"))
    except Exception:
        state["complex_collision"] = state["complex_as_simple"]
    return state


def set_complex_as_simple(mesh):
    """Write CTF_USE_COMPLEX_AS_SIMPLE on the mesh's BodySetup + verify.

    The flag is written, then read back; if the readback disagrees the write
    is retried on a freshly fetched BodySetup (a stale reference after the
    import is the known failure mode). `modify()` first: without marking the
    object dirty a later save can serialise the pre-edit value.
    """
    flag = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    for _attempt in range(2):
        setup = _body_setup(mesh)
        if setup is None:
            err("mesh has no body_setup; cannot set per-poly collision")
            break
        for marker in ("modify", "modify_now"):
            try:
                getattr(setup, marker)(True)
                break
            except Exception:
                pass
        try:
            setup.set_editor_property("collision_trace_flag", flag)
        except Exception as exc:  # noqa: BLE001
            err("body_setup.collision_trace_flag write failed: %s" % exc)
        # Harmless when absent, needed on some engine versions.
        for prop in ("collision_trace_flag", "collision_complexity"):
            try:
                mesh.set_editor_property(prop, flag)
            except Exception:
                pass
        try:
            if hasattr(mesh, "post_edit_change"):
                mesh.post_edit_change()
        except Exception:
            pass
        state = collision_state(mesh)
        if state.get("complex_as_simple"):
            return state
    return collision_state(mesh)


# ---------------------------------------------------------------------------
# Measurement
# ---------------------------------------------------------------------------

def measure(mesh, report):
    """Fill the report entry from the live (optionally just-reloaded) mesh."""
    try:
        bb = mesh.get_bounds()
        o, e = bb.origin, bb.box_extent
        size = [float(e.x) * 2.0, float(e.y) * 2.0, float(e.z) * 2.0]
        mn = [float(o.x) - float(e.x), float(o.y) - float(e.y),
              float(o.z) - float(e.z)]
        mx = [float(o.x) + float(e.x), float(o.y) + float(e.y),
              float(o.z) + float(e.z)]
        report["bounds_origin_cm"] = [float(o.x), float(o.y), float(o.z)]
        report["bounds_min_cm"] = mn
        report["bounds_max_cm"] = mx
        report["bounds_size_cm"] = size
        # UE X = layout z (south), UE Y = layout x (east), Z = up.
        report["footprint_m"] = [round(size[1] / 100.0, 2),
                                 round(size[0] / 100.0, 2)]
        report["height_m"] = round(size[2] / 100.0, 2)
        report["pivot_at_min_z"] = abs(mn[2]) < 1.0
        report["base_offset_m"] = round(mn[2] / 100.0, 3)
    except Exception as exc:  # noqa: BLE001
        err("bounds measurement failed: %s" % exc)
    for label, getter in (("triangles", lambda: mesh.get_num_triangles(0)),
                          ("vertices", lambda: mesh.get_num_vertices(0)),
                          ("sections", lambda: mesh.get_num_sections(0))):
        try:
            report[label] = int(getter())
        except Exception:
            report[label] = None
    try:
        report["material_slots"] = len(
            mesh.get_editor_property("static_materials"))
    except Exception:
        report["material_slots"] = None
    report["collision"] = collision_state(mesh)
    return report


# ---------------------------------------------------------------------------
# Import
# ---------------------------------------------------------------------------

def import_glb(src, name, dest):
    """Import one GLB into its OWN staging folder `dest`.

    Returns nothing useful: the caller must verify by loading.
    """
    if not os.path.isfile(src):
        raise RuntimeError("missing source file: %s" % src)
    unreal.EditorAssetLibrary.make_directory(dest)
    log("importing %s -> %s/%s" % (src, dest, name))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def static_meshes_under(folder):
    """[(object_path, triangle_count, obj)] for every StaticMesh under `folder`.

    Called with ONE model's staging folder (stage_dir(name)), never with the
    shared Landmark root: the candidate list of a promotion must not even be
    able to contain another model's mesh.
    """
    out = []
    for path in _list_assets(folder, recursive=True):
        obj = _load(path)
        if isinstance(obj, unreal.StaticMesh):
            tris = 0
            try:
                tris = int(obj.get_num_triangles(0))
            except Exception:
                tris = 0
            out.append((path, tris, obj))
    return out


def ensure_landmark(name, src):
    """Import DEST/<name> from `src` via its own staging folder.

    Flow (idempotent):
      1. A valid StaticMesh already at DEST/<name> is reused.
      2. Otherwise the model's own staging folder is wiped and the GLB imported
         THERE (never into the shared Landmark root), so Interchange's
         StaticMeshes/Materials/Textures sub-folders are per-model.
      3. If the import did not land a StaticMesh at DEST/<name> directly, the
         biggest StaticMesh INSIDE THE STAGING FOLDER ONLY is renamed onto the
         fixed runtime name. Nothing outside the staging folder is ever moved,
         so tower 1's mesh can no longer be renamed away (which is what left
         an ObjectRedirector at SM_RuinedSkyscraper).
    """
    asset_path = "%s/%s" % (DEST, name)
    object_path = "%s.%s" % (asset_path, name)

    existing = _valid_static_mesh(object_path)
    if existing is not None:
        log("%s already imported - reusing" % asset_path)
        return existing, "reused"

    if not os.path.isfile(src):
        raise RuntimeError("missing source file: %s" % src)

    # A redirector / stale asset at the target name is deleted first.
    if _delete(asset_path):
        log("deleted stale/redirector asset at %s" % asset_path)
    stage = stage_dir(name)
    removed = _delete_everything_under(stage)
    if removed:
        log("cleared %d stale asset(s) from %s" % (removed, stage))
    unreal.EditorAssetLibrary.make_directory(stage)
    import_glb(src, name, stage)

    mesh = _valid_static_mesh(object_path)
    if mesh is not None:
        log("%s imported and verified by load-after-save" % asset_path)
        return mesh, "imported"

    # Interchange sub-folder case: promote the biggest StaticMesh in THIS
    # model's staging folder only.
    produced = static_meshes_under(stage)
    if not produced:
        raise RuntimeError(
            "import produced no StaticMesh under the staging folder %s from %s"
            % (stage, src))
    produced.sort(key=lambda t: (t[1], t[0]), reverse=True)
    src_path, tris, _obj = produced[0]
    src_asset = src_path.split(".")[0]
    log("promoting %s (%d tris) -> %s (produced %d meshes in %s)"
        % (src_asset, tris, asset_path, len(produced), stage))
    try:
        unreal.EditorAssetLibrary.rename_asset(src_asset, asset_path)
    except Exception as exc:  # noqa: BLE001
        warn("rename_asset failed: %s; trying duplicate_asset" % exc)
        try:
            unreal.EditorAssetLibrary.duplicate_asset(src_asset, asset_path)
        except Exception as exc2:  # noqa: BLE001
            warn("duplicate_asset failed: %s" % exc2)
    mesh = _valid_static_mesh(object_path)
    if mesh is not None:
        _save(object_path)
        log("%s verified after promoting %s" % (asset_path, src_asset))
        return mesh, "promoted:" + src_asset

    raise RuntimeError("import of %s produced no StaticMesh at %s"
                       % (src, asset_path))


def produced_assets(name):
    """Materials / textures this model's import produced (its staging folder).

    Scoped to `stage_dir(name)` so one model's textures can never be reported
    for the other; the log then proves the two towers carry different source
    textures.
    """
    mats, texs = [], []
    for path in _list_assets(stage_dir(name), recursive=True):
        leaf = path.split(".")[0]
        cls = _asset_class_name(path)
        if "Material" in cls:
            mats.append(leaf)
        elif "Texture" in cls:
            texs.append(leaf)
    return sorted(set(mats)), sorted(set(texs))


def import_one(src_glb, name):
    """Import + verify ONE landmark tower. Returns its report entry."""
    asset_path = "%s/%s" % (DEST, name)
    object_path = "%s.%s" % (asset_path, name)
    report = {"asset": asset_path, "source": src_glb, "dest": DEST,
              "staging": stage_dir(name), "failures": []}
    try:
        mesh, state = ensure_landmark(name, src_glb)
    except Exception as exc:  # noqa: BLE001
        err("import failed for %s: %s" % (name, exc))
        report["failures"].append("import: %s" % exc)
        report["state"] = "missing"
        return report
    report["state"] = state

    before = collision_state(mesh)
    if not before.get("complex_as_simple"):
        set_complex_as_simple(mesh)
        _save(object_path)
    mats, texs = produced_assets(name)
    report["materials"] = mats
    report["textures"] = texs
    if not mats:
        report["failures"].append("no material was produced next to the mesh")
    if not texs:
        report["failures"].append("no texture was produced next to the mesh")

    measure(mesh, report)
    _save(object_path)

    # FINAL GATE: reload the package from disk and re-measure everything. A
    # mesh that only existed in memory, a collision flag that did not
    # serialise, or an ObjectRedirector left by a rename must all fail here.
    disk = _valid_static_mesh(object_path)
    if disk is None:
        report["failures"].append(
            "%s does not load as a StaticMesh from disk (class=%s)"
            % (asset_path, _asset_class_name(asset_path) or "missing"))
    else:
        measure(disk, report)
        disk_state = report.get("collision", {})
        report["collision_on_disk"] = disk_state
        if not disk_state.get("complex_as_simple"):
            report["failures"].append(
                "on-disk collision flag is %s, expected "
                "CTF_USE_COMPLEX_AS_SIMPLE (via %s)"
                % (disk_state.get("trace_flag"),
                   disk_state.get("flag_source")))
        if not report.get("triangles"):
            report["failures"].append("no triangles reported on disk")

    log("%s: %.1f x %.1f m footprint, %.1f m tall, %s tris, %s slots, "
        "collision=%s via %s, materials=%d, textures=%d"
        % (name, (report.get("footprint_m") or [0, 0])[0],
           (report.get("footprint_m") or [0, 0])[1],
           report.get("height_m", 0.0), report.get("triangles"),
           report.get("material_slots"),
           (report.get("collision_on_disk") or {}).get("trace_flag"),
           (report.get("collision_on_disk") or {}).get("flag_source"),
           len(mats), len(texs)))
    return report


def main():
    # NOTE: the report key stays "towers" (existing tooling/readers expect it)
    # even though it now also carries the gas station landmark.
    report = {"dest": DEST, "sources": [], "towers": {}, "failures": []}
    buildings_dir = os.path.dirname(SRC_GLB)
    if not os.path.isdir(buildings_dir):
        raise RuntimeError("missing source folder: %s" % buildings_dir)
    # Everything under Landmark/ is generated by this script from the two GLBs,
    # and the two models collide on material/texture names, so the whole folder
    # is rebuilt from scratch (this also clears any ObjectRedirector a previous
    # promotion left at a target name).
    clear_destination()
    for src_name, asset_name in SOURCES:
        src = os.path.join(buildings_dir, src_name)
        report["sources"].append(src)
        entry = import_one(src, asset_name)
        report["towers"][asset_name] = entry
        for f in entry.get("failures", []):
            report["failures"].append("%s: %s" % (asset_name, f))
    # The landmark models must end up as DIFFERENT meshes with DIFFERENT
    # textures (each used to import into the shared folder and overwrite the
    # previous one).
    states = {n: (t.get("state"), t.get("triangles"),
                  tuple(t.get("textures") or ()))
              for n, t in report["towers"].items()}
    _seen = {}
    for _n, _k in states.items():
        sig = (_k[1], _k[2])
        if _k[1] and sig in _seen:
            report["failures"].append(
                "%s and %s report the same triangle count and textures - "
                "one import overwrote the other: %s"
                % (_seen[sig], _n, states))
        else:
            _seen[sig] = _n
    report["tower_summary"] = {n: {"state": s, "triangles": tr,
                                   "textures": list(tx)}
                               for n, (s, tr, tx) in states.items()}
    # Save the whole destination folder once, at the end, so both towers keep
    # their materials / textures.
    try:
        unreal.EditorAssetLibrary.save_directory(
            DEST, only_if_is_dirty=False, recursive=True)
    except TypeError:
        try:
            unreal.EditorAssetLibrary.save_directory(DEST, recursive=True)
        except Exception as exc:  # noqa: BLE001
            warn("save_directory failed: %s" % exc)
    except Exception as exc:  # noqa: BLE001
        warn("save_directory failed: %s" % exc)
    report["count"] = len([t for t in report["towers"].values()
                           if t.get("state") not in (None, "missing")])
    _write_report(report)
    log("landmark towers imported: %d of %d, failures: %d"
        % (report["count"], len(SOURCES), len(report["failures"])))
    if report["failures"]:
        raise RuntimeError("landmark skyscraper import failures: %s"
                           % report["failures"])
    log("import OK")


def _write_report(report):
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2, sort_keys=True)
        log("report: %s" % REPORT)
    except Exception as exc:  # noqa: BLE001
        err("report write failed: %s" % exc)


if __name__ == "__main__":
    main()

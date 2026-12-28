"""import_ruined_buildings.py -- import the ruined-city building FBX set.

Run inside the UE editor (or via -run=pythonscript):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_ruined_buildings.py" -unattended -nop4 -stdout

Imports SourceAssets/RuinedCity/Buildings/{Skyscraper,Office,Apartment,
Warehouse,Shops,Collapsed}.fbx as static meshes

    /Game/RuinedCity/Buildings/SM_RC_<Name>

with their materials/textures, adds a simple box collision primitive to each
mesh, saves every asset, and logs the asset path plus the bounds size (cm).
Fails loudly (raises RuntimeError -> non-zero commandlet exit) when a source
FBX is missing or the expected StaticMesh asset did not get created.

Report JSON: Intermediate/ruined_buildings_import_report.json
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Buildings"
BUILDING_NAMES = ["Skyscraper", "Office", "Apartment", "Warehouse", "Shops",
                  "Collapsed"]
PROJECT_DIR = unreal.Paths.project_dir()
SOURCE_DIR = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity",
                          "Buildings")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "ruined_buildings_import_report.json")


def log(msg):
    unreal.log("RC-ImportBuildings: " + str(msg))
    try:
        print("RC-ImportBuildings: " + str(msg))
    except Exception:
        pass


def err(msg):
    unreal.log_error("RC-ImportBuildings: " + str(msg))
    try:
        print("RC-ImportBuildings ERROR: " + str(msg))
    except Exception:
        pass


def _set(obj, prop, value):
    """Best-effort set_editor_property (not every UE build exposes every prop)."""
    try:
        obj.set_editor_property(prop, value)
    except Exception:
        return False
    return True


def asset_path(name):
    return "%s/SM_RC_%s" % (DEST, name)


def object_path(name):
    base = "SM_RC_%s" % name
    return "%s/%s.%s" % (DEST, base, base)


def make_options():
    """FbxImportUI for a single combined static mesh + materials/textures."""
    opts = unreal.FbxImportUI()
    _set(opts, "automated_import_should_detect_type", False)
    try:
        _set(opts, "mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    except Exception:
        pass
    _set(opts, "import_as_skeletal", False)
    _set(opts, "import_mesh", True)
    _set(opts, "import_animations", False)
    _set(opts, "import_materials", True)
    _set(opts, "import_textures", True)
    _set(opts, "create_physics_asset", False)
    # Static-mesh specific import data: merge the building's parts into one
    # mesh and skip the auto convex hulls (we author one simple box instead).
    try:
        data = opts.get_editor_property("static_mesh_import_data")
    except Exception:
        data = None
    if data is not None:
        _set(data, "combine_meshes", True)
        _set(data, "auto_generate_collision", False)
        _set(data, "generate_lightmap_u_vs", True)
        _set(data, "remove_degenerates", True)
        _set(data, "build_nanite", False)
        try:
            _set(data, "normal_import_method",
                 unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
        except Exception:
            pass
    return opts


def import_one(name):
    src = os.path.join(SOURCE_DIR, "%s.fbx" % name)
    if not os.path.isfile(src):
        raise RuntimeError("REQUIRED FBX MISSING: %s" % src)
    unreal.EditorAssetLibrary.make_directory(DEST)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", "SM_RC_%s" % name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", make_options())
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = []
    try:
        imported = [o.get_path_name() for o in task.get_objects() if o]
    except Exception:
        pass
    mesh = None
    opath = object_path(name)
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path(name)):
            mesh = unreal.EditorAssetLibrary.load_asset(opath)
    except Exception:
        mesh = None
    if mesh is None or not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError(
            "import produced no StaticMesh for %s (source %s, imported=%s)"
            % (opath, src, imported))
    return src, mesh, imported


def save_asset(opath):
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(opath,
                                                         only_if_is_dirty=False))
    except TypeError:
        return bool(unreal.EditorAssetLibrary.save_asset(opath))


def _get_subsystem():
    try:
        sub = unreal.get_editor_subsystem(
            unreal.StaticMeshEditorSubsystem)
    except Exception:
        return None
    if sub is None or not hasattr(sub, "add_simple_collisions"):
        return None
    return sub


def _use_complex_as_simple(mesh):
    """Commandlet-safe collision: treat the (dense) render mesh as simple.

    Returns True only when the collision trace flag actually reads back as
    CTF_USE_COMPLEX_AS_SIMPLE, so the mesh blocks players and the navmesh.
    """
    want = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    setup = None
    try:
        setup = mesh.get_editor_property("body_setup")
    except Exception:
        setup = None
    if setup is None:
        try:
            setup = mesh.get_editor_property("complex_collision_mesh")
        except Exception:
            setup = None
    if setup is None:
        # Last resort: create the body setup through the mesh's own getter.
        for getter in ("get_body_setup", "create_body_setup"):
            try:
                setup = getattr(mesh, getter)()
                if setup is not None:
                    break
            except Exception:
                setup = None
    if setup is None:
        return False
    try:
        setup.set_editor_property("collision_trace_flag", want)
    except Exception:
        return False
    try:
        return setup.get_editor_property("collision_trace_flag") == want
    except Exception:
        return False


def ensure_collision(mesh):
    """Simple box via the subsystem when available, else complex-as-simple.

    Returns a short string describing the collision that was verified.
    """
    sub = _get_subsystem()
    if sub is not None:
        shape = unreal.ScriptCollisionShapeType.BOX
        try:
            try:
                sub.add_simple_collisions(mesh, shape)
            except TypeError:
                sub.add_simple_collisions(static_mesh=mesh, shape_type=shape)
        except Exception as exc:
            err("add_simple_collisions failed (%s); trying complex-as-simple"
                % exc)
        else:
            # The subsystem call succeeded: the box primitive blocks players
            # and the navmesh. Verify the shape count when the API allows it;
            # never override the box with complex-as-simple here.
            try:
                n = sub.get_simple_collision_count(mesh)
            except Exception:
                n = -1
            if n == 0:
                raise RuntimeError(
                    "add_simple_collisions returned but mesh has 0 collision "
                    "shapes")
            return "simple box (subsystem, shapes=%s)" % (
                n if n > 0 else "n/a")
    try:
        mesh.set_editor_property("collision_complexity",
                                 unreal.CollisionTraceFlag.
                                 CTF_USE_COMPLEX_AS_SIMPLE)
    except Exception:
        pass
    if _use_complex_as_simple(mesh):
        return "complex-as-simple (CTF_USE_COMPLEX_AS_SIMPLE)"
    # Retry the subsystem call after a failed first attempt is pointless;
    # report a hard failure so the run is loud.
    raise RuntimeError(
        "could not add simple box collision and CTF_USE_COMPLEX_AS_SIMPLE "
        "did not stick (subsystem=%s)" % ("available" if sub else "None"))


def bounds_of(mesh):
    try:
        bb = mesh.get_bounds()
        o = bb.origin
        e = bb.box_extent
        return ((float(o.x), float(o.y), float(o.z)),
                (float(e.x), float(e.y), float(e.z)))
    except Exception as exc:
        raise RuntimeError("get_bounds failed: %s" % exc)


def main():
    failures = []
    report = {"dest": DEST, "source": SOURCE_DIR, "meshes": {}}
    for name in BUILDING_NAMES:
        try:
            src, mesh, imported = import_one(name)
        except Exception as exc:
            err("FAILED %s: %s" % (name, exc))
            failures.append("%s: import: %s" % (name, exc))
            continue
        opath = object_path(name)
        collided = ""
        try:
            collided = ensure_collision(mesh)
        except Exception as exc:
            err("collision failed for %s: %s" % (opath, exc))
            failures.append("%s: collision: %s" % (name, exc))
        try:
            origin, extent = bounds_of(mesh)
        except Exception as exc:
            err("bounds failed for %s: %s" % (opath, exc))
            failures.append("%s: bounds: %s" % (name, exc))
            origin, extent = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
        size = (extent[0] * 2.0, extent[1] * 2.0, extent[2] * 2.0)
        mats = []
        try:
            mats = [str(m.get_editor_property("material_interface"))
                    for m in mesh.get_editor_property("static_materials")]
        except Exception:
            pass
        try:
            save_asset(opath)
        except Exception as exc:
            err("save failed for %s: %s" % (opath, exc))
            failures.append("%s: save: %s" % (name, exc))
        ent = {
            "source": src,
            "asset_path": opath,
            "imported": imported,
            "bounds_origin_cm": origin,
            "bounds_extent_cm": extent,
            "bounds_size_cm": size,
            "bounds_size_m": [size[0] / 100.0, size[1] / 100.0,
                              size[2] / 100.0],
            "num_materials": len(mats),
            "collision": collided or "FAILED",
        }
        report["meshes"][name] = ent
        log("imported %s  bounds origin=(%.1f, %.1f, %.1f) cm "
            "size=(%.1f x %.1f x %.1f) cm (%.2f x %.2f x %.2f m) mats=%d "
            "collision=%s"
            % (opath, origin[0], origin[1], origin[2],
               size[0], size[1], size[2],
               size[0] / 100.0, size[1] / 100.0, size[2] / 100.0, len(mats),
               collided or "FAILED"))
    try:
        save_dir = unreal.EditorAssetLibrary.save_directory
        try:
            save_dir(DEST, only_if_is_dirty=False, recursive=True)
        except TypeError:
            save_dir(DEST, recursive=True)
    except Exception as exc:
        err("save_directory failed: %s" % exc)
    report["failures"] = failures
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2)
    except Exception as exc:
        err("report write failed: %s" % exc)
    log("report: %s" % REPORT)
    if failures:
        raise RuntimeError("building import failures: %s" % failures)
    log("OK: %d building static meshes imported with collision + materials"
        % len(BUILDING_NAMES))


if __name__ == "__main__":
    main()

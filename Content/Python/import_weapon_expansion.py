"""import_weapon_expansion.py -- import the weapon-expansion assets (idempotent).

Run headless:

    UnrealEditor-Cmd.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_weapon_expansion.py" -unattended -nop4 -nullrhi -stdout

Assets created / verified, all under /Game/RuinedCity/Weapons/:

    SM_Knife               <- SourceAssets/RuinedCity/Weapons/knife_extracted/knife.fbx
    SM_Mk2Grenade          <- SourceAssets/RuinedCity/Weapons/mk2_extracted/mk2_grenade.glb
    T_BulletHole           <- SourceAssets/RuinedCity/Weapons/bullet_hole_0.png
    M_RC_BulletHole_Decal  <- deferred-decal material built from T_BulletHole

VERIFICATION CONTRACT (learned from the first, failed run):
  * Never trust the object list returned by the importer. GLB goes through
    Interchange, which returns an unrelated object list (or per-part meshes in
    a sub-folder). Verify ONLY by loading the saved package with
    unreal.EditorAssetLibrary.load_asset() and isinstance()-checking it -
    the same pattern import_flashlight_mesh.py uses.
  * Idempotent: if the target asset already exists and loads as the right
    class, it is reused and the import is skipped. Re-running is safe.
  * The mk2 grenade GLB is multi-part and Interchange explodes it into
    <dest>/mk2_grenade/StaticMeshes/{GrenadeBody,GrenadeTop,...}. If the
    top-level SM_Mk2Grenade is not a StaticMesh, the best static-mesh part
    (GrenadeBody first) is duplicated to SM_Mk2Grenade, which is the asset the
    C++ loads. A single-part body reads fine as the grenade in hand / in flight.
  * Paths are resolved to ABSOLUTE with convert_relative_path_to_full so
    error messages are trustworthy.
  * The report JSON is written (with per-asset states + a failures list)
    before the final "assets missing" exception is raised; a missing SOURCE
    file still fails immediately, like import_ruined_audio.py.

Report: Intermediate/weapon_expansion_import_report.json
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Weapons"
PROJECT_DIR = os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SRC_DIR = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity", "Weapons")
REPORT = os.path.join(PROJECT_DIR, "Intermediate", "weapon_expansion_import_report.json")

KNIFE_FBX = os.path.join(SRC_DIR, "knife_extracted", "knife.fbx")
GRENADE_GLB = os.path.join(SRC_DIR, "mk2_extracted", "mk2_grenade.glb")
BULLET_PNG = os.path.join(SRC_DIR, "bullet_hole_0.png")

DECAL_MAT = "M_RC_BulletHole_Decal"

# Interchange explodes the GLB here; GrenadeBody is the canonical body part.
GRENADE_PART_DIR = "%s/mk2_grenade/StaticMeshes" % DEST
GRENADE_PART_PREFERENCE = ["GrenadeBody", "GrenadeTop", "GrenadeSwitch", "GrenadeRing", "GrenadePin"]


def log(msg):
    unreal.log("RC-WeaponExpansion: " + str(msg))
    try:
        print("RC-WeaponExpansion: " + str(msg))
    except Exception:
        pass


def err(msg):
    unreal.log_error("RC-WeaponExpansion: " + str(msg))
    try:
        print("RC-WeaponExpansion ERROR: " + str(msg))
    except Exception:
        pass


def object_path(name, folder=DEST):
    return "%s/%s.%s" % (folder, name, name)


def load_asset(path):
    """Load by object path; None when it does not exist or fails to load."""
    try:
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            return None
        return unreal.EditorAssetLibrary.load_asset(path)
    except Exception as exc:  # noqa: BLE001
        log("load_asset(%s) failed: %s" % (path, exc))
        return None


def verify(name, cls, folder=DEST):
    """The ONLY success test: the saved package loads as the expected class."""
    obj = load_asset(object_path(name, folder))
    if isinstance(obj, cls):
        return obj
    if obj is not None:
        log("%s exists but is %s, expected %s"
            % (object_path(name, folder), type(obj).__name__, cls.__name__))
    return None


def save(path):
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(path, False))
    except TypeError:
        return bool(unreal.EditorAssetLibrary.save_asset(path))


def set_prop(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as exc:  # noqa: BLE001
        log("set %s on %s failed: %s" % (prop, obj.get_name(), exc))
        return False


def import_file(src, name, fbx_static_mesh=False):
    """Raw import. Returns nothing useful - callers must verify by loading."""
    if not os.path.isfile(src):
        raise RuntimeError("missing source file: %s" % src)
    log("importing %s -> %s/%s" % (src, DEST, name))
    unreal.EditorAssetLibrary.make_directory(DEST)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    if fbx_static_mesh and src.lower().endswith(".fbx"):
        opts = unreal.FbxImportUI()
        set_prop(opts, "automated_import_should_detect_type", False)
        set_prop(opts, "import_as_skeletal", False)
        set_prop(opts, "import_mesh", True)
        set_prop(opts, "import_animations", False)
        set_prop(opts, "import_materials", True)
        set_prop(opts, "import_textures", True)
        set_prop(opts, "create_physics_asset", False)
        task.set_editor_property("options", opts)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def list_static_meshes(folder, recursive=True):
    found = []
    try:
        for p in unreal.EditorAssetLibrary.list_assets(folder, recursive=recursive, include_folder=False):
            obj = load_asset(p)
            if isinstance(obj, unreal.StaticMesh):
                found.append(p)
    except Exception as exc:  # noqa: BLE001
        log("list_assets(%s) failed: %s" % (folder, exc))
    return found


def ensure_static_mesh(name, src, fbx_static_mesh=False, fallback_folders=None):
    """Reuse-or-import a StaticMesh at DEST/name, verified by load-after-save.

    If the import leaves no StaticMesh at DEST/name (Interchange multi-part
    GLB case), the best StaticMesh found in fallback_folders is duplicated to
    DEST/name so the runtime path the C++ loads always resolves.
    """
    existing = verify(name, unreal.StaticMesh)
    if existing is not None:
        log("%s already imported - reusing" % object_path(name))
        return existing, "reused"

    if not os.path.isfile(src):
        raise RuntimeError("missing source file: %s" % src)

    import_file(src, name, fbx_static_mesh=fbx_static_mesh)
    save(object_path(name))
    mesh = verify(name, unreal.StaticMesh)
    if mesh is not None:
        log("%s imported and verified" % object_path(name))
        return mesh, "imported"

    # Multi-part GLB: Interchange wrote part meshes into a sub-folder. Promote
    # the preferred part to the fixed runtime name.
    for folder in (fallback_folders or []):
        parts = list_static_meshes(folder)
        if not parts:
            continue
        chosen = None
        for pref in GRENADE_PART_PREFERENCE:
            for p in parts:
                if pref.lower() in p.lower():
                    chosen = p
                    break
            if chosen:
                break
        if chosen is None:
            chosen = parts[0]
        target = object_path(name)
        log("promoting multi-part piece %s -> %s" % (chosen, target))
        # Replace whatever non-StaticMesh asset sits at the target name.
        if unreal.EditorAssetLibrary.does_asset_exist(target):
            try:
                unreal.EditorAssetLibrary.delete_asset(target)
            except Exception as exc:  # noqa: BLE001
                log("delete_asset(%s) failed: %s" % (target, exc))
        try:
            unreal.EditorAssetLibrary.rename_asset(chosen.split(".")[0], target.split(".")[0])
        except Exception as exc:  # noqa: BLE001
            log("rename_asset failed: %s; trying duplicate_asset" % exc)
            try:
                unreal.EditorAssetLibrary.duplicate_asset(chosen, target)
            except Exception as exc2:  # noqa: BLE001
                log("duplicate_asset failed: %s" % exc2)
        save(target)
        mesh = verify(name, unreal.StaticMesh)
        if mesh is not None:
            log("%s verified after promoting %s" % (target, chosen))
            return mesh, "promoted:" + chosen

    return None, "missing"


def ensure_texture(name, src):
    existing = verify(name, unreal.Texture2D)
    if existing is not None:
        log("%s already imported - reusing" % object_path(name))
        return existing, "reused"
    if not os.path.isfile(src):
        raise RuntimeError("missing source file: %s" % src)
    import_file(src, name)
    save(object_path(name))
    tex = verify(name, unreal.Texture2D)
    return tex, ("imported" if tex is not None else "missing")


def ensure_decal_material(texture):
    mat_path = object_path(DECAL_MAT)
    existing = verify(DECAL_MAT, unreal.Material)
    if existing is not None:
        log("%s already exists - reusing" % mat_path)
        return existing, "reused"

    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        try:
            unreal.EditorAssetLibrary.delete_asset(mat_path)
        except Exception as exc:  # noqa: BLE001
            log("delete stale decal material failed: %s" % exc)

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(DECAL_MAT, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError("could not create decal material %s" % mat_path)

    mel = unreal.MaterialEditingLibrary
    # Deferred decal: translucent blend + deferred-decal material domain.
    # Enum names drift between engine versions; try the known spellings.
    for attr in ("MD_DEFERRED_DECAL", "MD_DeferredDecal"):
        dom = getattr(unreal.MaterialDomain, attr, None)
        if dom is not None and set_prop(mat, "material_domain", dom):
            break
    for attr in ("BLEND_TRANSLUCENT", "BLEND_Translucent"):
        bl = getattr(unreal.BlendMode, attr, None)
        if bl is not None and set_prop(mat, "blend_mode", bl):
            break

    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, -100)
    if texture is not None:
        set_prop(tex, "texture", texture)
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, 120)
    try:
        tint.set_editor_property("constant", unreal.LinearColor(0.05, 0.05, 0.05, 1.0))
    except Exception:  # noqa: BLE001
        pass
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, 0)
    try:
        mel.connect_material_expressions(tex, "RGB", mul, "A")
        mel.connect_material_expressions(tint, "", mul, "B")
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    except Exception as exc:  # noqa: BLE001
        err("decal material base color connect failed: %s" % exc)
    # Texture alpha feathers the hole edge so the decal quad's corners vanish.
    try:
        mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY)
    except Exception as exc:  # noqa: BLE001
        err("decal material opacity connect failed: %s" % exc)
    try:
        mel.recompile_material(mat)
    except Exception as exc:  # noqa: BLE001
        err("recompile decal material failed: %s" % exc)

    save(mat_path)
    verified = verify(DECAL_MAT, unreal.Material)
    return verified, ("created" if verified is not None else "missing")


def main():
    report = {"dest": DEST, "sources": {"knife": KNIFE_FBX, "grenade": GRENADE_GLB, "bullet_hole": BULLET_PNG}}
    failures = []

    # ---- SM_Knife ----
    knife, knife_state = ensure_static_mesh("SM_Knife", KNIFE_FBX, fbx_static_mesh=True)
    report["knife"] = {"asset": object_path("SM_Knife"), "state": knife_state,
                       "ok": knife is not None}
    if knife is None:
        failures.append("SM_Knife")

    # ---- SM_Mk2Grenade (multi-part GLB; promotes GrenadeBody if needed) ----
    grenade, grenade_state = ensure_static_mesh(
        "SM_Mk2Grenade", GRENADE_GLB, fbx_static_mesh=False,
        fallback_folders=[GRENADE_PART_DIR, DEST + "/mk2_grenade", DEST])
    report["grenade"] = {"asset": object_path("SM_Mk2Grenade"), "state": grenade_state,
                         "ok": grenade is not None}
    if grenade is None:
        failures.append("SM_Mk2Grenade")
    # Informational: what else the multi-part GLB produced (not used at runtime).
    try:
        report["grenade_parts"] = list_static_meshes(GRENADE_PART_DIR)
    except Exception as exc:  # noqa: BLE001
        log("could not list grenade parts: %s" % exc)
        report["grenade_parts"] = []
    if grenade is not None:
        try:
            b = grenade.get_bounds()
            report["grenade"]["bounds_extent"] = str(b.box_extent)
        except Exception:  # noqa: BLE001
            pass

    # ---- T_BulletHole ----
    texture, tex_state = ensure_texture("T_BulletHole", BULLET_PNG)
    report["bullet_hole_texture"] = {"asset": object_path("T_BulletHole"),
                                     "state": tex_state, "ok": texture is not None}
    if texture is None:
        failures.append("T_BulletHole")

    # ---- M_RC_BulletHole_Decal ----
    material, mat_state = ensure_decal_material(texture)
    report["decal_material"] = {"asset": object_path(DECAL_MAT),
                                "state": mat_state, "ok": material is not None}
    if material is None:
        failures.append(DECAL_MAT)

    report["failures"] = failures

    # The report is always written before raising, so a failed run still
    # documents exactly which step failed.
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("WEAPON_EXPANSION_IMPORT_REPORT=" + json.dumps(report))

    if failures:
        raise RuntimeError("weapon expansion import failed for: %s (see %s)"
                           % (", ".join(failures), REPORT))
    log("done: all assets verified")


main()

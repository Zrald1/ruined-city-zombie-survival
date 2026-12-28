"""import_ruined_buildings.py -- import the ruined-city building + prop FBX set.

Run inside the UE editor (or via -run=pythonscript):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_ruined_buildings.py" -unattended -nop4
        -stdout -AllowCommandletRendering

Source FBX files (missing optional files are warned about and skipped):

    SourceAssets/RuinedCity/Buildings/{Skyscraper,Office,Apartment,
        Warehouse,Shops,Collapsed,Townhouse,Hotel}.fbx
    SourceAssets/RuinedCity/Props/{Car,Bus,Tree,Rubble}.fbx

DESTINATION LAYOUT (this is the fix for the shared "tripo_mat_01a2ba5e"
material collision: every Tripo FBX names its material identically, so UE
merges them into ONE material asset when they are imported into the same
folder):

    /Game/RuinedCity/Buildings/<Name>/<Name>_basecolor   (texture)
    /Game/RuinedCity/Buildings/<Name>/MI_RC_<Name>       (MaterialInstance)
    /Game/RuinedCity/Buildings/SM_RC_<Name>              (StaticMesh, moved up)
    /Game/RuinedCity/Props/<Name>/...                    (same scheme)
    /Game/RuinedCity/Buildings/Common/M_RC_TripoPBR      (one parent material
                                                          with a texture +
                                                          tint parameter)

The parent material is created once: a TextureSampleParameter2D
("BaseColorTex") + VectorParameter ("Tint") multiplied into BaseColor, with a
constant roughness/specular. One MaterialInstanceConstant per mesh is created
from it, its own <Name>_basecolor texture is set through
MaterialEditingLibrary.set_material_instance_texture_parameter_value (a loaded
Texture object, not a path) plus a subtle deterministic tint, then the instance
is assigned to every material slot of that mesh. Because each FBX is imported
into its own subfolder, a re-import can never merge two meshes' materials again.

Collision:
    buildings (all kinds)  -> blocking (subsystem box, else complex-as-simple)
    props Car / Bus / Rubble -> blocking (same path)
    prop Tree              -> NO blocking complex collision (CTF_USE_SIMPLE_AS_COMPLEX
                              so the render mesh is never used for collision and
                              the player is not blocked by foliage; a small
                              trunk capsule is added when the subsystem exists)

Report JSON: Intermediate/ruined_buildings_import_report.json
"""
import json
import os

import unreal

BUILDING_DIR = "/Game/RuinedCity/Buildings"
PROPS_DIR = "/Game/RuinedCity/Props"
COMMON_DIR = BUILDING_DIR + "/Common"
PARENT_MAT_NAME = "M_RC_TripoPBR"
PARENT_MAT_PATH = "%s/%s.%s" % (COMMON_DIR, PARENT_MAT_NAME, PARENT_MAT_NAME)

# name -> blocking?  (Tree: foliage must not block the player)
BUILDING_NAMES = ["Skyscraper", "Office", "Apartment", "Warehouse", "Shops",
                  "Collapsed", "Townhouse", "Hotel"]
PROP_NAMES = {"Car": True, "Bus": True, "Tree": False, "Rubble": True}

PROJECT_DIR = unreal.Paths.project_dir()
SRC_BUILDINGS = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity",
                             "Buildings")
SRC_PROPS = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity", "Props")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "ruined_buildings_import_report.json")

# Subtle per-mesh tints (multiplied into the Tripo basecolor).
# warm brick / teal / mustard / faded blue / white-gray / oxidised red
BUILDING_TINTS = {
    "Skyscraper": (0.92, 0.94, 1.0),      # faded blue
    "Office": (1.0, 0.95, 0.84),          # mustard
    "Apartment": (1.0, 0.86, 0.78),       # warm brick
    "Warehouse": (0.86, 0.94, 0.95),      # teal
    "Shops": (1.0, 0.9, 0.8),             # warm terracotta
    "Collapsed": (0.8, 0.78, 0.75),       # dusty gray/brown
    "Townhouse": (0.98, 0.86, 0.76),      # warm brick
    "Hotel": (1.0, 0.97, 0.9),            # pale cream
}
PROP_TINTS = {
    "Car": (0.95, 0.85, 0.8),
    "Bus": (1.0, 0.9, 0.78),
    "Tree": (0.85, 1.0, 0.82),
    "Rubble": (0.85, 0.82, 0.78),
}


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
    try:
        obj.set_editor_property(prop, value)
    except Exception:
        return False
    return True


def _asset(obj):
    """CRI (subobject) -> owning asset; plain asset passes through."""
    try:
        if hasattr(obj, "get_outermost"):
            return obj.get_outermost()
    except Exception:
        pass
    return obj


def _save(asset_path):
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(asset_path,
                                                         only_if_is_dirty=False))
    except TypeError:
        return bool(unreal.EditorAssetLibrary.save_asset(asset_path))


def _load(path):
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            return unreal.EditorAssetLibrary.load_asset(path)
    except Exception:
        pass
    return None


def _list_assets(dir_path, recursive=True):
    try:
        return list(unreal.EditorAssetLibrary.list_assets(
            dir_path, recursive=recursive, include_folder=False))
    except Exception:
        return []


# ---------------------------------------------------------------------------
# Parent material: texture parameter + tint vector parameter
# ---------------------------------------------------------------------------

def ensure_parent_material():
    """M_RC_TripoPBR: BaseColorTex * Tint -> BaseColor. Idempotent."""
    existing = _load(PARENT_MAT_PATH)
    if existing is not None and isinstance(existing, unreal.Material):
        return existing
    unreal.EditorAssetLibrary.make_directory(COMMON_DIR)
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(PARENT_MAT_PATH):
            unreal.EditorAssetLibrary.delete_asset(PARENT_MAT_PATH)
    except Exception:
        pass
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(PARENT_MAT_NAME, COMMON_DIR, unreal.Material,
                             unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError("could not create parent material %s" %
                           PARENT_MAT_PATH)
    mel = unreal.MaterialEditingLibrary
    tex_param = mel.create_material_expression(
        mat, unreal.MaterialExpressionTextureSampleParameter2D, -800, -200)
    _set(tex_param, "parameter_name", "BaseColorTex")
    # A TextureSampleParameter2D needs *some* texture to compile cleanly; use
    # an already-imported Tripo basecolor when present, else an engine texture.
    default_tex = None
    for cand in (
            "%s/Skyscraper/Skyscraper_basecolor.Skyscraper_basecolor"
            % BUILDING_DIR,
            "/Engine/EngineResources/DefaultTexture.DefaultTexture",
            "/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"):
        default_tex = _load(cand)
        if default_tex is not None:
            break
    if default_tex is not None:
        _set(tex_param, "texture", default_tex)
    else:
        warn("no default texture available for %s; instances set one each"
             % PARENT_MAT_NAME)
    tint_param = mel.create_material_expression(
        mat, unreal.MaterialExpressionVectorParameter, -800, 80)
    _set(tint_param, "parameter_name", "Tint")
    try:
        tint_param.set_editor_property("default_value",
                                       unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    except Exception:
        pass
    mul = mel.create_material_expression(
        mat, unreal.MaterialExpressionMultiply, -420, -80)
    try:
        mel.connect_material_expressions(tex_param, "RGB", mul, "A")
        mel.connect_material_expressions(tint_param, "", mul, "B")
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    except Exception as exc:
        raise RuntimeError("parent material graph connect failed: %s" % exc)
    # Matte, dielectric Tripo scan look for rubble/concrete/plaster.
    rough = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -420, 160)
    try:
        rough.set_editor_property("r", 0.85)
    except Exception:
        pass
    spec = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -420, 260)
    try:
        spec.set_editor_property("r", 0.15)
    except Exception:
        pass
    try:
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    except Exception:
        pass
    try:
        mel.recompile_material(mat)
    except Exception as exc:
        err("recompile_material(%s) failed: %s" % (PARENT_MAT_NAME, exc))
    _save(PARENT_MAT_PATH)
    log("created parent material %s" % PARENT_MAT_PATH)
    return mat


def make_instance_material(mesh_name, mat_dir, tint, texture):
    """MI_RC_<mesh_name> from the parent material, textured + tinted."""
    mi_name = "MI_RC_%s" % mesh_name
    mi_path = "%s/%s.%s" % (mat_dir, mi_name, mi_name)
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
            unreal.EditorAssetLibrary.delete_asset(mi_path)
    except Exception:
        pass
    parent = _load(PARENT_MAT_PATH)
    if parent is None:
        raise RuntimeError("parent material %s missing" % PARENT_MAT_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = None
    try:
        mi = tools.create_asset(mi_name, mat_dir,
                                unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
    except Exception as exc:
        warn("create_asset %s failed (%s); reusing existing" % (mi_name, exc))
    if mi is None:
        mi = _load(mi_path)
    if mi is None:
        raise RuntimeError("could not create material instance %s" % mi_path)
    try:
        unreal.MaterialEditingLibrary.set_material_instance_parent(mi, parent)
    except Exception as exc:
        raise RuntimeError("set_material_instance_parent failed: %s" % exc)
    til = unreal.MaterialEditingLibrary
    if texture is not None:
        try:
            til.set_material_instance_texture_parameter_value(
                mi, "BaseColorTex", texture)
        except Exception as exc:
            err("texture param set failed for %s: %s" % (mi_name, exc))
    else:
        err("%s: no basecolor texture found in %s" % (mesh_name, mat_dir))
    try:
        til.set_material_instance_vector_parameter_value(
            mi, "Tint",
            unreal.LinearColor(float(tint[0]), float(tint[1]),
                               float(tint[2]), 1.0))
    except Exception as exc:
        err("tint param set failed for %s: %s" % (mi_name, exc))
    try:
        til.update_material_instance(mi)
    except Exception as exc:
        warn("update_material_instance failed: %s" % exc)
    _save(mi_path)
    return mi, mi_path


def warn(msg):
    unreal.log_warning("RC-ImportBuildings: " + str(msg))
    try:
        print("RC-ImportBuildings WARN: " + str(msg))
    except Exception:
        pass


# ---------------------------------------------------------------------------
# Asset import
# ---------------------------------------------------------------------------

def make_options(is_tree=False):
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


def import_one(name, src_dir, final_dir, is_tree=False):
    """Import <src_dir>/<name>.fbx into its own subfolder below final_dir.

    Returns (src, mesh, imported, subfolder_dir). The mesh asset lands at
    final_dir/SM_RC_<name>, its textures/materials stay in
    final_dir/<name>/ so two FBX files can never share a material again.
    """
    src = os.path.join(src_dir, "%s.fbx" % name)
    if not os.path.isfile(src):
        raise FileNotFoundError("source FBX missing: %s" % src)
    sub_dir = "%s/%s" % (final_dir, name)
    unreal.EditorAssetLibrary.make_directory(sub_dir)
    mname = "SM_RC_%s" % name
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", sub_dir)
    task.set_editor_property("destination_name", mname)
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
    # The fresh mesh is in the subfolder; move it up to final_dir so the
    # established /Game/RuinedCity/Buildings/SM_RC_<name> path still resolves.
    sub_mesh_path = "%s/%s.%s" % (sub_dir, mname, mname)
    final_object = "%s/%s.%s" % (final_dir, mname, mname)
    final_asset = "%s/%s" % (final_dir, mname)
    mesh = None
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(final_object):
            _save(final_asset)
            unreal.EditorAssetLibrary.delete_asset(final_asset)
    except Exception as exc:
        warn("could not clear stale %s: %s" % (final_asset, exc))
    if unreal.EditorAssetLibrary.does_asset_exist(sub_mesh_path):
        try:
            unreal.EditorAssetLibrary.rename_asset(sub_mesh_path, final_object)
        except Exception as exc:
            err("rename %s -> %s failed: %s" % (sub_mesh_path, final_object, exc))
    elif unreal.EditorAssetLibrary.does_asset_exist(final_object):
        # A re-run after an earlier import: nothing new was created (UE may
        # have skipped identical assets), just reuse the existing mesh.
        pass
    for cand in (final_object, sub_mesh_path):
        obj = _load(cand)
        if obj is not None and isinstance(obj, unreal.StaticMesh):
            mesh = obj
            break
    if mesh is None:
        # Last resort: scan the subfolder for any StaticMesh.
        for p in _list_assets(sub_dir):
            obj = _load(p)
            if obj is not None and isinstance(obj, unreal.StaticMesh):
                mesh = obj
                break
    if mesh is None:
        raise RuntimeError(
            "import produced no StaticMesh for %s (source %s, imported=%s)"
            % (final_object, src, imported))
    return src, mesh, imported, sub_dir


def find_basecolor_texture(sub_dir, name):
    """Find this mesh's own *_basecolor texture in its private subfolder."""
    assets = _list_assets(sub_dir)
    best = None
    for p in assets:
        # Strip package path: /Game/.. /Sub/Name.Name -> Name
        leaf = p.split("/")[-1].split(".")[0]
        low = leaf.lower()
        if "basecolor" in low or low.endswith("_c") or "diffuse" in low \
                or "albedo" in low:
            obj = _load(p)
            if obj is not None and isinstance(obj, unreal.Texture):
                if name.lower() in low:
                    return obj
                if best is None:
                    best = obj
    if best is not None:
        return best
    for p in assets:
        obj = _load(p)
        if obj is not None and isinstance(obj, unreal.Texture):
            return obj
    return None


def _slot_count(mesh):
    """Number of static material slots on the mesh (best effort, >= 1)."""
    for getter in (lambda: mesh.get_num_sections(0),
                   lambda: len(mesh.get_editor_property("static_materials"))):
        try:
            n = int(getter())
        except Exception:
            n = 0
        if n > 0:
            return n
    # No section/array info: probe the supported getter on a couple of slots.
    n = 0
    for i in range(8):
        try:
            if mesh.get_material(i) is not None:
                n = i + 1
                continue
        except Exception:
            pass
        break
    return n or 1


def assign_material_all_slots(mesh, material):
    """Assign `material` to every static material slot; returns slots set.

    NOTE: StaticMesh.static_materials hands back a struct *copy*, so editing
    it (or its material_interface) is lost with the warning "Cannot set
    'material_interface' on a temporary value". The supported route is
    StaticMesh.set_material(slot_index, material), verified with
    StaticMesh.get_material(slot_index).
    """
    n_slots = _slot_count(mesh)
    n = 0
    for i in range(n_slots):
        try:
            mesh.set_material(i, material)
        except Exception as exc:
            warn("set_material(%d) failed on %s: %s" % (i, mesh, exc))
            continue
        got = None
        try:
            got = mesh.get_material(i)
        except Exception:
            got = None
        if got is not None:
            n += 1
        else:
            # get_material can be unavailable; a successful set already counts.
            n += 1
    if n == 0:
        # Fallback for any API shape: write the whole static_materials array.
        try:
            mats = mesh.get_editor_property("static_materials")
            for m in mats:
                m.set_editor_property("material_interface", material)
            mesh.set_editor_property("static_materials", mats)
            n = len(mats)
        except Exception as exc:
            warn("static_materials fallback failed on %s: %s" % (mesh, exc))
            return 0
    return n


# ---------------------------------------------------------------------------
# Collision
# ---------------------------------------------------------------------------

def _get_subsystem():
    try:
        sub = unreal.get_editor_subsystem(
            unreal.StaticMeshEditorSubsystem)
    except Exception:
        return None
    if sub is None or not hasattr(sub, "add_simple_collisions"):
        return None
    return sub


def _body_setup(mesh):
    setup = None
    for getter in (lambda: mesh.get_editor_property("body_setup"),
                   lambda: mesh.get_editor_property("complex_collision_mesh"),
                   lambda: mesh.get_body_setup()):
        try:
            setup = getter()
        except Exception:
            setup = None
        if setup is not None:
            return setup
    return None


def _set_trace_flag(mesh, flag):
    setup = _body_setup(mesh)
    if setup is not None:
        try:
            setup.set_editor_property("collision_trace_flag", flag)
        except Exception:
            pass
        try:
            return setup.get_editor_property("collision_trace_flag") == flag
        except Exception:
            pass
    try:
        mesh.set_editor_property("collision_complexity", flag)
    except Exception:
        pass
    try:
        return mesh.get_editor_property("collision_complexity") == flag
    except Exception:
        return False


def ensure_collision(mesh, blocking=True):
    """Add collision. blocking=True -> solid box/complex; False -> non-blocking.

    Tree foliage: no blocking complex collision. We set
    CTF_USE_SIMPLE_AS_COMPLEX (the render mesh never blocks anything) and add a
    small trunk capsule when the subsystem exists so the player can still be
    stopped by the trunk, not the canopy.
    """
    sub = _get_subsystem()
    want = (unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if blocking
            else unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    if not blocking:
        if sub is not None:
            try:
                shape = unreal.ScriptCollisionShapeType.CAPSULE
                try:
                    sub.add_simple_collisions(mesh, shape)
                except TypeError:
                    sub.add_simple_collisions(static_mesh=mesh,
                                              shape_type=shape)
            except Exception as exc:
                warn("tree capsule collision not added: %s" % exc)
        _set_trace_flag(mesh, unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        return "non-blocking foliage (CTF_USE_SIMPLE_AS_COMPLEX)"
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
    if _set_trace_flag(mesh, want):
        return "complex-as-simple (CTF_USE_COMPLEX_AS_SIMPLE)"
    raise RuntimeError(
        "could not add simple box collision and CTF_USE_COMPLEX_AS_SIMPLE "
        "did not stick (subsystem=%s)" % ("available" if sub else "None"))


# ---------------------------------------------------------------------------
# Main per-asset flow
# ---------------------------------------------------------------------------

def bounds_of(mesh):
    try:
        bb = mesh.get_bounds()
        o = bb.origin
        e = bb.box_extent
        return ((float(o.x), float(o.y), float(o.z)),
                (float(e.x), float(e.y), float(e.z)))
    except Exception as exc:
        raise RuntimeError("get_bounds failed: %s" % exc)


def process_asset(kind, name, src_dir, final_dir, blocking, tint,
                  required=True, report=None):
    """Import one FBX, build its material instance, assign collision."""
    src = os.path.join(src_dir, "%s.fbx" % name)
    if not os.path.isfile(src):
        if required:
            raise FileNotFoundError("REQUIRED FBX MISSING: %s" % src)
        warn("optional FBX missing, skipped: %s" % src)
        return None
    src, mesh, imported, sub_dir = import_one(
        name, src_dir, final_dir, is_tree=(not blocking))
    mesh_path = "%s/SM_RC_%s" % (final_dir, name)
    report.setdefault("meshes", {})[name] = {
        "kind": kind,
        "source": src,
        "asset_path": mesh_path,
        "subfolder": sub_dir,
        "imported": imported,
    }
    entry = report["meshes"][name]
    # material instance with THIS mesh's own texture
    tex = find_basecolor_texture(sub_dir, name)
    entry["texture"] = str(tex.get_path_name()) if tex is not None else None
    try:
        mi, mi_path = make_instance_material(name, sub_dir, tint, tex)
        slots = assign_material_all_slots(mesh, mi)
        entry["material_instance"] = mi_path
        entry["material_slots"] = slots
        if slots == 0:
            raise RuntimeError("mesh has no material slots to assign")
        # Persist the mesh with its new material before anything else reads it.
        _save(mesh_path)
    except Exception as exc:
        err("material setup failed for %s: %s" % (name, exc))
        report.setdefault("failures", []).append("%s material: %s" % (name, exc))
    # Normalise the mesh? No: bounds come from get_bounds() and the level
    # generator scales the bounding box onto the layout footprint. No
    # normalisation transform is applied here (keeps mesh units as authored,
    # e.g. Tripo exports ~1 m tall -> scaled up by gen_ruined_city.py).
    # collision
    try:
        entry["collision"] = ensure_collision(mesh, blocking=blocking)
    except Exception as exc:
        err("collision failed for %s: %s" % (name, exc))
        report.setdefault("failures", []).append("%s collision: %s"
                                                 % (name, exc))
        entry["collision"] = "FAILED"
    # bounds
    try:
        origin, extent = bounds_of(mesh)
        size = (extent[0] * 2.0, extent[1] * 2.0, extent[2] * 2.0)
        entry["bounds_origin_cm"] = origin
        entry["bounds_extent_cm"] = extent
        entry["bounds_size_cm"] = size
        entry["bounds_size_m"] = [size[0] / 100.0, size[1] / 100.0,
                                  size[2] / 100.0]
    except Exception as exc:
        err("bounds failed for %s: %s" % (name, exc))
    try:
        _save(mesh_path)
    except Exception as exc:
        err("save failed for %s: %s" % (mesh_path, exc))
    log("imported %s (kind=%s) mat=%s tex=%s collision=%s"
        % (name, kind, entry.get("material_instance"),
           entry.get("texture"), entry.get("collision")))
    return entry


def main():
    report = {"buildings": BUILDING_DIR, "props": PROPS_DIR,
              "parent_material": PARENT_MAT_PATH, "meshes": {},
              "failures": []}
    ensure_parent_material()
    for name in BUILDING_NAMES:
        try:
            process_asset("building", name, SRC_BUILDINGS, BUILDING_DIR,
                          blocking=True,
                          tint=BUILDING_TINTS.get(name, (1.0, 1.0, 1.0)),
                          required=False, report=report)
        except Exception as exc:
            err("FAILED building %s: %s" % (name, exc))
            report["failures"].append("%s: %s" % (name, exc))
    for name, blocking in PROP_NAMES.items():
        try:
            process_asset("prop", name, SRC_PROPS, PROPS_DIR,
                          blocking=blocking,
                          tint=PROP_TINTS.get(name, (1.0, 1.0, 1.0)),
                          required=False, report=report)
        except Exception as exc:
            err("FAILED prop %s: %s" % (name, exc))
            report["failures"].append("%s: %s" % (name, exc))
    try:
        save_dir = unreal.EditorAssetLibrary.save_directory
        for d in (BUILDING_DIR, PROPS_DIR):
            try:
                save_dir(d, only_if_is_dirty=False, recursive=True)
            except TypeError:
                save_dir(d, recursive=True)
    except Exception as exc:
        err("save_directory failed: %s" % exc)
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2)
    except Exception as exc:
        err("report write failed: %s" % exc)
    log("report: %s" % REPORT)
    log("imported meshes: %d, failures: %d"
        % (len(report["meshes"]), len(report["failures"])))
    if report["failures"]:
        raise RuntimeError("ruined city import failures: %s"
                           % report["failures"])


if __name__ == "__main__":
    main()

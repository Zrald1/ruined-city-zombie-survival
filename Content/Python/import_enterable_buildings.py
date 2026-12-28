"""import_enterable_buildings.py -- import the CC0 "Unfinished Buildings" set
(construction-frame concrete buildings with real, walkable interiors) as
enterable static meshes, one master atlas material, and per-poly collision.

Run inside the UE editor (or via -run=pythonscript):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_enterable_buildings.py" -unattended -nop4
        -stdout

Sources
    SourceAssets/RuinedCity/Buildings/extracted/UnrealFBX/Structures_1..10.fbx
    SourceAssets/RuinedCity/Buildings/extracted/Textures/UnfinishedAtlas_1k/
        UnfinishedAtlas_1k_Base Color.png / _NORMAL / _ROUGHNESS (+ AO/ALPHA)

Destination
    /Game/RuinedCity/Buildings/Enterable/SM_Struct_1 .. SM_Struct_10
    /Game/RuinedCity/Buildings/Enterable/Textures/T_UnfinishedAtlas_BC|N|R
    /Game/RuinedCity/Buildings/Enterable/M_UnfinishedAtlas

COLLISION (the critical part)
    Interiors must be walkable, so each mesh is switched to
    CTF_USE_COMPLEX_AS_SIMPLE: doorways, floor slabs, ramps and stair holes are
    then collided exactly as modelled, with no convex hull or box sealing the
    openings. Tri counts are low (see the report), so per-poly collision is
    affordable. Auto simple collision is disabled on import so no generated box
    can ever appear and seal a doorway.

MATERIAL
    ONE master material M_UnfinishedAtlas (Base Color + Normal + Roughness
    texture parameters), shared by all 10 meshes: the pack ships a single
    atlas, so there is no per-mesh instance and no risk of material merging
    across FBX files (the reason import_ruined_buildings.py uses per-mesh
    instances is that Tripo names every material identically; one shared
    master bypasses that entirely).

Idempotent: safe to re-run. Existing assets are deleted before re-import and
every measurement is recomputed from the live asset.

Report: Intermediate/enterable_buildings_report.json
    per structure: footprint (m, layout axes), height (m), bounds origin and
    size (cm), triangle count, vertex count, simple-collision count, collision
    trace flag, whether complex collision exists, material slots + assigned
    material. gen_ruined_city.py reads it to fit structures to row footprints;
    when the JSON is absent it measures the loaded meshes instead.

Per-poly collision note from the web research: ProjectPointToNavigation alone
cannot prove "inside a building" (it returns the CLOSEST navmesh point), and
the robust spawn check is that projection PLUS a capsule overlap test at the
destination. That is runtime-side (ARCZombieCharacter::ValidateSpawnLocation);
this script's job is to make sure the interior geometry actually HAS collision
and navmesh-usable floors so those checks can succeed indoors.
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Buildings/Enterable"
TEX_DEST = DEST + "/Textures"
MAT_NAME = "M_UnfinishedAtlas"
MAT_PATH = "%s/%s.%s" % (DEST, MAT_NAME, MAT_NAME)

STRUCTURE_COUNT = 10
STRUCTURE_PREFIX = "SM_Struct_"

PROJECT_DIR = unreal.Paths.project_dir()
SRC_FBX_DIR = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity",
                           "Buildings", "extracted", "UnrealFBX")
SRC_TEX_DIR = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity",
                           "Buildings", "extracted", "Textures",
                           "UnfinishedAtlas_1k")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "enterable_buildings_report.json")

# atlas source file -> destination texture name (note the SPACE in the pack's
# "Base Color" filename: the destination name must stay a valid asset name).
TEXTURE_SOURCES = [
    ("UnfinishedAtlas_1k_Base Color.png", "T_UnfinishedAtlas_BC", False, False),
    ("UnfinishedAtlas_1k_NORMAL.png", "T_UnfinishedAtlas_N", True, False),
    ("UnfinishedAtlas_1k_ROUGHNESS.png", "T_UnfinishedAtlas_R", True, True),
]


def log(msg):
    unreal.log("RC-Enterable: " + str(msg))
    try:
        print("RC-Enterable: " + str(msg))
    except Exception:
        pass


def warn(msg):
    unreal.log_warning("RC-Enterable: " + str(msg))
    try:
        print("RC-Enterable WARN: " + str(msg))
    except Exception:
        pass


def err(msg):
    unreal.log_error("RC-Enterable: " + str(msg))
    try:
        print("RC-Enterable ERROR: " + str(msg))
    except Exception:
        pass


def _set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception:
        return False


def _load(path):
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            return unreal.EditorAssetLibrary.load_asset(path)
    except Exception:
        pass
    return None


def _save(asset_path):
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(asset_path,
                                                         only_if_is_dirty=False))
    except TypeError:
        try:
            return bool(unreal.EditorAssetLibrary.save_asset(asset_path))
        except Exception:
            return False
    except Exception:
        return False


def _list_assets(dir_path, recursive=True):
    try:
        return list(unreal.EditorAssetLibrary.list_assets(
            dir_path, recursive=recursive, include_folder=False))
    except Exception:
        return []


def _delete(path):
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
    except Exception as exc:
        warn("could not delete %s: %s" % (path, exc))


def _subsystem():
    """StaticMeshEditorSubsystem, or None when unavailable.

    NOTE: this object is NOT reachable in the commandlet environment this
    script was first run in (get_editor_subsystem returned None), so every
    measurement here has a BodySetup-based path that does not need it.
    """
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:
        return None
    return sub


def _body_setup(mesh):
    """The mesh's BodySetup -- the object that OWNS collision_trace_flag.

    `complex_collision_mesh` is deliberately NOT consulted: it is a StaticMesh
    holding the per-poly collision data, not a BodySetup, so it has no
    collision_trace_flag (that mismatch is what made the first run's readback
    report "did not stick (None)").
    """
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
    """'CTF_USE_COMPLEX_AS_SIMPLE' style name of a collision trace flag."""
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
    """True when a trace flag (enum, int or str) means per-poly collision."""
    if value is None:
        return False
    try:
        if value == unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
            return True
    except Exception:
        pass
    # Name fallback. NOTE: no int fallback on purpose - the enum ordinals of
    # ECollisionTraceFlag are not stable across engine versions, and the name
    # check is unambiguous ('...COMPLEX_AS_SIMPLE' vs '...SIMPLE_AS_COMPLEX'),
    # so a wrong integer assumption can never silently pass or fail this gate.
    name = str(_flag_name(value)).upper()
    if "COMPLEX_AS_SIMPLE" in name:
        return True
    return False


# ---------------------------------------------------------------------------
# Textures
# ---------------------------------------------------------------------------

def import_textures():
    """Import the atlas PNGs; returns {name: Texture} (missing ones omitted)."""
    unreal.EditorAssetLibrary.make_directory(TEX_DEST)
    out = {}
    for fname, dest_name, srgb_off, is_masks in TEXTURE_SOURCES:
        src = os.path.join(SRC_TEX_DIR, fname)
        if not os.path.isfile(src):
            warn("atlas texture missing, skipped: %s" % src)
            continue
        dest_path = "%s/%s.%s" % (TEX_DEST, dest_name, dest_name)
        _delete("%s/%s" % (TEX_DEST, dest_name))
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", src)
        task.set_editor_property("destination_path", TEX_DEST)
        task.set_editor_property("destination_name", dest_name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("replace_existing_settings", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        try:
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        except Exception as exc:
            err("texture import failed for %s: %s" % (fname, exc))
            continue
        tex = _load(dest_path)
        if tex is None:
            err("texture import produced nothing at %s" % dest_path)
            continue
        # Normal map = linear colour space; roughness = linear too. Base colour
        # keeps sRGB (default).
        if srgb_off:
            _set(tex, "srgb", False)
        if is_masks:
            try:
                _set(tex, "compression_settings",
                     unreal.TextureCompressionSettings.TC_MASKS)
            except Exception:
                pass
        _save(dest_path)
        out[dest_name] = tex
        log("texture %s -> %s" % (fname, dest_path))
    return out


# ---------------------------------------------------------------------------
# Master material
# ---------------------------------------------------------------------------

def ensure_master_material(textures):
    """M_UnfinishedAtlas: BC * tint -> BaseColor, N -> Normal, R -> Roughness.

    Simple and robust on purpose: three texture parameters wired straight to
    the material outputs (plus a scalar roughness multiplier so one atlas can
    be nudged matte/wet without a second material). Rebuilt from scratch on
    every run so an older, differently-wired version can never linger.
    """
    unreal.EditorAssetLibrary.make_directory(DEST)
    _delete("%s/%s" % (DEST, MAT_NAME))
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(MAT_NAME, DEST, unreal.Material,
                             unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError("could not create material %s" % MAT_PATH)
    mel = unreal.MaterialEditingLibrary

    def tex_param(name, default_tex, x, y, sample_type=None):
        node = mel.create_material_expression(
            mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        _set(node, "parameter_name", name)
        if default_tex is not None:
            _set(node, "texture", default_tex)
        if sample_type is not None:
            _set(node, "sampler_type", sample_type)
        return node

    bc_tex = textures.get("T_UnfinishedAtlas_BC")
    n_tex = textures.get("T_UnfinishedAtlas_N")
    r_tex = textures.get("T_UnfinishedAtlas_R")

    base = tex_param("BaseColorTex", bc_tex, -820, -320)
    try:
        mel.connect_material_property(
            base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    except Exception as exc:
        err("BaseColor connect failed: %s" % exc)

    normal = tex_param("NormalTex", n_tex, -820, -20,
                       unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    try:
        mel.connect_material_property(
            normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    except Exception as exc:
        err("Normal connect failed: %s" % exc)

    rough = tex_param("RoughnessTex", r_tex, -820, 280,
                      unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    try:
        mel.connect_material_property(
            rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    except Exception as exc:
        err("Roughness connect failed: %s" % exc)

    # Concrete/plaster is dielectric: a low constant specular keeps the
    # construction frame from reading as metal under the low sun.
    spec = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -420, 460)
    try:
        spec.set_editor_property("r", 0.15)
        mel.connect_material_property(
            spec, "", unreal.MaterialProperty.MP_SPECULAR)
    except Exception as exc:
        warn("specular constant skipped: %s" % exc)

    try:
        mel.recompile_material(mat)
    except Exception as exc:
        warn("recompile_material(%s) failed: %s" % (MAT_NAME, exc))
    _save(MAT_PATH)
    log("master material %s rebuilt (base=%s normal=%s roughness=%s)"
        % (MAT_PATH, bc_tex is not None, n_tex is not None, r_tex is not None))
    return mat


# ---------------------------------------------------------------------------
# Static mesh import + collision
# ---------------------------------------------------------------------------

def make_fbx_options():
    """FbxImportUI for one enterable structure: static mesh, NO auto collision.

    auto_generate_collision must stay off: a generated convex/box hull on a
    building with doorways would seal the interior shut.
    """
    opts = unreal.FbxImportUI()
    _set(opts, "automated_import_should_detect_type", False)
    try:
        _set(opts, "mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    except Exception:
        pass
    _set(opts, "import_as_skeletal", False)
    _set(opts, "import_mesh", True)
    _set(opts, "import_animations", False)
    # The atlas is applied by hand below; importing the FBX's own material
    # stubs would only create throwaway assets next to the meshes.
    _set(opts, "import_materials", False)
    _set(opts, "import_textures", False)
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
                 unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        except Exception:
            pass
        try:
            _set(data, "normal_generation_method",
                 unreal.FBXNormalGenerationMethod.MIKK_T_SPACE)
        except Exception:
            pass
    return opts


def import_structure(index):
    """Import Structures_<index>.fbx -> SM_Struct_<index>. Returns the mesh."""
    src = os.path.join(SRC_FBX_DIR, "Structures_%d.fbx" % index)
    if not os.path.isfile(src):
        raise FileNotFoundError("source FBX missing: %s" % src)
    name = "%s%d" % (STRUCTURE_PREFIX, index)
    unreal.EditorAssetLibrary.make_directory(DEST)
    final_obj = "%s/%s.%s" % (DEST, name, name)
    final_asset = "%s/%s" % (DEST, name)
    _delete(final_asset)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", make_fbx_options())
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = _load(final_obj)
    if not isinstance(mesh, unreal.StaticMesh):
        # Some FBX exports name the mesh after an inner node: take the first
        # StaticMesh the import produced and rename it onto the fixed name.
        produced = []
        try:
            produced = [o for o in task.get_objects() if o]
        except Exception:
            pass
        for obj in produced:
            if obj.get_class().get_name() != "StaticMesh":
                continue
            cur = obj.get_path_name().split(".")[0]
            if cur != final_asset:
                try:
                    unreal.EditorAssetLibrary.rename_asset(cur, final_obj)
                except Exception as exc:
                    warn("rename %s -> %s failed: %s" % (cur, final_obj, exc))
            mesh = _load(final_obj)
            if isinstance(mesh, unreal.StaticMesh):
                break
    if not isinstance(mesh, unreal.StaticMesh):
        # Last resort: scan the destination folder for the expected name.
        for p in _list_assets(DEST, recursive=False):
            leaf = p.split("/")[-1].split(".")[0]
            if leaf == name:
                mesh = _load(p)
                break
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("import produced no StaticMesh named %s from %s"
                           % (name, src))
    return mesh, src


def set_complex_as_simple(mesh):
    """Collide the render triangles exactly (doorways/floors/ramps stay open).

    The flag lives on the mesh's BodySetup (`body_setup.collision_trace_flag`).
    It does NOT live on the StaticMesh as `collision_complexity` (that property
    does not exist in UE5 Python), and `complex_collision_mesh` is a StaticMesh
    holding the per-poly data, not a BodySetup. The first run of this script
    wrote through BodySetup but VERIFIED through
    `mesh.get_editor_property("collision_complexity")` plus the
    StaticMeshEditorSubsystem (which is None in the commandlet), so it reported
    "did not stick (None)" for every structure even though the write had
    succeeded. Both halves now go through BodySetup.

    Returns the full collision state dict so the report proves the flag reads
    back off the asset after the write.
    """
    flag = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    setup = _body_setup(mesh)
    if setup is not None:
        # modify() marks the object dirty/transactional first: without it a
        # later save_asset can serialise the pre-edit value on some builds.
        for marker in ("modify", "modify_now"):
            try:
                getattr(setup, marker)(True)
                break
            except Exception:
                pass
        try:
            setup.set_editor_property("collision_trace_flag", flag)
        except Exception as exc:
            err("body_setup.collision_trace_flag write failed: %s" % exc)
    else:
        err("mesh has no body_setup; cannot set per-poly collision")
    # Some engine versions ALSO expose the flag on the mesh wrapper itself.
    # Harmless when present, silently skipped when not.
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
    # Verify-and-retry once: if the readback still disagrees, the object was
    # not the live BodySetup (e.g. a stale reference after import).
    if setup is not None and not state.get("complex_as_simple"):
        again = _body_setup(mesh)
        if again is not None:
            try:
                again.set_editor_property("collision_trace_flag", flag)
            except Exception as exc:
                err("collision_trace_flag retry failed: %s" % exc)
            state = collision_state(mesh)
    return state


def collision_state(mesh):
    """Measured collision state of a mesh: flag, complex mesh, simple count.

    Read order: BodySetup first (the authoritative, always-available path and
    the one import_ruined_buildings.py verifies with), then the
    StaticMeshEditorSubsystem when it exists, then a mesh-level property.
    """
    state = {"trace_flag": None, "complex_collision": False,
             "simple_collision_count": None, "complex_as_simple": False,
             "flag_source": None, "weighted_triangles": None}

    setup = _body_setup(mesh)
    if setup is not None:
        try:
            got = setup.get_editor_property("collision_trace_flag")
            state["trace_flag"] = _flag_name(got)
            state["complex_as_simple"] = _is_complex_as_simple(got)
            state["flag_source"] = "body_setup.collision_trace_flag"
        except Exception as exc:
            warn("body_setup readback failed: %s" % exc)
        # Simple-collision primitive count lives on the same BodySetup via
        # agg_geom; it is legitimately 0 for a pure per-poly mesh, which is
        # what we want (a generated box primitive here would seal the doorway,
        # and any convex hull of a building interior would plug it too).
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
            state["simple_collision_count_source"] = "body_setup.agg_geom"
        except Exception:
            pass

    sub = _subsystem()
    if sub is not None:
        try:
            got = sub.get_collision_complexity(mesh)
            if state["trace_flag"] is None:
                state["trace_flag"] = _flag_name(got)
                state["complex_as_simple"] = _is_complex_as_simple(got)
                state["flag_source"] = "subsystem.get_collision_complexity"
        except Exception:
            pass
        if state["simple_collision_count"] is None:
            try:
                state["simple_collision_count"] = int(
                    sub.get_simple_collision_count(mesh))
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

    # Per-poly collision data presence: `complex_collision_mesh` is a StaticMesh
    # (or None) holding the cooked triangle soup.
    try:
        ccm = mesh.get_editor_property("complex_collision_mesh")
        state["complex_collision"] = bool(ccm)
    except Exception:
        # Not exposed: with CTF_USE_COMPLEX_AS_SIMPLE the render mesh IS the
        # collision source, so the flag implies it.
        state["complex_collision"] = state["complex_as_simple"]
    if state["trace_flag"] is None:
        state["complex_collision"] = False
    return state


def assign_material(mesh, material):
    """Assign `material` to every static material slot; returns slots set."""
    if material is None:
        return 0
    n_slots = 1
    for getter in (lambda: len(mesh.get_editor_property("static_materials")),
                   lambda: mesh.get_num_sections(0)):
        try:
            n = int(getter())
        except Exception:
            n = 0
        if n > 0:
            n_slots = n
            break
    done = 0
    for i in range(n_slots):
        try:
            mesh.set_material(i, material)
            done += 1
        except Exception as exc:
            warn("set_material(%d) failed on %s: %s" % (i, mesh, exc))
            break
    if done == 0:
        try:
            mats = mesh.get_editor_property("static_materials")
            for m in mats:
                m.set_editor_property("material_interface", material)
            mesh.set_editor_property("static_materials", mats)
            done = len(mats)
        except Exception as exc:
            warn("static_materials fallback failed on %s: %s" % (mesh, exc))
    return done


def measure(mesh, index, src):
    """Per-structure measurement entry for the report."""
    entry = {
        "structure": index,
        "asset": "%s/%s%d" % (DEST, STRUCTURE_PREFIX, index),
        "source": src,
    }
    try:
        bb = mesh.get_bounds()
        o, e = bb.origin, bb.box_extent
        size = [float(e.x) * 2.0, float(e.y) * 2.0, float(e.z) * 2.0]
        mn = [float(o.x) - float(e.x), float(o.y) - float(e.y),
              float(o.z) - float(e.z)]
        mx = [float(o.x) + float(e.x), float(o.y) + float(e.y),
              float(o.z) + float(e.z)]
        # layout axes: layout x (east) = UE Y, layout z (south) = UE X
        entry["bounds_origin_cm"] = [float(o.x), float(o.y), float(o.z)]
        entry["bounds_size_cm"] = size
        entry["bounds_min_cm"] = mn
        entry["bounds_max_cm"] = mx
        entry["footprint_m"] = [size[1] / 100.0, size[0] / 100.0]
        entry["height_m"] = size[2] / 100.0
        entry["pivot_at_min_z"] = abs(mn[2]) < 1.0
        entry["floor_offset_m"] = mn[2] / 100.0
    except Exception as exc:
        err("bounds failed for structure %d: %s" % (index, exc))
    for label, getter in (("triangles", lambda: mesh.get_num_triangles(0)),
                          ("vertices", lambda: mesh.get_num_vertices(0)),
                          ("sections", lambda: mesh.get_num_sections(0))):
        try:
            entry[label] = int(getter())
        except Exception:
            entry[label] = None
    try:
        entry["material_slots"] = len(
            mesh.get_editor_property("static_materials"))
    except Exception:
        entry["material_slots"] = None
    entry["collision"] = collision_state(mesh)
    entry["collision_probe"] = probe_collision_api(mesh)
    return entry


def probe_collision_api(mesh):
    """One-off diagnostic: which collision properties actually resolve.

    Written into the report so any future "flag did not stick" failure can be
    diagnosed from the JSON instead of another editor round-trip.
    """
    probe = {"subsystem_available": _subsystem() is not None}
    setup = _body_setup(mesh)
    probe["body_setup_found"] = setup is not None
    if setup is not None:
        for prop in ("collision_trace_flag", "agg_geom"):
            try:
                probe["body_setup.%s" % prop] = _flag_name(
                    setup.get_editor_property(prop))
            except Exception as exc:
                probe["body_setup.%s" % prop] = "ERR %s" % exc
    for prop in ("collision_trace_flag", "collision_complexity",
                 "complex_collision_mesh", "body_setup"):
        try:
            got = mesh.get_editor_property(prop)
            probe["mesh.%s" % prop] = ("set" if got is not None else None)
        except Exception as exc:
            probe["mesh.%s" % prop] = "ERR %s" % exc
    return probe


def clear_previous():
    """Delete the assets this script owns so a re-run rebuilds cleanly.

    Order matters: the meshes reference the material and the material
    references the textures, so they are removed in that order (mesh ->
    material -> textures) to keep the deletes reference-safe.
    """
    for index in range(1, STRUCTURE_COUNT + 1):
        _delete("%s/%s%d" % (DEST, STRUCTURE_PREFIX, index))
    _delete("%s/%s" % (DEST, MAT_NAME))
    for _fname, dest_name, _srgb, _masks in TEXTURE_SOURCES:
        _delete("%s/%s" % (TEX_DEST, dest_name))


def main():
    report = {
        "destination": DEST,
        "material": MAT_PATH,
        "textures": TEX_DEST,
        "structures": {},
        "failures": [],
    }
    if not os.path.isdir(SRC_FBX_DIR):
        raise RuntimeError("missing source FBX folder: %s" % SRC_FBX_DIR)

    clear_previous()
    textures = import_textures()
    report["texture_assets"] = sorted(textures.keys())
    missing_tex = [n for (_f, n, _s, _m) in TEXTURE_SOURCES
                   if n not in textures]
    if missing_tex:
        report["failures"].append("atlas textures missing: %s" % missing_tex)
    material = ensure_master_material(textures)
    if material is None:
        raise RuntimeError("master material %s was not created" % MAT_PATH)

    for index in range(1, STRUCTURE_COUNT + 1):
        try:
            mesh, src = import_structure(index)
        except Exception as exc:
            err("structure %d import failed: %s" % (index, exc))
            report["failures"].append("structure %d import: %s" % (index, exc))
            continue
        name = "%s%d" % (STRUCTURE_PREFIX, index)
        asset_path = "%s/%s" % (DEST, name)
        slots = assign_material(mesh, material)
        # Persist the mesh BEFORE reading collision back: some builds only
        # serialise the BodySetup flag on save, and the report must describe
        # what is on disk, not what was in memory a moment ago.
        _save(asset_path)
        state = set_complex_as_simple(mesh)
        _save(asset_path)
        entry = measure(mesh, index, src)
        entry["material_slots_assigned"] = slots
        entry["collision"] = state
        # Hard requirement: interior collision must be per-poly.
        if not state.get("complex_as_simple"):
            report["failures"].append(
                "structure %d: CTF_USE_COMPLEX_AS_SIMPLE did not stick "
                "(trace_flag=%s via %s)"
                % (index, state.get("trace_flag"), state.get("flag_source")))
        if not entry.get("triangles"):
            report["failures"].append(
                "structure %d: no triangles reported (collision would be empty)"
                % index)
        if slots == 0:
            report["failures"].append(
                "structure %d: no material slot received M_UnfinishedAtlas"
                % index)
        if _save(asset_path) is False:
            warn("could not save %s; the mesh may lose its collision flag"
                 % asset_path)
        report["structures"][name] = entry
        log("SM_Struct_%d: %.1f x %.1f x %.1f m, %s tris, %s slots, "
            "collision=%s via %s (complex=%s, simple=%s)"
            % (index, entry.get("footprint_m", [0, 0])[0],
               entry.get("footprint_m", [0, 0])[1], entry.get("height_m", 0.0),
               entry.get("triangles"), slots, state.get("trace_flag"),
               state.get("flag_source"),
               state.get("complex_collision"),
               state.get("simple_collision_count")))

    # Save the whole destination folder so the meshes keep their material.
    try:
        save_dir = unreal.EditorAssetLibrary.save_directory
        for d in (DEST, TEX_DEST):
            try:
                save_dir(d, only_if_is_dirty=False, recursive=True)
            except TypeError:
                save_dir(d, recursive=True)
    except Exception as exc:
        warn("save_directory failed: %s" % exc)

    # Final read-back from the ASSETS ON DISK: reload each mesh and re-measure
    # its collision flag. This is the number the report is judged on, so a
    # flag that only existed in memory cannot pass.
    for name, entry in sorted(report["structures"].items()):
        try:
            reloaded = unreal.EditorAssetLibrary.load_asset(
                "%s/%s.%s" % (DEST, name, name))
        except Exception:
            reloaded = None
        if not isinstance(reloaded, unreal.StaticMesh):
            warn("%s could not be re-loaded for the on-disk collision check"
                 % name)
            continue
        disk_state = collision_state(reloaded)
        entry["collision_on_disk"] = disk_state
        if not disk_state.get("complex_as_simple"):
            report["failures"].append(
                "%s: on-disk collision flag is %s, expected "
                "CTF_USE_COMPLEX_AS_SIMPLE (via %s)"
                % (name, disk_state.get("trace_flag"),
                   disk_state.get("flag_source")))

    report["count"] = len(report["structures"])
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2, sort_keys=True)
    except Exception as exc:
        err("report write failed: %s" % exc)
    log("report: %s" % REPORT)
    log("imported structures: %d, failures: %d"
        % (report["count"], len(report["failures"])))
    if report["failures"]:
        raise RuntimeError("enterable building import failures: %s"
                           % report["failures"])


if __name__ == "__main__":
    main()

"""build_ruined_city_materials.py -- procedural surface materials for the
Ruined City level (stdlib only, no PIL).

Run inside the UE editor (needs rendering, so NOT with -nullrhi):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/build_ruined_city_materials.py" -unattended ^
        -nop4 -stdout -AllowCommandletRendering

What it does
------------
1. Generates tileable 256x256 albedo PNGs with zlib/struct (value-noise based,
   periodic so they tile): asphalt, cracked dirt, brick, rusty metal, stained
   concrete (3 colours), grass/moss, plaza paving, water.
2. Imports them as Texture2D into /Game/RuinedCity/Surfaces/Textures/.
3. Builds TWO master materials whose UVs come from WORLD POSITION so that
   stretched cubes never stretch their textures:

     M_RC_Surface_Ground  UV = WorldXY * TileScale   (floors / roads / ground)
     M_RC_Surface_Wall    UV = (WorldX + WorldY, WorldZ) * TileScale
                                                   (walls / blocks / façades)

   Each master has params: SurfaceTex (TextureSampleParameter2D),
   Tint (VectorParameter, default white), TileScale (ScalarParameter,
   texture repeats per metre; 100 uu = 1 m).
4. Creates one MaterialInstanceConstant per surface:
     MI_RC_Surf_<Name>_Ground and MI_RC_Surf_<Name>_Wall
   into /Game/RuinedCity/Surfaces/Instances/.

Report: Intermediate/ruined_city_surfaces_report.json
"""
import json
import math
import os
import struct
import zlib

import unreal

SURF_ROOT = "/Game/RuinedCity/Surfaces"
TEX_DIR = SURF_ROOT + "/Textures"
INST_DIR = SURF_ROOT + "/Instances"
MAT_GROUND = SURF_ROOT + "/M_RC_Surface_Ground"
MAT_WALL = SURF_ROOT + "/M_RC_Surface_Wall"

PROJECT_DIR = unreal.Paths.project_dir()
PNG_DIR = os.path.join(PROJECT_DIR, "Intermediate", "RCCitySurfaces")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "ruined_city_surfaces_report.json")
TEX_SIZE = 256


def log(msg):
    unreal.log("RC-Surfaces: " + str(msg))


def err(msg):
    unreal.log_error("RC-Surfaces: " + str(msg))


# ---------------------------------------------------------------------------
# Deterministic noise (periodic -> tileable)
# ---------------------------------------------------------------------------

def _hash2(ix, iy, seed, period):
    ix %= period
    iy %= period
    h = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    h = (h ^ (h >> 13)) * 1274126177 & 0xFFFFFFFF
    h = h ^ (h >> 16)
    return (h & 0xFFFFFF) / float(0x1000000)


def value_noise(x, y, period, seed):
    """Smooth periodic value noise in [0,1] on a `period` lattice."""
    x0 = int(math.floor(x))
    y0 = int(math.floor(y))
    fx = x - x0
    fy = y - y0
    sx = fx * fx * (3.0 - 2.0 * fx)
    sy = fy * fy * (3.0 - 2.0 * fy)
    n00 = _hash2(x0, y0, seed, period)
    n10 = _hash2(x0 + 1, y0, seed, period)
    n01 = _hash2(x0, y0 + 1, seed, period)
    n11 = _hash2(x0 + 1, y0 + 1, seed, period)
    a = n00 + (n10 - n00) * sx
    b = n01 + (n11 - n01) * sx
    return a + (b - a) * sy


def fbm(u, v, base_period, seed, octaves=4):
    total = 0.0
    amp = 1.0
    norm = 0.0
    period = base_period
    for o in range(octaves):
        total += amp * value_noise(u * period, v * period, period, seed + o * 17)
        norm += amp
        amp *= 0.5
        period *= 2
    return total / norm


def clamp8(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def mix(a, b, t):
    return a + (b - a) * t


def mix3(c1, c2, t):
    return (mix(c1[0], c2[0], t), mix(c1[1], c2[1], t), mix(c1[2], c2[2], t))


# ---------------------------------------------------------------------------
# Tileable generators: each returns a function (x, y) -> (r,g,b)
# ---------------------------------------------------------------------------

def tex_asphalt(x, y, n):
    u, v = x / float(n), y / float(n)
    g = fbm(u, v, 8, 11, 4)
    speck = fbm(u, v, 96, 23, 2)
    c = mix3((52, 54, 58), (86, 88, 90), g * 0.7 + speck * 0.3)
    # faint tire-like streaks along x
    streak = fbm(u * 1.0, v * 4.0, 8, 41, 2)
    c = mix3(c, (72, 72, 70), max(0.0, streak - 0.55) * 0.6)
    return c


def tex_dirt(x, y, n):
    u, v = x / float(n), y / float(n)
    g = fbm(u, v, 6, 5, 5)
    c = mix3((86, 68, 48), (128, 104, 76), g)
    # dirt cracks: thresholded high-freq noise
    cr = fbm(u, v, 24, 77, 3)
    edge = abs(cr - 0.5)
    if edge < 0.03:
        c = mix3(c, (44, 34, 24), 0.85)
    pebble = fbm(u, v, 64, 99, 2)
    if pebble > 0.72:
        c = mix3(c, (150, 140, 120), 0.5)
    return c


def tex_brick(x, y, n):
    rows = 8
    cols = 4
    row = int(y * rows / n)
    off = (row % 2) * (n / cols / 2.0)
    bx = (x + off) % n
    col = int(bx * cols / n)
    mortar = 6
    fx = bx - col * (n / cols)
    fy = (y - row * (n / rows))
    is_mortar = (fx < mortar or fy < mortar)
    u, v = x / float(n), y / float(n)
    tone = _hash2(col, row, 3, 976)
    noise = fbm(u, v, 16, 13, 3)
    if is_mortar:
        c = mix3((150, 142, 130), (176, 168, 152), noise)
    else:
        base = mix3((134, 52, 40), (168, 78, 56), tone)
        c = mix3(base, (110, 46, 34), noise * 0.5)
    return c


def tex_rust(x, y, n):
    u, v = x / float(n), y / float(n)
    g = fbm(u, v, 7, 61, 5)
    c = mix3((98, 56, 30), (158, 92, 44), g)
    patch = fbm(u, v, 12, 83, 3)
    if patch > 0.6:
        c = mix3(c, (72, 74, 80), (patch - 0.6) * 2.0)   # exposed steel
    return c


def tex_concrete(base, stain, seed):
    def fn(x, y, n):
        u, v = x / float(n), y / float(n)
        g = fbm(u, v, 6, seed, 4)
        c = mix3(base, (base[0] + 18, base[1] + 18, base[2] + 16), g)
        # vertical rain stains (periodic in v by construction)
        st = fbm(u * 4.0, v * 0.5, 8, seed + 33, 3)
        if st > 0.58:
            c = mix3(c, stain, (st - 0.58) * 1.4)
        # cracks
        cr = fbm(u, v, 14, seed + 51, 3)
        if abs(cr - 0.5) < 0.02:
            c = mix3(c, (56, 54, 52), 0.8)
        return c
    return fn


def tex_grass(x, y, n):
    """Damp, dusty olive ground cover (deliberately dark and desaturated)."""
    u, v = x / float(n), y / float(n)
    g = fbm(u, v, 8, 7, 4)
    c = mix3((30, 46, 22), (62, 78, 38), g)
    patch = fbm(u, v, 16, 27, 3)
    if patch > 0.60:
        c = mix3(c, (78, 68, 44), (patch - 0.60) * 2.4)   # dead moss/dirt
    if patch < 0.36:
        c = mix3(c, (24, 40, 24), (0.36 - patch) * 2.2)   # damp shadow
    # dust film tying the patch into the rubble palette
    c = mix3(c, (70, 62, 48), 0.18)
    return c


def tex_paving(x, y, n):
    tiles = 4
    tx = int(x * tiles / n)
    ty = int(y * tiles / n)
    gap = 4
    fx = (x * tiles / n) - tx
    fy = (y * tiles / n) - ty
    gx = fx * n / tiles
    gy = fy * n / tiles
    u, v = x / float(n), y / float(n)
    noise = fbm(u, v, 24, 19, 3)
    if gx < gap or gy < gap:
        c = mix3((70, 66, 58), (92, 88, 78), noise)      # grout
    else:
        tone = _hash2(tx, ty, 5, 64)
        c = mix3((146, 136, 120), (176, 166, 148), tone)
        c = mix3(c, (120, 112, 100), noise * 0.4)
    return c


def tex_water(x, y, n):
    u, v = x / float(n), y / float(n)
    a = fbm(u, v, 5, 91, 4)
    b = fbm(u * 2.0, v * 1.0, 10, 37, 3)
    c = mix3((28, 52, 62), (58, 96, 104), a)
    if b > 0.6:
        c = mix3(c, (120, 152, 150), (b - 0.6) * 1.4)     # glints
    return c


# Multiplicative instance tints (mixed with the master's white default).
SURFACE_TINTS = {
    "grass": (0.78, 0.76, 0.62),    # damp olive over the dark grass texture
    "water": (0.80, 0.86, 0.84),    # silted river, less saturated
    "rust": (0.92, 0.88, 0.84),
}

SURFACES = {
    "asphalt":        (tex_asphalt, 1.0),
    "dirt":           (tex_dirt, 1.0),
    "brick":          (tex_brick, 0.8),
    "rust":           (tex_rust, 1.0),
    "concrete_gray":  (tex_concrete((122, 122, 120), (74, 72, 70), 5), 1.0),
    "concrete_warm":  (tex_concrete((150, 134, 112), (92, 78, 62), 15), 1.0),
    "concrete_teal":  (tex_concrete((108, 132, 130), (62, 84, 86), 25), 1.0),
    "grass":          (tex_grass, 1.0),
    "paving":         (tex_paving, 1.0),
    "water":          (tex_water, 0.5),
}


# ---------------------------------------------------------------------------
# PNG writing (zlib + struct only)
# ---------------------------------------------------------------------------

def write_png(path, width, height, rows):
    def chunk(tag, data):
        c = tag + data
        return struct.pack(">I", len(data)) + c + \
            struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    raw = bytearray()
    for r in rows:
        raw.append(0)
        raw.extend(r)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit RGB
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + \
        chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as fh:
        fh.write(png)


def generate_surface_pngs():
    os.makedirs(PNG_DIR, exist_ok=True)
    out = {}
    for name, (fn, _tile) in SURFACES.items():
        rows = []
        for y in range(TEX_SIZE):
            row = bytearray()
            for x in range(TEX_SIZE):
                c = fn(x, y, TEX_SIZE)
                row += bytes((clamp8(c[0]), clamp8(c[1]), clamp8(c[2])))
            rows.append(row)
        path = os.path.join(PNG_DIR, "T_RC_Surf_%s.png" % name)
        write_png(path, TEX_SIZE, TEX_SIZE, rows)
        out[name] = path
        log("wrote %s" % path)
    return out


# ---------------------------------------------------------------------------
# UE asset creation
# ---------------------------------------------------------------------------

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


def import_texture(src, name):
    unreal.EditorAssetLibrary.make_directory(TEX_DIR)
    path = "%s/%s" % (TEX_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # The PNG content changed: delete the .uasset on disk so the importer
        # cannot reuse the stale source hash and skip the texture rebuild.
        try:
            unreal.EditorAssetLibrary.delete_asset(path)
        except Exception:
            pass
        try:
            pkg = os.path.join(
                unreal.Paths.convert_relative_path_to_full(
                    unreal.Paths.project_content_dir()),
                "RuinedCity", "Surfaces", "Textures", name + ".uasset")
            if os.path.isfile(pkg):
                os.remove(pkg)
        except Exception as exc:
            err("could not remove stale package: %s" % exc)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", TEX_DIR)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = _load("%s/%s.%s" % (TEX_DIR, name, name))
    if tex is None:
        raise RuntimeError("texture import failed: %s" % src)
    try:
        tex.set_editor_property("filter",
                                unreal.TextureFilter.TF_LINEAR)
    except Exception:
        pass
    try:
        tex.set_editor_property("srgb", True)
    except Exception:
        pass
    try:
        tex.set_editor_property("mip_gen_settings",
            unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    except Exception:
        pass
    _save("%s/%s" % (TEX_DIR, name))
    return tex


def _new_material(name, asset_dir):
    path = "%s/%s" % (asset_dir, name)
    unreal.EditorAssetLibrary.make_directory(asset_dir)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        try:
            unreal.EditorAssetLibrary.delete_asset(path)
        except Exception:
            pass
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = None
    try:
        mat = tools.create_asset(name, asset_dir, unreal.Material,
                                 unreal.MaterialFactoryNew())
    except Exception as exc:
        err("create_asset %s failed: %s" % (name, exc))
    if mat is None:
        mat = _load("%s/%s.%s" % (asset_dir, name, name))
    if mat is None:
        raise RuntimeError("could not create material %s" % path)
    return mat, "%s/%s.%s" % (asset_dir, name, name)


def _constant(mel, mat, value, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionConstant,
                                       x, y)
    try:
        e.set_editor_property("r", float(value))
    except Exception:
        pass
    return e


def _mask(mel, mat, src, use_r, use_g, use_b, x, y):
    """ComponentMask of `src` selecting the given channels."""
    m = mel.create_material_expression(
        mat, unreal.MaterialExpressionComponentMask, x, y)
    for prop, val in (("r", use_r), ("g", use_g), ("b", use_b),
                      ("a", False)):
        try:
            m.set_editor_property(prop, val)
        except Exception:
            pass
    mel.connect_material_expressions(src, "", m, "")
    return m


def _binary(mel, mat, cls, a, a_pin, b, b_pin, x, y):
    n = mel.create_material_expression(mat, cls, x, y)
    mel.connect_material_expressions(a, a_pin, n, "A")
    mel.connect_material_expressions(b, b_pin, n, "B")
    return n


def make_surface_material(name, mesh_uv_wall=False, default_tex=None):
    """Master material: world-position UV -> texture param * tint.

    Ground: uv = (worldX, worldY) * TileScale
    Wall:   uv = (worldX + worldY, worldZ) * TileScale
    """
    mat, mat_path = _new_material(name, SURF_ROOT)
    mel = unreal.MaterialEditingLibrary
    try:
        world = mel.create_material_expression(
            mat, unreal.MaterialExpressionWorldPosition, -1600, -150)
        if mesh_uv_wall:
            mx = _mask(mel, mat, world, True, False, False, -1350, -350)
            my = _mask(mel, mat, world, False, True, False, -1350, -150)
            mz = _mask(mel, mat, world, False, False, True, -1350, 50)
            add = _binary(mel, mat, unreal.MaterialExpressionAdd,
                          mx, "", my, "", -1150, -250)
            uv_src = _binary(mel, mat, unreal.MaterialExpressionAppendVector,
                             add, "", mz, "", -950, -250)
        else:
            uv_src = _mask(mel, mat, world, True, True, False, -1350, -150)
        # TileScale is repeats per CENTIMETRE (0.01 -> one tile per metre).
        scale = mel.create_material_expression(
            mat, unreal.MaterialExpressionScalarParameter, -950, -520)
        try:
            scale.set_editor_property("parameter_name", "TileScale")
            scale.set_editor_property("default_value", 0.01)
        except Exception:
            pass
        uv_mul = _binary(mel, mat, unreal.MaterialExpressionMultiply,
                         uv_src, "", scale, "", -750, -300)
        tex = mel.create_material_expression(
            mat, unreal.MaterialExpressionTextureSampleParameter2D, -550, -350)
        try:
            tex.set_editor_property("parameter_name", "SurfaceTex")
            if default_tex is not None:
                tex.set_editor_property("texture", default_tex)
        except Exception as exc:
            err("%s: texture param default failed: %s" % (name, exc))
        mel.connect_material_expressions(uv_mul, "", tex, "UV")
        tint = mel.create_material_expression(
            mat, unreal.MaterialExpressionVectorParameter, -550, 60)
        try:
            tint.set_editor_property("parameter_name", "Tint")
            tint.set_editor_property("default_value",
                                     unreal.LinearColor(1, 1, 1, 1))
        except Exception:
            pass
        mul = _binary(mel, mat, unreal.MaterialExpressionMultiply,
                      tex, "RGB", tint, "", -250, -120)
        mel.connect_material_property(mul, "",
                                      unreal.MaterialProperty.MP_BASE_COLOR)
        rough = _constant(mel, mat, 0.88, -250, 160)
        mel.connect_material_property(rough, "",
                                      unreal.MaterialProperty.MP_ROUGHNESS)
        spec = _constant(mel, mat, 0.12, -250, 260)
        mel.connect_material_property(spec, "",
                                      unreal.MaterialProperty.MP_SPECULAR)
        mel.recompile_material(mat)
    except Exception as exc:
        err("%s graph failed: %s" % (name, exc))
        raise
    _save(str(mat.get_path_name().rsplit(".", 1)[0]))
    log("created surface master %s (wall=%s)" % (mat_path, mesh_uv_wall))
    return mat_path


def _drop_stale_instance(inst_name, mi_path):
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
            unreal.EditorAssetLibrary.delete_asset(mi_path)
            return
    except Exception:
        pass
    try:
        pkg = os.path.join(
            unreal.Paths.convert_relative_path_to_full(
                unreal.Paths.project_content_dir()),
            "RuinedCity", "Surfaces", "Instances", inst_name + ".uasset")
        if os.path.isfile(pkg):
            os.remove(pkg)
    except Exception as exc:
        err("could not drop stale instance %s: %s" % (inst_name, exc))


def make_surface_instance(master_path, tex, inst_name, tile_per_m, tint=None):
    unreal.EditorAssetLibrary.make_directory(INST_DIR)
    mi_path = "%s/%s.%s" % (INST_DIR, inst_name, inst_name)
    _drop_stale_instance(inst_name, mi_path)
    master = _load(master_path)
    if master is None:
        raise RuntimeError("master material missing: %s" % master_path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = None
    try:
        mi = tools.create_asset(inst_name, INST_DIR,
                                unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
    except Exception as exc:
        err("create_asset %s failed: %s" % (inst_name, exc))
    if mi is None:
        mi = _load(mi_path)
    if mi is None:
        raise RuntimeError("could not create instance %s" % mi_path)
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, "SurfaceTex", tex)
    try:
        mel.set_material_instance_scalar_parameter_value(
            mi, "TileScale", float(tile_per_m))
    except Exception as exc:
        err("scalar set failed for %s: %s" % (inst_name, exc))
    if tint is not None:
        mel.set_material_instance_vector_parameter_value(
            mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    try:
        mel.update_material_instance(mi)
    except Exception as exc:
        err("update_material_instance failed: %s" % exc)
    _save(mi_path.split(".")[0])
    return mi_path


def main():
    log("=== RuinedCity surfaces start ===")
    report = {"textures": {}, "materials": {}, "instances": {},
              "errors": []}
    pngs = generate_surface_pngs()
    textures = {}
    for name, path in pngs.items():
        try:
            textures[name] = import_texture(path, "T_RC_Surf_%s" % name)
            report["textures"][name] = str(
                textures[name].get_path_name().split(".")[0])
        except Exception as exc:
            err("texture %s failed: %s" % (name, exc))
            report["errors"].append("texture %s: %s" % (name, exc))
    try:
        master_ground = make_surface_material(
            "M_RC_Surface_Ground", False, textures.get("dirt"))
        report["materials"]["ground"] = master_ground
    except Exception as exc:
        err("ground master failed: %s" % exc)
        report["errors"].append("M_RC_Surface_Ground: %s" % exc)
        master_ground = None
    try:
        master_wall = make_surface_material(
            "M_RC_Surface_Wall", True, textures.get("concrete_gray"))
        report["materials"]["wall"] = master_wall
    except Exception as exc:
        err("wall master failed: %s" % exc)
        report["errors"].append("M_RC_Surface_Wall: %s" % exc)
        master_wall = None
    # One instance per surface, ground + wall flavour.
    for name, (fn, tile) in SURFACES.items():
        tex = textures.get(name)
        if tex is None:
            continue
        for kind, master in (("Ground", master_ground),
                             ("Wall", master_wall)):
            if master is None:
                continue
            inst_name = "MI_RC_Surf_%s_%s" % (name.capitalize(), kind)
            # Per-surface instance tint: keep grass a muted olive-brown so it
            # reads as damp ground cover instead of bright lawn.
            inst_tint = SURFACE_TINTS.get(name)
            try:
                # tile = texture repeats per METRE -> TileScale is per cm
                p = make_surface_instance(master, tex, inst_name,
                                          float(tile) / 100.0,
                                          tint=inst_tint)
                report["instances"]["%s_%s" % (name, kind.lower())] = p
            except Exception as exc:
                err("instance %s failed: %s" % (inst_name, exc))
                report["errors"].append("%s: %s" % (inst_name, exc))
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2)
    except Exception as exc:
        err("report write failed: %s" % exc)
    log("instances: %d, errors: %d"
        % (len(report["instances"]), len(report["errors"])))
    if report["errors"]:
        err("surface material errors: %s" % report["errors"])


if __name__ == "__main__":
    main()

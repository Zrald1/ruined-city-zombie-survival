"""build_safezone_beacon_material.py -- light-beam material for the safe zone.

Creates /Game/RuinedCity/FX/M_SafeZoneBeam: an UNLIT, ADDITIVE, TWO-SIDED
material for the safe-zone beacon cylinder.

Shipped graph (deliberately minimal -- only node classes already proven in
this project, so it compiles on the first try):

    V       = ComponentMask( TextureCoordinate, G )        # 0 bottom .. 1 top
    ramp    = 1 - V                                        # bright at bottom
    ramp   *= ramp                                         # soft falloff
    Emissive = BeamColor * ramp * BeamIntensity
    Opacity  = ramp            (additive ignores it; keeps the asset sane if
                                someone flips the blend mode to translucent)

Opt-in polish (default OFF -- flip the flags after the base beam is confirmed):

    INCLUDE_EDGE_FADE  adds a Fresnel-driven silhouette fade
    INCLUDE_PULSE      adds a Time+Sine breathing pulse on intensity

Idempotent: an existing M_SafeZoneBeam is deleted and rebuilt from scratch.

Run inside the editor (needs rendering, so NOT with -nullrhi):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/build_safezone_beacon_material.py" -unattended ^
        -nop4 -stdout -AllowCommandletRendering

Report: Intermediate/safezone_beacon_material_report.json
"""
import json
import os

import unreal

FX_DIR = "/Game/RuinedCity/FX"
MAT_NAME = "M_SafeZoneBeam"
MAT_ASSET_PATH = "%s/%s" % (FX_DIR, MAT_NAME)
MAT_OBJECT_PATH = "%s.%s" % (MAT_ASSET_PATH, MAT_NAME)

PROJECT_DIR = unreal.Paths.project_dir()
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "safezone_beacon_material_report.json")

# Ship the guaranteed-simple beam first. Set these True only after the base
# material is confirmed compiling + looking right in game.
INCLUDE_EDGE_FADE = False
INCLUDE_PULSE = False

# #3CFF7A in sRGB -> linear is ~(0.045, 1.0, 0.196); kept slightly desaturated
# so the additive stack does not blow out to white neon.
BEAM_COLOR = (0.030, 0.900, 0.190, 1.0)
BEAM_INTENSITY = 9.5

REPORT_DATA = {"nodes": [], "fallbacks": [], "errors": [],
               "properties": {}, "flags": {"edge_fade": INCLUDE_EDGE_FADE,
                                           "pulse": INCLUDE_PULSE}}


def log(msg):
    unreal.log("RC-SafeZoneBeam: " + str(msg))


def err(msg):
    unreal.log_error("RC-SafeZoneBeam: " + str(msg))


def _fallback(what):
    REPORT_DATA["fallbacks"].append(str(what))
    log("fallback: %s" % what)


# ---------------------------------------------------------------------------
# Asset plumbing
# ---------------------------------------------------------------------------

def _save(asset_path):
    try:
        return bool(unreal.EditorAssetLibrary.save_asset(asset_path))
    except Exception as exc:
        err("save_asset(%s) failed: %s" % (asset_path, exc))
        return False


def _load(path):
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            return unreal.EditorAssetLibrary.load_asset(path)
    except Exception as exc:
        err("load_asset(%s) failed: %s" % (path, exc))
    return None


def _new_material(name, asset_dir):
    """Idempotent: wipe any previous asset and create a fresh empty graph."""
    path = "%s/%s" % (asset_dir, name)
    unreal.EditorAssetLibrary.make_directory(asset_dir)
    mel = unreal.MaterialEditingLibrary
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        try:
            unreal.EditorAssetLibrary.delete_asset(path)
            log("deleted existing %s for a clean rebuild" % path)
        except Exception as exc:
            err("delete_asset(%s) failed: %s" % (path, exc))
    mat = None
    try:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, asset_dir, unreal.Material, unreal.MaterialFactoryNew())
    except Exception as exc:
        err("create_asset %s failed: %s" % (name, exc))
    if not isinstance(mat, unreal.Material):
        # The delete may have been deferred -- reuse the asset, clear the graph.
        mat = _load(path)
        if isinstance(mat, unreal.Material):
            log("reusing existing %s" % path)
            try:
                for old in list(mel.get_material_expressions(mat)):
                    mel.delete_material_expression(mat, old)
            except Exception as exc:
                err("could not clear old graph: %s" % exc)
        else:
            mat = None
    if mat is None:
        raise RuntimeError("could not create material %s" % path)
    return mat


# ---------------------------------------------------------------------------
# Node helpers -- every lookup is defensive
# ---------------------------------------------------------------------------

def _expr_class(*names):
    for n in names:
        cls = getattr(unreal, n, None)
        if cls is not None:
            return cls
    return None


def _node(mat, *names):
    cls = _expr_class(*names)
    if cls is None:
        _fallback("node class missing: %s" % (names,))
        return None
    try:
        node = unreal.MaterialEditingLibrary.create_material_expression(
            mat, cls, 0, 0)
    except Exception as exc:
        err("create_material_expression(%s) failed: %s" % (names, exc))
        return None
    if node is not None:
        REPORT_DATA["nodes"].append(names[0])
    return node


def _setprop(node, **props):
    for key, val in props.items():
        try:
            node.set_editor_property(key, val)
        except Exception as exc:
            REPORT_DATA["errors"].append("set %s: %s" % (key, exc))


def _const(mat, value):
    n = _node(mat, "MaterialExpressionConstant")
    if n is not None:
        _setprop(n, r=float(value))
    return n


def _scalar(mat, name, default):
    n = _node(mat, "MaterialExpressionScalarParameter")
    if n is not None:
        _setprop(n, parameter_name=name, default_value=float(default))
        return n
    return _const(mat, default)


def _vector(mat, name, rgba):
    n = _node(mat, "MaterialExpressionVectorParameter")
    if n is not None:
        _setprop(n, parameter_name=name,
                 default_value=unreal.LinearColor(float(rgba[0]),
                                                  float(rgba[1]),
                                                  float(rgba[2]),
                                                  float(rgba[3])))
        return n
    _fallback("VectorParameter missing -> Constant3Vector")
    return _node(mat, "MaterialExpressionConstant3Vector")


def _connect(src, src_pin, dst, dst_pin):
    if src is None or dst is None:
        return False
    try:
        unreal.MaterialEditingLibrary.connect_material_expressions(
            src, src_pin or "", dst, dst_pin or "")
        return True
    except Exception as exc:
        err("connect %s.%s -> %s.%s failed: %s"
            % (src, src_pin, dst, dst_pin, exc))
        REPORT_DATA["errors"].append("connect failed: %s" % exc)
        return False


def _connect_prop(src, src_pin, prop):
    if src is None or prop is None:
        return False
    try:
        unreal.MaterialEditingLibrary.connect_material_property(
            src, src_pin or "", prop)
        return True
    except Exception as exc:
        err("connect_material_property %s failed: %s" % (prop, exc))
        REPORT_DATA["errors"].append("property connect: %s" % exc)
        return False


def _binary(mat, cls_names, a, a_pin, b, b_pin):
    """A/B-pin binary node -- the same shape proven by build_ruined_city_materials."""
    n = _node(mat, *cls_names)
    if n is None:
        return None
    _connect(a, a_pin, n, "A")
    _connect(b, b_pin, n, "B")
    return n


def _mul(mat, a, a_pin, b, b_pin):
    return _binary(mat, ("MaterialExpressionMultiply",), a, a_pin, b, b_pin)


def _mask(mat, src, use_r, use_g, use_b):
    if src is None:
        return None
    m = _node(mat, "MaterialExpressionComponentMask")
    if m is None:
        return None
    _setprop(m, r=bool(use_r), g=bool(use_g), b=bool(use_b), a=False)
    _connect(src, "", m, "")
    return m


# ---------------------------------------------------------------------------
# Material properties -- set BEFORE any expression is created
# ---------------------------------------------------------------------------

def _enum_value(enum_name, *candidates):
    enum = getattr(unreal, enum_name, None)
    if enum is None:
        return None
    for cand in candidates:
        val = getattr(enum, cand, None)
        if val is not None:
            return val
    return None


def _configure_material(mat):
    def _apply_enum(prop, enum_name, candidates):
        val = _enum_value(enum_name, *candidates)
        if val is None:
            _fallback("%s: no %s value among %s" % (prop, enum_name,
                                                    candidates))
            return False
        try:
            mat.set_editor_property(prop, val)
            REPORT_DATA["properties"][prop] = str(val)
            return True
        except Exception as exc:
            err("set %s failed: %s" % (prop, exc))
            REPORT_DATA["errors"].append("set %s: %s" % (prop, exc))
            return False

    if not _apply_enum("blend_mode", "BlendMode",
                       ("BLEND_ADDITIVE", "BLEND_TRANSLUCENTADDITIVE",
                        "ADDITIVE")):
        _apply_enum("blend_mode", "BlendMode",
                    ("BLEND_TRANSLUCENT", "TRANSLUCENT"))
    _apply_enum("shading_model", "MaterialShadingModel",
                ("MSM_UNLIT", "UNLIT"))
    try:
        mat.set_editor_property("two_sided", True)
        REPORT_DATA["properties"]["two_sided"] = True
    except Exception as exc:
        _fallback("two_sided property: %s" % exc)


# ---------------------------------------------------------------------------
# Graph
# ---------------------------------------------------------------------------

def _vertical_ramp(mat):
    """1 at the bottom of the beam, fading to 0 at the top."""
    v = None
    tc = _node(mat, "MaterialExpressionTextureCoordinate")
    if tc is not None:
        v = _mask(mat, tc, False, True, False)   # green channel == V
    if v is None:
        _fallback("TextureCoordinate unavailable -> world-Z ramp")
        wp = _node(mat, "MaterialExpressionWorldPosition")
        z = _mask(mat, wp, False, False, True)
        height = _scalar(mat, "BeamHeight", 300.0)
        if z is not None:
            v = _binary(mat, ("MaterialExpressionDivide",), z, "",
                        height, "")
    if v is None:
        _fallback("no vertical coordinate -> flat ramp")
        return _const(mat, 0.6)

    # ramp = 1 - V : bright at the bottom, zero at the top.
    ramp = _binary(mat, ("MaterialExpressionSubtract",),
                   _const(mat, 1.0), "", v, "")
    if ramp is None:
        _fallback("Subtract missing -> raw V as ramp")
        return v
    # Square it for a softer dissolve (Multiply, not Power: fewer unknowns).
    sq = _mul(mat, ramp, "", ramp, "")
    return sq if sq is not None else ramp


def _edge_fade(mat):
    """Optional Fresnel silhouette fade (off by default)."""
    fres = _node(mat, "MaterialExpressionFresnel")
    if fres is None:
        _fallback("Fresnel missing -> no edge fade")
        return None
    inv = _binary(mat, ("MaterialExpressionSubtract",),
                  _const(mat, 1.0), "", fres, "")
    if inv is None:
        return None
    # Lift the floor so the silhouette dims instead of vanishing.
    return _binary(mat, ("MaterialExpressionAdd",),
                   inv, "", _const(mat, 0.15), "")


def _pulse(mat):
    """Optional Time+Sine breathing pulse (off by default)."""
    t = _node(mat, "MaterialExpressionTime")
    sine = _node(mat, "MaterialExpressionSine")
    if t is None or sine is None:
        _fallback("Time/Sine missing -> no pulse")
        return None
    speed = _scalar(mat, "PulseSpeed", 1.15)
    amp = _scalar(mat, "PulseAmp", 0.32)
    scaled = _mul(mat, t, "", speed, "")
    if scaled is None:
        return None
    _connect(scaled, "", sine, "")
    half = _const(mat, 0.5)
    half_sin = _mul(mat, sine, "", half, "")
    if half_sin is None:
        return None
    # unit = sin*0.5 + 0.5  -> 0..1 ; out = 0.68 + amp * unit -> 0.68..1.0
    unit = _binary(mat, ("MaterialExpressionAdd",), half_sin, "", half, "")
    if unit is None:
        return None
    span = _mul(mat, unit, "", amp, "")
    if span is None:
        return None
    return _binary(mat, ("MaterialExpressionAdd",), span, "",
                   _const(mat, 0.68), "")


def build():
    mat = _new_material(MAT_NAME, FX_DIR)
    _configure_material(mat)

    color = _vector(mat, "BeamColor", BEAM_COLOR)
    intensity = _scalar(mat, "BeamIntensity", BEAM_INTENSITY)
    ramp = _vertical_ramp(mat)

    terms = [color, ramp, intensity]
    if INCLUDE_EDGE_FADE:
        terms.append(_edge_fade(mat))
    if INCLUDE_PULSE:
        terms.append(_pulse(mat))

    acc = None
    for t in terms:
        if t is None:
            continue
        if acc is None:
            acc = t
            continue
        m = _mul(mat, acc, "", t, "")
        if m is not None:
            acc = m
    if acc is None:
        err("graph collapsed to nothing -- connecting a flat constant")
        acc = _const(mat, 0.0)

    if _connect_prop(acc, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        REPORT_DATA["properties"]["emissive_connected"] = True
    if ramp is not None and _connect_prop(
            ramp, "", unreal.MaterialProperty.MP_OPACITY):
        REPORT_DATA["properties"]["opacity_connected"] = True

    # No BaseColor hookup: the material is unlit, so it would only add risk.

    mel = unreal.MaterialEditingLibrary
    try:
        mat.post_edit_change()
    except Exception:
        pass
    try:
        ok = mel.recompile_material(mat)
        REPORT_DATA["recompiled"] = bool(ok) if ok is not None else True
        if ok is False:
            err("recompile_material returned False")
            REPORT_DATA["errors"].append("recompile_returned_false")
    except Exception as exc:
        err("recompile_material failed: %s" % exc)
        REPORT_DATA["errors"].append("recompile: %s" % exc)
        REPORT_DATA["recompiled"] = False

    _save(MAT_ASSET_PATH)
    REPORT_DATA["material"] = MAT_OBJECT_PATH
    try:
        REPORT_DATA["node_count"] = int(len(mel.get_material_expressions(mat)))
    except Exception:
        REPORT_DATA["node_count"] = len(REPORT_DATA["nodes"])
    # Read the properties straight back off the asset so the report proves
    # what the material actually ended up as.
    for prop in ("blend_mode", "shading_model", "two_sided"):
        try:
            REPORT_DATA["properties"]["readback_%s" % prop] = str(
                mat.get_editor_property(prop))
        except Exception:
            pass
    log("created %s (%s expressions)"
        % (MAT_OBJECT_PATH, REPORT_DATA["node_count"]))
    return mat


def main():
    log("=== M_SafeZoneBeam build start ===")
    try:
        build()
    except Exception as exc:
        err("build failed: %s" % exc)
        REPORT_DATA["errors"].append("build: %s" % exc)
    try:
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        with open(REPORT, "w", encoding="utf-8") as fh:
            json.dump(REPORT_DATA, fh, indent=2)
    except Exception as exc:
        err("report write failed: %s" % exc)
    log("report: " + json.dumps(REPORT_DATA))
    log("=== M_SafeZoneBeam build end ===")


if __name__ == "__main__":
    main()

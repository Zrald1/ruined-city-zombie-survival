"""Import the authored FP_Arms knife + grenade hand-animation clips.

Source FBX (authored by Intermediate/blenderjobs/run_weapon_clips.py - the same
analytic-IK pipeline as Intermediate/blender_author_grenade_throw.py):
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_KnifeIdle.fbx      48f loop
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_KnifeSlash.fbx     14f one-shot
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_KnifeStab.fbx      14f one-shot
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_KnifeDraw.fbx      12f one-shot
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_GrenadeHold.fbx    48f loop
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_GrenadeThrow2.fbx  36f one-shot
  SourceAssets/RuinedCity/Weapons/Clips/FP_Arms_WeaponShift.fbx    10f one-shot
Every clip is keyed at 2x sub-frame rate (SUB=2), so e.g. KnifeIdle is 96
frames @ 24 fps = 2.000 s.

Destination: /Game/RuinedCity/Weapons/FPSPack/Animations/<name>
Idempotent: each asset is deleted and re-imported, then re-loaded and verified.
Report: Intermediate/fpspack_weapon_clips_import.json
"""
import os, json, unreal

PROJECT = r'C:\Users\Zrald\Documents\Unreal Projects\MyProject'
SRC_DIR = os.path.join(PROJECT, 'SourceAssets', 'RuinedCity', 'Weapons', 'Clips')
DEST = '/Game/RuinedCity/Weapons/FPSPack/Animations'
SKEL = '/Game/RuinedCity/Weapons/FPSPack/FP_Arms_Skeleton.FP_Arms_Skeleton'
REPORT = os.path.join(PROJECT, 'Intermediate', 'fpspack_weapon_clips_import.json')

NAMES = [
    ('FP_Arms_KnifeIdle', 96),
    ('FP_Arms_KnifeSlash', 28),
    ('FP_Arms_KnifeStab', 28),
    ('FP_Arms_KnifeDraw', 24),
    ('FP_Arms_GrenadeHold', 96),
    ('FP_Arms_GrenadeThrow2', 72),
    ('FP_Arms_WeaponShift', 20),
]

out = {'dest': DEST, 'clips': {}}
skel = unreal.load_asset(SKEL)
out['skeleton'] = bool(skel)


def import_one(name, want_frames):
    info = {'name': name, 'want_frames': want_frames}
    src = os.path.join(SRC_DIR, name + '.fbx')
    info['src'] = src
    info['src_exists'] = os.path.exists(src)
    objpath = f'{DEST}/{name}.{name}'
    if not (info['src_exists'] and skel):
        info['skipped'] = True
        return info
    if unreal.EditorAssetLibrary.does_asset_exist(objpath):
        unreal.EditorAssetLibrary.delete_asset(objpath)
    opts = unreal.FbxImportUI()
    opts.set_editor_property('automated_import_should_detect_type', False)
    opts.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_ANIMATION)
    opts.set_editor_property('import_as_skeletal', True)
    opts.set_editor_property('import_mesh', False)
    opts.set_editor_property('import_animations', True)
    opts.set_editor_property('create_physics_asset', False)
    opts.set_editor_property('import_materials', False)
    opts.set_editor_property('import_textures', False)
    opts.set_editor_property('skeleton', skel)
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', src)
    task.set_editor_property('destination_path', DEST)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('replace_existing_settings', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    task.set_editor_property('options', opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    info['imported_paths'] = list(getattr(task, 'imported_object_paths', []))
    seq = unreal.load_asset(objpath)
    info['loaded'] = bool(seq)
    if seq:
        info['class'] = seq.get_class().get_name()
        try:
            info['length'] = seq.get_play_length()
        except Exception as exc:
            info['length_err'] = str(exc)[:200]
        try:
            seq_skel = seq.get_editor_property('skeleton')
            info['seq_skeleton'] = seq_skel.get_path_name() if seq_skel else None
        except Exception as exc:
            info['seq_skeleton_err'] = str(exc)[:200]
        try:
            info['additive'] = bool(seq.is_valid_additive())
        except Exception as exc:
            info['additive_err'] = str(exc)[:200]
    return info


for nm, want in NAMES:
    out['clips'][nm] = import_one(nm, want)
    c = out['clips'][nm]
    unreal.log('FPSPACK_WEAPON_CLIP %s loaded=%s len=%s' %
               (nm, c.get('loaded'), c.get('length')))

with open(REPORT, 'w', encoding='utf-8') as fh:
    json.dump(out, fh, indent=2)
unreal.log('FPSPACK_WEAPON_CLIPS_IMPORT=' + json.dumps(out, default=str))

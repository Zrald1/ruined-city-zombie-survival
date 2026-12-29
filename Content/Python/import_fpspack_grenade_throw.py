"""Import the authored FP_Arms grenade-throw clip into the FPSPack animations folder.

Source FBX: Intermediate/FPSPack/arms/animations/rifle_01/FP_Arms_GrenadeThrow.fbx
  authored by Intermediate/blender_retarget_grenade_throw.py: the CC0 Quaternius
  Universal Animation Library 2 `OverhandThrow` world-space rotation deltas
  retargeted additively onto the FP_Arms Rifle BasePose stance (arms-only rig,
  camera space). 33 frames @ 24 fps -> 1.333 s.

Destination: /Game/RuinedCity/Weapons/FPSPack/Animations/FP_Arms_GrenadeThrow
"""
import os, json, unreal

PROJECT = r'C:\Users\Zrald\Documents\Unreal Projects\MyProject'
SRC = os.path.join(PROJECT, 'Intermediate', 'FPSPack', 'arms', 'animations', 'rifle_01', 'FP_Arms_GrenadeThrow.fbx')
DEST = '/Game/RuinedCity/Weapons/FPSPack/Animations'
NAME = 'FP_Arms_GrenadeThrow'
SKEL = '/Game/RuinedCity/Weapons/FPSPack/FP_Arms_Skeleton.FP_Arms_Skeleton'
REPORT = os.path.join(PROJECT, 'Intermediate', 'fpspack_grenade_throw_import.json')

out = {'src': SRC, 'src_exists': os.path.exists(SRC)}
skel = unreal.load_asset(SKEL)
out['skeleton'] = bool(skel)
objpath = f'{DEST}/{NAME}.{NAME}'

if out['src_exists'] and skel:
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
    task.set_editor_property('filename', SRC)
    task.set_editor_property('destination_path', DEST)
    task.set_editor_property('destination_name', NAME)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('replace_existing_settings', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    task.set_editor_property('options', opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    out['imported_paths'] = list(getattr(task, 'imported_object_paths', []))
    seq = unreal.load_asset(objpath)
    out['loaded'] = bool(seq)
    if seq:
        out['class'] = seq.get_class().get_name()
        try:
            out['length'] = seq.get_play_length()
        except Exception as exc:
            out['length_err'] = str(exc)[:200]
        try:
            seq_skel = seq.get_editor_property('skeleton')
            out['seq_skeleton'] = seq_skel.get_path_name() if seq_skel else None
        except Exception as exc:
            out['seq_skeleton_err'] = str(exc)[:200]
        try:
            out['num_frames'] = seq.get_number_of_sampled_frames()
        except Exception as exc:
            out['num_frames_err'] = str(exc)[:200]

with open(REPORT, 'w', encoding='utf-8') as f:
    json.dump(out, f, indent=2)
unreal.log('FPSPACK_GRENADE_THROW_IMPORT=' + json.dumps(out, default=str))

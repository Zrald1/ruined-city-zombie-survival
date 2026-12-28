"""Import the rifle breathing cycle omitted by the initial small FPSPack test set."""
import os, json, unreal
PROJECT=r'C:\Users\Zrald\Documents\Unreal Projects\MyProject'
SRC=os.path.join(PROJECT,'Intermediate','RetroWeaponPackFull','Assets','RetroWeaponsPack','FP_Arms','FBX_Files','Animations','Rifle_01_Animations','Cycles','FP_Arms_Rifle_01_Breathing.fbx')
DEST='/Game/RuinedCity/Weapons/FPSPack/Animations'
NAME='FP_Arms_Rifle_01_Breathing'
skel=unreal.load_asset('/Game/RuinedCity/Weapons/FPSPack/FP_Arms_Skeleton.FP_Arms_Skeleton')
out={'src_exists':os.path.exists(SRC),'skeleton':bool(skel)}
objpath=f'{DEST}/{NAME}.{NAME}'
if unreal.EditorAssetLibrary.does_asset_exist(objpath):
    unreal.EditorAssetLibrary.delete_asset(objpath)
if out['src_exists'] and skel:
    opts=unreal.FbxImportUI()
    opts.set_editor_property('automated_import_should_detect_type',False)
    opts.set_editor_property('mesh_type_to_import',unreal.FBXImportType.FBXIT_ANIMATION)
    opts.set_editor_property('import_as_skeletal',True)
    opts.set_editor_property('import_mesh',False)
    opts.set_editor_property('import_animations',True)
    opts.set_editor_property('create_physics_asset',False)
    opts.set_editor_property('import_materials',False)
    opts.set_editor_property('import_textures',False)
    opts.set_editor_property('skeleton',skel)
    task=unreal.AssetImportTask()
    task.set_editor_property('filename',SRC)
    task.set_editor_property('destination_path',DEST)
    task.set_editor_property('destination_name',NAME)
    task.set_editor_property('replace_existing',True)
    task.set_editor_property('replace_existing_settings',True)
    task.set_editor_property('automated',True)
    task.set_editor_property('save',True)
    task.set_editor_property('options',opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    out['imported_paths']=list(getattr(task,'imported_object_paths',[]))
    seq=unreal.load_asset(objpath)
    out['loaded']=bool(seq)
    if seq:
        out['length']=seq.get_play_length()
open(os.path.join(PROJECT,'Intermediate','fpspack_breathing_import.json'),'w').write(json.dumps(out,indent=2))
unreal.log('FPSPACK_BREATHING='+json.dumps(out,default=str))

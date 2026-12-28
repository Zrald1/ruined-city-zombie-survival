"""Import the downloaded PSX-style first-person arms/rifle FBX animation pack."""
import json, os, unreal
PROJECT=r'C:\Users\Zrald\Documents\Unreal Projects\MyProject'
SRC=os.path.join(PROJECT,'Intermediate','FPSPack')
DEST='/Game/RuinedCity/Weapons/FPSPack'
ANIMDEST='/Game/RuinedCity/Weapons/FPSPack/Animations'
REPORT=os.path.join(PROJECT,'Intermediate','fpspack_ue_import_report.json')

def task_base(src,dst,name):
 unreal.EditorAssetLibrary.make_directory(dst)
 opts=unreal.FbxImportUI()
 opts.set_editor_property('automated_import_should_detect_type',False)
 opts.set_editor_property('mesh_type_to_import',unreal.FBXImportType.FBXIT_SKELETAL_MESH)
 opts.set_editor_property('import_as_skeletal',True)
 opts.set_editor_property('import_mesh',True)
 opts.set_editor_property('import_animations',False)
 opts.set_editor_property('create_physics_asset',False)
 opts.set_editor_property('import_materials',True)
 opts.set_editor_property('import_textures',True)
 task=unreal.AssetImportTask()
 task.set_editor_property('filename',src)
 task.set_editor_property('destination_path',dst)
 task.set_editor_property('destination_name',name)
 task.set_editor_property('replace_existing',True)
 task.set_editor_property('replace_existing_settings',True)
 task.set_editor_property('automated',True)
 task.set_editor_property('save',True)
 task.set_editor_property('options',opts)
 unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
 objs=[]
 try:objs=list(task.get_objects())
 except Exception:pass
 return {'objects':[o.get_path_name() for o in objs if o], 'classes':[o.get_class().get_name() for o in objs if o], 'paths':list(getattr(task,'imported_object_paths',[]))}

def task_anim(src,dst,name,skelpath):
 unreal.EditorAssetLibrary.make_directory(dst)
 skel=unreal.load_asset(skelpath)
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
 task.set_editor_property('filename',src)
 task.set_editor_property('destination_path',dst)
 task.set_editor_property('destination_name',name)
 task.set_editor_property('replace_existing',True)
 task.set_editor_property('replace_existing_settings',True)
 task.set_editor_property('automated',True)
 task.set_editor_property('save',True)
 task.set_editor_property('options',opts)
 unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
 objs=[]
 try:objs=list(task.get_objects())
 except Exception:pass
 return {'objects':[o.get_path_name() for o in objs if o], 'classes':[o.get_class().get_name() for o in objs if o], 'paths':list(getattr(task,'imported_object_paths',[]))}

report={}
report['arms']=task_base(os.path.join(SRC,'arms','FP_Arms.fbx'),DEST,'FP_Arms')
report['rifle']=task_base(os.path.join(SRC,'rifle','Rifle_01.fbx'),DEST,'Rifle_01')
# Discover generated skeletons.
assets=[]
for path in unreal.EditorAssetLibrary.list_assets(DEST,recursive=False,include_folder=False):
 data=unreal.EditorAssetLibrary.find_asset_data(path)
 cls=data.asset_class_path.asset_name if hasattr(data,'asset_class_path') else str(data.asset_class)
 assets.append({'path':path,'class':cls})
report['base_assets']=assets
armskel=None; rifleskel=None
for e in assets:
 if e['class']=='Skeleton':
  if 'FP_Arms' in e['path']: armskel=e['path'].split('.')[0]+'.'+e['path'].split('.')[-1]
  if 'Rifle_01' in e['path']: rifleskel=e['path'].split('.')[0]+'.'+e['path'].split('.')[-1]
# Skeleton object paths are normally /Game/.../FP_Arms_Skeleton.FP_Arms_Skeleton.
def object_path(package):
 if not package:return None
 if '.' in package:return package
 nm=package.rsplit('/',1)[-1]
 return package+'.'+nm
armskel=object_path(armskel); rifleskel=object_path(rifleskel)
report['skeletons']={'arms':armskel,'rifle':rifleskel}
arms_anims={
 'FP_Arms_Rifle_01_BasePose':'arms/animations/rifle_01/FP_Arms_Rifle_01_BasePose.fbx',
 'FP_Arms_Rifle_01_Fire':'arms/animations/rifle_01/FP_Arms_Rifle_01_Fire.fbx',
 'FP_Arms_Rifle_01_Reload':'arms/animations/rifle_01/FP_Arms_Rifle_01_Reload.fbx',
 'FP_Arms_Rifle_01_Walk':'arms/animations/rifle_01/FP_Arms_Rifle_01_Walk.fbx',
 'FP_Arms_Rifle_01_Run':'arms/animations/rifle_01/FP_Arms_Rifle_01_Run.fbx',
 'FP_Arms_Rifle_01_Draw':'arms/animations/rifle_01/FP_Arms_Rifle_01_Draw.fbx',
}
rifle_anims={
 'Rifle_01_BasePose':'rifle/animations/Rifle_01_BasePose.fbx',
 'Rifle_01_Fire':'rifle/animations/Rifle_01_Fire.fbx',
 'Rifle_01_Reload':'rifle/animations/Rifle_01_Reload.fbx',
}
report['animations']={}
if armskel:
 for name,rel in arms_anims.items():
  report['animations'][name]=task_anim(os.path.join(SRC,*rel.split('/')),ANIMDEST,name,armskel)
if rifleskel:
 for name,rel in rifle_anims.items():
  report['animations'][name]=task_anim(os.path.join(SRC,*rel.split('/')),ANIMDEST,name,rifleskel)
# Summarize resulting animation assets.
summary=[]
for path in unreal.EditorAssetLibrary.list_assets(ANIMDEST,recursive=False,include_folder=False):
 data=unreal.EditorAssetLibrary.find_asset_data(path)
 cls=data.asset_class_path.asset_name if hasattr(data,'asset_class_path') else str(data.asset_class)
 ent={'path':path,'class':cls}
 obj=data.get_asset()
 if obj and cls=='AnimSequence':
  for prop in ['sequence_length','num_frames','rate_scale']:
   try:ent[prop]=obj.get_editor_property(prop)
   except Exception:pass
 summary.append(ent)
report['animation_assets']=summary
open(REPORT,'w',encoding='utf-8').write(json.dumps(report,indent=2,default=str))
unreal.log('FPSPACK_IMPORT_REPORT='+json.dumps(report,default=str))

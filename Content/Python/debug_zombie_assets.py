import json, os, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie\asset_debug_report.json"
root='/Game/RuinedCity/Zombies'
rep={'paths':[],'errors':[]}
for args in [(root,True,False)]:
 try:
  paths=unreal.EditorAssetLibrary.list_assets(*args)
 except Exception as e:
  rep['errors'].append('list positional '+repr(e)); paths=[]
for path in paths:
 item={'path':path}
 try:
  obj=unreal.EditorAssetLibrary.load_asset(path)
  item['loaded']=bool(obj)
  if obj:
   item['class']=obj.get_class().get_name()
   item['is_material']=bool(isinstance(obj,unreal.Material))
   item['is_mic']=bool(isinstance(obj,unreal.MaterialInstanceConstant))
   item['is_mi']=bool(isinstance(obj,unreal.MaterialInstance))
   item['is_minterface']=bool(isinstance(obj,unreal.MaterialInterface))
 except Exception as e: item['error']=repr(e)
 rep['paths'].append(item)
os.makedirs(os.path.dirname(OUT),exist_ok=True)
open(OUT,'w',encoding='utf-8').write(json.dumps(rep,indent=2))
unreal.log('asset debug written')

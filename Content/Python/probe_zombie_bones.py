import json, os, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie\bone_probe.json"
paths=[
 '/Game/RuinedCity/Zombies/SK_Zombie_Crawler/SkeletalMeshes/SK_Zombie_Crawler.SK_Zombie_Crawler',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_0.tripo_part_0',
 '/Game/RuinedCity/Zombies/SK_Zombie_Variant/SkeletalMeshes/SK_Zombie_Variant.SK_Zombie_Variant']
candidates=['mixamorig:Hips','mixamorig_Hips','mixamorig:Spine1','mixamorig_Spine1','mixamorig:LeftArm','mixamorig_LeftArm','mixamorig:RightHand','mixamorig_RightHand','mixamorig:Head','mixamorig_Head']
rep={}
for p in paths:
 o=unreal.load_object(None,p); rr={}
 if o:
  for n in candidates:
   try: rr[n]=str(o.get_bone_parent(n))
   except Exception as e: rr[n]='ERR '+type(e).__name__+': '+str(e)[:100]
  try: rr['materials_prop']=str(o.get_editor_property('materials'))[:2000]
  except Exception as e: rr['materials_prop']='ERR '+str(e)[:120]
 rep[p]=rr
os.makedirs(os.path.dirname(OUT),exist_ok=True)
open(OUT,'w',encoding='utf-8').write(json.dumps(rep,indent=2))
unreal.log('bone probe written')

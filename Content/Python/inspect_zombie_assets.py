import json
import os
import unreal

OUT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie\asset_report.json"
PATHS = [
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_0.tripo_part_0',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_1.tripo_part_1',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_2.tripo_part_2',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_3.tripo_part_3',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_4.tripo_part_4',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_5.tripo_part_5',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_6.tripo_part_6',
 '/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_7.tripo_part_7',
 '/Game/RuinedCity/Zombies/SK_Zombie_Crawler/SkeletalMeshes/SK_Zombie_Crawler.SK_Zombie_Crawler',
 '/Game/RuinedCity/Zombies/SK_Zombie_Variant/SkeletalMeshes/SK_Zombie_Variant.SK_Zombie_Variant',
]

def call(obj, name, *args):
    try:
        fn=getattr(obj,name)
        return {'ok': fn(*args)}
    except Exception as exc:
        return {'error': type(exc).__name__+': '+str(exc)[:160]}

def unwrap(v):
    return v.get('ok') if isinstance(v,dict) and 'ok' in v else v

report={}
for path in PATHS:
    obj=unreal.load_object(None,path)
    rec={'exists': bool(obj)}
    if not obj:
        report[path]=rec; continue
    rec['class']=obj.get_class().get_name()
    rec['methods_interesting']=[x for x in dir(obj) if any(k in x.lower() for k in ['bone','material','bound','section','vertex','skeleton','lod'])]
    for meth,args in [
      ('get_num_materials',()),('get_num_bones',()),('get_num_lods',()),('get_num_sections',()),('get_num_vertices',()),
      ('get_bounds',()),('get_imported_bounds',())]:
        rec[meth]=call(obj,meth,*args)
    mats=[]
    nm=unwrap(rec.get('get_num_materials'))
    if isinstance(nm,int):
        for i in range(nm):
            m=call(obj,'get_material',i)
            mo=unwrap(m)
            mats.append(mo.get_path_name() if mo and not isinstance(mo,dict) else str(m))
    rec['materials']=mats
    for prop in ['skeleton','physics_asset','imported_bounds','skel_mesh_type','min_lod','lod_info']:
        try: rec['prop_'+prop]=str(obj.get_editor_property(prop))
        except Exception as exc: rec['prop_'+prop]='ERR '+type(exc).__name__+': '+str(exc)[:120]
    bone_names=[]
    # Try every plausible API spelling and stop at the first that yields names.
    for cname in ['get_bone_name','get_bone_name_at_index','get_ref_bone_name']:
        if hasattr(obj,cname):
            vals=[]
            for i in range(100):
                r=call(obj,cname,i)
                if 'ok' not in r: break
                vals.append(str(r['ok']))
            rec['bone_name_method']=cname
            bone_names=vals
            break
    rec['bone_names']=bone_names
    skel=None
    try: skel=obj.get_editor_property('skeleton')
    except Exception: pass
    if skel:
        rec['skeleton_path']=skel.get_path_name()
        rec['skeleton_methods_interesting']=[x for x in dir(skel) if any(k in x.lower() for k in ['bone','skeleton','compatible','rig'])]
        # Try bone access on the skeleton too.
        for cname in ['get_bone_name','get_bone_name_at_index']:
            if hasattr(skel,cname):
                vals=[]
                for i in range(100):
                    r=call(skel,cname,i)
                    if 'ok' not in r: break
                    vals.append(str(r['ok']))
                rec['skeleton_bone_names']=vals
                break
    report[path]=rec
os.makedirs(os.path.dirname(OUT),exist_ok=True)
with open(OUT,'w',encoding='utf-8') as f:
    json.dump(report,f,indent=2,sort_keys=True,default=str)
unreal.log('RCZOMBIE_ASSET_REPORT_WRITTEN '+OUT)

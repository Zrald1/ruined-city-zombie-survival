import json, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\zombie_skeleton_methods.json"
mesh=unreal.load_object(None,'/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_0.tripo_part_0')
rep={}
if mesh:
    rep['mesh_methods']=[x for x in dir(mesh) if 'bone' in x.lower() or 'ref_pose' in x.lower() or 'skeleton' in x.lower()]
    try:
        skel=mesh.skeleton
    except Exception:
        try: skel=mesh.get_editor_property('skeleton')
        except Exception as e: skel=None; rep['skel_error']=repr(e)
    rep['skeleton']=str(skel)
    if skel:
        rep['skel_methods']=[x for x in dir(skel) if 'bone' in x.lower() or 'ref' in x.lower()]
        for meth in ['get_bone_parent','get_bone_name','get_num_bones','get_ref_bone_pose','get_bone_tree']:
            rep['has_'+meth]=hasattr(skel,meth)
open(OUT,'w').write(json.dumps(rep,indent=2))
unreal.log('zombie skeleton methods written')

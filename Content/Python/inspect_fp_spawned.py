import json, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\fp_spawned_report.json"
rep={}
try:
    bp=unreal.load_object(None,'/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.BP_FirstPersonCharacter')
    cls=bp.generated_class() if bp else None
    rep['cls']=str(cls)
    world=unreal.EditorLevelLibrary.get_editor_world()
    rep['world']=str(world)
    actor=unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(0,0,0), unreal.Rotator(0,0,0)) if cls else None
    rep['actor']=str(actor)
    comps=[]
    if actor:
        for c in actor.get_components_by_class(unreal.SkeletalMeshComponent):
            item={'name':str(c.get_name()),'class':c.get_class().get_name()}
            for prop in ['relative_location','relative_rotation','relative_scale3d','skeletal_mesh','anim_class','only_owner_see','owner_no_see','visible','hidden_in_game','cast_shadow']:
                try: item[prop]=str(c.get_editor_property(prop))
                except Exception as e: item[prop]='ERR '+repr(e)
            try: item['attach_parent']=str(c.get_attach_parent())
            except Exception as e: item['attach_parent']='ERR '+repr(e)
            comps.append(item)
        unreal.EditorLevelLibrary.destroy_actor(actor)
    rep['skeletal_components']=comps
except Exception as e:
    rep['fatal']=repr(e)
open(OUT,'w').write(json.dumps(rep,indent=2))
unreal.log('fp spawned report written')

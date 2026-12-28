import json, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\fp_component_report.json"
bp=unreal.load_object(None,'/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.BP_FirstPersonCharacter')
cls=bp.generated_class() if bp else None
cdo=unreal.get_default_object(cls) if cls else None
rep={}
comp=None
if cdo:
    try:
        attr=getattr(cdo,'first_person_mesh')
        rep['first_person_mesh_attr']=str(attr)
        try:
            comp=attr()
            rep['first_person_mesh_call']=str(comp)
        except Exception as e: rep['first_person_mesh_call_error']=repr(e)
        if comp is None and attr is not None and not callable(attr): comp=attr
    except Exception as e: rep['attr_error']=repr(e)
if comp is None:
    for path in [
      '/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.Default__BP_FirstPersonCharacter_C:FirstPersonMesh',
      '/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.Default__BP_FirstPersonCharacter_C:FirstPersonMesh_GEN_VARIABLE']:
        obj=unreal.load_object(None,path)
        rep['load_'+path.split(':')[-1]]=str(obj)
        if obj: comp=obj; break
if comp:
    rep['comp_name']=str(comp.get_name()); rep['class']=comp.get_class().get_name()
    for prop in ['relative_location','relative_rotation','relative_scale3d','skeletal_mesh','anim_class','only_owner_see','owner_no_see','visible','hidden_in_game','cast_shadow','mobility','use_attach_parent_bound','attachment_rules']:
        try: rep[prop]=str(comp.get_editor_property(prop))
        except Exception as e: rep[prop]='ERR '+repr(e)
    try: rep['attach_parent']=str(comp.get_attach_parent())
    except Exception as e: rep['attach_parent']='ERR '+repr(e)
    try: rep['attach_socket']=str(comp.get_attach_socket_name())
    except Exception as e: rep['attach_socket']='ERR '+repr(e)
open(OUT,'w').write(json.dumps(rep,indent=2))
unreal.log('fp component report written')

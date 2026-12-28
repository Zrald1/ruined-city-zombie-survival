import json, os, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\fp_template_report.json"
rep={}
bp=unreal.load_object(None,'/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.BP_FirstPersonCharacter')
rep['bp']=str(bp)
if bp:
    try:
        cls=bp.generated_class()
    except Exception:
        cls=bp
    try:
        cdo=unreal.get_default_object(cls)
        rep['cdo']=str(cdo)
        comps=[]
        if cdo:
            for c in cdo.get_components():
                item={'name':str(c.get_name()),'class':c.get_class().get_name()}
                for prop in ['relative_location','relative_rotation','relative_scale3d','skeletal_mesh','anim_class','owner_no_see','only_owner_see','visible','hidden_in_game','cast_shadow']:
                    try: item[prop]=str(c.get_editor_property(prop))
                    except Exception as e: item[prop]='ERR'
                comps.append(item)
        rep['components']=comps
    except Exception as e:
        rep['error']=repr(e)
os.makedirs(os.path.dirname(OUT),exist_ok=True)
open(OUT,'w').write(json.dumps(rep,indent=2))
unreal.log('fp template report written')

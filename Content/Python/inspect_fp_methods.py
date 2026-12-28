import json, unreal, os
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\fp_methods.json"
bp=unreal.load_object(None,'/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter.BP_FirstPersonCharacter')
cls=bp.generated_class() if bp else None
cdo=unreal.get_default_object(cls) if cls else None
rep={'cdo_methods':[], 'class_methods':[]}
if cdo:
    rep['cdo_methods']=[x for x in dir(cdo) if 'component' in x.lower() or 'attach' in x.lower() or 'mesh' in x.lower()]
    # Try known actor methods.
    for meth in ['get_components_by_class','get_owned_components','get_components','k2_get_components_by_class']:
        try:
            fn=getattr(cdo,meth)
            try:
                if meth in ['get_components_by_class','k2_get_components_by_class']:
                    vals=fn(unreal.SkeletalMeshComponent)
                else:
                    vals=fn()
                rep[meth]=[str(v) for v in vals]
            except Exception as e: rep[meth+'_call_error']=repr(e)
        except Exception as e: rep[meth+'_missing']=repr(e)
    # dump editor properties on cdo itself that mention mesh
    for prop in ['first_person_mesh','first_person_mesh_component','mesh1p','first_person_mesh_gen_variable']:
        try: rep['prop_'+prop]=str(cdo.get_editor_property(prop))
        except Exception as e: rep['prop_'+prop]='ERR '+repr(e)
open(OUT,'w').write(json.dumps(rep,indent=2))
unreal.log('fp methods written')

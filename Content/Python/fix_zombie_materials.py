import json, os, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie\material_fix_report.json"
root='/Game/RuinedCity/Zombies'
report={'usage_enum':None,'materials':{},'errors':[]}
try:
    attrs=[a for a in dir(unreal.MaterialUsage) if 'SKELETAL' in a.upper()]
    report['usage_attrs']=attrs
    usage=getattr(unreal.MaterialUsage, attrs[0]) if attrs else None
    report['usage_enum']=str(usage)
except Exception as e:
    usage=None
    report['errors'].append('enum discovery failed: '+repr(e))
try:
    paths=unreal.EditorAssetLibrary.list_assets(root, recursive=True, include_folder=False)
except TypeError:
    paths=unreal.EditorAssetLibrary.list_assets(root, True, False)
except Exception as e:
    paths=[]
    report['errors'].append('list assets failed: '+repr(e))
for path in paths:
    try:
        obj=unreal.EditorAssetLibrary.load_asset(path)
        if not obj or not isinstance(obj, unreal.Material):
            continue
        name=str(obj.get_name())
        entry={'path':path,'before':None,'after':None,'save':None,'expressions':[],'textures':[]}
        try:
            entry['before']=bool(unreal.MaterialEditingLibrary.has_material_usage(obj, usage)) if usage is not None else None
        except Exception as e:
            entry['before_error']=repr(e)
        try:
            if usage is not None:
                unreal.MaterialEditingLibrary.set_base_material_usage(obj, usage, True)
        except Exception as e:
            entry['set_error']=repr(e)
            try:
                r=unreal.MaterialEditingLibrary.set_material_usage(obj, usage)
                entry['set_fallback_result']=str(r)
            except Exception as e2:
                entry['set_fallback_error']=repr(e2)
        try:
            entry['after']=bool(unreal.MaterialEditingLibrary.has_material_usage(obj, usage)) if usage is not None else None
        except Exception as e:
            entry['after_error']=repr(e)
        try:
            exprs=unreal.MaterialEditingLibrary.get_material_expressions(obj)
            for ex in exprs:
                cn=ex.get_class().get_name() if ex else 'None'
                entry['expressions'].append(cn+':'+str(ex.get_name()))
                if 'Texture' in cn:
                    tex=None
                    for prop in ['texture','texture_object']:
                        try:
                            tex=ex.get_editor_property(prop)
                            if tex: break
                        except Exception: pass
                    entry['textures'].append(cn+':'+str(ex.get_name())+':'+(str(tex.get_path_name()) if tex else 'NO_TEXTURE'))
        except Exception as e:
            entry['expressions_error']=repr(e)
        try:
            ok=unreal.EditorAssetLibrary.save_loaded_asset(obj)
            entry['save']=str(ok)
        except Exception as e:
            try:
                ok=unreal.EditorAssetLibrary.save_asset(path)
                entry['save']='path:'+str(ok)
            except Exception as e2:
                entry['save_error']=repr(e)+' / '+repr(e2)
        report['materials'][path]=entry
    except Exception as e:
        report['errors'].append(path+': '+repr(e))
os.makedirs(os.path.dirname(OUT),exist_ok=True)
open(OUT,'w',encoding='utf-8').write(json.dumps(report,indent=2))
unreal.log('zombie material fix report written: '+OUT)

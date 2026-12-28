import json, os, unreal
OUT=r"C:\Users\Zrald\Documents\Unreal Projects\MyProject\Intermediate\htmlzombie\material_instance_fix_report.json"
root='/Game/RuinedCity/Zombies'
rep={'errors':[],'materials':{},'usage':str(unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)}
usage=unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH
try:
    paths=unreal.EditorAssetLibrary.list_assets(root, recursive=True, include_folder=False)
except TypeError:
    paths=unreal.EditorAssetLibrary.list_assets(root, True, False)
count=0
for path in paths:
    try:
        obj=unreal.EditorAssetLibrary.load_asset(path)
        if not obj or not isinstance(obj, unreal.MaterialInstanceConstant):
            continue
        count+=1
        e={'before':None,'after':None,'parent':None,'parent_fixed':None,'save':None,'texture_parameters':[],'scalar_parameters':[]}
        try: e['before']=bool(unreal.MaterialEditingLibrary.has_material_usage(obj,usage))
        except Exception as ex: e['before_error']=repr(ex)
        try:
            parent=obj.get_editor_property('parent')
            e['parent']=str(parent.get_path_name()) if parent else 'NONE'
            if parent and isinstance(parent, unreal.Material):
                unreal.MaterialEditingLibrary.set_base_material_usage(parent, usage, True)
                unreal.EditorAssetLibrary.save_loaded_asset(parent)
                e['parent_fixed']=str(bool(unreal.MaterialEditingLibrary.has_material_usage(parent,usage)))
        except Exception as ex: e['parent_error']=repr(ex)
        try:
            unreal.MaterialEditingLibrary.set_material_usage_override(obj, usage, True, True)
        except Exception as ex: e['set_error']=repr(ex)
        try: e['after']=bool(unreal.MaterialEditingLibrary.has_material_usage(obj,usage))
        except Exception as ex: e['after_error']=repr(ex)
        try:
            vals=obj.get_editor_property('texture_parameter_values')
            for v in vals:
                try:
                    pi=v.get_editor_property('parameter_info')
                    pname=str(pi.get_editor_property('name')) if pi else '?'
                except Exception:
                    pname=str(v)[:80]
                tex=None
                for prop in ['parameter_value','texture']:
                    try:
                        tex=v.get_editor_property(prop)
                        if tex: break
                    except Exception: pass
                e['texture_parameters'].append({'name':pname,'texture':str(tex.get_path_name()) if tex else 'NONE'})
        except Exception as ex: e['texture_read_error']=repr(ex)
        try:
            vals=obj.get_editor_property('scalar_parameter_values')
            for v in vals[:20]:
                e['scalar_parameters'].append(str(v)[:160])
        except Exception: pass
        try: e['save']=str(bool(unreal.EditorAssetLibrary.save_loaded_asset(obj)))
        except Exception as ex: e['save_error']=repr(ex)
        rep['materials'][path]=e
    except Exception as ex:
        rep['errors'].append(path+': '+repr(ex))
rep['count']=count
os.makedirs(os.path.dirname(OUT),exist_ok=True)
open(OUT,'w',encoding='utf-8').write(json.dumps(rep,indent=2))
unreal.log('zombie material instance fix written count=%d'%count)

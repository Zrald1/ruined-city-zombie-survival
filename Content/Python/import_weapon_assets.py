"""Import the user's sci-fi laser rifle GLB as a first-person weapon viewmodel."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
RIFLE_GLB = r"C:\Users\Zrald\Downloads\sci-fi laser rifle 3d model.glb"
DEST = "/Game/RuinedCity/Weapons/LaserRifle"
REPORT = os.path.join(PROJECT, "Intermediate", "weapon_import_report.json")


def import_one(source, dest):
    unreal.EditorAssetLibrary.make_directory(dest)
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = dest
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    try:
        objects = list(task.get_objects())
    except Exception:
        objects = []
    return {
        "source": source,
        "objects": [
            {
                "path": o.get_path_name() if o else "",
                "class": o.get_class().get_name() if o else "",
                "name": o.get_name() if o else "",
            }
            for o in objects
        ],
    }


report = {"rifle_glb": import_one(RIFLE_GLB, DEST), "assets": []}
for path in unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False):
    data = unreal.EditorAssetLibrary.find_asset_data(path)
    entry = {
        "path": path,
        "class": data.asset_class_path.asset_name if hasattr(data, "asset_class_path") else str(data.asset_class),
    }
    obj = data.get_asset()
    if obj is not None and entry["class"] == "StaticMesh":
        try:
            bb = obj.get_bounds()
            entry["bounds_extent"] = str(bb.box_extent)
        except Exception:
            pass
    report["assets"].append(entry)
with open(REPORT, "w", encoding="utf-8") as f:
    json.dump(report, f, indent=2)
unreal.log("WEAPON_IMPORT_REPORT=" + json.dumps(report))

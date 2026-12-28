"""Automated UE editor import for the Ruined City zombie GLBs."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
DEST = "/Game/RuinedCity/Zombies"
SOURCES = [
    (os.path.join(PROJECT, "Intermediate", "importsource", "SK_Zombie_Main.glb"), "SK_Zombie_Main"),
    (os.path.join(PROJECT, "Intermediate", "importsource", "SK_Zombie_Crawler.glb"), "SK_Zombie_Crawler"),
    (os.path.join(PROJECT, "Intermediate", "importsource", "SK_Zombie_Variant.glb"), "SK_Zombie_Variant"),
]

def log(msg):
    unreal.log("RCZOMBIE_IMPORT: " + str(msg))

def main():
    unreal.EditorAssetLibrary.make_directory(DEST)
    report = {}
    tasks = []
    for src, desired in SOURCES:
        if not os.path.exists(src):
            report[desired] = {"error": "missing source", "source": src}
            continue
        task = unreal.AssetImportTask()
        task.filename = src
        task.destination_path = DEST
        task.destination_name = desired
        task.replace_existing = True
        task.replace_existing_settings = True
        task.automated = True
        task.save = True
        tasks.append((desired, task))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    for desired, task in tasks:
        try:
            objects = list(task.get_objects())
        except Exception:
            objects = []
        paths = []
        try:
            paths = list(task.imported_object_paths)
        except Exception:
            pass
        report[desired] = {
            "objects": [o.get_path_name() if o else "None" for o in objects],
            "object_classes": [o.get_class().get_name() if o else "None" for o in objects],
            "imported_object_paths": paths,
        }
    try:
        unreal.EditorAssetLibrary.save_directory(DEST)
    except Exception as exc:
        log("save_directory failed: %s" % exc)
    print("RCZOMBIE_IMPORT_REPORT=" + json.dumps(report, sort_keys=True))
    log(json.dumps(report, sort_keys=True))

main()

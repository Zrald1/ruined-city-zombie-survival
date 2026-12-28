"""Import the CC0 Quaternius UAL2 Standard GLB and report generated assets."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
SOURCE = os.path.join(PROJECT, "Intermediate", "importsource", "ual2", "extracted", "Universal Animation Library 2[Standard]", "Unreal-Godot", "UAL2_Standard.glb")
DEST = "/Game/RuinedCity/Zombies/AnimSource"
REPORT = os.path.join(PROJECT, "Intermediate", "ual2_import_report.json")


def main():
    unreal.EditorAssetLibrary.make_directory(DEST)
    task = unreal.AssetImportTask()
    task.filename = SOURCE
    task.destination_path = DEST
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    objects = []
    try:
        objects = list(task.get_objects())
    except Exception as exc:
        unreal.log_warning("UAL2 get_objects failed: %s" % exc)
    report = {
        "source": SOURCE,
        "objects": [
            {
                "path": obj.get_path_name() if obj else "",
                "class": obj.get_class().get_name() if obj else "",
                "name": obj.get_name() if obj else "",
            }
            for obj in objects
        ],
        "imported_object_paths": list(getattr(task, "imported_object_paths", [])),
    }
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("UAL2_IMPORT_REPORT=" + json.dumps(report))


main()

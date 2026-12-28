"""Import the three downloaded Winged Relay zombie run variants."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
ROOT = os.path.join(PROJECT, "Intermediate", "importsource", "zombie_run")
DEST_ROOT = "/Game/RuinedCity/Zombies/AnimSource/RunVariants"
REPORT = os.path.join(PROJECT, "Intermediate", "zombie_run_import_report.json")

SOURCES = {
    "Walker": os.path.join(ROOT, "skeleton_zombie", "fbx", "skeleton-zombie.fbx"),
    "Runner": os.path.join(ROOT, "low_poly_skeleton", "fbx", "skeleton.fbx"),
    "Brute": os.path.join(ROOT, "gravekeeper_runtime", "fbx", "gravekeeper.fbx"),
}


def import_one(kind, source):
    dest = DEST_ROOT + "/" + kind
    unreal.EditorAssetLibrary.make_directory(dest)
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = dest
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    objects = []
    try:
        objects = list(task.get_objects())
    except Exception as exc:
        unreal.log_warning("Run variant get_objects failed %s: %s" % (kind, exc))
    return {
        "source": source,
        "destination": dest,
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


def main():
    report = {"variants": {}}
    for kind, source in SOURCES.items():
        report["variants"][kind] = import_one(kind, source)
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("ZOMBIE_RUN_IMPORT_REPORT=" + json.dumps(report))


main()

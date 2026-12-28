"""Import the user wolf GLB and the CC0 Quaternius animated wolf FBX."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
USER_GLB = r"C:\Users\Zrald\Downloads\dbaa1573-50a4-42a6-9fe3-4c9015070521.glb"
WOLF_FBX = os.path.join(
    PROJECT,
    "Intermediate",
    "importsource",
    "wolf",
    "extracted",
    "Animal Pack Vol.2 by @Quaternius",
    "FBX",
    "Wolf.fbx",
)
MANNEKO_FBX = os.path.join(
    PROJECT,
    "Intermediate",
    "importsource",
    "wolf",
    "manneko",
    "ManNekoWolf.fbx",
)
DEST = "/Game/RuinedCity/Zombies/Wolf"
MANNEKO_DEST = "/Game/RuinedCity/Zombies/Wolf/ManNeko"
REPORT = os.path.join(PROJECT, "Intermediate", "wolf_import_report.json")


def import_one(source, dest=DEST):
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
        unreal.log_warning("Wolf get_objects failed %s: %s" % (source, exc))
    return {
        "source": source,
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
    report = {
        "user_glb": import_one(USER_GLB),
        "animated_wolf_fbx": import_one(WOLF_FBX),
        "manneko_wolf_fbx": import_one(MANNEKO_FBX, MANNEKO_DEST),
        "wolf_assets": [],
    }
    for path in unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False):
        data = unreal.EditorAssetLibrary.find_asset_data(path)
        entry = {
            "path": path,
            "class": data.asset_class_path.asset_name if hasattr(data, "asset_class_path") else str(data.asset_class),
        }
        obj = data.get_asset()
        if obj is not None and data.asset_class_path.asset_name == "AnimSequence":
            try:
                entry["num_frames"] = obj.get_editor_property("num_frames")
                entry["sequence_length"] = obj.get_editor_property("sequence_length")
            except Exception:
                pass
        if obj is not None and data.asset_class_path.asset_name == "SkeletalMesh":
            try:
                bb = obj.get_editor_property("imported_bounds")
                entry["imported_bounds"] = str(bb)
            except Exception:
                pass
        report["wolf_assets"].append(entry)
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("WOLF_IMPORT_REPORT=" + json.dumps(report))


main()

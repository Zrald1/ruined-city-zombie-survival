"""Import the synthesized laser-burst WAV as a USoundWave for the rifle."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
SOURCES = [
    os.path.join(PROJECT, r"Content\RuinedCity\Weapons\LaserRifle\AudioSynth\rc_laser_burst.wav"),
]
DEST = "/Game/RuinedCity/Weapons/LaserRifle/AudioSynth"
REPORT = os.path.join(PROJECT, "Intermediate", "laser_synth_report.json")


def import_one(source):
    unreal.EditorAssetLibrary.make_directory(DEST)
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = DEST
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


report = {"imports": [import_one(s) for s in SOURCES if os.path.exists(s)]}
report["assets"] = list(unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False))
with open(REPORT, "w", encoding="utf-8") as f:
    json.dump(report, f, indent=2)
unreal.log("LASER_SYNTH_REPORT=" + json.dumps(report))

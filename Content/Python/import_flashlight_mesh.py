"""import_flashlight_mesh.py -- import the CC0 weapon-light body as a StaticMesh.

Run inside the UE editor (or via -run=pythonscript):

    UnrealEditor.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_flashlight_mesh.py" -unattended -nop4
        -stdout

Source : SourceAssets/RuinedCity/Weapons/flashlight_attachment.glb
         (real-world scale metres, +Z faces front, 4 x 6 x 10 cm)
Dest   : /Game/RuinedCity/Weapons/SM_FlashlightAttachment  (UStaticMesh)

Same import approach as import_weapon_assets.py: a plain AssetImportTask with
replace_existing + save (GLB goes through Interchange in UE5, no explicit
FbxImportUI needed). After the import the asset is renamed to the fixed name
the runtime code loads:
    /Game/RuinedCity/Weapons/SM_FlashlightAttachment.SM_FlashlightAttachment
Collision is disabled at runtime in URCWeaponComponent, so no collision setup
is done here. Report JSON: Intermediate/flashlight_mesh_import_report.json
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Weapons"
DEST_NAME = "SM_FlashlightAttachment"
PROJECT_DIR = unreal.Paths.project_dir()
SRC_GLB = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity", "Weapons",
                       "flashlight_attachment.glb")
REPORT = os.path.join(PROJECT_DIR, "Intermediate",
                      "flashlight_mesh_import_report.json")


def log(msg):
    unreal.log("RC-FlashlightImport: " + str(msg))
    try:
        print("RC-FlashlightImport: " + str(msg))
    except Exception:
        pass


def err(msg):
    unreal.log_error("RC-FlashlightImport: " + str(msg))
    try:
        print("RC-FlashlightImport ERROR: " + str(msg))
    except Exception:
        pass


def main():
    if not os.path.isfile(SRC_GLB):
        raise RuntimeError("missing source GLB: %s" % SRC_GLB)

    unreal.EditorAssetLibrary.make_directory(DEST)

    # Remove a stale asset so a re-import always lands cleanly at DEST_NAME.
    dest_asset = "%s/%s" % (DEST, DEST_NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(dest_asset):
        try:
            unreal.EditorAssetLibrary.delete_asset(dest_asset)
        except Exception as exc:  # noqa: BLE001 - replace_existing handles it
            log("could not delete existing %s: %s" % (dest_asset, exc))

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", SRC_GLB)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", DEST_NAME)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("replace_existing_settings", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    objects = []
    try:
        objects = [o for o in task.get_objects() if o]
    except Exception:  # noqa: BLE001
        pass

    # The GLB importer may name the mesh after the file (or a node inside it).
    # Rename the first StaticMesh it produced to the fixed runtime name.
    static_meshes = [o for o in objects
                     if o.get_class().get_name() == "StaticMesh"]
    mesh = None
    if static_meshes:
        mesh = static_meshes[0]
        current_pkg = mesh.get_path_name().split(".")[0]
        target_pkg = "%s/%s" % (DEST, DEST_NAME)
        if current_pkg != target_pkg:
            try:
                unreal.EditorAssetLibrary.rename_asset(current_pkg, target_pkg)
            except Exception as exc:  # noqa: BLE001
                log("rename_asset(%s -> %s) failed: %s"
                    % (current_pkg, target_pkg, exc))

    final_path = "%s/%s.%s" % (DEST, DEST_NAME, DEST_NAME)
    final_mesh = None
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(final_path):
            final_mesh = unreal.EditorAssetLibrary.load_asset(final_path)
    except Exception:  # noqa: BLE001
        pass

    report = {
        "source": SRC_GLB,
        "destination": final_path,
        "imported_objects": [
            {"path": o.get_path_name(), "class": o.get_class().get_name()}
            for o in objects
        ],
        "mesh_ok": isinstance(final_mesh, unreal.StaticMesh),
    }
    if isinstance(final_mesh, unreal.StaticMesh):
        try:
            b = final_mesh.get_bounds()
            report["bounds_origin"] = str(b.origin)
            report["bounds_extent"] = str(b.box_extent)
        except Exception:  # noqa: BLE001
            pass
        unreal.EditorAssetLibrary.save_asset(final_path, False)

    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("FLASHLIGHT_MESH_IMPORT_REPORT=" + json.dumps(report))

    if not report["mesh_ok"]:
        raise RuntimeError(
            "import did not produce a StaticMesh at %s (imported objects: %s)"
            % (final_path, json.dumps(report["imported_objects"])))
    log("done: %s" % final_path)


main()

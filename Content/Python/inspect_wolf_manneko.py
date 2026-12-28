"""Inspect the imported ManNeko wolf mesh/skeleton/animations."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
REPORT = os.path.join(PROJECT, "Intermediate", "wolf_manneko_inspect.json")
MESH = "/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolf.ManNekoWolf"
ANIM_DIR = "/Game/RuinedCity/Zombies/Wolf/ManNeko"


def vec(v):
    return [round(v.x, 2), round(v.y, 2), round(v.z, 2)]


def main():
    report = {"anims": []}
    mesh = unreal.EditorAssetLibrary.load_asset(MESH)
    if mesh:
        bb = mesh.get_bounds()
        report["bounds_origin"] = vec(bb.origin)
        report["bounds_extent"] = vec(bb.box_extent)
        report["bounds_sphere"] = round(bb.sphere_radius, 2)
        names = []
        try:
            n = mesh.get_num_bones()
            for i in range(n):
                names.append(str(mesh.get_bone_name(i)))
        except Exception as exc:
            names = ["ERR:" + str(exc)]
        report["bones"] = names
    for path in unreal.EditorAssetLibrary.list_assets(ANIM_DIR, recursive=False, include_folder=False):
        data = unreal.EditorAssetLibrary.find_asset_data(path)
        cls = data.asset_class_path.asset_name if hasattr(data, "asset_class_path") else ""
        if cls == "AnimSequence":
            obj = data.get_asset()
            entry = {"name": obj.get_name(), "path": path}
            for prop in ("sequence_length", "rate_scale"):
                try:
                    entry[prop] = obj.get_editor_property(prop)
                except Exception:
                    pass
            report["anims"].append(entry)
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("WOLF_INSPECT=" + json.dumps(report))


main()

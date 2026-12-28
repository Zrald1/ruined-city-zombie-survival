"""Dump wolf head/tail/hips bone positions to determine anatomical forward."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
REPORT = os.path.join(PROJECT, "Intermediate", "wolf_facing.json")
SKEL = "/Game/RuinedCity/Zombies/Wolf/ManNeko/ManNekoWolf_Skeleton.ManNekoWolf_Skeleton"

WATCH = ["root", "hips", "body", "neck", "head", "chest", "tail", "tail1", "tail2",
         "front_paw_L", "front_paw1_L", "hind-paw_L", "hind-paw1_L"]


def tr(t):
    try:
        return [round(t.translation.x, 2), round(t.translation.y, 2), round(t.translation.z, 2)]
    except Exception:
        return str(t)


def main():
    report = {}
    skel = unreal.EditorAssetLibrary.load_asset(SKEL)
    if skel:
        pose = skel.get_reference_pose()
        pos = {}
        for n in WATCH:
            for space_name, space in (("world", unreal.AnimPoseSpaces.WORLD),
                                      ("local", unreal.AnimPoseSpaces.LOCAL)):
                try:
                    t = pose.get_bone_pose(n, space)
                    pos.setdefault(n, {})[space_name] = tr(t)
                except Exception as exc:
                    pos.setdefault(n, {})[space_name] = "ERR:" + str(exc)
        report["bone_poses"] = pos
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("WOLF_FACING=" + json.dumps(report)[:4000])


main()

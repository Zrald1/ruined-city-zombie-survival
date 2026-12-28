"""Retarget the three Winged Relay run loops onto the three imported zombie rigs."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
REPORT = os.path.join(PROJECT, "Intermediate", "zombie_run_retarget_report.json")
RIG_DIR = "/Game/RuinedCity/Zombies/Retarget/Rigs"
OUT_ROOT = "/Game/RuinedCity/Zombies/Retarget/RunAnimations"

SOURCE_CHAINS = [
    ("Spine", "Spine", "Chest"),
    ("Neck", "Neck", "Head"),
    ("LeftArm", "Clavicle_L", "Hand_L"),
    ("RightArm", "Clavicle_R", "Hand_R"),
    ("LeftLeg", "Thigh_L", "Foot_L"),
    ("RightLeg", "Thigh_R", "Foot_R"),
]
TARGET_CHAINS = [
    ("Spine", "mixamorig_Spine", "mixamorig_Spine2"),
    ("Neck", "mixamorig_Neck", "mixamorig_Head"),
    ("LeftArm", "mixamorig_LeftShoulder", "mixamorig_LeftHand"),
    ("RightArm", "mixamorig_RightShoulder", "mixamorig_RightHand"),
    ("LeftLeg", "mixamorig_LeftUpLeg", "mixamorig_LeftFoot"),
    ("RightLeg", "mixamorig_RightUpLeg", "mixamorig_RightFoot"),
]
TARGETS = [
    {
        "tag": "Walker",
        "source_mesh": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Walker/skeleton-zombie.skeleton-zombie",
        "source_anim": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Walker/skeleton-zombieZombieRun.skeleton-zombieZombieRun",
        "target_mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_0.tripo_part_0",
        "rtg": "RTG_WingedWalker_To_Zombie_Walker",
    },
    {
        "tag": "Runner",
        "source_mesh": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Runner/skeleton.skeleton",
        "source_anim": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Runner/skeletonSkeletonRun.skeletonSkeletonRun",
        "target_mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Crawler/SkeletalMeshes/SK_Zombie_Crawler.SK_Zombie_Crawler",
        "rtg": "RTG_WingedRunner_To_Zombie_Runner",
    },
    {
        "tag": "Brute",
        "source_mesh": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Brute/gravekeeper.gravekeeper",
        "source_anim": "/Game/RuinedCity/Zombies/AnimSource/RunVariants/Brute/gravekeeperZombieRun.gravekeeperZombieRun",
        "target_mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Variant/SkeletalMeshes/SK_Zombie_Variant.SK_Zombie_Variant",
        "rtg": "RTG_WingedBrute_To_Zombie_Brute",
    },
]


def log(msg):
    unreal.log("RCZOMBIE_RUN_RETARGET: " + str(msg))


def save(asset):
    if asset:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)


def load_or_create(package_path, asset_name, asset_class, factory):
    asset_path = package_path.rstrip("/") + "/" + asset_name + "." + asset_name
    return unreal.load_asset(asset_path) or unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, package_path, asset_class, factory)


def clear_retarget_chains(controller):
    for chain in list(controller.get_retarget_chains()):
        try:
            name = chain.get_editor_property("chain_name")
        except Exception:
            name = getattr(chain, "chain_name", chain)
        try:
            controller.remove_retarget_chain(name)
        except Exception as exc:
            log("remove chain %s failed: %s" % (name, exc))


def configure_rig(asset_name, mesh, root_bone, chains):
    rig = load_or_create(RIG_DIR, asset_name, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    if not rig:
        raise RuntimeError("failed to create IK rig " + asset_name)
    controller = unreal.IKRigController.get_controller(rig)
    controller.set_skeletal_mesh(mesh)
    clear_retarget_chains(controller)
    if not controller.set_retarget_root(root_bone):
        log("set_retarget_root failed for " + asset_name)
    status = {}
    for chain_name, start_bone, end_bone in chains:
        try:
            created = controller.add_retarget_chain(chain_name, start_bone, end_bone, "None")
            status[chain_name] = {
                "created": str(created),
                "start_ok": controller.set_retarget_chain_start_bone(chain_name, start_bone),
                "end_ok": controller.set_retarget_chain_end_bone(chain_name, end_bone),
            }
        except Exception as exc:
            status[chain_name] = {"error": str(exc)}
    save(rig)
    return rig, status


def configure_retargeter(asset_name, source_rig, target_rig, source_mesh, target_mesh):
    rtg = load_or_create(RIG_DIR, asset_name, unreal.IKRetargeter, unreal.IKRetargetFactory())
    if not rtg:
        raise RuntimeError("failed to create retargeter " + asset_name)
    controller = unreal.IKRetargeterController.get_controller(rtg)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    controller.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, source_mesh)
    controller.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, target_mesh)
    if controller.get_num_retarget_ops() == 0:
        controller.add_default_ops()
    controller.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, source_rig)
    controller.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, target_rig)
    try:
        controller.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
    except Exception as exc:
        log("auto_map_chains failed for %s: %s" % (asset_name, exc))
    mappings = {}
    for chain_name, _, _ in TARGET_CHAINS:
        controller.set_source_chain(chain_name, chain_name)
        mappings[chain_name] = str(controller.get_source_chain(chain_name))
    save(rtg)
    return rtg, mappings


def retarget_one(rtg, anim_path, source_mesh, target_mesh, tag):
    asset_subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    data = asset_subsystem.find_asset_data(anim_path)
    if not data or not data.is_valid():
        return {"missing": anim_path}
    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property("assets_to_retarget", [data])
    inputs.set_editor_property("source_mesh", source_mesh)
    inputs.set_editor_property("target_mesh", target_mesh)
    inputs.set_editor_property("ik_retarget_asset", rtg)
    inputs.set_editor_property("search", "")
    inputs.set_editor_property("replace", "")
    inputs.set_editor_property("prefix", "RC_")
    inputs.set_editor_property("suffix", "_" + tag)
    inputs.set_editor_property("target_path", OUT_ROOT + "/" + tag)
    inputs.set_editor_property("use_source_path", False)
    inputs.set_editor_property("include_referenced_assets", False)
    inputs.set_editor_property("overwrite_existing_files", True)
    results = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    saved = []
    for result in results or []:
        obj = result.get_asset()
        if obj:
            save(obj)
            saved.append(obj.get_path_name())
    return {"results": [str(r.package_name) for r in results] if results else [], "saved": saved}


def main():
    unreal.EditorAssetLibrary.make_directory(RIG_DIR)
    unreal.EditorAssetLibrary.make_directory(OUT_ROOT)
    source_mesh = unreal.load_asset(TARGETS[0]["source_mesh"])
    if not source_mesh:
        raise RuntimeError("missing shared source rig preview mesh")
    source_rig, source_status = configure_rig("IK_WingedRelay_Run", source_mesh, "Hips", SOURCE_CHAINS)
    report = {"source_rig": source_rig.get_path_name(), "source_chains": source_status, "targets": {}}
    for target in TARGETS:
        tag = target["tag"]
        source_mesh = unreal.load_asset(target["source_mesh"])
        target_mesh = unreal.load_asset(target["target_mesh"])
        if not source_mesh or not target_mesh:
            report["targets"][tag] = {"error": "missing mesh"}
            continue
        target_rig, target_status = configure_rig(
            "IK_Zombie_" + tag + "_Run", target_mesh, "mixamorig_Hips", TARGET_CHAINS)
        rtg, mappings = configure_retargeter(
            target["rtg"], source_rig, target_rig, source_mesh, target_mesh)
        unreal.EditorAssetLibrary.make_directory(OUT_ROOT + "/" + tag)
        batch = retarget_one(rtg, target["source_anim"], source_mesh, target_mesh, tag)
        report["targets"][tag] = {
            "target_rig": target_rig.get_path_name(),
            "target_chains": target_status,
            "retargeter": rtg.get_path_name(),
            "mappings": mappings,
            "batch": batch,
        }
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2, default=str)
    log("REPORT_WRITTEN " + REPORT)


main()

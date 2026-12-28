"""Build IK Rig + IK Retargeter assets and bake UAL2 zombie clips onto the imported Mixamo rigs."""
import json
import os
import unreal

PROJECT = r"C:\Users\Zrald\Documents\Unreal Projects\MyProject"
REPORT = os.path.join(PROJECT, "Intermediate", "zombie_retarget_report.json")
RIG_DIR = "/Game/RuinedCity/Zombies/Retarget/Rigs"
OUT_ROOT = "/Game/RuinedCity/Zombies/Retarget/Animations"
SOURCE_MESH_PATH = "/Game/RuinedCity/Zombies/AnimSource/UAL2_Standard/SkeletalMeshes/UAL2_Standard.UAL2_Standard"
SOURCE_ANIMS = [
    "/Game/RuinedCity/Zombies/AnimSource/UAL2_Standard/SkeletalMeshes/UAL2_StandardZombie_Scratch.UAL2_StandardZombie_Scratch",
    "/Game/RuinedCity/Zombies/AnimSource/UAL2_Standard/SkeletalMeshes/UAL2_StandardZombie_Idle_Loop.UAL2_StandardZombie_Idle_Loop",
    "/Game/RuinedCity/Zombies/AnimSource/UAL2_Standard/SkeletalMeshes/UAL2_StandardZombie_Walk_Fwd_Loop.UAL2_StandardZombie_Walk_Fwd_Loop",
]
TARGETS = [
    {
        "tag": "Walker",
        "mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Main/SkeletalMeshes/tripo_part_0.tripo_part_0",
        "rig": "IK_Zombie_Walker",
        "rtg": "RTG_UAL2_To_Zombie_Walker",
        "suffix": "_Walker",
    },
    {
        "tag": "Runner",
        "mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Crawler/SkeletalMeshes/SK_Zombie_Crawler.SK_Zombie_Crawler",
        "rig": "IK_Zombie_Runner",
        "rtg": "RTG_UAL2_To_Zombie_Runner",
        "suffix": "_Runner",
    },
    {
        "tag": "Brute",
        "mesh": "/Game/RuinedCity/Zombies/SK_Zombie_Variant/SkeletalMeshes/SK_Zombie_Variant.SK_Zombie_Variant",
        "rig": "IK_Zombie_Brute",
        "rtg": "RTG_UAL2_To_Zombie_Brute",
        "suffix": "_Brute",
    },
]
# Logical chain names intentionally match between source and target so exact/fuzzy auto-map has a stable fallback.
SOURCE_CHAINS = [
    ("Spine", "spine_01", "spine_03"),
    ("Neck", "neck_01", "Head"),
    ("LeftArm", "clavicle_l", "hand_l"),
    ("RightArm", "clavicle_r", "hand_r"),
    ("LeftLeg", "thigh_l", "foot_l"),
    ("RightLeg", "thigh_r", "foot_r"),
    ("LeftFoot", "foot_l", "ball_l"),
    ("RightFoot", "foot_r", "ball_r"),
]
TARGET_CHAINS = [
    ("Spine", "mixamorig_Spine", "mixamorig_Spine2"),
    ("Neck", "mixamorig_Neck", "mixamorig_Head"),
    ("LeftArm", "mixamorig_LeftShoulder", "mixamorig_LeftHand"),
    ("RightArm", "mixamorig_RightShoulder", "mixamorig_RightHand"),
    ("LeftLeg", "mixamorig_LeftUpLeg", "mixamorig_LeftFoot"),
    ("RightLeg", "mixamorig_RightUpLeg", "mixamorig_RightFoot"),
    ("LeftFoot", "mixamorig_LeftFoot", "mixamorig_LeftToeBase"),
    ("RightFoot", "mixamorig_RightFoot", "mixamorig_RightToeBase"),
]


def log(msg):
    unreal.log("RCZOMBIE_RETARGET: " + str(msg))


def save(asset):
    try:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
    except Exception as exc:
        log("save failed %s: %s" % (asset, exc))


def load_or_create(package_path, asset_name, asset_class, factory):
    package_path = package_path.rstrip("/")
    asset_path = package_path + "/" + asset_name + "." + asset_name
    asset = unreal.load_asset(asset_path)
    if asset:
        return asset
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, package_path, asset_class, factory)


def clear_retarget_chains(controller):
    for chain in list(controller.get_retarget_chains()):
        try:
            name = chain.get_editor_property("chain_name")
        except Exception:
            try:
                name = chain.chain_name
            except Exception:
                name = chain
        try:
            controller.remove_retarget_chain(name)
        except Exception as exc:
            log("remove_retarget_chain %s failed: %s" % (name, exc))


def configure_rig(package_path, asset_name, mesh, root_bone, chains):
    rig = load_or_create(package_path, asset_name, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    if not rig:
        raise RuntimeError("failed to create IK rig " + asset_name)
    controller = unreal.IKRigController.get_controller(rig)
    if not controller.set_skeletal_mesh(mesh):
        log("set_skeletal_mesh returned false for " + asset_name)
    clear_retarget_chains(controller)
    if not controller.set_retarget_root(root_bone):
        log("set_retarget_root returned false for " + asset_name + " root=" + root_bone)
    chain_status = {}
    for chain_name, start_bone, end_bone in chains:
        try:
            created = controller.add_retarget_chain(chain_name, start_bone, end_bone, "None")
            chain_status[chain_name] = {
                "created": str(created),
                "start_ok": controller.set_retarget_chain_start_bone(chain_name, start_bone),
                "end_ok": controller.set_retarget_chain_end_bone(chain_name, end_bone),
            }
        except Exception as exc:
            chain_status[chain_name] = {"error": type(exc).__name__ + ": " + str(exc)}
    save(rig)
    return rig, chain_status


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
        log("auto_map_chains exact failed for %s: %s" % (asset_name, exc))
    mappings = {}
    for chain_name, _, _ in TARGET_CHAINS:
        try:
            controller.set_source_chain(chain_name, chain_name)
        except Exception as exc:
            log("set_source_chain %s failed for %s: %s" % (chain_name, asset_name, exc))
        try:
            mappings[chain_name] = str(controller.get_source_chain(chain_name))
        except Exception as exc:
            mappings[chain_name] = "ERR " + str(exc)
    save(rtg)
    return rtg, mappings


def retarget_batch(rtg, source_mesh, target_mesh, target_path, suffix):
    asset_subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    assets = []
    missing = []
    for path in SOURCE_ANIMS:
        try:
            data = asset_subsystem.find_asset_data(path)
            if data and data.is_valid():
                assets.append(data)
            else:
                missing.append(path)
        except Exception:
            missing.append(path)
    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property("assets_to_retarget", assets)
    inputs.set_editor_property("source_mesh", source_mesh)
    inputs.set_editor_property("target_mesh", target_mesh)
    inputs.set_editor_property("ik_retarget_asset", rtg)
    inputs.set_editor_property("search", "")
    inputs.set_editor_property("replace", "")
    inputs.set_editor_property("prefix", "RC_")
    inputs.set_editor_property("suffix", suffix)
    inputs.set_editor_property("target_path", target_path)
    inputs.set_editor_property("use_source_path", False)
    inputs.set_editor_property("include_referenced_assets", False)
    inputs.set_editor_property("overwrite_existing_files", True)
    results = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    saved = []
    for result in results or []:
        try:
            obj = result.get_asset()
            if obj:
                unreal.EditorAssetLibrary.save_loaded_asset(obj)
                saved.append(obj.get_path_name())
        except Exception as exc:
            log("save retargeted asset failed for %s: %s" % (result, exc))
    return {
        "missing_inputs": missing,
        "result_paths": [str(r.package_name) for r in results] if results else [],
        "result_names": [str(r.asset_name) for r in results] if results else [],
        "saved": saved,
    }


def main():
    unreal.EditorAssetLibrary.make_directory(RIG_DIR)
    unreal.EditorAssetLibrary.make_directory(OUT_ROOT)
    report = {"source_mesh": SOURCE_MESH_PATH, "targets": {}}
    source_mesh = unreal.load_asset(SOURCE_MESH_PATH)
    if not source_mesh:
        raise RuntimeError("source mesh missing " + SOURCE_MESH_PATH)
    source_rig, source_chains = configure_rig(
        RIG_DIR, "IK_UAL2_Standard", source_mesh, "pelvis", SOURCE_CHAINS)
    report["source_rig"] = source_rig.get_path_name()
    report["source_chains"] = source_chains
    asset_subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    for target in TARGETS:
        tag = target["tag"]
        target_mesh = unreal.load_asset(target["mesh"])
        if not target_mesh:
            report["targets"][tag] = {"error": "missing target mesh " + target["mesh"]}
            continue
        target_rig, target_chains = configure_rig(
            RIG_DIR, target["rig"], target_mesh, "mixamorig_Hips", TARGET_CHAINS)
        rtg, mappings = configure_retargeter(
            target["rtg"], source_rig, target_rig, source_mesh, target_mesh)
        out_dir = OUT_ROOT + "/" + tag
        unreal.EditorAssetLibrary.make_directory(out_dir)
        batch = retarget_batch(rtg, source_mesh, target_mesh, out_dir, target["suffix"])
        report["targets"][tag] = {
            "mesh": target_mesh.get_path_name(),
            "target_rig": target_rig.get_path_name(),
            "target_chains": target_chains,
            "retargeter": rtg.get_path_name(),
            "mappings": mappings,
            "batch": batch,
        }
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2, default=str)
    log("REPORT_WRITTEN " + REPORT)


main()

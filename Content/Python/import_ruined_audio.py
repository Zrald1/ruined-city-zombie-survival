"""import_ruined_audio.py -- import the 30 Ruined City WAV cues as SoundWave assets.

Runs in the pythonscript commandlet (works headless with -nullrhi):

    UnrealEditor-Cmd.exe <uproject> -run=pythonscript ^
        -script="Content/Python/import_ruined_audio.py" -unattended -nop4 -nullrhi -stdout

Sources : SourceAssets/RuinedCity/Audio/<name>.wav
Dest    : /Game/RuinedCity/Audio/<name>  (USoundWave, replace_existing, saved)
Looping : sfx_rifle_loop + amb_city_loop get the SoundWave `looping` flag.

Any missing source file, failed import or missing asset raises: the commandlet
must fail loudly rather than leave the game silent.
"""
import json
import os

import unreal

DEST = "/Game/RuinedCity/Audio"
PROJECT_DIR = unreal.Paths.project_dir()
SRC_DIR = os.path.join(PROJECT_DIR, "SourceAssets", "RuinedCity", "Audio")
REPORT = os.path.join(PROJECT_DIR, "Intermediate", "ruined_audio_import_report.json")

SOUNDS = [
    # soldier voice
    "vo_hurt_1", "vo_hurt_2", "vo_hurt_3",
    "vo_bitten_1", "vo_bitten_2", "vo_bitten_3",
    "vo_fire_1", "vo_fire_2", "vo_fire_3",
    "vo_reload_1", "vo_reload_2",
    "vo_empty_1",
    "vo_run_1",
    "vo_tired_1",
    "vo_death_1",
    # effects
    "sfx_rifle_loop",
    "sfx_shot_1", "sfx_shot_2", "sfx_shot_3",
    "sfx_reload",
    "sfx_dry",
    "sfx_step_1", "sfx_step_2", "sfx_step_3",
    "sfx_bite",
    "sfx_knife_swing",
    "sfx_knife_hit",
    "sfx_grenade_explosion",
    "sfx_grenade_bounce",
    "sfx_flashlight_click",
    "sfx_zombie_growl_1", "sfx_zombie_growl_2",
    "sfx_zombie_attack",
    "sfx_zombie_death",
    "sfx_horde_alert",
    "sfx_wolf_howl",
    "amb_city_loop",
]

LOOPING = ["sfx_rifle_loop", "amb_city_loop"]


def log(msg):
    unreal.log("RC-Audio: " + str(msg))
    print("RC-Audio: " + str(msg))


def err(msg):
    unreal.log_error("RC-Audio: " + str(msg))
    print("RC-Audio ERROR: " + str(msg))


def asset_path(name):
    return "%s/%s" % (DEST, name)


def force_inline_loading(wave):
    """Keep the short cues fully decoded in memory.

    Streamed SoundWaves are only prefetched shortly before playback, which adds
    audible start latency to one-shots (and to the first gunshot loop start).
    The enum moved around between engine versions, so resolve it defensively;
    a miss is a warning, never a failed import.
    """
    enum = getattr(unreal, "SoundWaveLoadingBehavior", None)
    if enum is None:
        log("SoundWaveLoadingBehavior enum not exposed; leaving loading behavior default")
        return
    for value_name in ("FORCE_INLINE", "ForceInline"):
        value = getattr(enum, value_name, None)
        if value is None:
            continue
        try:
            wave.set_editor_property("loading_behavior", value)
            if wave.get_editor_property("loading_behavior") != value:
                log("loading_behavior did not stick (ignored)")
        except Exception as exc:  # noqa: BLE001 - purely an optimisation
            log("could not set loading_behavior (ignored): %s" % exc)
        return
    log("SoundWaveLoadingBehavior.FORCE_INLINE missing; leaving loading behavior default")


def source_path(name):
    """Top-level SourceAssets/RuinedCity/Audio/<name>.wav, with a fallback to
    Audio/originals/ (the ElevenLabs CLI output folder) for cues that have not
    been promoted to the top level yet, e.g. sfx_flashlight_click."""
    primary = os.path.join(SRC_DIR, name + ".wav")
    if os.path.isfile(primary):
        return primary
    return os.path.join(SRC_DIR, "originals", name + ".wav")


def import_one(name, source):
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = DEST
    task.destination_name = name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    path = asset_path(name)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        raise RuntimeError("import produced no asset for %s (%s)" % (name, source))
    wave = unreal.EditorAssetLibrary.load_asset(path)
    if not isinstance(wave, unreal.SoundWave):
        raise RuntimeError("%s is %s, expected SoundWave" % (path, type(wave).__name__))
    return wave


def main():
    missing = [n for n in SOUNDS if not os.path.isfile(source_path(n))]
    if missing:
        raise RuntimeError("missing WAV source files in %s: %s" % (SRC_DIR, ", ".join(missing)))

    unreal.EditorAssetLibrary.make_directory(DEST)

    imported = []
    for name in SOUNDS:
        wave = import_one(name, source_path(name))
        loop = name in LOOPING
        try:
            wave.set_editor_property("looping", loop)
        except Exception as exc:
            raise RuntimeError("could not set looping on %s: %s" % (name, exc))
        if bool(wave.get_editor_property("looping")) != loop:
            raise RuntimeError("looping flag did not stick on %s" % name)
        # Short cues: load fully into memory instead of streaming from disk.
        force_inline_loading(wave)
        if not unreal.EditorAssetLibrary.save_asset(asset_path(name), False):
            raise RuntimeError("could not save %s" % asset_path(name))
        imported.append({
            "name": name,
            "asset": asset_path(name),
            "looping": loop,
            "duration": round(float(wave.get_editor_property("duration")), 3),
        })
        log("imported %s (looping=%s)" % (name, loop))

    report = {"destination": DEST, "count": len(imported), "sounds": imported}
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("RUINED_AUDIO_REPORT=" + json.dumps(report))
    log("done: %d SoundWave assets in %s" % (len(imported), DEST))


main()

"""Respiración / fatiga / dolor del operador -> /Game/_main/audio/player/ (IW9 primero, IW8 después).
UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/import_mw19_audio_player.py -nullrhi -unattended -AllowCommandletAudio
"""
import os
import re
import unreal

IW9 = r"D:/Unreal Assets/Sounds"
IW8 = r"D:/greyhound/exported_files/modern_warfare_4/sounds"
DEST = "/Game/_main/audio/player"

dirs9 = [IW9 + "/player"]
dirs8 = [IW8 + "/vo_efforts/plr"]
BREATH = (r"^plr_breath_(sprint_inh|sprint_exh|sprint_rec_inh|sprint_rec_exh|run_inh|run_exh|run_rec_inh|run_rec_exh|"
          r"land_hi|land_lo|jump|mantle|pain_init|pain_ong_inh|pain_ong_exh|pain_rec_inh|pain_rec_exh|better|"
          r"idle_walk_inh|idle_walk_exh)(_\d+)?\.wav$")
# Ropa de fatiga del jugador (IW9): al empezar y al terminar el sprint.
FAT9 = IW9 + "/core/fly/mvmt/cloth/sprint"
FATIGUE = r"^iw9_mvmtstep_fatigue_light_plr_(sprint_pre|sprint_post|super_sprint_pre)_\d+\.wav$"

found = {}  # nombre -> ruta (IW9 gana)
for order, ds in ((0, dirs8), (1, dirs9)):  # IW8 primero, IW9 pisa
    for d in ds:
        if os.path.isdir(d):
            for f in os.listdir(d):
                if re.match(BREATH, f):
                    found[f[:-4]] = os.path.join(d, f)
if os.path.isdir(FAT9):
    for f in os.listdir(FAT9):
        if re.match(FATIGUE, f):
            found[f[:-4]] = os.path.join(FAT9, f)

tasks, skipped = [], 0
for name, path in sorted(found.items()):
    if unreal.EditorAssetLibrary.does_asset_exist(f"{DEST}/{name}"):
        skipped += 1
        continue
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", False)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    tasks.append(t)
unreal.log(f"[PLAYERAUDIO] total={len(found)} existentes={skipped} a_importar={len(tasks)}")
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
unreal.log("[PLAYERAUDIO] importados=%d" % sum(1 for t in tasks if t.get_editor_property("imported_object_paths")))

"""Hitmarkers y capas de impacto en carne (MW19 / IW8 primero, IW9 solo si falta).
UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/import_mw19_audio_hitmarkers.py -nullrhi -unattended -AllowCommandletAudio

/Game/_main/audio/hitmarkers/  mp_hit_marker_v2a/v2c (estándar), mrk_headshot_5/6 (capa de headshot),
                               iw8_killsound_test_141 (baja)
/Game/_main/audio/impacts/     blt_imp_flesh_npc_head/torso + capas lyr (carne, 3D en el punto de impacto),
                               blt_imp_flesh_kill_head_accent (solo IW9: no existe en IW8)
"""
import os
import re
import unreal

IW8 = r"D:/greyhound/exported_files/modern_warfare_4/sounds"
IW9 = r"D:/Unreal Assets/Sounds"

# (carpeta destino, regex del nombre, carpetas IW8, carpetas IW9)
GROUPS = [
    ("/Game/_main/audio/hitmarkers", r"^mp_hit_marker_v2[ac]\.wav$", [IW8 + "/impacts/alert"], [IW9 + "/core/prj/impacts/alert"]),
    ("/Game/_main/audio/hitmarkers", r"^mrk_headshot_[56]\.wav$", [IW8 + "/impacts/bullet"], []),
    ("/Game/_main/audio/hitmarkers", r"^iw8_killsound_test_141\.wav$", [IW8 + "/impacts/alert"], []),
    ("/Game/_main/audio/impacts", r"^blt_imp_flesh_npc_(lyr_)?(head|torso)_\d+\.wav$", [IW8 + "/impacts/ballistic"],
     [IW9 + "/core/prj/impacts/ballistic"]),
    ("/Game/_main/audio/impacts", r"^blt_imp_flesh_kill_head_accent_\d+\.wav$", [IW8 + "/impacts/ballistic"],
     [IW9 + "/core/prj/impacts/bullet/plr"]),
]

tasks, skipped, report = [], 0, []
for dest, pattern, dirs8, dirs9 in GROUPS:
    found = {}  # nombre -> (ruta, origen); IW8 gana
    for origin, ds in (("IW9", dirs9), ("IW8", dirs8)):  # IW9 primero, IW8 pisa
        for d in ds:
            if os.path.isdir(d):
                for f in os.listdir(d):
                    if re.match(pattern, f) and not f.endswith("_armor.wav"):
                        found[f[:-4]] = (os.path.join(d, f), origin)
    for name, (path, origin) in sorted(found.items()):
        report.append(f"{origin} {dest}/{name}")
        if unreal.EditorAssetLibrary.does_asset_exist(f"{dest}/{name}"):
            skipped += 1
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", path)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("replace_existing", False)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        tasks.append(t)

for line in report:
    unreal.log(f"[HITAUDIO] {line}")
unreal.log(f"[HITAUDIO] total={len(report)} existentes={skipped} a_importar={len(tasks)}")
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
unreal.log("[HITAUDIO] importados=%d" % sum(1 for t in tasks if t.get_editor_property("imported_object_paths")))

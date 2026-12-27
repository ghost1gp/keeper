"""Vida (MW19): manchas de sangre / dolor / muerte y sonidos de daño recibido y puertas de la muerte.
UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/import_health_assets.py -nullrhi -unattended -AllowCommandletAudio
"""
import os
import re
import unreal

UI = "D:/Unreal Assets/UI Other"
DD = "D:/Unreal Assets/systems/deaths_door"
IMP = "D:/greyhound/exported_files/modern_warfare_4/sounds/impacts"
TEX = "/Game/_main/ui/pain"
SND = "/Game/_main/audio/health"

files = [(f"{UI}/{n}.png", TEX) for n in ("ui_player_pain_blood_overlay", "ui_player_pain_damage_overlay", "ui_player_pain_impact_overlay",
                                          "ui_player_pain_deathsdoor_pulse_overlay", "ui_player_death_overlay", "ui_player_death_tunnel_overlay")]
for d, pat in ((DD, r"^(sys_deaths_door_(initial_impact|intro_impact_low|tinnitus_01)|deaths_door_(lp_01|exit_2|plr_impact_\d+)|player_death)\.wav$"),
               (IMP + "/ballistic", r"^blt_imp_flesh_(lyr_)?plr_(\d+|lfe)\.wav$"), (IMP + "/flesh", r"^bullet_flesh_plr_head_\d+\.wav$")):
    files += [(f"{d}/{f}", SND) for f in sorted(os.listdir(d)) if re.match(pat, f)]

tasks = []
for path, dest in files:
    name = os.path.splitext(os.path.basename(path))[0]
    if unreal.EditorAssetLibrary.does_asset_exist(f"{dest}/{name}"):
        continue
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", dest), ("destination_name", name), ("replace_existing", False), ("automated", True), ("save", True)):
        t.set_editor_property(k, v)
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for path, dest in files:
    name = os.path.splitext(os.path.basename(path))[0]
    a = unreal.load_asset(f"{dest}/{name}")
    if isinstance(a, unreal.Texture2D):
        for k, v in (("compression_settings", unreal.TextureCompressionSettings.TC_BC7), ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS),
                     ("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI), ("srgb", True), ("never_stream", True)):
            a.set_editor_property(k, v)
        unreal.EditorAssetLibrary.save_loaded_asset(a)
    elif isinstance(a, unreal.SoundWave) and name == "deaths_door_lp_01":
        a.set_editor_property("looping", True)
        unreal.EditorAssetLibrary.save_loaded_asset(a)
    if not a:
        unreal.log_error(f"[VIDA] falta {dest}/{name}")
unreal.log(f"[VIDA] {len(files)} archivos, {len(tasks)} importados")

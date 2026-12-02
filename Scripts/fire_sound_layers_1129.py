# Capas de disparo con la cadena de alias de MW19 (Greyhound, weapon_ar_mike4/akilo47.all.sabs.csv), usando por ahora
# los wav de MWII (D:/Unreal Assets/Sounds) porque los del jugador de MW19 solo están dentro de los .sabs.
#   Último tiro (weap_*_fire_last_plr): estampido y mecánica propios en lugar de los normales.
#     M4: weap_iw9_mike4_fire_plr_last_shot_01-03 + weap_mike4_fire_plr_last_mech(_ads)_01-03.
#     Kastov: MWII no trae last_shot del akilo: sigue con Shot / Mech.
#   Aire del ambiente (weap_*_fire_plr_atmo): MW19 usa weap_ar_fire_plr_atmo_int1 adentro para la M4 y el AK.
#     Afuera MW19 usa ext1 de cada arma (weap_ar2_* la M4, weap_ar_* el AK), que no están en MWII; afuera queda la cola
#     de las reflexiones (Reflections.Distant), así que AtmoExterior se deja vacío.
import os, unreal
SND = "D:/Unreal Assets/Sounds/wpn"
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

def wavs(folder, prefix, n):
    return ["%s/%s/%s_%02d.wav" % (SND, folder, prefix, i) for i in range(1, n + 1)]

def import_files(files, dest, submix=None):
    tasks = []
    for f in files:
        if not os.path.exists(f):
            unreal.log_warning("[FIRELAYERS] falta " + f)
            continue
        t = unreal.AssetImportTask()
        t.filename = f; t.destination_path = dest; t.automated = True; t.replace_existing = True; t.save = True
        tasks.append(t)
    AT.import_asset_tasks(tasks)
    out = [unreal.load_asset(p) for t in tasks for p in t.imported_object_paths]
    for s in out:
        if submix is not None:
            s.set_editor_property("sound_submix_object", submix)
            EAL.save_loaded_asset(s)
    return out

atmo_int = import_files(wavs("atmo/interior/ar", "weap_ar_fire_plr_atmo_int1", 4), "/Game/_main/audio/atmo")

m4 = unreal.load_asset("/Game/_main/DA_Weapon_M4")
fs = m4.get_editor_property("fire_sounds")
shot = list(fs.get_editor_property("shot"))
mech = list(fs.get_editor_property("mech"))
sub_shot = shot[0].get_editor_property("sound_submix_object") if shot else None
sub_mech = mech[0].get_editor_property("sound_submix_object") if mech else None
A = "/Game/_main/audio/mike4"
fs.set_editor_property("last_shot_fire", import_files(wavs("ar_mike4", "weap_iw9_mike4_fire_plr_last_shot", 3), A, sub_shot))
fs.set_editor_property("last_shot_mech", import_files(wavs("ar_mike4", "weap_mike4_fire_plr_last_mech", 3), A, sub_mech))
fs.set_editor_property("last_shot_mech_ads", import_files(wavs("ar_mike4", "weap_mike4_fire_plr_last_mech_ads", 3), A, sub_mech))
fs.set_editor_property("atmo_interior", atmo_int)
m4.set_editor_property("fire_sounds", fs)
EAL.save_loaded_asset(m4)

k = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
kfs = k.get_editor_property("fire_sounds")
kfs.set_editor_property("atmo_interior", atmo_int)
k.set_editor_property("fire_sounds", kfs)
EAL.save_loaded_asset(k)

fs = m4.get_editor_property("fire_sounds")
unreal.log("[FIRELAYERS] M4 last_fire=%d last_mech=%d/%d atmo_int=%d | Kastov atmo_int=%d" % (
    len(fs.get_editor_property("last_shot_fire")), len(fs.get_editor_property("last_shot_mech")),
    len(fs.get_editor_property("last_shot_mech_ads")), len(fs.get_editor_property("atmo_interior")),
    len(k.get_editor_property("fire_sounds").get_editor_property("atmo_interior"))))

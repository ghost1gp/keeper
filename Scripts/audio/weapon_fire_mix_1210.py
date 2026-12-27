# Bus de disparo de las armas (2026-12-10). Commandlet pythonscript (ver Docs/WEAPON_AUDIO.md):
#   1. Crea /Game/_main/audio/mix/SMX_WeaponFire (bus del arma) y SMX_WeaponReverb (bus de envío a la reverb de sala).
#      Las cadenas DSP (compresor + limitador / pasa-altos + reverb) las arma AMW19Character::GetWeaponFireSubmix en tiempo
#      de ejecución con UAudioMixerBlueprintLibrary::AddSubmixEffect: así se calibran en vivo con snd_weaponComp* y
#      snd_reverb* sin tocar assets.
#   2. Rutea al bus todas las capas cercanas de disparo de Kastov, M4 y MP5 (antes estampido y mecánica iban a
#      SM_WeaponTail, una reverb fija de 2 s, y el LFE y los clics directo al master: el compresor no los juntaba).
#   3. Re-balance por capa: LFE +3 dB, mecánica -5 dB (respecto de los valores anteriores).
import os
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MIX = "/Game/_main/audio/mix"
LOG = []


def log(s):
    LOG.append(str(s))
    unreal.log("[WPNMIX] " + str(s))


def submix(name):
    path = MIX + "/" + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    s = AT.create_asset(name, MIX, unreal.SoundSubmix, unreal.SoundSubmixFactory())
    EAL.save_loaded_asset(s)
    log("creado " + path)
    return s


fire = submix("SMX_WeaponFire")
rvb = submix("SMX_WeaponReverb")

LFE_DB, MECH_DB = 3.0, -5.0
LAYERS = ("shot", "shot_lfe", "mech", "mech_ads", "first_shot", "first_shot_ads", "low_ammo", "low_ammo_ads", "last_shot",
          "last_shot_ads", "last_shot_fire", "last_shot_mech", "last_shot_mech_ads", "dry_fire", "dry_fire_ads")
# Valores de partida (iguales en las tres armas, ver Saved/Logs/weapon_fire_mix_1210.txt). Fijos para que el script se
# pueda correr de nuevo sin acumular dB.
BASE_LFE, BASE_MECH = 1.6, 0.32
for n in ("Kastov762", "M4", "MP5"):
    w = unreal.load_asset("/Game/_main/DA_Weapon_" + n)
    fs = w.get_editor_property("fire_sounds")
    routed = 0
    for k in LAYERS:
        for s in fs.get_editor_property(k):
            if s and s.get_editor_property("sound_submix_object") != fire:
                s.set_editor_property("sound_submix_object", fire)
                s.set_editor_property("enable_base_submix", True)
                EAL.save_loaded_asset(s)
                routed += 1
    lfe0, mech0 = fs.get_editor_property("lfe_volume"), fs.get_editor_property("mech_volume")
    lfe1 = BASE_LFE * 10 ** (LFE_DB / 20)
    mech1 = BASE_MECH * 10 ** (MECH_DB / 20)
    fs.set_editor_property("lfe_volume", lfe1)
    fs.set_editor_property("mech_volume", mech1)
    w.set_editor_property("fire_sounds", fs)
    EAL.save_loaded_asset(w)
    log("%s: %d sonidos al bus; LFE %.3f -> %.3f (+%.0f dB), mecánica %.3f -> %.3f (%.0f dB), estampido %.2f" % (
        n, routed, lfe0, lfe1, LFE_DB, mech0, mech1, MECH_DB, fs.get_editor_property("shot_volume")))


# El retorno de la reverb entra al bus del arma: el limitador ve el disparo entero (estampido + sala) y la ráfaga no satura.
# ParentSubmix es de solo lectura desde Python: lo cambia el comando snd_setSubmixParent (MW19Character.cpp).
if rvb.get_editor_property("parent_submix") != fire:
    unreal.SystemLibrary.execute_console_command(None, "snd_setSubmixParent %s %s" % (rvb.get_path_name(), fire.get_path_name()))
    EAL.save_loaded_asset(rvb, False)
log("SMX_WeaponReverb padre: %s" % rvb.get_editor_property("parent_submix"))
open(os.path.join(unreal.Paths.project_saved_dir(), "Logs", "weapon_fire_mix_1210.txt"), "w").write("\n".join(LOG))

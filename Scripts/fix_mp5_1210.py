# Correcciones de la MP5 tras la prueba en el editor (2026-12-10, segunda ronda). Corre después de setup_mp5.py
# (setup_mp5.py lo llama al final). Mismo uso: commandlet pythonscript con -AllowCommandletAudio.
#   1. Ritmo 0,75 s y arco "U" de cadera solo en esta arma (bHipJogArc).
#   2. Menos recoil y menos gun kick desde la cadera (HipRecoilScale + Feel de cadera).
#   3. ADSViewmodelFOV +4°.
#   4. Sonidos de MW19 (alias de weapon_sm_mpapa5.all.sabs.csv) que hay exportados, y foley de recarga alineado al
#      movimiento de j_charging_handle de los clips del arma (medido con Scripts/anim/measure_mp5_bolt.py).
#   5. Agarre de la mano izquierda en el Data Asset (medido con cg_leftGripFromAsset 0 + [LGRIP]).
import os
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SND = "D:/Unreal Assets/Sounds/wpn"
GH = "D:/greyhound/exported_files/modern_warfare_4/sounds"
A = "/Game/_main/audio/mpapa5"
P = "vm_sm_mpapa5_"
LOG = []


def log(s):
    LOG.append(str(s))
    unreal.log("[MP5FIX] " + str(s))


def import_layer(files, dest, like):
    tasks = []
    for f in files:
        if not os.path.exists(f):
            log("FALTA " + f)
            continue
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = dest
        t.automated = True
        t.replace_existing = True
        t.save = True
        tasks.append(t)
    AT.import_asset_tasks(tasks)
    out = [unreal.load_asset(p) for t in tasks for p in t.imported_object_paths]
    submix = like[0].get_editor_property("sound_submix_object") if like else None
    for s in out:
        if submix is not None:
            s.set_editor_property("sound_submix_object", submix)
            EAL.save_loaded_asset(s)
    return out


w = unreal.load_asset("/Game/_main/DA_Weapon_MP5")
m4 = unreal.load_asset("/Game/_main/DA_Weapon_M4")
m4fs = m4.get_editor_property("fire_sounds")

# ---- 1. Movimiento de cadera de mp5-movement.mp4 solo en la MP5 ----
w.set_editor_property("hip_jog_arc", True)

# ---- 2. Recoil de cadera ----
# Antes: 48,91 °/s x AimKickScale 0,57 = 27,9 °/s en cadera contra 5,4 °/s en ADS (x0,194): 5 veces más. Con 0,5 queda en
# 13,9 °/s (2,6 veces el de ADS). El gun kick visual de cadera baja ~35-40 % y la trepada sostenida de la ráfaga (giro del
# brazo y cabeceo de la muñeca) se limita como en la Kastov.
stats = w.get_editor_property("stats")
rec = stats.get_editor_property("recoil")
rec.set_editor_property("hip_recoil_scale", 0.5)
stats.set_editor_property("recoil", rec)
w.set_editor_property("stats", stats)
feel = w.get_editor_property("feel")
for k, v in (("kick_rot_hip", 0.6), ("kick_back_hip", 0.55), ("kick_up", 0.05), ("kick_roll_hip", 0.5),
             ("hip_rise_stack_max", 0.4), ("hip_rise_burst_max", 0.25), ("hip_wrist_burst_rise_max", 0.45)):
    log("feel %s: %.3f -> %.3f" % (k, feel.get_editor_property(k), v))
    feel.set_editor_property(k, v)
w.set_editor_property("feel", feel)

# ---- 3. FOV del viewmodel en ADS +4° ----
fov = w.get_editor_property("ads_viewmodel_fov")
w.set_editor_property("ads_viewmodel_fov", fov + 4.0)
log("ads_viewmodel_fov %.1f -> %.1f" % (fov, fov + 4.0))

# ---- 5. Agarre de la mano izquierda (muñeca j_wrist_le en espacio de j_gun, pose de reposo de la MP5) ----
w.set_editor_property("has_left_hand_grip", True)
w.set_editor_property("left_hand_grip_location", unreal.Vector(1.1935, -4.7162, -0.8041))
w.set_editor_property("left_hand_grip_rotation", unreal.Rotator(roll=-128.1047, pitch=-11.9319, yaw=30.7780))

# ---- 4a. Disparo: alias de MW19 (weapon_sm_mpapa5.all.sabs.csv) ----
fs = w.get_editor_property("fire_sounds")
W8 = SND + "/iw8_mpapa5/"
lfe = import_layer([W8 + "weap_mpapa5_fire_plr_lfe.wav"], A + "/iw8", list(m4fs.get_editor_property("shot_lfe")))
if lfe:
    fs.set_editor_property("shot_lfe", lfe)
first = import_layer([W8 + "weap_mpapa5_fire_first_plr_%02d.wav" % i for i in range(1, 7)], A + "/iw8", list(m4fs.get_editor_property("first_shot")))
first_ads = import_layer([W8 + "weap_mpapa5_fire_first_plr_ads_%02d.wav" % i for i in range(1, 7)], A + "/iw8", list(m4fs.get_editor_property("first_shot_ads")))
if first:
    fs.set_editor_property("first_shot", first)
    fs.set_editor_property("last_shot", first)
if first_ads:
    fs.set_editor_property("first_shot_ads", first_ads)
    fs.set_editor_property("last_shot_ads", first_ads)
atmo_like = list(m4fs.get_editor_property("atmo_exterior")) or list(m4fs.get_editor_property("echo_near"))
ext = import_layer([SND + "/atmo/exterior/smg/weap_smg_fire_plr_atmo_ext1_%02d.wav" % i for i in range(1, 7)], A + "/iw8", atmo_like)
inn = import_layer([SND + "/atmo/interior/smg/weap_smg_fire_plr_atmo_int1_%02d.wav" % i for i in range(1, 7)], A + "/iw8", atmo_like)
fs.set_editor_property("atmo_exterior", ext)
fs.set_editor_property("atmo_interior", inn)
W7 = SND + "/iw8_mpapa7/"
dry = import_layer([W7 + "weap_mpapa7_deadtrigger_plr_%02d.wav" % i for i in range(1, 7)], A + "/iw8", list(m4fs.get_editor_property("dry_fire")))
dry_ads = import_layer([W7 + "weap_mpapa7_deadtrigger_plr_ads_%02d.wav" % i for i in range(1, 7)], A + "/iw8", list(m4fs.get_editor_property("dry_fire_ads")))
fs.set_editor_property("dry_fire", dry)
fs.set_editor_property("dry_fire_ads", dry_ads)
# Faltan en la exportación de Greyhound (no hay copia en el disco): weap_mpapa5_fire_plr_01..06, _fire_plr_mech_01..06 (+ads),
# _disconnector_plr_01..06 (+ads). Quedan las capas anteriores (shot / mech / low_ammo).
for f in ("shot", "mech", "mech_ads", "low_ammo", "low_ammo_ads"):
    log("sin MW19 para %s: queda %s" % (f, [s.get_name() for s in fs.get_editor_property(f)][:2]))
w.set_editor_property("fire_sounds", fs)
for group in (lfe, first, first_ads):
    for s in group:
        s.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
        s.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        EAL.save_loaded_asset(s)
log("disparo MW19: lfe %d, first %d+%d, atmo %d+%d, vacío %d+%d" % (len(lfe), len(first), len(first_ads), len(ext), len(inn), len(dry), len(dry_ads)))

# ---- 4b. Foley de recarga ----
# j_charging_handle (clips del arma, 60 Hz): recarga vacía y táctica: la manija va atrás entre 0,17 y 0,27 s (traba arriba a
# 0,26) y vuelve de golpe entre 2,33 y 2,42 s (tope adelante: 2,41 vacía, 2,39 táctica). raise_first: golpe adelante 0,58-0,67 s
# (tope 0,655). Cada sonido empieza su ataque (primer pico > 50 %, Scripts/audio/wav_onset.ps1) en ese cuadro:
#   cue = instante del tope - ataque del .wav.
# El cierre usa el golpe de MW19 (wfoly_pi_mpapa5_raise_first_closebolt_01, ataque 0,021 s): es la misma palmada HK.
# La apertura queda con p02_*_retract (no hay boltopen de MW19 exportado: ataque 0,077 / 0,066 s).
R8 = GH + "/reloads/iw8_mpapa5/wfoly_pi_mpapa5_"
R9 = SND + "/reloads/iw9_mpapa5/p02_sm_mpapa5_"
foley_like = list(m4.get_editor_property("action_sounds")[0].get_editor_property("sounds"))
cache = {}


def snd(f):
    if f not in cache:
        g = import_layer([f + ".wav"], A + "/foley", foley_like)
        cache[f] = g[0] if g else None
    return cache[f]


BOLT_BACK, CLOSE_EMPTY, CLOSE_TAC, CLOSE_FIRST = 0.258, 2.410, 2.388, 0.655
NEW = {
    "reload_empty": [(0.100, R9 + "reload_empty_mvt1"), (BOLT_BACK - 0.077, R9 + "reload_empty_retract"),
                     (0.533, R9 + "reload_empty_grabmag"), (0.700, R8 + "reload_magout_01"), (1.567, R8 + "reload_magin_01"),
                     (1.767, R9 + "reload_empty_maghit"), (2.100, R9 + "reload_empty_grab"),
                     (CLOSE_EMPTY - 0.021, R8 + "raise_first_closebolt_01"), (2.533, R9 + "reload_empty_shoulder")],
    "reload": [(0.033, R9 + "reload_mvt1"), (BOLT_BACK - 0.066, R9 + "reload_retract"), (0.767, R9 + "reload_grabmag"),
               (1.000, R8 + "reload_magout_01"), (1.567, R8 + "reload_magin_01"), (1.767, R9 + "reload_magclick"),
               (1.933, R9 + "reload_grab"), (CLOSE_TAC - 0.021, R8 + "raise_first_closebolt_01"), (2.567, R9 + "reload_shoulder")],
    "raise_first": [(0.233, R8 + "raise_first_mvmnt"), (CLOSE_FIRST - 0.021, R8 + "raise_first_closebolt_01"), (0.867, R8 + "raise_first_end")],
}
cues = []
for c in w.get_editor_property("action_sounds"):
    name = str(c.get_editor_property("clip_name"))
    if name[len(P):] not in NEW:
        cues.append(c)
for clipname, lst in NEW.items():
    for t, f in lst:
        s = snd(f)
        if not s:
            continue
        c = unreal.MW19ActionSoundCue()
        c.import_text('(ClipName="%s%s",Time=%f,Sounds=("%s"),Volume=1.000000)' % (P, clipname, t, s.get_path_name()))
        cues.append(c)
        log("cue %s %.3f %s" % (clipname, t, s.get_name()))
w.set_editor_property("action_sounds", cues)

EAL.save_loaded_asset(w)
log("DA_Weapon_MP5 guardado")
open(os.path.join(unreal.Paths.project_saved_dir(), "Logs", "fix_mp5_1210.txt"), "w").write("\n".join(LOG))

# Arma la MP5 (mpapa5 de MW19) como la M4: Data Assets de piezas (sin pistolgrip: en la MP5 es un accesorio),
# AnimSet con los clips vm_sm_mpapa5_* (importados con cg_importWeaponAnims y re-muestreados a 60 Hz), Data Asset del
# arma con las stats del panel (pedido de Ghost 2026-12-10), curvas de patrón de recoil, sonidos de disparo por capas,
# foley sincronizado con los notetracks ps_wfoly_plr_sm_mpapa5_* de los .seanim y casquillo de 9 mm.
# Uso (editor cerrado; quitar antes el solo-lectura de los .uasset que se tocan):
#   UnrealEditor-Cmd.exe "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript
#       -script="D:\Unreal Projects\keeper\Scripts\setup_mp5.py" -nullrhi -unattended -nosplash -AllowCommandletAudio  (sin él el import de .wav se cae: BINKA)
import os
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SND = "D:/Unreal Assets/Sounds"
GH = "D:/greyhound/exported_files/modern_warfare_4/sounds"
MESH = "/Game/_main/placeholder/weapon/mpapa5"
ANIM = "/Game/_main/placeholder/anim/wp/mpapa5"
A = "/Game/_main/audio/mpapa5"
P = "vm_sm_mpapa5_"
LOG = []


def log(s):
    LOG.append(str(s))
    unreal.log("[MP5] " + str(s))


def import_files(files, dest):
    tasks = []
    for f in files:
        if not os.path.exists(f):
            log("FALTA archivo " + f)
            continue
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = dest
        t.automated = True
        t.replace_existing = True
        t.save = True
        tasks.append(t)
    AT.import_asset_tasks(tasks)
    out = []
    for t in tasks:
        for p in t.imported_object_paths:
            out.append(unreal.load_asset(p))
    return out


def fresh_duplicate(src, dst):
    if EAL.does_asset_exist(dst):
        EAL.delete_asset(dst)
    return EAL.duplicate_asset(src, dst)


def clip(name):
    p = ANIM + "/" + P + name
    if not EAL.does_asset_exist(p):
        log("FALTA clip " + p)
        return None
    return unreal.load_asset(p)


m4 = unreal.load_asset("/Game/_main/DA_Weapon_M4")
m4fs = m4.get_editor_property("fire_sounds")

# ---------------- Piezas (sin pistolgrip) ----------------
parts_src = {
    "barrel": ("DA_wp_M4_barrel", MESH + "/wp_sm_mpapa5_barrel/attachment_vm_sm_mpapa5_barrel_mp"),
    "mag": ("DA_wp_M4_mag", MESH + "/wp_sm_mpapa5_mag/wp_sm_mpapa5_mag"),
    "stock": ("DA_wp_M4_stock", MESH + "/wp_sm_mpapa5_stock/wp_sm_mpapa5_stock"),
}
part_das = {}
for key, (src, mesh_path) in parts_src.items():
    srcda = unreal.load_asset("/Game/_main/" + src)
    log("pieza M4 %s: %s" % (src, srcda.export_text() if hasattr(srcda, "export_text") else ""))
    da = fresh_duplicate("/Game/_main/" + src, "/Game/_main/DA_wp_MP5_" + key)
    da.set_editor_property("part_mesh", unreal.load_asset(mesh_path))
    da.set_editor_property("display_name", unreal.Text("MP5 " + key))
    EAL.save_loaded_asset(da)
    part_das[da.get_editor_property("slot")] = da
    log("pieza %s -> %s (socket %s)" % (da.get_name(), mesh_path, da.get_editor_property("attach_socket_name")))

# ---------------- AnimSet (mismo armado que la M4) ----------------
anims = fresh_duplicate("/Game/_main/DA_Anims_M4", "/Game/_main/DA_Anims_MP5")
LOCO = {"walk_loop": "walk_offset_additive", "jog_loop": "jog_offset_additive", "sprint_loop": "sprint_offset_additive",
        "super_sprint_loop": "super_sprint_offset_additive"}


def trip(prop, base, l=None, r=None, rec=None):
    t = anims.get_editor_property(prop)
    for f, n in (("base", base), ("pose_l", l), ("pose_r", r), ("recoil", rec)):
        t.set_editor_property(f, clip(n) if n else None)
    anims.set_editor_property(prop, t)
    log("%s: %s" % (prop, " | ".join(x or "-" for x in (base, l, r, rec))))


trip("idle", "idle", "pose_l", "pose_r")
for loop, off in LOCO.items():
    trip(loop, "idle", loop, off)
for src in ("walk", "jog", "sprint", "super_sprint"):
    for dst in ("walk", "jog", "sprint", "super_sprint"):
        if src == dst or (src == "walk" and dst == "walk"):
            continue
        prop = "%s_to_%s" % (src, dst)
        if not EAL.does_asset_exist(ANIM + "/" + P + prop):
            continue
        # Igual que la M4: capa R = offset del estado de origen (TryPlayLocomotionTransition lo cruza con el destino).
        trip(prop, "idle", prop, LOCO[src + "_loop"])
trip("ads_idle", "idle", "ads_up", "ads_additive")
trip("ads_up", "idle", "ads_up", "ads_additive")
trip("ads_down", "idle", "ads_down", "ads_down_settle")
trip("fire", "fire", "recoil_additive", "pose_l", "pose_r")
trip("ads_fire", "fire_ads", "recoil_additive", "pose_l", "pose_r")
trip("ads_fire_last", "fire_last_ads", "pose_l", "pose_r")
for a in ("reload", "inspect", "raise", "raise_first", "raise_quick", "drop", "drop_quick"):
    trip(a, a, "pose_l", "pose_r")
anims.set_editor_property("weapon_clips_folder", ANIM + "/weapon")
EAL.save_loaded_asset(anims)

# ---------------- Sonidos de disparo ----------------
def wavs(folder, prefix, n, start=1):
    return ["%s/%s/%s_%02d.wav" % (SND, folder, prefix, i) for i in range(start, n + 1)]


def import_layer(files, dest, like):
    # Mismo submix que la capa equivalente de la M4 (la cola de reverb del arma).
    out = import_files(files, dest)
    submix = like[0].get_editor_property("sound_submix_object") if like else None
    for s in out:
        if submix is not None:
            s.set_editor_property("sound_submix_object", submix)
            EAL.save_loaded_asset(s)
    return out


W = "wpn/sm_mpapa5"
fire = {
    # campo: (archivos, capa de la M4 de la que copia el submix)
    "shot": (wavs(W, "weap_mpapa5_fire_plr_shot", 8), "shot"),
    "shot_lfe": (wavs(W, "weap_mpapa5_fire_plr_lfe", 2), "shot_lfe"),
    "mech": (wavs(W, "weap_mpapa5_fire_plr_mech", 8), "mech"),
    "mech_ads": (wavs(W, "weap_mpapa5_fire_plr_mech_ads", 8), "mech_ads"),
    # Clic del grupo de disparo en el primer tiro de cada apretón (MW19: weap_mpapa5_fire_first_plr).
    "first_shot": (wavs("wpn/iw8_mpapa5", "weap_mpapa5_fire_first_plr", 6), "first_shot"),
    "first_shot_ads": (wavs("wpn/iw8_mpapa5", "weap_mpapa5_fire_first_plr_ads", 6), "first_shot_ads"),
    "low_ammo": (wavs(W, "weap_mpapa5_fcg_disconnector_plr", 6), "low_ammo"),
    "low_ammo_ads": (wavs(W, "weap_mpapa5_fcg_disconnector_plr_ads", 6), "low_ammo_ads"),
    "echo_near": (wavs(W, "weap_mpapa5_fire_npc_med", 6), "echo_near"),
    "echo_far": (wavs(W, "weap_mpapa5_fire_npc_far", 6) + wavs(W, "weap_mpapa5_fire_npc_dist", 6), "echo_far"),
}
weapon = fresh_duplicate("/Game/_main/DA_Weapon_M4", "/Game/_main/DA_Weapon_MP5")
fs = weapon.get_editor_property("fire_sounds")
got = {}
for field, (files, like) in fire.items():
    sounds = import_layer(files, A, list(m4fs.get_editor_property(like)))
    fs.set_editor_property(field, sounds)
    got[field] = sounds
    log("disparo %s: %d sonidos" % (field, len(sounds)))
# Último tiro: como en MW19 (weap_*_fire_last_plr), lleva el mismo clic del primer tiro. Sin capas propias de last_shot.
fs.set_editor_property("last_shot", got["first_shot"])
fs.set_editor_property("last_shot_ads", got["first_shot_ads"])
fs.set_editor_property("last_shot_fire", [])
fs.set_editor_property("last_shot_mech", [])
fs.set_editor_property("last_shot_mech_ads", [])
# Gatillo en vacío: la MP5 no trae deadtrigger propio; el de la MP7 de MW19 (mismo grupo de disparo de subfusil).
dry = import_layer(wavs("wpn/iw8_mpapa7", "weap_mpapa7_deadtrigger_plr", 6), A, list(m4fs.get_editor_property("dry_fire")))
dry_ads = import_layer(wavs("wpn/iw8_mpapa7", "weap_mpapa7_deadtrigger_plr_ads", 4), A, list(m4fs.get_editor_property("dry_fire_ads")))
fs.set_editor_property("dry_fire", dry)
fs.set_editor_property("dry_fire_ads", dry_ads)
log("vacío: %d + %d (mpapa7)" % (len(dry), len(dry_ads)))
weapon.set_editor_property("fire_sounds", fs)

# Capas cercanas sin compresión y cargadas con el nivel (ver fire_sounds_pcm_1130.py: si no, el estampido arranca tarde).
pcm = 0
for field in ("shot", "shot_lfe", "mech", "mech_ads", "first_shot", "first_shot_ads", "low_ammo", "low_ammo_ads"):
    for s in got[field]:
        s.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
        s.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        EAL.save_loaded_asset(s)
        pcm += 1
log("PCM: %d" % pcm)

# ---------------- Foley (notetracks ps_wfoly_plr_sm_mpapa5_* de MW19, 30 fps) ----------------
# Los wav de foley de MW19 que hay exportados son pocos (greyhound: magout, magin, raise_first); el resto sale de la MP5
# de MWII (p02_sm_mpapa5_*, misma arma y mismas acciones). Asignados por el evento que se ve en la animación en ese cuadro
# (j_charging_handle atrás en el cuadro 6 y adelante en el 70-72; cargador viejo afuera ~33 / ~22; nuevo encastra en 53).
foley_like = list(m4.get_editor_property("action_sounds")[0].get_editor_property("sounds"))
R9 = SND + "/wpn/reloads/iw9_mpapa5/p02_sm_mpapa5_"
R8 = GH + "/reloads/iw8_mpapa5/wfoly_pi_mpapa5_"
CUES = [
    # recarga táctica: 01 mvt, 02 traba la manija, 03 agarra el cargador, 04 saca el viejo, 06 mete el nuevo,
    # 065 encastre, 07 mano a la manija, 09 golpe de la manija (HK slap), 10 hombro
    ("reload", 1, R9 + "reload_mvt1"), ("reload", 6, R9 + "reload_retract"), ("reload", 23, R9 + "reload_grabmag"),
    ("reload", 30, R8 + "reload_magout_01"), ("reload", 47, R8 + "reload_magin_01"), ("reload", 53, R9 + "reload_magclick"),
    ("reload", 58, R9 + "reload_grab"), ("reload", 70, R9 + "reload_release"), ("reload", 77, R9 + "reload_shoulder"),
    # recarga en vacío
    ("reload_empty", 3, R9 + "reload_empty_mvt1"), ("reload_empty", 6, R9 + "reload_empty_retract"),
    ("reload_empty", 16, R9 + "reload_empty_grabmag"), ("reload_empty", 21, R8 + "reload_magout_01"),
    ("reload_empty", 47, R8 + "reload_magin_01"), ("reload_empty", 53, R9 + "reload_empty_maghit"),
    ("reload_empty", 63, R9 + "reload_empty_grab"), ("reload_empty", 72, R9 + "reload_empty_release"),
    ("reload_empty", 76, R9 + "reload_empty_shoulder"),
    # inspect
    ("inspect", 1, R9 + "inspect_mvt1"), ("inspect", 39, R9 + "inspect_mvt2"), ("inspect", 70, R9 + "inspect_mvt3"),
    ("inspect", 98, R9 + "inspect_mvt4"), ("inspect", 127, R9 + "inspect_shoulder"),
    # sacar / guardar
    ("raise", 1, R9 + "raise"), ("raise_quick", 3, R9 + "raise_quick_up"),
    ("raise_first", 7, R8 + "raise_first_mvmnt"), ("raise_first", 18, R8 + "raise_first_closebolt_01"),
    ("raise_first", 26, R8 + "raise_first_end"),
    ("drop", 1, R9 + "retracted_in"), ("drop_quick", 1, R9 + "retracted_in"),
]


def make_cue(clipname, t, sounds):
    c = unreal.MW19ActionSoundCue()
    refs = ",".join('"%s"' % s.get_path_name() for s in sounds)
    c.import_text('(ClipName="%s%s",Time=%f,Sounds=(%s),Volume=1.000000)' % (P, clipname, t, refs))
    return c


cues = []
cache = {}
for clipname, frame, f in CUES:
    if f not in cache:
        g = import_layer([f + ".wav"], A + "/foley", foley_like)
        cache[f] = g[0] if g else None
    if cache[f]:
        cues.append(make_cue(clipname, frame / 30.0, [cache[f]]))
for side, frame in (("on", 8), ("off", 6)):
    g = import_layer([SND + "/core/fly/selector/weap_sm_mpapa5_selector_" + side + ".wav"], A + "/foley", foley_like)
    for c in ("selectsemi_" + side, "selectsemi_" + side + "_ads"):
        cues.append(make_cue(c, frame / 30.0, g))
weapon.set_editor_property("action_sounds", cues)
log("foley: %d cues" % len(cues))
kads = list(m4.get_editor_property("ads_up_sounds"))
weapon.set_editor_property("ads_up_sounds", import_layer([SND + "/wpn/reloads/iw8_mpapa5/wfoly_sm_mpapa5_ads_up.wav"], A + "/foley", kads))
weapon.set_editor_property("ads_down_sounds", import_layer([SND + "/wpn/reloads/iw8_mpapa5/wfoly_sm_mpapa5_ads_down.wav"], A + "/foley", kads))

# ---------------- Casquillo 9 mm ----------------
# La vaina real de 9 mm (SM_AmmoSpent_9p, ammo_spent_9p de MWII) y sus rebotes blt_case_bounce_9 los importa
# Scripts/audio/iw_weapon_bank.py. Si todavía no existe, se usa la de 5,56 acortada al largo de la 9x19 (1,9 cm contra
# 4,5) con CasingScale del Data Asset (el rebuild de la malla no corre en el commandlet sin RHI).
if EAL.does_asset_exist("/Game/_main/fx/rounds/SM_AmmoSpent_9p"):
    cas = unreal.load_asset("/Game/_main/fx/rounds/SM_AmmoSpent_9p")
    casing_scale = [1.0, 1.0, 1.0]
    casing_prefix = "blt_case_bounce_9"
else:
    cas = unreal.load_asset("/Game/_main/fx/rounds/SM_AmmoSpent_556n")
    ext = cas.get_bounds().box_extent
    axis = max(range(3), key=lambda i: [ext.x, ext.y, ext.z][i])
    casing_scale = [1.04, 1.04, 1.04]
    casing_scale[axis] = 1.9 / (2.0 * [ext.x, ext.y, ext.z][axis])
    casing_prefix = "blt_case_bounce_556"
log("casquillo: %s escala %s, rebotes %s" % (cas.get_name(), casing_scale, casing_prefix))

# ---------------- Curvas de patrón de recoil ----------------
# 30 balas: sube en diagonal a la derecha los primeros ~16 tiros y después vira suave hacia arriba a la izquierda.
# Las curvas dan la FORMA (se normalizan a la media de la vertical); el tamaño lo da RecoilDegPerSecond.
V = [1.18, 1.10, 1.04] + [1.0] * 13 + [0.97, 0.95] + [0.93] * 12
H = [0.10, 0.22, 0.30, 0.34, 0.36] + [0.38] * 11 + [0.22, 0.02, -0.14, -0.22] + [-0.27] * 10


def make_curve(name, vals):
    path = "/Game/_main/curves/" + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    # FloatCurve no está expuesto a Python: se importa un CSV (Time,Value) como CurveFloat.
    import tempfile
    csv = os.path.join(tempfile.gettempdir(), name + ".csv")
    with open(csv, "w") as f:
        # sin cabecera: el importador de CurveFloat toma cada fila (tiempo,valor) como una clave
        for i, v in enumerate(vals):
            f.write("%d,%f\n" % (i, v))
    fac = unreal.CSVImportFactory()
    st = unreal.CSVImportSettings()
    st.set_editor_property("import_type", unreal.CSVImportType.ECSV_CURVE_FLOAT)
    fac.set_editor_property("automated_import_settings", st)
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", csv)
    t.set_editor_property("destination_path", "/Game/_main/curves")
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    t.set_editor_property("factory", fac)
    AT.import_asset_tasks([t])
    c = unreal.load_asset(path)
    vals_back = [c.get_float_value(float(i)) for i in (0, 10, 17, 25)] if c else None
    log("curva %s: %s, muestras %s" % (name, c is not None, vals_back and ["%.2f" % v for v in vals_back]))
    return c


vcur = make_curve("Curve_MP5_RecoilVertical", V)
hcur = make_curve("Curve_MP5_RecoilHorizontal", H)

# ---------------- Arma ----------------
weapon.set_editor_property("weapon_name", unreal.Text("MP5"))
weapon.set_editor_property("receiver_mesh", unreal.load_asset(MESH + "/wp_sm_mpapa5_receiver/attachment_vm_sm_mpapa5_receiver_mp"))
weapon.set_editor_property("arms_anim_set", anims)
weapon.set_editor_property("default_parts", part_das)
weapon.set_editor_property("base_rounds_per_minute", 800.0)
weapon.set_editor_property("base_magazine_capacity", 30)
weapon.set_editor_property("casing_mesh", cas)
weapon.set_editor_property("casing_scale", unreal.Vector(*casing_scale))
weapon.set_editor_property("casing_sound_prefix", casing_prefix)
weapon.set_editor_property("mag_round_mesh", None)  # el cargador de la MP5 usa j_bullet_01/02, no j_ammo_NN
# Mira de anillo (tambor del alza, tag_align_gun) alineada con el guion encapuchado del cañón (tag_weapon_focus).
weapon.set_editor_property("ads_rear_sight_bone", "tag_align_gun")
weapon.set_editor_property("ads_align_rear_to_front", True)
weapon.set_editor_property("has_left_hand_grip", False)

stats = weapon.get_editor_property("stats")


def bracket(m, d):
    b = unreal.WeaponDamageRangeBracket()
    b.set_editor_property("start_meters", m)
    b.set_editor_property("damage", d)
    return b


stats.set_editor_property("damage_ranges", [bracket(0.0, 30.0), bracket(15.2, 22.0), bracket(40.6, 17.0)])
hz = stats.get_editor_property("hit_zone_multipliers")
for k, v in (("head", 1.6), ("neck", 1.13), ("upper_torso", 1.13), ("lower_torso", 1.13), ("upper_arms", 1.0),
             ("lower_arms", 1.0), ("upper_legs", 1.0), ("lower_legs", 1.0)):
    hz.set_editor_property(k, v)
stats.set_editor_property("hit_zone_multipliers", hz)
stats.set_editor_property("bullet_velocity", 513.0)
pen = stats.get_editor_property("penetration")
pen.set_editor_property("penetration_power_cm", 16.0)  # 9x19: menos que la 5,56 (26) y la 7,62 (38)
stats.set_editor_property("penetration", pen)

rec = stats.get_editor_property("recoil")
rec.set_editor_property("recoil_deg_per_second", 48.91)              # GunKick
rec.set_editor_property("vertical_recoil_control_deg_per_sec", 33.70)
rec.set_editor_property("horizontal_recoil_control_deg_per_sec", 11.89)
rec.set_editor_property("vertical_pattern_curve", vcur)
rec.set_editor_property("horizontal_pattern_curve", hcur)
rec.set_editor_property("horizontal_bias_ratio", 0.0)
rec.set_editor_property("hip_horizontal_bias_ratio", -99.0)
stats.set_editor_property("recoil", rec)

han = stats.get_editor_property("handling")
han.set_editor_property("reload_time_ms", 0.0)  # la recarga dura lo que la animación
han.set_editor_property("ads_time_ms", 211.0)
han.set_editor_property("ads_out_time_ms", 211.0)
han.set_editor_property("sprint_to_fire_ms", 110.0)
# Cambio de arma 1133 ms = guardar + sacar (los clips de MW19 duran 0,40 + 0,73 s).
han.set_editor_property("drop_time_ms", 400.0)
han.set_editor_property("raise_time_ms", 733.0)
stats.set_editor_property("handling", han)

mob = stats.get_editor_property("mobility")
for k, v in (("move_speed", 5.0), ("sprint_speed", 5.6), ("super_sprint_speed", 7.2), ("crouch_speed", 2.1),
             ("ads_move_speed", 3.3), ("strafe_speed_multiplier", 0.88), ("back_speed_multiplier", 0.76),
             ("ads_strafe_speed_multiplier", 0.91), ("ads_back_speed_multiplier", 0.80)):
    mob.set_editor_property(k, v)
stats.set_editor_property("mobility", mob)
weapon.set_editor_property("stats", stats)
EAL.save_loaded_asset(weapon)
log("DA_Weapon_MP5 listo: " + weapon.get_editor_property("stats").export_text()[:600])

open(os.path.join(unreal.Paths.project_saved_dir(), "Logs", "setup_mp5.txt"), "w").write("\n".join(LOG))

# Correcciones de la segunda ronda (cadera solo MP5, recoil de cadera, FOV ADS, sonidos MW19, foley contra j_charging_handle,
# agarre izquierdo): ver fix_mp5_1210.py.
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "fix_mp5_1210.py"), encoding="utf-8").read())

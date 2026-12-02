# Arma la M4 como la Kastov: Data Assets de piezas, AnimSet (clips vm_p01_ar_mike4_* ya importados con
# cg_importWeaponAnims), Data Asset del arma (stats provisionales), íconos de HUD y sonidos (disparo por capas,
# foley sincronizado con los notetracks ps_wfoly_* de los .seanim, ADS).
# Uso (editor cerrado; quitar antes el solo-lectura de los .uasset que se tocan):
#   UnrealEditor-Cmd.exe "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript
#       -script="D:\Unreal Projects\keeper\Scripts\setup_m4.py" -nullrhi -unattended -nosplash
import os
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SND = "D:/Unreal Assets/Sounds"
MESH = "/Game/_main/placeholder/weapon/mike4"
ANIM = "/Game/_main/placeholder/anim/wp/mike4"
LOG = []


def log(s):
    LOG.append(str(s))
    unreal.log("[M4] " + str(s))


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


# ---------------- Íconos de HUD ----------------
icons = {}
for name in ["hud_icon_weapon_ar_mike4", "hud_icon_weapon_ar_akilo"]:
    for tex in import_files(["D:/Unreal Assets/Icon Weapons/%s.png" % name], "/Game/_main/ui/hud/weapons"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("srgb", True)
        EAL.save_loaded_asset(tex)
        icons[name] = tex
        log("icono " + tex.get_path_name())

# ---------------- Piezas ----------------
parts = {
    "barrel": ("DA_wp_Kastov762_barrel", MESH + "/att_vm_p01_ar_mike4_barrel_v0_LOD0/att_vm_p01_ar_mike4_barrel"),
    "mag": ("DA_wp_Kastov762_mag", MESH + "/att_vm_p01_ar_mike4_mag_v0_LOD0/att_vm_p01_ar_mike4_mag"),
    "grip": ("DA_wp_Kastov762_grip", MESH + "/att_vm_p01_ar_mike4_pistolgrip_v0_LOD0/att_vm_p01_ar_mike4_pistolgrip_v0_LOD0"),
    "stock": ("DA_wp_Kastov762_Stock", MESH + "/att_vm_p01_ar_mike4_stock_v0_LOD0/att_vm_p01_ar_mike4_stock_v0_LOD0"),
}
part_das = {}
for key, (src, mesh_path) in parts.items():
    da = fresh_duplicate("/Game/_main/" + src, "/Game/_main/DA_wp_M4_" + key)
    da.set_editor_property("part_mesh", unreal.load_asset(mesh_path))
    da.set_editor_property("display_name", unreal.Text("M4 " + key))
    EAL.save_loaded_asset(da)
    part_das[da.get_editor_property("slot")] = da
    log("pieza %s -> %s (socket %s)" % (da.get_name(), mesh_path, da.get_editor_property("attach_socket_name")))

# ---------------- AnimSet ----------------
RENAME = {"ads_fire": "fire_ads", "ads_fire_last": "fire_last_ads", "ads_up_additive": "ads_additive",
          "recoil": "recoil_additive", "recoil_ads": "recoil_additive_ads"}


def m4_clip(a):
    if a is None:
        return None
    n = a.get_name()
    if not n.startswith("vm_p04_ar_akilo_"):
        log("sin equivalente: " + n)
        return None
    s = n[len("vm_p04_ar_akilo_"):]
    s = RENAME.get(s, s)
    p = ANIM + "/vm_p01_ar_mike4_" + s
    if not EAL.does_asset_exist(p):
        log("FALTA clip " + p)
        return None
    return unreal.load_asset(p)


anims = fresh_duplicate("/Game/_main/DA_Anims_Kastov762", "/Game/_main/DA_Anims_M4")
TRIPLETS = ["idle", "walk_loop", "jog_loop", "sprint_loop", "super_sprint_loop", "walk_to_jog", "walk_to_sprint",
            "walk_to_super_sprint", "jog_to_walk", "jog_to_sprint", "jog_to_super_sprint", "sprint_to_walk",
            "sprint_to_jog", "sprint_to_super_sprint", "super_sprint_to_walk", "super_sprint_to_jog",
            "super_sprint_to_sprint", "ads_idle", "ads_up", "ads_down", "fire", "ads_fire", "ads_fire_last",
            "recoil", "reload", "reload_empty", "inspect", "raise", "raise_first", "raise_quick", "drop", "drop_quick"]
for prop in TRIPLETS:
    t = anims.get_editor_property(prop)
    names = []
    for f in ["base", "pose_l", "pose_r", "recoil"]:
        c = m4_clip(t.get_editor_property(f))
        t.set_editor_property(f, c)
        names.append(c.get_name() if c else "-")
    anims.set_editor_property(prop, t)
    log("%s: %s" % (prop, " | ".join(names)))
anims.set_editor_property("weapon_clips_folder", ANIM + "/weapon")
EAL.save_loaded_asset(anims)

# ---------------- Sonidos ----------------
def wavs(folder, prefix, n, start=1):
    return ["%s/%s/%s_%02d.wav" % (SND, folder, prefix, i) for i in range(start, n + 1)]


kastov = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
kfs = kastov.get_editor_property("fire_sounds")


def import_layer(files, dest, like):
    # Mismo submix que la capa equivalente de la Kastov (la cola de reverb del arma).
    out = import_files(files, dest)
    submix = like[0].get_editor_property("sound_submix_object") if like else None
    for s in out:
        if submix is not None:
            s.set_editor_property("sound_submix_object", submix)
            EAL.save_loaded_asset(s)
    return out


A = "/Game/_main/audio/mike4"
fire = {
    "shot": wavs("wpn/ar_mike4", "weap_iw9_mike4_fire_plr", 8),
    "shot_lfe": wavs("wpn/ar_mike4", "weap_mike4_fire_plr_lfe", 1),
    "mech": wavs("wpn/ar_mike4", "weap_iw9_mike4_fire_plr_mech", 8),
    "mech_ads": wavs("wpn/ar_mike4", "weap_iw9_mike4_fire_plr_mech_ads", 8),
    "low_ammo": wavs("wpn/iw8_mike4", "weap_mike4_fire_plr_disconnector", 6),
    "low_ammo_ads": wavs("wpn/iw8_mike4", "weap_mike4_fire_plr_disconnector_ads", 6),
    "last_shot": wavs("wpn/iw8_mike4", "weap_mike4_deadtrigger_plr", 6),
    "last_shot_ads": wavs("wpn/iw8_mike4", "weap_mike4_deadtrigger_plr_ads", 6),
    "dry_fire": wavs("wpn/iw8_mike4", "weap_mike4_fire_dryfire_plr", 6),
    "dry_fire_ads": wavs("wpn/iw8_mike4", "weap_mike4_fire_dryfire_plr_ads", 6),
    "echo_near": wavs("wpn/ar_mike4", "weap_mike4_fire_npc_med", 8),
    "echo_far": wavs("wpn/ar_mike4", "weap_mike4_fire_npc_far", 6) + wavs("wpn/ar_mike4", "weap_mike4_fire_npc_dist", 5),
}

weapon = fresh_duplicate("/Game/_main/DA_Weapon_Kastov762", "/Game/_main/DA_Weapon_M4")
fs = weapon.get_editor_property("fire_sounds")
for field, files in fire.items():
    sounds = import_layer(files, A, list(kfs.get_editor_property(field)))
    fs.set_editor_property(field, sounds)
    log("disparo %s: %d sonidos" % (field, len(sounds)))
# La M4 no trae capa de "primer tiro" (first_fcg): queda vacía.
fs.set_editor_property("first_shot", [])
fs.set_editor_property("first_shot_ads", [])
weapon.set_editor_property("fire_sounds", fs)

kfoley = list(kastov.get_editor_property("action_sounds"))
foley_like = list(kfoley[0].get_editor_property("sounds")) if kfoley else []
R = SND + "/wpn/reloads/iw9_mike4/p01_ar_mike4_"
SEL = SND + "/core/fly/selector/weap_ar_mike4_selector_"
# (clip, cuadro del notetrack ps_wfoly_* a 30 fps, sonidos). Cuadros leídos de los .seanim de la M4.
CUES = [
    ("reload", 0, ["reload_lift"]), ("reload", 10, ["reload_magout"]), ("reload", 18, ["reload_mvt1"]),
    ("reload", 20, ["reload_magbump"]), ("reload", 34, ["reload_magin"]), ("reload", 39, ["reload_maghit"]),
    ("reload", 46, ["reload_mvt2"]), ("reload", 66, ["reload_shoulder"]),
    ("reload_empty", 0, ["reload_empty_mvt1"]), ("reload_empty", 7, ["reload_empty_magout"]),
    ("reload_empty", 18, ["reload_empty_grab"]), ("reload_empty", 35, ["reload_empty_magin"]),
    ("reload_empty", 40, ["reload_empty_maghit"]), ("reload_empty", 48, ["reload_empty_mvt2"]),
    ("reload_empty", 55, ["reload_empty_bolt"]), ("reload_empty", 63, ["reload_empty_shoulder"]),
    ("inspect", 0, ["inspect_mvt1"]), ("inspect", 17, ["inspect_mvt2"]), ("inspect", 44, ["inspect_magout"]),
    ("inspect", 57, ["inspect_magbump"]), ("inspect", 87, ["inspect_magin"]), ("inspect", 108, ["inspect_charge"]),
    ("inspect", 119, ["inspect_return"]), ("inspect", 134, ["inspect_shoulder"]),
    ("raise", 0, ["raise"]), ("raise_first", 0, ["raise_first_retract"]), ("raise_first", 18, ["raise_first_release"]),
    ("raise_first", 31, ["raise_first_shoulder"]), ("raise_quick", 0, ["raise_quick"]),
    ("drop", 1, ["drop"]), ("drop_quick", 0, ["drop_quick"]),
]
def make_cue(clip, t, sounds):
    c = unreal.MW19ActionSoundCue()
    refs = ",".join('"%s"' % s.get_path_name() for s in sounds)
    c.import_text('(ClipName="vm_p01_ar_mike4_%s",Time=%f,Sounds=(%s),Volume=1.000000)' % (clip, t, refs))
    return c


cues = []
cache = {}
for clip, frame, names in CUES:
    sounds = []
    for n in names:
        if n not in cache:
            got = import_layer([R + n + ".wav"], A + "/foley", foley_like)
            cache[n] = got[0] if got else None
        if cache[n]:
            sounds.append(cache[n])
    cues.append(make_cue(clip, frame / 30.0, sounds))
for side in ["on", "off"]:
    got = import_layer([SEL + side + ".wav"], A + "/foley", foley_like)
    for clip in ["selectsemi_" + side, "selectsemi_" + side + "_ads"]:
        cues.append(make_cue(clip, 0.0, got))
weapon.set_editor_property("action_sounds", cues)
log("foley: %d cues" % len(cues))
kads = list(kastov.get_editor_property("ads_up_sounds"))
weapon.set_editor_property("ads_up_sounds", import_layer([SND + "/wpn/reloads/iw8_mike4/wfoly_ar_mike4_ads_up.wav"], A + "/foley", kads))
weapon.set_editor_property("ads_down_sounds", import_layer([SND + "/wpn/reloads/iw8_mike4/wfoly_ar_mike4_ads_down.wav"], A + "/foley", kads))
# Reflexiones: las mismas de la Kastov (son las genéricas de fusil, weap_refl_ar_urb_ext_*), ya vienen en el duplicado.

# ---------------- Arma ----------------
weapon.set_editor_property("weapon_name", unreal.Text("M4"))
weapon.set_editor_property("receiver_mesh", unreal.load_asset(MESH + "/att_vm_p01_ar_mike4_rec_v0/att_vm_p01_mike4_rec"))
weapon.set_editor_property("arms_anim_set", anims)
weapon.set_editor_property("default_parts", part_das)
weapon.set_editor_property("hud_icon", icons.get("hud_icon_weapon_ar_mike4"))
# PROVISIONAL hasta la captura de stats de Ghost: 800 rpm, 30 balas, recoil más liviano que la Kastov (5.56).
weapon.set_editor_property("base_rounds_per_minute", 800.0)
weapon.set_editor_property("base_magazine_capacity", 30)
stats = weapon.get_editor_property("stats")
b0 = unreal.WeaponDamageRangeBracket(); b0.set_editor_property("start_meters", 0.0); b0.set_editor_property("damage", 28.0)
b1 = unreal.WeaponDamageRangeBracket(); b1.set_editor_property("start_meters", 38.0); b1.set_editor_property("damage", 23.0)
b2 = unreal.WeaponDamageRangeBracket(); b2.set_editor_property("start_meters", 60.0); b2.set_editor_property("damage", 20.0)
stats.set_editor_property("damage_ranges", [b0, b1, b2])
stats.set_editor_property("bullet_velocity", 590.0)
rec = stats.get_editor_property("recoil")
rec.set_editor_property("aim_kick_scale", rec.get_editor_property("aim_kick_scale") * 0.8)
rec.set_editor_property("horizontal_bias_ratio", 0.2)
stats.set_editor_property("recoil", rec)
han = stats.get_editor_property("handling")
han.set_editor_property("reload_time_ms", 0.0)  # la recarga dura lo que la animación
han.set_editor_property("ads_time_ms", 250.0)
stats.set_editor_property("handling", han)
weapon.set_editor_property("stats", stats)
EAL.save_loaded_asset(weapon)
log("DA_Weapon_M4 listo")

# La Kastov también lleva su silueta para el aviso de recoger.
kastov.set_editor_property("hud_icon", icons.get("hud_icon_weapon_ar_akilo"))
EAL.save_loaded_asset(kastov)

# Teclas ya usadas en el contexto por defecto (para no pisar F / 1 / 2 / rueda).
try:
    ch = unreal.get_default_object(unreal.load_asset("/Game/_main/BP_MW19Character").generated_class())
    imc = ch.get_editor_property("default_mapping_context")
    for m in imc.get_editor_property("mappings"):
        log("IMC %s -> %s" % (m.get_editor_property("key").get_editor_property("key_name"), m.get_editor_property("action").get_name() if m.get_editor_property("action") else None))
except Exception as e:
    log("IMC error " + str(e))

open(os.path.join(unreal.Paths.project_saved_dir(), "Logs", "setup_m4.txt"), "w").write("\n".join(LOG))

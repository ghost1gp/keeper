# Sistema de alias de IW para la MP5 (2026-12-11). Commandlet pythonscript con -AllowCommandletAudio (ver Docs/IW_WEAPON_AUDIO.md):
#   1-3. Bus, wav ORIGINALES de MW19 (Cordycep) y banco /Game/_main/audio/iw/SB_IW_MP5: los arma iw_bank_lib.build_bank desde
#        weapon_sm_mpapa5.all.sabs.csv. La plantilla de volúmenes y el EQ del bus de iw_bank_lib SON la calibración de la MP5
#        capa por capa contra MW19 (2026-12-26). Valores y resultado: Docs/IW_WEAPON_AUDIO.md, secciones 2 y 4.
#        El aire es el smg (ext1/int1) y el gatillo en vacío el de mpapa7 (lo dice la tabla de IW).
#   4. Casquillo de 9 mm: malla ammo_spent_9p de MWII (Saved/AmmoImport, extract_round.py --all --casing) y rebotes
#      blt_case_bounce_9 de MW19 (greyhound modern_warfare_4/sounds/foley/casings/9mm).
#   5. DA_Weapon_MP5: IWSoundBank, CasingMesh, CasingScale 1 y CasingSoundPrefix. FireSounds queda como estaba (A/B con
#      snd_iwFire 0).
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "audio"))
import iw_bank_lib as L  # noqa: E402

EAL, AT, SAVED, log, fresh, import_sounds = L.EAL, L.AT, L.SAVED, L.log, L.fresh, L.import_sounds
GH4 = "D:/greyhound/exported_files/modern_warfare_4/sounds/foley/casings/9mm"

# ---------------- 1-3. Banco ----------------
bank = L.build_bank("mpapa5", "SB_IW_MP5", unreal.IWWeaponClass.SMG)


# ---------------- 4. Casquillo de 9 mm ----------------
ROUNDS = "/Game/_main/fx/rounds"
for p in (ROUNDS + "/SM_AmmoSpent_9p", ROUNDS + "/MI_Ammo_9p", ROUNDS + "/T_Ammo_9p_c"):
    fresh(p)
imp = os.path.join(SAVED, "AmmoImport")
t = unreal.AssetImportTask()
t.filename = os.path.join(imp, "T_Ammo_9p_c.png")
t.destination_path = ROUNDS
t.destination_name = "T_Ammo_9p_c"
t.automated = True
t.replace_existing = True
t.save = True
AT.import_asset_tasks([t])
tex = unreal.load_asset(ROUNDS + "/T_Ammo_9p_c")
mi = EAL.duplicate_asset(ROUNDS + "/MI_Ammo_556n", ROUNDS + "/MI_Ammo_9p")
old_tex = unreal.load_asset(ROUNDS + "/T_Ammo_556n_c")
for pv in mi.get_editor_property("texture_parameter_values"):
    if pv.get_editor_property("parameter_value") == old_tex:
        name = pv.get_editor_property("parameter_info").get_editor_property("name")
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, name, tex)
        log("MI_Ammo_9p: %s -> T_Ammo_9p_c" % name)
EAL.save_loaded_asset(mi)

unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.OBJ 0")
ui = unreal.FbxImportUI()
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("import_as_skeletal", False)
sd = ui.static_mesh_import_data
sd.set_editor_property("combine_meshes", True)
sd.set_editor_property("generate_lightmap_u_vs", False)
sd.set_editor_property("auto_generate_collision", False)
sd.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
t = unreal.AssetImportTask()
t.filename = os.path.join(imp, "SM_AmmoSpent_9p.obj")
t.destination_path = ROUNDS
t.destination_name = "SM_AmmoSpent_9p"
t.automated = True
t.replace_existing = True
t.save = False
t.options = ui
AT.import_asset_tasks([t])
cas = unreal.load_asset(ROUNDS + "/SM_AmmoSpent_9p")
if cas:
    cas.set_material(0, mi)
    EAL.save_loaded_asset(cas)
    log("casquillo SM_AmmoSpent_9p: caja %s cm" % cas.get_bounds().box_extent)
else:
    log("FALLO la malla del casquillo")

# Rebotes de 9 mm de MW19 (8 por superficie: MW19Effects::RandomSound busca _01.._08). Mismos ajustes que los de 5,56.
CAS = "/Game/_main/audio/casings"
like = unreal.load_asset(CAS + "/blt_case_bounce_556_cement_close_lrg_01")
COPY = ("attenuation_settings", "sound_class_object", "sound_submix_object", "enable_base_submix", "volume", "concurrency_set",
        "override_concurrency", "sound_asset_compression_type", "loading_behavior")
n_cas = 0
for surf in ("cement_close_lrg", "dirt_close_lrg", "metal_close_lrg", "wood_hard_close_lrg", "grass", "sand_close_lrg"):
    # La numeración de greyhound tiene huecos (wood_hard: 01, 05, 07, 09...): se toman los 8 primeros que existen y se
    # renumeran seguidos, porque RandomSound corta en el primer número que falta.
    import re
    pat = re.compile(r"^blt_case_bounce_9_%s_(\d+)\.wav$" % re.escape(surf))
    found = sorted((int(m.group(1)), fn) for fn in os.listdir(GH4) for m in [pat.match(fn)] if m)[:8]
    pairs = [(os.path.join(GH4, fn), "blt_case_bounce_9_%s_%02d" % (surf, k + 1)) for k, (_, fn) in enumerate(found)]
    for s in import_sounds(pairs, CAS, routed=False):
        for prop in COPY:
            try:
                s.set_editor_property(prop, like.get_editor_property(prop))
            except Exception as e:
                log("no copia %s: %s" % (prop, e))
        EAL.save_loaded_asset(s)
        n_cas += 1
log("rebotes de casquillo 9 mm: %d" % n_cas)

# ---------------- 5. DA de la MP5 ----------------
L.writable("/Game/_main/DA_Weapon_MP5")
w = unreal.load_asset("/Game/_main/DA_Weapon_MP5")
w.set_editor_property("iw_sound_bank", bank)
if cas:
    w.set_editor_property("casing_mesh", cas)
    w.set_editor_property("casing_scale", unreal.Vector(1.0, 1.0, 1.0))
w.set_editor_property("casing_sound_prefix", "blt_case_bounce_9")
EAL.save_loaded_asset(w)
log("DA_Weapon_MP5: iw_sound_bank=%s casing=%s prefijo=%s" % (w.get_editor_property("iw_sound_bank"), w.get_editor_property("casing_mesh"),
                                                              w.get_editor_property("casing_sound_prefix")))
L.write_log("iw_weapon_bank.txt")

# M4: roles de las capas de sonido según la tabla de alias de MW19 (Greyhound,
# xrawfiles/weapon_ar_mike4.all.sabs.csv). setup_m4.py los había asignado por suposición y quedaron cruzados:
#   weap_mike4_fire_first_plr -> weap_mike4_fire_dryfire_plr(_ads)_XX  (+ cadena del disparo normal)
#       = clic del grupo de disparo en el PRIMER tiro de cada apretón (estaba como DryFire).
#   weap_mike4_dryfire_plr    -> weap_mike4_deadtrigger_plr(_ads)_XX
#       = gatillo apretado con el cargador vacío (estaba como LastShot).
#   weap_mike4_fire_last_plr  -> weap_mike4_fire_dryfire_plr(_ads)_XX + weap_mike4_fire_last_plr_XX + last_plr_mech + lfe
#       = el último tiro también lleva el clic; los archivos last_plr / last_plr_mech de MW19 solo están dentro del
#         banco .sabs (no exportados como wav), así que LastShot queda con el clic.
#   weap_mike4_disconnector_plr -> weap_mike4_fire_plr_disconnector(_ads)_XX = LowAmmo (ya estaba bien).
import unreal
A = "/Game/_main/audio/mike4/"
def load(prefix, n):
    return [unreal.load_asset("%s%s_%02d" % (A, prefix, i)) for i in range(1, n + 1)]
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
fs = d.get_editor_property("fire_sounds")
click, click_ads = load("weap_mike4_fire_dryfire_plr", 6), load("weap_mike4_fire_dryfire_plr_ads", 6)
fs.set_editor_property("first_shot", click)
fs.set_editor_property("first_shot_ads", click_ads)
fs.set_editor_property("last_shot", click)
fs.set_editor_property("last_shot_ads", click_ads)
fs.set_editor_property("dry_fire", load("weap_mike4_deadtrigger_plr", 6))
fs.set_editor_property("dry_fire_ads", load("weap_mike4_deadtrigger_plr_ads", 6))
d.set_editor_property("fire_sounds", fs)
unreal.EditorAssetLibrary.save_loaded_asset(d)
fs = d.get_editor_property("fire_sounds")
unreal.log("[M4SND] first=%s last=%s dry=%s" % ([a.get_name() for a in fs.get_editor_property("first_shot")][:2],
           [a.get_name() for a in fs.get_editor_property("last_shot")][:2], [a.get_name() for a in fs.get_editor_property("dry_fire")][:2]))

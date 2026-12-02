# Solo lectura: volúmenes de capas y reflexiones del sonido de disparo de cada arma.
import unreal
for path in ("/Game/_main/DA_Weapon_Kastov762", "/Game/_main/DA_Weapon_M4"):
    d = unreal.load_asset(path)
    fire = d.get_editor_property("fire_sounds"); refl = d.get_editor_property("reflections")
    for p in ("volume", "shot_volume", "lfe_volume", "mech_volume", "first_shot_volume", "sustained_shot_attenuation_db", "atmo_volume", "echo_near_volume", "echo_far_volume"):
        unreal.log("[FIRESND] %s fire.%s = %s" % (path[-6:], p, fire.get_editor_property(p)))
    for p in ("volume", "distant_volume"):
        unreal.log("[FIRESND] %s refl.%s = %s" % (path[-6:], p, refl.get_editor_property(p)))
    for p in ("close_front", "med_front", "far_front", "distant"):
        v = refl.get_editor_property(p); unreal.log("[FIRESND] %s refl.%s = %s" % (path[-6:], p, [x.get_name() for x in v][:2]))
    unreal.log("[FIRESND] %s shot = %s" % (path[-6:], [x.get_name() for x in fire.get_editor_property("shot")][:3]))

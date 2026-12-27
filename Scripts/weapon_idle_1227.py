# Reposo en cadera como en MW19 (video 2026-12-26 22-41-39: M4 23,6 / 68,9 s y MP5 75-77,7 s): el arma casi no se mueve.
# La respiración en ADS queda igual (BreathADSScale compensa): el ADS quieto ya estaba calibrado aparte.
import os
import stat

import unreal

BREATH, FRONT = 0.06, 0.12
# Vaivén del clip _ads que queda en la mira al recargar apuntando: el de la M4 trae la mitad que el de la Kastov.
LIFE = {"Kastov762": 1.0, "AR15": 1.8, "MP5": 1.0}
for w in ("Kastov762", "AR15", "MP5"):
    p = "/Game/_main/DA_Weapon_" + w
    d = unreal.load_asset(p)
    f = d.get_editor_property("feel")
    old = [f.get_editor_property(k) for k in ("breath_deg", "breath_ads_scale", "play_front_sway_hip")]
    if old[0] > BREATH:
        f.set_editor_property("breath_ads_scale", old[1] * old[0] / BREATH)
        f.set_editor_property("breath_deg", BREATH)
    f.set_editor_property("play_front_sway_hip", FRONT)
    f.set_editor_property("reload_ads_life", LIFE[w])
    d.set_editor_property("feel", f)
    os.chmod(unreal.Paths.project_content_dir() + "_main/DA_Weapon_%s.uasset" % w, stat.S_IWRITE | stat.S_IREAD)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d, False)
    unreal.log("[IDLE] %s antes breath %.3f x ADS %.3f, front %.3f -> %.3f x %.3f, %.3f guardado=%s" % (
        (w,) + tuple(old) + (f.get_editor_property("breath_deg"), f.get_editor_property("breath_ads_scale"), FRONT, ok)))
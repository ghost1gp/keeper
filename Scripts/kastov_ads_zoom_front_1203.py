# Ghost (2026-12-03): zoom de ADS de la Kastov 71,4 -> 63,5 y juego de la parte delantera (guardamanos y poste no clavados).
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
d.set_editor_property("ads_zoom_fov", 63.5)
f = d.get_editor_property("feel")
V = {"play_front_hip": 0.6, "play_front_ads": 0.3, "play_front_sway_hip": 0.5, "play_front_sway_ads": 0.3}
for k, v in V.items():
    f.set_editor_property(k, v)
d.set_editor_property("feel", f)
ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
f = d.get_editor_property("feel")
unreal.log("[KASTOV1203] guardado=%s fov=%s %s" % (ok, d.get_editor_property("ads_zoom_fov"), {k: f.get_editor_property(k) for k in V}))

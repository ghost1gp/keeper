# Ghost (2026-12-01): "el ADS mientras me muevo no se siente". El límite del poste de la M4 a 2 px (ads_front_post_1201.py)
# frenaba también el sway quieto y el movimiento del poste al caminar: vuelve a 10 px (igual que la Kastov).
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
f = d.get_editor_property("feel")
f.set_editor_property("ads_front_post_max_px", 10.0)
d.set_editor_property("feel", f)
unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[FRONTPOST] M4 %s" % d.get_editor_property("feel").get_editor_property("ads_front_post_max_px"))

# Desfase de miras en ADS caminando (Ghost 2026-12-01, M4-Kastov-ADS-Sway-8dir.mp4): en la M4 el poste casi no se mueve y el
# anillo trasero se balancea alrededor (anillo-poste ~15 px de costado). Límite del poste por arma: M4 2 px, Kastov 10.
import unreal
for path, v in (("/Game/_main/DA_Weapon_M4", 2.0), ("/Game/_main/DA_Weapon_Kastov762", 10.0)):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("ads_front_post_max_px", v)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    unreal.log("[FRONTPOST] %s %s" % (path, d.get_editor_property("feel").get_editor_property("ads_front_post_max_px")))

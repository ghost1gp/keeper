# Cruz de cadera (video kastov-hip-spread-in-movmnt.mp4). Regla de Ghost: todas las armas con la misma lógica y sus
# propios valores. El Data Asset guarda los valores del panel de MW de cada arma; el código los convierte a lo que
# muestra la cruz (cg_hipSpreadStandScale 0,891 y cg_hipSpreadMoveScale 1,69, calibrados con la Kastov: panel 7,7 / 8,8
# -> 6,86 / 14,87 -> cruz 46 / 100 px). Este script deja el panel en las dos armas (la primera versión ponía 6,86 /
# 14,87 directo en la Kastov) y el spread de ADS de la M4 en 0, como estaba.
import unreal
for path, stand, move in (("/Game/_main/DA_Weapon_Kastov762", 7.70, 8.80), ("/Game/_main/DA_Weapon_M4", 7.70, 8.80)):
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats"); sp = st.get_editor_property("spread")
    sp.set_editor_property("standing_deg", stand)
    sp.set_editor_property("moving_deg", move)
    if "M4" in path:
        sp.set_editor_property("ads_deg", 0.0)
    st.set_editor_property("spread", sp); d.set_editor_property("stats", st)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    unreal.log("[HIPSPREAD] %s %s" % (path, d.get_editor_property("stats").get_editor_property("spread")))

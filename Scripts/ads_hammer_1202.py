# Ghost (2026-12-02): "no se aprecia que retroceda el martillazo" en ADS. Medido con [SIGHTLOG] (ultima columna = VmKickPos.X, cm)
# en rafaga ADS: Kastov max -2.67 cm, M4 -2.08 cm (la M4 habia bajado de 4.7 a 1.7 en recoil_soften_1201.py).
# Sube el golpe hacia el ojo: Kastov 2.45/2.7 -> 2.9/3.3, M4 1.7/2.1 -> 2.8/3.4 (3.4/3.6 dieron pop de mano 3.4 y alza x1.25 en Kastov vs x1.16 del video).
import unreal
PLAN = {"/Game/_main/DA_Weapon_M4": (2.8, 3.4), "/Game/_main/DA_Weapon_Kastov762": (2.9, 3.3)}
for path, (kb, mx) in PLAN.items():
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("kick_back_ads", kb)
    f.set_editor_property("ads_kick_back_max_cm", mx)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log("[HAMMER] %s %.2f/%.2f" % (path, kb, mx))


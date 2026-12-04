# Ghost (2026-12-03): desfase dinámico alza/poste en ADS al caminar y al girar (FWeaponFeelStats: ADSSightLockMoving,
# ADSTurnGapDeg, ADSTurnGapMaxDeg; defaults 0,2 / 0,13 / 0,2). Medido con cg_autoTest + [POSELOG] (alza - poste, px a 1080p);
# MW19 (M4-Kastov-ADS-Sway-8dir.mp4) caminando: 17-20 px de costado y 12-15 vertical.
#  - M4: el anillo está mucho más cerca del ojo y el mismo movimiento lo corre ~3-4 veces más: con 0,2 caminando daba 58-70 px.
#    Con 0,75 / 0,05 / 0,075: caminando 18-29 x 9-11, girando 6,8 px a 60 grados/s y 17 a 180.
#  - Kastov con ADSViewmodelFOV 63,5 (arma ~30 % más grande en pantalla que con 78): 0,35 / 0,10 / 0,14.
import unreal
V = {
    "/Game/_main/DA_Weapon_M4": {"ads_sight_lock_moving": 0.75, "ads_turn_gap_deg": 0.05, "ads_turn_gap_max_deg": 0.075},
    "/Game/_main/DA_Weapon_Kastov762": {"ads_sight_lock_moving": 0.35, "ads_turn_gap_deg": 0.10, "ads_turn_gap_max_deg": 0.14},
}
for path, vals in V.items():
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    for k, v in vals.items():
        f.set_editor_property(k, v)
    d.set_editor_property("feel", f)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SIGHTGAP1203] %s guardado=%s %s" % (path, ok, {k: round(f.get_editor_property(k), 3) for k in vals}))

# Ghost (2026-12-04): calibrar el sway caminando en ADS en 8 direcciones contra M4-Kastov-ADS-Sway-8dir.mp4.
# Video (30 cuadros/s, [Sway]::Run, px a 1080p): el paso marca ~0,8 s de lado a lado y ~0,4 s arriba/abajo en las dos armas.
#  - M4: poste osc 17,5-23,6 x / 8-9,4 y; desfase anillo-poste osc 12-19 x / 9-14 y.
#  - Kastov: poste osc 5-6,5 / 3-3,8; desfase alza-poste osc 4,1-4,6 / 1,2 (alza y poste casi juntos).
# keeper antes: ritmo 1,6 / 0,8 s (atado a la velocidad de ADS); M4 poste 5-13 / 4-5,5; desfase Kastov 18 / 8 px con el punto
# de alza de la M4 (con su alza real 2,2 / 1,0). El desfase de más de la M4 venía del tope del poste (10 px): al llegar al
# tope el arma gira alrededor del alza. Medido con Scripts/video/sway8_keeper.ps1.
import unreal
PLAN = {
    "/Game/_main/DA_Weapon_M4": dict(ads_bob_rate_scale=2.0, ads_bob_amp_scale=2.0, ads_sight_lock_moving=0.94, ads_front_post_max_px=14.0),
    "/Game/_main/DA_Weapon_Kastov762": dict(ads_bob_rate_scale=2.5, ads_bob_amp_scale=1.0, ads_sight_lock_moving=0.0),
}
for path, vals in PLAN.items():
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    for k, v in vals.items():
        f.set_editor_property(k, v)
    d.set_editor_property("feel", f)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SWAY8CAL1204] %s guardado=%s %s" % (path, ok, {k: round(f.get_editor_property(k), 3) for k in vals}))

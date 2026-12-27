# Ghost (2026-12-27): miras al caminar apuntando (AR15). Corrige la calibracion del 2026-12-04, que media con un punto de alza
# sintetico (rear2, a 7 cm del ojo) y no con el aro real (14,6 cm): exageraba el desfase x2 y dejo todo casi soldado.
# Medido sobre la imagen (px a 1080p, oscilacion p10-p90 x/y): MW poste 4,5/5, aro 22/12, desfase 20/14.
#   antes (14 / 0.94 / 0): poste 12/7, aro 20/9,8, desfase 7,5/2,5.   ahora (5.5 / 0.84 / 13): poste 6/5,2, aro 26/12,5, desfase 20,5/7,8.
import unreal
PLAN = {"/Game/_main/DA_Weapon_AR15": dict(ads_front_post_max_px=5.5, ads_sight_lock_moving=0.84, ads_rear_rise_move_px=13.0),
    # MP5: el video (mp5-all-basics.mp4) no camina apuntando; mismo criterio que la M4 (antes poste 16,5/8,5, desfase 9/2,5).
    "/Game/_main/DA_Weapon_MP5": dict(ads_front_post_max_px=5.5, ads_sight_lock_moving=0.88, ads_rear_rise_move_px=9.0),
    # Kastov (video 47-82 s): poste 5-6,5/3-3,8 (keeper 5,3/2,8, bien); desfase 4,1-4,6/1,2 y keeper daba 2,8/1,3.
    "/Game/_main/DA_Weapon_Kastov762": dict(ads_sight_lock_moving=-0.5)}
for path, vals in PLAN.items():
    d = unreal.load_asset(path); f = d.get_editor_property("feel")
    for k, v in vals.items(): f.set_editor_property(k, v)
    d.set_editor_property("feel", f)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d); f = d.get_editor_property("feel")
    unreal.log("[SIGHTGAP1227] %s guardado=%s %s" % (path, ok, {k: round(f.get_editor_property(k), 3) for k in vals}))

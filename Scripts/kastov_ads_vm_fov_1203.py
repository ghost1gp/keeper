# Ghost (2026-12-03): "el ADSZoomFOV 63,5 de la Kastov no se aplica solo al jugar (sí desde consola)".
# ADSZoomFOV (FOV del mundo en ADS) ya estaba guardado en 63,5 y se aplica al equipar (RefreshWeaponStats). Lo que se ajustó
# por consola fue cg_viewmodelFovADS (historial de Saved/Config/WindowsEditor/Input.ini: 65, 63, 60...), que pisa
# ADSViewmodelFOV: el tamaño del arma en ADS, que seguía en 78. Se lleva al Data Asset. Los dos quedan en 63,5.
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
d.set_editor_property("ads_viewmodel_fov", 63.5)
ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[KASTOVVMFOV1203] guardado=%s ads_viewmodel_fov=%s ads_zoom_fov=%s depth=%s" % (
    ok, d.get_editor_property("ads_viewmodel_fov"), d.get_editor_property("ads_zoom_fov"), d.get_editor_property("ads_viewmodel_depth_cm")))

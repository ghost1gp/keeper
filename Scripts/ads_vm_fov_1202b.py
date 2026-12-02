# Kastov: FOV y profundidad de ADS recalibrados con DOS rasgos (guion delantero = lejos, tapa/arco del receiver = cerca) contra
# "2026-12-02 03-11-31.mp4". El 90 de ads_vm_fov_1202.py salia de un solo rasgo y dejaba la parte trasera del arma chica y sin el arco.
# Barrido visual (cg_viewmodelFovADS / cg_adsDepthOverride): 78 / -3 cm iguala guion (~43 px) y ancho del arco (~270 px).
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
unreal.log("[VMFOV2] antes fov=%s depth=%s" % (d.get_editor_property("ads_viewmodel_fov"), d.get_editor_property("ads_viewmodel_depth_cm")))
d.set_editor_property("ads_viewmodel_fov", 78.0)
d.set_editor_property("ads_viewmodel_depth_cm", -3.0)
unreal.EditorAssetLibrary.save_asset("/Game/_main/DA_Weapon_Kastov762")
unreal.log("[VMFOV2] ahora fov=78 depth=-3")

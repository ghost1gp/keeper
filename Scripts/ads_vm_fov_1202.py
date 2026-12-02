# FOV del viewmodel en ADS recalibrado contra "2026-12-02 03-11-31.mp4" (MWII): alza/anillo ~x1,3 mas grandes en keeper con 75/56.
#   tan(F'/2) = tan(F/2) x (tamano keeper / tamano video):  Kastov 88/68 px -> 89,6 grados;  M4 anillo 67/50 px -> 70,8 grados.
# Cadera: FirstPersonFOV 70 sigue igual (la pose de cadera coincide con el video).
import unreal
for path, fov in (("/Game/_main/DA_Weapon_Kastov762", 90.0), ("/Game/_main/DA_Weapon_M4", 71.0)):
    d = unreal.load_asset(path)
    before = d.get_editor_property("ads_viewmodel_fov")
    d.set_editor_property("ads_viewmodel_fov", fov)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log("[VMFOV] %s ads_viewmodel_fov %s -> %s" % (path, before, fov))

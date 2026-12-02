# Sway caminando en ADS por dirección, calibrado contra M4-Kastov-ADS-Sway-8dir.mp4 (Scripts/video/sway_calib.ps1).
# Escala del stride en ADS (lado / adelante) e inclinación hacia arriba al caminar. Error medio por dirección
# (px a 1080p): M4 9 -> 1,8; Kastov -> 2,2. Ver Docs/GUN_FEEL.md, "Sway caminando en ADS".
import unreal
for path, side, fwd, up in (("/Game/_main/DA_Weapon_M4", 0.77, -0.1, 0.11), ("/Game/_main/DA_Weapon_Kastov762", 0.33, 0.0, 0.07)):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("ads_stride_side_scale", side)
    f.set_editor_property("ads_stride_forward_scale", fwd)
    f.set_editor_property("ads_stride_up_deg", up)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[ADSSTRIDE] %s side %s fwd %s up %s" % (path, f.get_editor_property("ads_stride_side_scale"),
               f.get_editor_property("ads_stride_forward_scale"), f.get_editor_property("ads_stride_up_deg")))

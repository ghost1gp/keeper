# Lee FOV del viewmodel: BP del personaje (CDO) y los DA de armas.
import unreal
bp = unreal.load_asset("/Game/_main/BP_MW19Character")
cls = bp.generated_class() if hasattr(bp, "generated_class") else None
cdo = unreal.get_default_object(cls) if cls else None
if cdo:
    for comp_name in ("FirstPersonCamera",):
        pass
    try:
        cam = cdo.get_editor_property("first_person_camera")
        for n in ("first_person_fov","first_person_adsfov","first_person_hip_scale","first_person_ads_scale","field_of_view","fovinterp_speed","adsin_time","adsout_time"):
            try: unreal.log("[VMFOV] cam.%s = %s" % (n, cam.get_editor_property(n)))
            except Exception as e: unreal.log("[VMFOV] cam.%s ? %s" % (n, e))
    except Exception as e:
        unreal.log("[VMFOV] no cam: %s" % e)
for path in ("/Game/_main/DA_Weapon_M4", "/Game/_main/DA_Weapon_Kastov762"):
    d = unreal.load_asset(path)
    for n in ("ads_viewmodel_fov","ads_viewmodel_depth_cm","ads_zoom_fov","ads_time","ads_out_time"):
        try: unreal.log("[VMFOV] %s %s = %s" % (path.split('/')[-1], n, d.get_editor_property(n)))
        except Exception as e: unreal.log("[VMFOV] %s %s ? " % (path.split('/')[-1], n))

# M4: vuelve a ads_viewmodel_fov 56. El 71 de ads_vm_fov_1202.py (un solo rasgo, el aro trasero) achicaba ~25 % el desfase
# alza/poste caminando en ADS, calibrado con "Call of Duty 2026-11-27 00-07-40.mp4" (suite sway_ads: sight_osc_x/y, sight_x/y).
import unreal
p = "/Game/_main/DA_Weapon_M4"
d = unreal.load_asset(p)
d.set_editor_property("ads_viewmodel_fov", 56.0)
unreal.EditorAssetLibrary.save_asset(p)
unreal.log("[VMFOV3] M4 fov=56")

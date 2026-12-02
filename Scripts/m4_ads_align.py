# M4: en ADS el alza (tag_align_gun) se alinea con el guión (tag_weapon_focus). ALIGN=0 solo cambia el hueso (para medir antes).
import os, unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
d.set_editor_property("ads_rear_sight_bone", "tag_align_gun")
d.set_editor_property("ads_align_rear_to_front", os.environ.get("ALIGN", "1") == "1")
unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[M4] ads_rear_sight_bone=%s align=%s" % (d.get_editor_property("ads_rear_sight_bone"), d.get_editor_property("ads_align_rear_to_front")))

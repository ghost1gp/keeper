# Ghost (2026-12-02): la Kastov se levanta demasiado en ráfaga desde cadera. Techos verticales desde el segundo tiro
# (el primero queda entero): muñeca 0,4 y giro del brazo 0,15, en golpes de un tiro. Solo la Kastov.
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
f = d.get_editor_property("feel")
f.set_editor_property("hip_wrist_burst_rise_max", 0.4)
f.set_editor_property("hip_rise_burst_max", 0.15)
d.set_editor_property("feel", f)
ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
f = d.get_editor_property("feel")
unreal.log("[HIPBURST] guardado=%s muneca=%s brazo=%s" % (ok, f.get_editor_property("hip_wrist_burst_rise_max"), f.get_editor_property("hip_rise_burst_max")))

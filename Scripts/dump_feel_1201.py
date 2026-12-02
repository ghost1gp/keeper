# Vuelca feel + recoil + spread de las dos armas al log (para comparar antes/después).
import unreal
def dump(tag, obj, depth=0):
    for p in obj.get_editor_property_names() if hasattr(obj, "get_editor_property_names") else []:
        pass
for path in ("/Game/_main/DA_Weapon_M4", "/Game/_main/DA_Weapon_Kastov762"):
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats")
    for nm in ("feel",):
        f = d.get_editor_property(nm)
        unreal.log("[DUMP] %s %s = %s" % (path, nm, f))
    unreal.log("[DUMP] %s recoil = %s" % (path, st.get_editor_property("recoil")))
    unreal.log("[DUMP] %s spread = %s" % (path, st.get_editor_property("spread")))
    unreal.log("[DUMP] %s rpm = %s" % (path, st.get_editor_property("fire_rate_rpm") if hasattr(st,"fire_rate_rpm") else "?"))

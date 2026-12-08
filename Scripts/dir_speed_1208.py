# Velocidad por dirección por arma (2026-12-08, pedido de Ghost): fracción de la velocidad hacia adelante de costado y hacia
# atrás, en cadera y en ADS (FWeaponMobilityStats). Estilo MW19 para fusiles de asalto ~0,82 / ~0,68; la Kastov un poco más
# pesada que la M4. En ADS la penalización es algo menor porque la velocidad base de ADS ya es baja.
# Referencia: el panel de MWII da StrafeSpeed / MoveSpeed = 3,6/4,7 = 0,77 (M4) y 3,5/4,5 = 0,78 (Kastov).
import unreal
VALUES = {
    "/Game/_main/DA_Weapon_M4":        (0.83, 0.70, 0.86, 0.74),
    "/Game/_main/DA_Weapon_Kastov762": (0.81, 0.67, 0.84, 0.71),
}
for path, (hs, hb, a_s, a_b) in VALUES.items():
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats")
    m = st.get_editor_property("mobility")
    m.set_editor_property("strafe_speed_multiplier", hs)
    m.set_editor_property("back_speed_multiplier", hb)
    m.set_editor_property("ads_strafe_speed_multiplier", a_s)
    m.set_editor_property("ads_back_speed_multiplier", a_b)
    st.set_editor_property("mobility", m)
    d.set_editor_property("stats", st)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    unreal.log("[DIRSPEED] %s %s" % (path, d.get_editor_property("stats").get_editor_property("mobility").export_text()))
bp = unreal.load_asset("/Game/_main/BP_MW19Character")
cdo = unreal.get_default_object(bp.generated_class())
mv = cdo.get_editor_property("character_movement")
for p in ("slide_friction", "slide_braking", "slide_jump_speed_scale", "slide_jump_air_braking", "default_strafe_speed_multiplier", "default_back_speed_multiplier"):
    unreal.log("[DIRSPEED] BP %s = %s" % (p, mv.get_editor_property(p)))
cam = cdo.get_editor_property("first_person_camera")
for p in ("enable_head_bob", "walk_bob_amplitude"):
    try: unreal.log("[DIRSPEED] BP cam %s = %s" % (p, cam.get_editor_property(p)))
    except Exception as e: unreal.log("[DIRSPEED] BP cam %s ? %s" % (p, e))

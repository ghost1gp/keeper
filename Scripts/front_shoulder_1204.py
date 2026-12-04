# Ghost (2026-12-04): "un poco más de movimiento en el asa delantera" (global: defaults de WeaponStats.h subidos a
# 0,75 / 0,36 / 0,65 / 0,38) y "devolver el kick hacia el hombro" (ShoulderKick*, golpe axial nuevo con resorte propio).
# La M4 toma los defaults de plantilla; la Kastov (más pesada, cajón largo) un poco más en los dos.
import unreal
PLAN = {
    "/Game/_main/DA_Weapon_M4": dict(play_front_hip=0.75, play_front_ads=0.36, play_front_sway_hip=0.65, play_front_sway_ads=0.38,
                                     shoulder_kick_hip=1.3, shoulder_kick_ads=0.65, shoulder_kick_freq_hz=12.0, shoulder_kick_damping=0.55),
    "/Game/_main/DA_Weapon_Kastov762": dict(play_front_hip=0.85, play_front_ads=0.42, play_front_sway_hip=0.7, play_front_sway_ads=0.42,
                                            shoulder_kick_hip=1.6, shoulder_kick_ads=0.8, shoulder_kick_freq_hz=11.0, shoulder_kick_damping=0.55),
}
for path, vals in PLAN.items():
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    for k, v in vals.items():
        f.set_editor_property(k, v)
    d.set_editor_property("feel", f)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[FRONTSHOULDER1204] %s guardado=%s %s" % (path, ok, {k: round(f.get_editor_property(k), 3) for k in vals}))

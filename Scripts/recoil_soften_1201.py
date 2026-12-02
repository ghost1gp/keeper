# Ghost (2026-12-01): "la M4 tiene muchisimo recoil comparado a la Kastov, deberia ser al reves; el recoil y el kick de camara es
# demasiado, suavizalo; -50 % de dispersion de cadera". Medido antes con cg_fireLog (Scripts/video/fire_recoil_log.ps1):
#   cadera |v| por tiro: M4 1,10 (primer tiro 2,37 por starting_kick_percent 2,3) / Kastov 1,07;  ADS: M4 0,245 / Kastov 0,39.
# Ahora: M4 baja (recoil de mira x0,67, arranque 2,3 -> 1,5, golpes de arma x0,7) y Kastov apenas (x0,9) para que patee mas
# por tiro en cadera y ADS. Mas suave en las dos: punch del kick de mira 0,35 -> 0,2, golpe de camara en cadera x0,5 y resorte
# 13 Hz / 0,6 -> 11 Hz / 0,75. Dispersion de cadera (panel) -50 % en las dos.
import unreal

def setf(f, **kw):
    for k, v in kw.items():
        f.set_editor_property(k, v)

PLAN = {
    "/Game/_main/DA_Weapon_M4": dict(
        aim_kick_scale=0.57, starting_kick_percent=1.5,
        feel=dict(aim_kick_punch=0.2, kick_back_hip=0.8, kick_back_ads=1.7, ads_kick_back_max_cm=2.1, kick_up=0.08,
                  kick_rot_hip=0.95, kick_rot_ads=0.5, kick_roll_hip=0.8,
                  camera_kick_pitch=1.2, camera_kick_yaw=3.4, camera_kick_hip_scale=0.5, camera_kick_freq_hz=11.0, camera_kick_damping=0.75)),
    "/Game/_main/DA_Weapon_Kastov762": dict(
        aim_kick_scale=0.54, starting_kick_percent=1.0,
        feel=dict(aim_kick_punch=0.2, kick_back_hip=1.1, kick_back_ads=2.45, ads_kick_back_max_cm=2.7, kick_up=0.11,
                  kick_rot_hip=1.3, kick_rot_ads=0.75, kick_roll_hip=1.0,
                  camera_kick_pitch=1.5, camera_kick_yaw=3.0, camera_kick_hip_scale=0.5, camera_kick_freq_hz=11.0, camera_kick_damping=0.75)),
}
for path, p in PLAN.items():
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats")
    rc = st.get_editor_property("recoil")
    rc.set_editor_property("aim_kick_scale", p["aim_kick_scale"])
    rc.set_editor_property("starting_kick_percent", p["starting_kick_percent"])
    sp = st.get_editor_property("spread")
    for k in ("standing_deg", "moving_deg", "jumping_deg", "sliding_deg"):
        sp.set_editor_property(k, round(sp.get_editor_property(k) * 0.5, 4))
    st.set_editor_property("recoil", rc); st.set_editor_property("spread", sp)
    d.set_editor_property("stats", st)
    f = d.get_editor_property("feel")
    setf(f, **p["feel"])
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    st = d.get_editor_property("stats"); f = d.get_editor_property("feel")
    unreal.log("[SOFTEN] %s aim_kick_scale %s start %s spread %s/%s/%s/%s | cam %s/%s hip %s %sHz z%s | back_ads %s/%s" % (
        path, st.get_editor_property("recoil").get_editor_property("aim_kick_scale"), st.get_editor_property("recoil").get_editor_property("starting_kick_percent"),
        *[st.get_editor_property("spread").get_editor_property(k) for k in ("standing_deg", "moving_deg", "jumping_deg", "sliding_deg")],
        f.get_editor_property("camera_kick_pitch"), f.get_editor_property("camera_kick_yaw"), f.get_editor_property("camera_kick_hip_scale"),
        f.get_editor_property("camera_kick_freq_hz"), f.get_editor_property("camera_kick_damping"), f.get_editor_property("kick_back_ads"), f.get_editor_property("ads_kick_back_max_cm")))

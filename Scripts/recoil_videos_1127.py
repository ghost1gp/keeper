# Recoil en ADS medido contra los videos de Ghost del 2026-11-27 (Saved/ref/Call of Duty 2026-11-27 00-07-40.mp4):
# cargador entero en ADS sin compensar, escena seguida cuadro a cuadro a 640x360.
#   AK (0:05-0:08): sube 83 px, derecha 25 px.  M4 (0:18.2-0:20.5): sube 43 px, derecha ~0 (oscila ±4 px).
# Lo nuestro antes: AK 117 / 38, M4 74 / 8.
import os, unreal
def setk(path, kick, bias=None):
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats"); r = st.get_editor_property("recoil")
    r.set_editor_property("aim_kick_scale", kick)
    if bias is not None: r.set_editor_property("horizontal_bias_ratio", bias)
    st.set_editor_property("recoil", r); d.set_editor_property("stats", st)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    unreal.log("[RECOIL] %s kick=%s bias=%s" % (path, kick, r.get_editor_property("horizontal_bias_ratio")))
setk("/Game/_main/DA_Weapon_Kastov762", float(os.environ.get("AK_KICK", "0.317")))
setk("/Game/_main/DA_Weapon_M4", float(os.environ.get("M4_KICK", "0.259")), float(os.environ.get("M4_BIAS", "0.0")))

# Cadera (video 00-09-20, rafagas cortas sin compensar, 640x360 con FOV 90): AK sube ~1.0 grado por tiro (45 px en 8),
# M4 ~0.95 (53 px en 10). En ADS por tiro: AK 0.356, M4 0.184. AimKick fija la cadera y ADSRecoilScale el ADS.
def setk2(path, kick, ads):
    d = unreal.load_asset(path)
    st = d.get_editor_property("stats"); r = st.get_editor_property("recoil")
    r.set_editor_property("aim_kick_scale", kick); r.set_editor_property("ads_recoil_scale", ads)
    st.set_editor_property("recoil", r); d.set_editor_property("stats", st)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    unreal.log("[RECOIL] %s kick=%s ads=%s" % (path, kick, ads))
if os.environ.get("HIP", "1") == "1":
    setk2("/Game/_main/DA_Weapon_Kastov762", 0.598, 0.356)
    setk2("/Game/_main/DA_Weapon_M4", 0.848, 0.194)

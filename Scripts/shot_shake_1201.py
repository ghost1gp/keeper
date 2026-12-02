# Ghost (2026-12-01): el golpe de cámara por tiro marea. -15 % de amplitud (pitch y yaw) y más amortiguado
# (0,3 -> 0,45: casi sin rebote después del primer golpe). Parte de los valores de shot_shake_1130.py.
import unreal
for path in ("/Game/_main/DA_Weapon_M4", "/Game/_main/DA_Weapon_Kastov762"):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("camera_kick_pitch", round(f.get_editor_property("camera_kick_pitch") * 0.85, 4))
    f.set_editor_property("camera_kick_yaw", round(f.get_editor_property("camera_kick_yaw") * 0.85, 4))
    f.set_editor_property("camera_kick_damping", 0.45)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SHOTSHAKE] %s pitch %s yaw %s freq %s damp %s" % (path, f.get_editor_property("camera_kick_pitch"), f.get_editor_property("camera_kick_yaw"),
               f.get_editor_property("camera_kick_freq_hz"), f.get_editor_property("camera_kick_damping")))

# Ghost (2026-12-01): golpe vinculado al recoil del tiro (cg_shotShakeRecoilLink 1). CameraKickPitch/Yaw pasan a ser
# multiplicadores: arriba = recoil vertical x pitch; costado al azar = (vertical + horizontal) x yaw. Calibrados para que
# con el recoil promedio por tiro (FIRELOG: M4 |v| 0,658 |h| 0,133; Kastov |v| 0,638 |h| 0,103) el golpe quede igual
# que con el -15 % de arriba (M4 1,32 / 4,25; Kastov 1,23 / 2,55).
for path, pitch, yaw in (("/Game/_main/DA_Weapon_M4", 2.0, 5.4), ("/Game/_main/DA_Weapon_Kastov762", 2.0, 3.4)):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("camera_kick_pitch", pitch)
    f.set_editor_property("camera_kick_yaw", yaw)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SHOTSHAKE-LINK] %s pitch x%s yaw x%s damp %s" % (path, f.get_editor_property("camera_kick_pitch"), f.get_editor_property("camera_kick_yaw"), f.get_editor_property("camera_kick_damping")))

# Ghost (2026-12-01, 2ª pasada): todavía marea. Multiplicadores -10 % (pitch 2,0 -> 1,8; yaw x0,9) y más suave:
# amortiguación 0,45 -> 0,6 y frecuencia 16 -> 13 Hz (el golpe sube y vuelve más lento, sin rebote).
for path, pitch, yaw in (("/Game/_main/DA_Weapon_M4", 1.8, 4.86), ("/Game/_main/DA_Weapon_Kastov762", 1.8, 3.06)):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("camera_kick_pitch", pitch)
    f.set_editor_property("camera_kick_yaw", yaw)
    f.set_editor_property("camera_kick_damping", 0.6)
    f.set_editor_property("camera_kick_freq_hz", 13.0)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SHOTSHAKE-2] %s pitch x%s yaw x%s freq %s damp %s" % (path, f.get_editor_property("camera_kick_pitch"), f.get_editor_property("camera_kick_yaw"), f.get_editor_property("camera_kick_freq_hz"), f.get_editor_property("camera_kick_damping")))

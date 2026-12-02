# Golpe de cámara por tiro (visual, no mueve las balas) igualado al temblor tiro a tiro de MW19 en ADS
# (video 2026-11-28 01-50-59.mp4, ventanas de 50 ms sin la tendencia lenta; Scripts/video/shot_jitter.awk):
# M4 28 / 14 px a 1080p (costado / vertical), AK 17 / 15. keeper antes: 1,2 / 1,7 y 1,5 / 2,6 ("láser").
import unreal
for path, pitch, yaw in (("/Game/_main/DA_Weapon_M4", 1.55, 5.0), ("/Game/_main/DA_Weapon_Kastov762", 1.45, 3.0)):
    d = unreal.load_asset(path)
    f = d.get_editor_property("feel")
    f.set_editor_property("camera_kick_pitch", pitch)
    f.set_editor_property("camera_kick_yaw", yaw)
    f.set_editor_property("camera_kick_freq_hz", 16.0)
    f.set_editor_property("camera_kick_damping", 0.3)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[SHOTSHAKE] %s pitch %s yaw %s freq %s damp %s" % (path, f.get_editor_property("camera_kick_pitch"), f.get_editor_property("camera_kick_yaw"),
               f.get_editor_property("camera_kick_freq_hz"), f.get_editor_property("camera_kick_damping")))

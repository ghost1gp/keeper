# Valores del movimiento por tiro (MW19ShotMotion.cpp) en los Data Assets. Medidos en el video 2026-12-26 22-41-39.
import unreal
V = {
 "Kastov762": dict(set="AKILO47", shot_punch_ads_cm=5.7, shot_punch_ads_drop_deg=0.75, shot_roll_ads_deg=-3.3, shot_burst_fade=0.26,
   shot_depth_scale_ads=1.65, shot_punch_omega=27.0, shot_punch_hip_cm=2.6, shot_punch_hip_pitch_deg=0.4, shot_roll_hip_deg=-2.0, shot_hip_drop_scale=0.15),
 "AR15":      dict(set="MIKE4",   shot_punch_ads_cm=4.0, shot_punch_ads_drop_deg=0.85, shot_roll_ads_deg=1.0, shot_punch_omega=25.0, shot_punch_hip_cm=3.1,
   shot_punch_hip_pitch_deg=0.4, shot_roll_hip_deg=-2.0, shot_hip_drop_scale=0.15),
 "MP5":       dict(set="MPAPA5",  shot_punch_ads_cm=3.5, shot_punch_ads_drop_deg=0.7, shot_roll_ads_deg=0.8, shot_punch_omega=27.0, shot_punch_hip_cm=2.0,
   shot_punch_hip_pitch_deg=0.4, shot_roll_hip_deg=-1.5, shot_hip_drop_scale=0.15),
}
for w, v in V.items():
    d = unreal.load_asset("/Game/_main/DA_Weapon_" + w); f = d.get_editor_property("feel")
    for k, x in v.items():
        if k == "set": f.set_editor_property("shot_motion_set", getattr(unreal.MW19ShotMotionSet, x))
        else: f.set_editor_property(k, x)
    d.set_editor_property("feel", f)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d, False)
    unreal.log("[SM] %s guardado=%s set=%s" % (w, ok, f.get_editor_property("shot_motion_set")))

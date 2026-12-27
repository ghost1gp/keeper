# Vuelca (60 Hz) la pista tag_weapon de los clips base de disparo que usa keeper -> Saved/shot_base_clips.json (paso 1 de shot_motion_inl.py)
import unreal, json
o = {}
for w, p in (("Akilo47", "Kastov762"), ("Mike4", "M4"), ("Mpapa5", "MP5")):
    s = unreal.load_asset("/Game/_main/DA_Anims_" + p)
    for k, nm in (("Hip", "fire"), ("Ads", "ads_fire")):
        a = s.get_editor_property(nm).get_editor_property("base")
        L = a.get_play_length(); v = []
        for i in range(int(round(L * 60)) + 1):
            T = unreal.AnimationLibrary.get_bone_pose_for_time(a, "tag_weapon", min(i / 60.0, L), True)
            v.append([T.translation.x, T.translation.y, T.translation.z, T.rotation.x, T.rotation.y, T.rotation.z, T.rotation.w])
        o[w + k] = v
json.dump(o, open(unreal.Paths.project_saved_dir() + "shot_base_clips.json", "w"))
unreal.log("[BASE] ok %d" % len(o))

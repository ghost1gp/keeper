import unreal
da = unreal.load_asset("/Game/_main/DA_Anims_Kastov762")
for nm in ("fire","ads_fire"):
    t = da.get_editor_property(nm)
    for part in ("base","pose_l","pose_r","recoil"):
        a = t.get_editor_property(part)
        unreal.log("[FIRECLIP] %s.%s = %s len=%s" % (nm, part, a.get_name() if a else None, a.get_play_length() if a else None))
for nm, part in (("fire","pose_l"),("fire","base"),("fire","pose_r"),("fire","recoil")):
    a = da.get_editor_property(nm).get_editor_property(part)
    if not a: continue
    names = unreal.AnimationLibrary.get_animation_track_names(a) if hasattr(unreal.AnimationLibrary,"get_animation_track_names") else []
    unreal.log("[FIRECLIP] %s.%s tracks=%d" % (nm, part, len(names)))
    for bone in ("tag_weapon","j_gun","tag_ads","tag_camera","j_wrist_ri","tag_view"):
        if bone not in [str(n) for n in names]: continue
        out=[]
        for tt in (0.0,0.02,0.04,0.06,0.08,0.10,0.15,0.2,0.3,0.5):
            if tt > a.get_play_length(): continue
            try:
                tr = unreal.AnimationLibrary.get_bone_pose_for_time(a, bone, tt, True)
                loc = tr.translation
                out.append("%.2f:(%.2f,%.2f,%.2f)" % (tt, loc.x, loc.y, loc.z))
            except Exception as e:
                out.append("err")
                break
        unreal.log("[FIRECLIP] %s.%s %s %s" % (nm, part, bone, " ".join(out)))

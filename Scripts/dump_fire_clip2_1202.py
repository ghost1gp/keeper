import unreal
da = unreal.load_asset("/Game/_main/DA_Anims_Kastov762")
for nm in ("fire",):
    a = da.get_editor_property(nm).get_editor_property("pose_l")
    for bone in ("tag_weapon",):
        out=[]
        for tt in (0.0,0.1,0.2,0.3,0.4,0.5,0.6,0.7,0.8,1.0,1.2,1.5,2.0,2.5,3.0):
            tr = unreal.AnimationLibrary.get_bone_pose_for_time(a, bone, min(tt, a.get_play_length()), True)
            r = tr.rotation.rotator()
            out.append("%.1f:(%.2f,%.2f,%.2f|r%.1f,%.1f,%.1f)" % (tt, tr.translation.x, tr.translation.y, tr.translation.z, r.roll, r.pitch, r.yaw))
        unreal.log("[FIRECLIP2] %s %s %s" % (nm, bone, " ".join(out)))

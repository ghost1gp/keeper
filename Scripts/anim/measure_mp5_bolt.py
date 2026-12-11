# Mide el cerrojo / manija de carga de la MP5 en los clips del arma (vm_sm_mpapa5_reload*, carpeta weapon) cuadro a cuadro,
# para fijar los tiempos del foley (boltopen / boltclose) donde se ve el movimiento. Además vuelca los valores actuales del
# DA_Weapon_MP5 que toca fix_mp5_1210.py. Salida: Saved/Logs/mp5_bolt.txt
#   UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=".../measure_mp5_bolt.py" -nullrhi -unattended -nosplash
import os
import unreal

OUT = []
W = "/Game/_main/placeholder/anim/wp/mpapa5/weapon/vm_sm_mpapa5_"
for clip in ("reload_empty", "reload", "raise_first"):
    path = W + clip
    a = unreal.load_asset(path)
    if not a:
        OUT.append("FALTA " + path)
        continue
    skel = a.get_editor_property("skeleton")
    n = unreal.AnimationLibrary.get_num_frames(a)
    length = a.get_editor_property("sequence_length") if hasattr(a, "sequence_length") else unreal.AnimationLibrary.get_sequence_length(a)
    bones = [str(b) for b in unreal.AnimationLibrary.get_animation_track_names(a)]
    sel = [b for b in bones if "bolt" in b.lower() or "charg" in b.lower()]
    OUT.append("%s: %d cuadros, %.3f s, huesos %s" % (clip, n, length, sel))
    for b in sel:
        base = None
        for f in range(n + 1):
            t = min(f * length / max(n, 1), length)
            tr = unreal.AnimationLibrary.get_bone_pose_for_time(a, b, t, False)
            loc = tr.translation
            if base is None:
                base = loc
            d = loc - base
            OUT.append("  %s f%03d t=%.3f d=(%.2f, %.2f, %.2f)" % (b, f, t, d.x, d.y, d.z))

w = unreal.load_asset("/Game/_main/DA_Weapon_MP5")
OUT.append("ads_viewmodel_fov %s hip_viewmodel_fov %s" % (w.get_editor_property("ads_viewmodel_fov"), w.get_editor_property("hip_viewmodel_fov")))
feel = w.get_editor_property("feel")
for k in ("kick_back_hip", "kick_up", "kick_rot_hip", "kick_roll_hip", "hip_rise_stack_max", "hip_wrist_rise_stack_max",
          "hip_wrist_burst_rise_max", "hip_rise_burst_max", "hip_kick_stack_max"):
    OUT.append("feel %s = %s" % (k, feel.get_editor_property(k)))
rec = w.get_editor_property("stats").get_editor_property("recoil")
for k in ("recoil_deg_per_second", "ads_recoil_scale", "aim_kick_scale", "visual_kick_scale", "hip_recoil_scale"):
    OUT.append("recoil %s = %s" % (k, rec.get_editor_property(k)))
for c in w.get_editor_property("action_sounds"):
    s = c.get_editor_property("sounds")
    OUT.append("cue %s %.3f %s" % (c.get_editor_property("clip_name"), c.get_editor_property("time"), [x.get_name() for x in s]))
open(os.path.join(unreal.Paths.project_saved_dir(), "Logs", "mp5_bolt.txt"), "w").write("\n".join(OUT))

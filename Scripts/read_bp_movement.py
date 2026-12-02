# Solo lectura: valores de postura del componente de movimiento y de la cámara en BP_MW19Character.
import unreal
bp = unreal.load_asset("/Game/_main/BP_MW19Character")
cdo = unreal.get_default_object(bp.generated_class())
m = cdo.get_editor_property("character_movement")
for p in ("capsule_height_interp_speed", "prone_capsule_interp_speed", "transition_speed_multiplier", "settle_duration", "crouch_speed", "prone_speed", "prone_capsule_half_height", "crouched_half_height"):
    try: unreal.log("[BPMOVE] %s = %s" % (p, m.get_editor_property(p)))
    except Exception as e: unreal.log("[BPMOVE] %s = ? (%s)" % (p, e))
for p in ("prone_camera_boom_z_offset", "standing_camera_boom_z_offset", "prone_camera_interp_speed", "crouched_eye_height", "base_eye_height"):
    try: unreal.log("[BPMOVE] %s = %s" % (p, cdo.get_editor_property(p)))
    except Exception as e: unreal.log("[BPMOVE] %s = ? (%s)" % (p, e))

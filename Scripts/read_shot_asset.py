# Solo lectura: cómo están importados los sonidos de las capas de disparo (tipo, carga, compresión, duración).
import unreal
for p in ("/Game/_main/audio/kastov762/weap_akilo_fire_plr_shot_07", "/Game/_main/audio/kastov762/weap_akilo_fire_plr_lfe_01",
          "/Game/_main/audio/kastov762/weap_akilo_fire_plr_mech_02", "/Game/_main/audio/mike4/weap_iw9_mike4_fire_plr_01"):
    a = unreal.load_asset(p)
    info = [type(a).__name__]
    for prop in ("duration", "loading_behavior", "sound_asset_compression_type", "compression_quality", "is_streaming", "b_seekable_streaming", "initial_chunk_size", "virtualization_mode", "sound_class_object"):
        try:
            info.append("%s=%s" % (prop, a.get_editor_property(prop)))
        except Exception:
            pass
    unreal.log("[SHOTASSET] %s %s" % (p.split("/")[-1], " ".join(info)))

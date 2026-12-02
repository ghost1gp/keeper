# Capas de disparo del jugador sin compresión (PCM) y cargadas con el nivel: los sonidos largos comprimidos se
# decodificaban en tiempo real y el estampido arrancaba ~130 ms tarde (medido con Scripts/video/audio_compare.ps1 contra
# el video de MW19 2026-11-30 00-38-53.mp4). Afecta solo a las capas cercanas del arma (fire_plr / lfe / mech / fcg).
import unreal
lib = unreal.EditorAssetLibrary
done = []
for folder in ("/Game/_main/audio/kastov762", "/Game/_main/audio/mike4"):
    for path in lib.list_assets(folder, recursive=False):
        name = path.split("/")[-1].split(".")[0]
        if "_fire_plr" not in name and "_fcg_" not in name:
            continue
        a = unreal.load_asset(path)
        if not isinstance(a, unreal.SoundWave):
            continue
        a.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
        a.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        lib.save_loaded_asset(a)
        done.append(name)
unreal.log("[FIREPCM] %d sonidos: %s" % (len(done), ", ".join(done[:12])))

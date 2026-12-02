# Sway quieto en ADS calibrado contra kastov-m4-sway-ads.mp4 (Scripts/video/idle_calib.ps1, sway_fit.awk, sway_reg.awk).
# Vista: período horizontal 4,7 s y vertical 2,9 s (cvars r_scope_relief_sway_freq_x/y 0,85 / 1,38), amplitud con
# IdleADSSwayDegPerSec. Mira: el arma gira en contra de la deriva filtrada (IdleSwayGunLag*). Sin respiración en ADS:
# en el video la mira se explica entera por la deriva (r 0,98).
import unreal
for path, speed, lag, sx, sy in (("/Game/_main/DA_Weapon_Kastov762", 0.51, 0.45, 0.36, 0.52),
                                 ("/Game/_main/DA_Weapon_M4", None, 0.1, 0.34, 0.16)):
    d = unreal.load_asset(path)
    if speed is not None:
        st = d.get_editor_property("stats"); s = st.get_editor_property("sway")
        s.set_editor_property("idle_ads_sway_deg_per_sec", speed)
        st.set_editor_property("sway", s); d.set_editor_property("stats", st)
    f = d.get_editor_property("feel")
    f.set_editor_property("idle_sway_gun_lag_sec", lag)
    f.set_editor_property("idle_sway_gun_lag_scale", sx)
    f.set_editor_property("idle_sway_gun_lag_scale_y", sy)
    f.set_editor_property("breath_ads_scale", 0.0)
    d.set_editor_property("feel", f)
    unreal.EditorAssetLibrary.save_loaded_asset(d)
    f = d.get_editor_property("feel")
    unreal.log("[IDLESWAY] %s speed %s lag %s sx %s sy %s breathADS %s" % (path, d.get_editor_property("stats").get_editor_property("sway").get_editor_property("idle_ads_sway_deg_per_sec"),
               f.get_editor_property("idle_sway_gun_lag_sec"), f.get_editor_property("idle_sway_gun_lag_scale"),
               f.get_editor_property("idle_sway_gun_lag_scale_y"), f.get_editor_property("breath_ads_scale")))

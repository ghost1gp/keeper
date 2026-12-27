# Calibración de la M4 (MW19 mike4) medida en el video 2026-12-26 21-04-33.mp4: cafetería y ruina (cadera) y hotel (ADS).
_FIRE = dict(volume=0.85, volume_ads=0.56, burst_drop_db=4.5, burst_drop_db_ads=2.6)
_MECH = dict(volume=0.28, volume_ads=0.40, burst_drop_db=2.5, burst_drop_db_ads=2.3, pitch_min_ads=0.985, pitch_max_ads=1.015)
_CLICK = dict(volume=0.53, volume_ads=0.58)
OVERRIDES = {
    "fire_first_plr": _CLICK,
    "fire_last_plr": _CLICK,
    "fire_plr": _FIRE,
    "fire_last_fire_plr": _FIRE,
    "fire_plr_mech": _MECH,
    "fire_last_plr_mech": _MECH,
    "fire_plr_lfe": dict(volume=0.45, volume_ads=0.85, burst_drop_db=3.5, burst_drop_db_ads=3.2, delay_sec=0.001,
                         pitch_min=1.05, pitch_max=1.08, pitch_min_ads=0.98, pitch_max_ads=1.015),
    # Exterior: video 2026-12-26 22-41-39.mp4, por energía entre 90 y 250 ms (el wav original weap_ar2_..._ext1 no está en ningún
    # volcado; el genérico trae ~8 dB más de 50-100 Hz: pasa altos).
    "fire_plr_atmo:ext": dict(volume=0.85, volume_ads=0.85, burst_drop_db=6.5, burst_drop_db_ads=6.0, high_pass_hz=130.0),
    "fire_plr_atmo:int": dict(volume=0.60, volume_ads=0.50, burst_drop_db=5.4, burst_drop_db_ads=5.4, delay_sec=0.034,
                              pitch_min=0.85, pitch_max=1.10),
}
EQ = [(380.0, -2.0, 1.1), (98.0, 2.0, 2.0), (5200.0, 2.0, 2.0)]

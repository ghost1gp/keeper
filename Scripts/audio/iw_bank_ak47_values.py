# Calibración del AK-47 (MW19 akilo47) medida en el video 2026-12-26 22-41-39.mp4 (163-176 s, exterior, ADS, 53 tiros).
# El video no tiene al AK disparando en cadera ni en interiores: cadera = ADS con la relación cadera/ADS de la M4 (misma
# clase), interior = el aire de la M4.
OVERRIDES = {
    "fire_first_plr": dict(volume=0.72, volume_ads=0.80, attack_sec=0.0213, delay_sec=-0.008),
    "fire_plr": dict(volume=0.95, volume_ads=0.64, burst_drop_db=3.2, burst_drop_db_ads=2.2, attack_sec=0.029),
    "fire_plr_mech": dict(volume=0.36, volume_ads=0.50, burst_drop_db=0.0, burst_drop_db_ads=0.0, attack_sec=0.0293),
    "fire_plr_lfe": dict(volume=0.22, volume_ads=0.28, burst_drop_db=1.5, burst_drop_db_ads=1.5, attack_sec=0.0229, delay_sec=0.002,
                         pitch_min=0.95, pitch_max=1.0, pitch_min_ads=0.91, pitch_max_ads=0.98),
    "fire_plr_atmo": dict(attack_sec=0.0214),
    "fire_plr_atmo:ext": dict(volume=0.70, volume_ads=0.70, high_pass_hz=90.0, burst_drop_db=3.0, burst_drop_db_ads=3.0, delay_sec=0.026,
                              pitch_min=0.92, pitch_max=1.05),
    "fire_plr_atmo:int": dict(volume=0.60, volume_ads=0.50, burst_drop_db=5.4, burst_drop_db_ads=5.4, delay_sec=0.034,
                              pitch_min=0.85, pitch_max=1.10),
    "dryfire_plr": dict(attack_sec=0.0218),
}
EQ = [(60.0, 5.5, 1.0), (330.0, -2.5, 1.6), (9000.0, 1.0, 1.5)]
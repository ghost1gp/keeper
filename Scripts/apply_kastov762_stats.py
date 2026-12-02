# Carga los valores del panel de stats de la Kastov 762 (sin accesorios, panel de la build que mostró el usuario el 2026-11-25) en SU Data Asset.
# Otras armas: copiar este script, cambiar ASSET_PATH y los números.
#
# Uso (editor cerrado):
#   UnrealEditor-Cmd.exe "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript
#       -script="D:\Unreal Projects\keeper\Scripts\apply_kastov762_stats.py" -unattended -nosplash
# o desde el editor: Tools > Execute Python Script.
import unreal

ASSET_PATH = "/Game/_main/DA_Weapon_Kastov762"

da = unreal.load_asset(ASSET_PATH)
if da is None:
    raise RuntimeError("No se encontró " + ASSET_PATH)

log = unreal.log


def setp(obj, **kwargs):
    for k, v in kwargs.items():
        obj.set_editor_property(k, v)
    return obj


# ---- Stats simples (las usa el resto del sistema y las armas sin tramos) ----
setp(da,
     base_damage=34.0,
     base_rounds_per_minute=600.0,
     base_effective_range=4100.0,   # cm: fin del primer tramo (41 m)
     base_magazine_capacity=30)

stats = da.get_editor_property("stats")

# ---- Daño por distancia: el panel nuevo solo da el primer tramo (34); los otros dos quedan del panel viejo ----
brackets = []
for start, dmg in [(0.0, 34.0), (41.0, 27.0), (53.0, 25.0)]:
    b = unreal.WeaponDamageRangeBracket()
    setp(b, start_meters=start, damage=dmg)
    brackets.append(b)
stats.set_editor_property("damage_ranges", brackets)

# ---- Zonas: daño de zona / daño del tramo (34) ----
# cabeza 50 (x1.5 del panel), cuello y torso superior 36, resto 34
zones = stats.get_editor_property("hit_zone_multipliers")
setp(zones, head=50.0 / 34.0, neck=36.0 / 34.0, upper_torso=36.0 / 34.0, upper_arms=1.0, lower_arms=1.0,
     lower_torso=1.0, upper_legs=1.0, lower_legs=1.0)
stats.set_editor_property("hit_zone_multipliers", zones)

# ---- Potencia de fuego ----
stats.set_editor_property("fire_modes", [unreal.WeaponFireMode.FULL_AUTO, unreal.WeaponFireMode.SEMI_AUTO])
setp(stats, bullet_velocity=560.0, reserve_magazines=3)  # 30 + 90 de reserva

# ---- Hipfire (máximos). Regla: todo es "de pie" salvo que el estado lo reemplace.
# SUPOSICIÓN de orden (etiquetas cortadas en el panel): de pie, moviéndose, saltando, deslizando ----
spread = stats.get_editor_property("spread")
setp(spread, standing_deg=7.70, moving_deg=8.80, jumping_deg=13.00, sliding_deg=10.00,
     crouched_deg=0.0, prone_deg=0.0,  # el panel no los da: 0 = usar el valor de pie
     min_spread_fraction=0.4, ads_deg=0.3)
stats.set_editor_property("spread", spread)

# ---- Recoil ----
recoil = stats.get_editor_property("recoil")
# Gun Kick 18.2 ° = subida media de la mira (°/s); recoil control = velocidad de vuelta; flinch recibido 0.3x = resistencia 0.7
setp(recoil, first_shot_recoil_scale=1.0, recoil_deg_per_second=18.2,
     horizontal_recoil_control_deg_per_sec=28.7, vertical_recoil_control_deg_per_sec=51.9,
     recovery_delay_ms=150.0, flinch_resistance=0.7,
     # Sensación (no viene del panel): kick al 60%, suavizado 40 ms, ±10%, deriva lateral suave
     aim_kick_scale=0.6, kick_smoothing_ms=40.0, kick_randomness=0.1,
     horizontal_drift_ratio=0.08, visual_kick_scale=1.0,
     # Patrón preliminar (captura de la puerta): sube casi recto y se va a la derecha ~0.3 del vertical
     horizontal_bias_ratio=0.3, horizontal_bias_ramp_shots=5.0)
stats.set_editor_property("recoil", recoil)

# ---- Sway ----
sway = stats.get_editor_property("sway")
setp(sway, idle_ads_sway_deg_per_sec=0.4, idle_sway_delay_ms=2200.0,
     hip_gun_bob_deg=1.1, ads_gun_bob_deg=0.1,  # bob de ADS = 0.1 / 1.1 del de cadera
     hip_idle_sway_deg=1.3, hip_turn_sway_deg=20.9, hip_strafe_accuracy_deg=-1.9)
stats.set_editor_property("sway", sway)

# ---- Handling ----
handling = stats.get_editor_property("handling")
# La recarga NO se toca (la da la animación; pedido del usuario 2026-11-25).
setp(handling, ads_time_ms=280.0, ads_out_time_ms=370.0, ads_in_air_time_ms=326.0,
     raise_time_ms=967.0, drop_time_ms=700.0,
     sprint_to_fire_ms=210.0, sprint_to_fire_in_air_ms=231.0, slide_to_fire_ms=370.0,
     dive_to_fire_ms=450.0)
stats.set_editor_property("handling", handling)

# ---- Movilidad (m/s) ----
mobility = stats.get_editor_property("mobility")
setp(mobility, move_speed=4.5, crouch_speed=2.1, sprint_speed=6.1, ads_move_speed=2.3,
     super_sprint_speed=7.4, super_sprint_duration_sec=6.5, strafe_speed=3.5, firing_move_speed=4.0)
stats.set_editor_property("mobility", mobility)

da.set_editor_property("stats", stats)
ok = unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)
log("[KASTOV] Guardado: %s" % ok)

# ---- Verificación ----
s = da.get_editor_property("stats")
log("[KASTOV] tramos: %s" % [(b.get_editor_property("start_meters"), b.get_editor_property("damage"))
                            for b in s.get_editor_property("damage_ranges")])
log("[KASTOV] spread: %s" % s.get_editor_property("spread"))
log("[KASTOV] recoil: %s" % s.get_editor_property("recoil"))
log("[KASTOV] handling: %s" % s.get_editor_property("handling"))
log("[KASTOV] mobility: %s" % s.get_editor_property("mobility"))

# Info de las curvas de recoil existentes (para saber cómo se normaliza el patrón)
for path in ["/Game/_main/placeholder/patterns/Curve_RecoilVertical",
             "/Game/_main/placeholder/patterns/Curve_RecoilHorizontal"]:
    c = unreal.load_asset(path)
    if c:
        vals = [round(c.get_float_value(float(i)), 3) for i in range(0, 30, 3)]
        log("[KASTOV] %s: %s" % (path, vals))

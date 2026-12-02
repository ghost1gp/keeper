# Compara DA_Weapon_M4 con el panel de MWII que mandó Ghost el 2026-11-29 (solo lectura).
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
st = d.get_editor_property("stats")
def g(o, n):
    try: return o.get_editor_property(n)
    except Exception as e: return "FALTA"
out = []
def cmp(label, have, want):
    ok = isinstance(have, (int, float)) and abs(float(have) - float(want)) < 0.006
    out.append("%s %s: DA=%s panel=%s" % ("OK " if ok else "DIF", label, round(have, 4) if isinstance(have, float) else have, want))
cmp("rpm", g(d, "base_rounds_per_minute"), 811); cmp("cargador", g(d, "base_magazine_capacity"), 30)
cmp("reserva cargadores", g(st, "reserve_magazines"), 3); cmp("velocidad bala", g(st, "bullet_velocity"), 900)
for b, (s0, dm) in zip(g(st, "damage_ranges"), [(0, 34), (40, 31), (58, 26)]):
    cmp("tramo %s m" % s0, g(b, "start_meters"), s0); cmp("dano tramo %s m" % s0, g(b, "damage"), dm)
hz = g(st, "hit_zone_multipliers")
for n, v in [("head", 41), ("neck", 34), ("upper_torso", 34), ("lower_torso", 34), ("upper_arms", 30), ("lower_arms", 34), ("upper_legs", 30), ("lower_legs", 30)]:
    cmp("zona " + n, g(hz, n), round(v / 34.0, 4))
h = g(st, "handling")
for n, v in [("ads_time_ms", 235), ("ads_out_time_ms", 240), ("sprint_to_fire_ms", 180), ("raise_time_ms", 933), ("drop_time_ms", 667)]:
    cmp(n, g(h, n), v)
m = g(st, "mobility")
for n, v in [("move_speed", 4.70), ("ads_move_speed", 2.99), ("firing_move_speed", 4.15), ("strafe_speed", 3.60), ("crouch_speed", 2.20), ("sprint_speed", 6.92), ("super_sprint_speed", 7.37), ("super_sprint_duration_sec", 4.0)]:
    cmp(n, g(m, n), v)
r = g(st, "recoil")
for n, v in [("recoil_deg_per_second", 16.2), ("horizontal_recoil_control_deg_per_sec", 12.3), ("vertical_recoil_control_deg_per_sec", 43.1), ("flinch_resistance", 0.77)]:
    cmp(n, g(r, n), v)
s = g(st, "sway")
for n, v in [("idle_ads_sway_deg_per_sec", 0.40), ("ads_gun_bob_deg", 0.09), ("hip_idle_sway_deg", 1.31), ("hip_gun_bob_deg", 1.15), ("hip_turn_sway_deg", 20.9), ("hip_strafe_accuracy_deg", -1.90)]:
    cmp(n, g(s, n), v)
for x in out: unreal.log("[M4DIFF] " + x)

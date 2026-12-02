# Stats de la M4 de la captura del panel de MWII (Saved/ref/m4 stats.png, sin accesorios) + FOV/distancia de ADS medidos
# contra Saved/ref/M4 Ads fov.png. Mapeo igual que la Kastov (ver memoria weapon-stats-system).
import unreal
L = []
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
k = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")

def setp(obj, name, val):
    try:
        obj.set_editor_property(name, val)
        L.append("%s=%s" % (name, val))
    except Exception as e:
        L.append("FALTA %s (%s)" % (name, e))

setp(d, "base_rounds_per_minute", 811.0)
setp(d, "base_magazine_capacity", 30)
setp(d, "ads_viewmodel_fov", 56.0)
setp(d, "ads_viewmodel_depth_cm", 4.7)
st = d.get_editor_property("stats")
br = []
for start, dmg in [(0.0, 34.0), (40.0, 31.0), (58.0, 26.0)]:
    b = unreal.WeaponDamageRangeBracket(); b.set_editor_property("start_meters", start); b.set_editor_property("damage", dmg); br.append(b)
setp(st, "damage_ranges", br)
hz = st.get_editor_property("hit_zone_multipliers")
# Panel (de arriba abajo): cabeza 41, cuello 34, torso sup 34, torso inf 34, brazo sup 30, brazo inf 34, pierna sup 30, pierna inf 30.
for n, v in [("head", 41.0), ("neck", 34.0), ("upper_torso", 34.0), ("lower_torso", 34.0), ("upper_arms", 30.0), ("lower_arms", 34.0), ("upper_legs", 30.0), ("lower_legs", 30.0)]:
    setp(hz, n, v / 34.0)
setp(st, "hit_zone_multipliers", hz)
setp(st, "bullet_velocity", 900.0)
setp(st, "reserve_magazines", 3)
h = st.get_editor_property("handling")
setp(h, "ads_time_ms", 235.0); setp(h, "ads_out_time_ms", 240.0); setp(h, "sprint_to_fire_ms", 180.0); setp(h, "reload_time_ms", 0.0)
setp(st, "handling", h)
m = st.get_editor_property("mobility")
for n, v in [("move_speed", 4.70), ("ads_move_speed", 2.99), ("firing_move_speed", 4.15), ("strafe_speed", 3.60), ("crouch_speed", 2.20), ("sprint_speed", 6.92), ("super_sprint_speed", 7.37), ("super_sprint_duration_sec", 4.0)]:
    setp(m, n, v)
setp(st, "mobility", m)
r = st.get_editor_property("recoil")
kr = k.get_editor_property("stats").get_editor_property("recoil")
setp(r, "recoil_deg_per_second", 16.2)
setp(r, "horizontal_recoil_control_deg_per_sec", 12.3)
setp(r, "vertical_recoil_control_deg_per_sec", 43.1)
setp(r, "aim_kick_scale", kr.get_editor_property("aim_kick_scale"))
setp(r, "horizontal_bias_ratio", round(2.3 / 16.2, 3))
setp(st, "recoil", r)
s = st.get_editor_property("sway")
setp(s, "idle_ads_sway_deg_per_sec", 0.40); setp(s, "hip_idle_sway_deg", 1.31); setp(s, "hip_turn_sway_deg", 20.9); setp(s, "hip_strafe_accuracy_deg", -1.90)
setp(st, "sway", s)
setp(d, "stats", st)
unreal.EditorAssetLibrary.save_loaded_asset(d)
for x in L: unreal.log("[M4STATS] " + x)

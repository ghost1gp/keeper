# M4: valores del panel de MWII (captura de Ghost del 2026-11-29, sin accesorios) que el Data Asset tenía copiados de la
# Kastov (DA_Weapon_M4 se creó duplicando DA_Weapon_Kastov762). El resto del panel ya coincidía (m4_stats.py).
# - Estremecimiento recibido x0,23 -> FlinchResistance 0,77.
# - Aumento de velocidad 933 ms / velocidad de caída 667 ms -> RaiseTimeMs / DropTimeMs.
# No se tocan: el bob de ADS (0,3, calibrado contra el video 00-07-40 en ac8286e; el panel dice 0,09) ni el de cadera.
# Sin campo todavía: retroceso y control desde la cadera (21,9 / 34,2 / 59,8 grados/s), estremecimiento infligido x0,71,
# penetración 13 in.
import unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
st = d.get_editor_property("stats")
r = st.get_editor_property("recoil"); r.set_editor_property("flinch_resistance", 0.77); st.set_editor_property("recoil", r)
h = st.get_editor_property("handling"); h.set_editor_property("raise_time_ms", 933.0); h.set_editor_property("drop_time_ms", 667.0)
st.set_editor_property("handling", h)
d.set_editor_property("stats", st)
unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[M4PANEL] flinch_resistance=%s raise=%s drop=%s" % (r.get_editor_property("flinch_resistance"),
           h.get_editor_property("raise_time_ms"), h.get_editor_property("drop_time_ms")))

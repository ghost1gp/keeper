# M4 en cadera (video 00-09-20, 0:26.6-0:27.3): ~22 px a la derecha por ~53 arriba en una rafaga de ~10 tiros; en ADS recta.
import os, unreal
d = unreal.load_asset("/Game/_main/DA_Weapon_M4"); st = d.get_editor_property("stats"); r = st.get_editor_property("recoil")
r.set_editor_property("hip_horizontal_bias_ratio", float(os.environ.get("HIP_BIAS", "0.55")))
st.set_editor_property("recoil", r); d.set_editor_property("stats", st); unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[BIAS] hip=%s" % r.get_editor_property("hip_horizontal_bias_ratio"))

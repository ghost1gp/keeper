# ADS caminando (video 00-07-40, M4 0:24-0:36): el aro del alza sube y baja 8 px y va 5-8 px de costado (640x360).
# Lo nuestro: 2.7 px vertical. El bob de ADS sale de ADSGunBobDeg/HipGunBobDeg: 0.1/1.1 -> 0.3/1.1.
import os, unreal
v = float(os.environ.get("ADS_BOB", "0.3"))
for p in ["/Game/_main/DA_Weapon_Kastov762", "/Game/_main/DA_Weapon_M4"]:
    d = unreal.load_asset(p); st = d.get_editor_property("stats"); s = st.get_editor_property("sway")
    s.set_editor_property("ads_gun_bob_deg", v); st.set_editor_property("sway", s); d.set_editor_property("stats", st)
    unreal.EditorAssetLibrary.save_loaded_asset(d); unreal.log("[BOB] %s ads_gun_bob_deg=%s" % (p, v))

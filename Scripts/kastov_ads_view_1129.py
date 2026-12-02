# Kastov: tamaño de las miras en ADS igual al video de MW19 (2026-11-28 01-50-59.mp4, 76,9 s, a 1920x1080).
# Medido en recortes x4: video cara del alza 137,5 px, aro del guión 32,5 px.
# Tamaño en pantalla = ancho / (distancia x tan(FOV/2)). Dos piezas a distancias distintas (alza cerca, guión lejos)
# separan las dos perillas: el corrimiento de profundidad cambia más el alza; el FOV escala las dos igual.
# OJO: la cara del alza del AK NO está en tag_align_gun (que queda sobre la tapa del cajón): está ~12 cm más adelante.
# Su distancia real se sacó midiendo el alza en dos estados (FOV 69,5 / corrimiento -3,35 -> 121 px; FOV 73,7 /
# -7,77 -> 140 px): queda a ~17,7 cm del ojo. Iteraciones (keeper, cara / guión): FOV 42 y 0 -> ~186 / 55,8;
# 73,7 y -7,77 -> 140 / 33,8; final 75 y -7,77 (abre un 3 % más).
# Golpe hacia el ojo: el alza crece x1,16 en el video -> 17,7 x (1 - 1/1,16) = 2,45 cm; tope = 2,45 / 0,9 = 2,7.
import unreal
k = unreal.load_asset("/Game/_main/DA_Weapon_Kastov762")
k.set_editor_property("ads_viewmodel_fov", 75.0)
k.set_editor_property("ads_viewmodel_depth_cm", -7.77)
f = k.get_editor_property("feel")
f.set_editor_property("kick_back_ads", 2.45)
f.set_editor_property("ads_kick_back_max_cm", 2.7)
k.set_editor_property("feel", f)
unreal.EditorAssetLibrary.save_loaded_asset(k)
unreal.log("[KASTOVADS] fov %s depth %s kick %s max %s" % (k.get_editor_property("ads_viewmodel_fov"),
           k.get_editor_property("ads_viewmodel_depth_cm"), f.get_editor_property("kick_back_ads"),
           f.get_editor_property("ads_kick_back_max_cm")))

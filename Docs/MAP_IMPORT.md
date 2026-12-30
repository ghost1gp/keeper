# Importar mapas de CoD (export de Husky) — keeper

Mapa importado: **Armistice Training Facility (mp_br_tut, MW19)** → `/Game/Maps/mp_br_tut/mp_br_tut`.
Uso local como campo de pruebas (no se distribuye).

Después se importaron igual **Shipment** (`mp_shipment`), **King** (`mp_m_king`) y **Killhouse** (`mp_killhouse`): ver el final.

## Qué trae el export
- `.c2m`: binario con la geometría del mundo (`mapGeometry`, 95 superficies) y los 341 xmodels usados. Formato
  descifrado en `Scripts/map_import/c2m_convert.py` (cabecera del archivo).
- `.map`: 4263 `misc_model` con `origin` / `angles` (pitch yaw roll, estilo Quake) / `modelscale`.
- `_mats.json`: textura color/normal/gloss/reveal y TechSet de cada material. `exported_images/`: TGA.
- El `.obj` de Husky es solo la geometría del mundo (sin props) y con escala rara: no se usa.

## Pasos (reproducibles)
1. `python -I Scripts/map_import/c2m_convert.py <exported_maps/modern_warfare_4> mp_br_tut Saved/MapImport/mp_br_tut`
   (python de UE: `Engine/Binaries/ThirdParty/Python3/Win64/python.exe`). ~30 s.
2. `UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=D:/Unreal Projects/keeper/Scripts/map_import/ue_import_map.py -nullrhi -unattended`
   con `MAPIMPORT_PHASES=textures` → `materials,meshes` → `level` (ruta del script con `/`, con `\u` falla).
3. Puntos de aparición: `python -I Scripts/map_import/find_spawns.py Saved/MapImport/mp_br_tut <x> <y> 4` → copiar
   `spawns.json` a `Scripts/map_import/mp_br_tut_spawns.json` y volver a correr la fase `level`.

## Decisiones
- Ejes: CoD pulgadas, Y izquierda → UE cm, Y derecha. El OBJ va en espacio CoD (cm): el importador de OBJ de UE
  ya espeja Y (verificado). Rotaciones: matriz Quake → `S·R·S` → cuaternión.
- UV: se escriben tal cual en el OBJ (con `1-v` los carteles salian con el texto invertido en vertical).
- `MAPIMPORT_FORCE=1` reimporta mallas existentes.
- Materiales: `M_IW_Opaque` / `M_IW_Masked` en `/Game/Maps/_IW`. Roughness = 1 − gloss. TechSet `alt` = recorte
  (opacidad del revealMap o alfa del color), `bad`/`bar` = capas de mezcla (recorte por revealMap, la malla se
  separa 0.4 cm por la normal para que no parpadee). Las capas de 2 texturas (`2n`, `26n`…) usan solo la primera.
- Hologramas de punto de captura (`cop_*`) no se importan.
- Mallas opacas con Nanite (respaldo al 100 % de triángulos: la colisión compleja usa esa malla). Colisión compleja
  como simple; pasto, cables, casquillos, capas de mezcla y periferia sin colisión.
- Luz: sol móvil 10 lux + SkyAtmosphere + SkyLight en tiempo real + niebla + nubes; exposición histograma EV100 0–3.5.
- GameMode del nivel: `BP_GameMode`. KillZ −3000.

## Shipment, King y Killhouse (2026-12-30)
Mismos pasos, más dos al final. `MAPIMPORT_MAP` / `MAPIMPORT_SRC` dicen qué mapa; el centro y la zona de juego están en `MW19MatchSetup.cpp` y
`Config/DefaultGame.ini` (`PlayAreas`).

| Mapa | Actores | Grupos de copias | Capturas de reflexión |
|---|---|---|---|
| Shipment | 9656 | 99 | no lleva (al aire libre) |
| King | 2746 | 90 | 13 |
| Killhouse | 6890 | 206 | 16 |

- **Copias juntas**: la fase `level` llama a `cg_packInstances`: cada malla repetida pasa a un solo actor con instancias. De los 9535 props de
  Shipment, 4600 son contenedores del horizonte.
- **Vidrio**: los materiales de vidrio salían opacos y negros. Ahora van a `M_IW_Glass` (translúcido; opacidad 0,28, vehículos 0,6). En King y
  Killhouse es lo que deja entrar el sol por las claraboyas.
- **Tintes**: Husky no exporta el color con que IW tiñe contenedores y maderas. Se estiman por el nombre del material (`TINTES` en
  `ue_import_map.py`), con los contenedores medidos sobre las capturas de Ghost.
- **Brillo** (`gloss_range.py` → `<mapa>_gloss.json` → `MAPIMPORT_PHASES=gloss`): en IW el mapa de gloss viene estirado de 0 a 1 y cada material
  lo achica con una constante que Husky no exporta. Un ladrillo sucio quedaba en 0,87 y paredes, lonas y bolsas de arena parecían mojadas. Se
  estima un tope por tipo de superficie (`GlossScale` en los maestros); lo que dice `wet`, los vidrios y los vehículos no se tocan. Gloss medio:
  Killhouse 0,43 → 0,27, Shipment 0,47 → 0,34, King 0,44 → 0,28, Armistice 0,41 → 0,26. **Son topes estimados**, no datos de IW.
- **Reflejos**: dentro de un galpón todo reflejaba el cielo. `Scripts/map_import/reflections.py` pone una captura de caja y una grilla de
  esferas y las hornea (`cg_buildReflections` → `<mapa>_BuiltData`). **Hay que correrlo después de cada fase `level`**, que las borra, y necesita
  el editor con placa de video.
- `MAPIMPORT_ONLY=glass,…` rehace solo los materiales con ese texto. `MAPIMPORT_MASTERS=1` rehace los maestros, pero el editor se cierra al borrar
  un grafo ya usado: para agregar un parámetro, hacerlo como `ensure_tint` / `ensure_gloss`.
- Desde 2026-12-30 los reflejos en vivo son de Lumen (`r.ReflectionMethod=1`); las capturas quedan de respaldo.
- Volver a hornear reflejos encima de un `_BuiltData` cerraba el editor sin guardar (el paquete viene cargado a medias) y el mapa quedaba sin
  datos. Corregido en `cg_buildReflections`; el registro tiene que decir `16 de 16 capturas con datos … guardado=1`.
- **Minimapa**: `cg_minimapBake 60 560` en King y Killhouse, `60 1500` en Shipment (ver `Docs/HUD.md`).
- **Foto aérea y de carga**: ver las cabeceras de `Scripts/match/aerial.py` y `loading_pictures.py`.
- **Límite conocido**: en King falta la franja roja de las paredes: no viene en el export.

## Capas de mugre (2026-12-30)
Pasos: `python -I Scripts/map_import/layers.py <export> <mapa>` y después la fase `layers` de `ue_import_map.py` (con el editor compilado).

- **Color de vértice.** El `.c2m` lo trae y `c2m_convert.py` lo salteaba. En capas sueltas el alfa es cuánto se ven. En superficies de 2 y 3
  capas (`_0_2_2_`, `_0_3_3_` en el TechSet: casi todos los pisos y paredes) verde, azul y alfa son los pesos de las capas de arriba.
  `cg_vertexColors` los pasa a la malla por posición (error máximo 0,017 cm, ninguno sin pareja en Shipment).
- **Qué hace cada peso es un estimado**: Husky exporta solo las texturas de la primera capa. Verde = suciedad oscura, azul = humedad (más
  oscuro, brillante y liso), alfa = mugre de rincones. El dibujo sí es el de IW; un ruido le rompe el borde.
- `M_IW_Opaque`: interruptor `Layers`; `DirtAmount`, `DampAmount`, `RoughVar` (0,3), `NormalBoost` (1,3). `M_IW_Masked`: `VertexBlend` y
  `HeightBlend`. Para retocar solo el código: `MAPIMPORT_LAYERS=codigo`.
- **Máscaras en el canal verde** (rojo lleno): se importaban por el rojo y la capa salía entera. Eran los rectángulos claros de los
  contenedores, que en realidad son el logo de Cromwell. Los de TAAC y Rothwynn no están en el export (`shipping_container_logo_blank_r`).

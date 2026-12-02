# Importar mapas de CoD (export de Husky) — keeper

Mapa importado: **Armistice Training Facility (mp_br_tut, MW19)** → `/Game/Maps/mp_br_tut/mp_br_tut`.
Uso local como campo de pruebas (no se distribuye).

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

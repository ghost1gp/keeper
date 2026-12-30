# Materiales IW9 del plugin IWToUE (2026-12-27)

Referencias: 9 capturas de Ghost (maniquíes, M4, Kastov, MP5) y los videos de MW. Respaldo previo: `Saved/Backup_materials_1227`.

## Formato
- `unk_semantic_0x0`: color; alpha = metal (`_s`). En el cargador de la AR15 el alpha no es metal: `Default Spec` queda en 1 (metal apagado).
- `unk_semantic_0x4` (IW8: `0x9`): NOG. R = gloss, G y A = normal hemi-octaédrica, B = oclusión.
- `0xC` (IW8: `0x1B`): opacidad. `0x8`: emisivo. `0x32` / `_cm`: máscara de camuflaje. `0x3D` / `_dm`: máscara de detalle.

## Errores corregidos
1. **Normales** (`Shaders/NOGConvert.usf`). Usaba (G, A) directo: quedaban giradas 45° y exageradas √2. Lo correcto es
   `((G+A)/2, (G−A)/2)`. Prueba: en 6 texturas es el único par casi sin rotacional (0,37–0,71 contra 0,77–0,87), y la divergencia
   coincide con la oclusión (+0,53 a +0,78). Este era el error que más se notaba.
2. **Gloss.** `1 − g` → `α = √(2/(1+2^(12g)))`, rugosidad = √α. El 12 es una calibración a ojo contra las capturas, no un dato de IW. La
   k = 18 de la charla de CoD:WWII deja la AR15 y la Kastov como charol.
3. **Ventana del cargador AR15.** Dos causas: `IW9_Glass` tenía opacidad = Fresnel con base blanca (siempre 1), y detrás del vidrio hay una
   pared que mira hacia adentro y que el master de doble cara dibujaba del revés. `IW9_Glass` se rehízo (capa ahumada, reflejo entero,
   remaches opacos) y el cargador es de una cara. `IW8_Glass` usa el mismo grafo.
4. **Culata AR15**: tenía el material del mapa (`M_IW_Opaque`) con `_cm` como gloss → `IW9_Base`.
5. **Receiver Kastov**: `Default Spec` 1 apagaba el metal → 0.
6. **SkyLight** (`proto` y `mp_br_tut`): hemisferio inferior negro → color del piso. Sin reflejos de Lumen, el metal reflejaba negro.

## Parámetros nuevos
- `Roughness Scale` (IW9_Base / IW9_Cloth, 1). MP5: 0,8 en el acero (upper, sight, mag, suppressor), porque en MW19 es más pulida.
- `Glass Tint`, `Glass Opacity`, `Glass Edge Opacity`, `Glass Roughness`, `Glass Specular`, `Glass Dirt` (vidrios).

## Herramientas (`Scripts/materials`)
- `studio.ps1 -Tag x [-Only AR15,white]`: fotos con luz fija en `Saved/MatStudio/x`. Tarda ~1 min.
- `iw9_masters.py`, `iw9_instances.py`: commandlet, en ese orden. `skylight_ground.py`: necesita el editor completo.
- `cg_matWpo <material>`: conecta World Position Offset (Python 5.5 no lo expone).

## Gotchas
- La primera corrida después de tocar un master sale con materiales a medio compilar (brazos sin normales): descartarla.
- `delete_all_material_expressions` no borra todo de una pasada: repetir.
- `r.ReflectionMethod=1` (Lumen) desde 2026-12-30, pedido de Ghost. Las fotos y medidas anteriores son con 0: los metales reflejaban solo
  el cielo y el color del piso.
- Un reimportado con IWToUE puede volver a poner `Default Spec` y texturas: correr `iw9_instances.py`.

## Ronda 2: cuello de los maniquíes y balas del cargador
Script: `Scripts/materials/iw9_polish.py` (commandlet). Respaldo previo: `Saved/Backup_mat2_1227`. Comparación: `Saved/Informe_1227/materiales.jpg`.

1. **Tela y plástico oscuros lavados** (`IW9_Base`, `IW9_Cloth`). La relación blanco / tela oscura es 18× en MW y era 7,6× acá: UE le suma a
   lo negro y rugoso un especular parejo. `Rough Specular` (0,3) dice cuánto queda con gloss bajo, y la oclusión también tapa el reflejo.
2. **Cuello**. Comparte material con la cara brillante, por eso salía como goma lustrada. `Dark Area Roughness` (0 = apagado) vuelve mate solo
   lo oscuro de un material mixto y `Dark Area Tint` lo oscurece. En los dos maniquíes: 0,85 y 0,5.
3. **Balas de la AR15**. `MI_Ammo_556n`: `Default Spec` 0,18 (menos metal, el difuso rellena lo oscuro), `Roughness Scale` 1,15 y textura
   desaturada `T_Ammo_556n_win_c`. Vidrio: `Glass Tint` 0,012 / 0,010 / 0,008, `Glass Opacity` 0,34, `Glass Edge Opacity` 0,6,
   `Glass Roughness` 1,8.

| Medido en las fotos | antes | ahora | MW |
|---|---|---|---|
| Brillo de la bala (RGB) | 208 187 90 | 183 175 143 | 182 173 129 |
| Saturación del brillo | 57 % | 22 % | 29 % |
| Claro / oscuro entre balas | ~100× | 9× | 3,2× |
| Luminancia del cuello (lineal) | 0,10 | 0,044 | 0,008 a 0,086 (rojo), 0,025 (blanco) |

El hueco entre balas sigue más oscuro que en MW: en su captura hay una mesa clara que rebota luz y en el estudio el fondo es negro.
El velo del vidrio se ajusta con el sol del juego, no en el estudio: las luces de área no iluminan lo traslúcido.

## Ronda 3: operadores "bajo la lluvia" (2026-12-30)
Rangers I (MilSim), Rasp (Thirst) y Barrage parecían mojados. Script: `Scripts/materials/oper_wet_fix.py` (commandlet, 58 instancias).

1. **El alpha no era metal.** `IW9_Base` usa el alpha del color como metal cuando `Default Spec` = 0. En estos tres el alpha trae otra cosa:
   la cara de Rangers I quedaba 39 % metálica, las manos 48-58 % y el pasamontañas de Barrage 64 %. Con `Default Spec` = 1 se apaga.
2. **Tela**: le faltaba la rugosidad que sí tiene la de Ghost → `Roughness Scale` 1,8. Piel → 1,4.
3. **Lentes naranjas de Rangers I**: material `3ac1bed2` con padre `IW9_Glass`, tinte (0,42 0,13 0,015), opacidad 0,45.
4. **Retratos**: rehechos. `cg_portrait tomar` se usa desde `cg_menu 1` y con `-NoTextureStreaming` (sin eso salen borrosos); el filo rojo de
   la página de facciones se apaga solo mientras saca la foto. `portraits.py` reimporta los nueve: si solo cambiaron tres, descartar el resto.

Antes de dar por bueno un operador importado: mirar el alpha del color. Si en la piel o la tela no es casi negro, no es metal.

## Ronda 4: acero más pulido (2026-12-30)
`iw9_instances.py`: en Kastov, AR15 y MP5 las piezas con acero (receiver, cañones, frenos, miras, rieles, cargadores metálicos) van a
`Roughness Scale` 0,8 y `Rough Specular` 0,5; el polímero queda en 1 y 0,38 (antes 0,3 todo). El guardamanos comparte material con el cañón.

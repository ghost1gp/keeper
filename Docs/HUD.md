# HUD de MW19 (2026-12-28)

Todo dibujado con Canvas. Medidas a 1080p, sacadas de `2026-12-26 21-04-33.mp4` cuadro a cuadro.
Código: `MW19HUD.cpp` (cruz, hitmarker, puntaje, aviso de arma), `MW19HUDStatus.cpp` (brújula, munición, nombre), `MW19HUDMatch.cpp` (partida, ver `MATCH.md`), `MW19Minimap.cpp`, `MW19UIPaint.h`.

## Tipografía
DIN del sistema (`bahnschrift.ttf`), con Roboto de respaldo. Sin hinting. `DrawUIText(... Wide)` la estira: la de MW19 es entre 1,10 y 1,20 más ancha.

## Brújula (`cg_compass`)
- Es un cilindro visto de frente: `x = 470 · sen(0,5185° · d)`. Marcas cada 15°.
- Se apaga hacia las puntas (215-355 px) y cerca del centro (60-90 px). Dos barras a ±41 px y el rumbo en naranja; muestra la letra si está a menos de 11,25° de un cardinal.
- `cg_northYaw` (-90) es el norte. El nombre del lugar es uno por mapa (`PlaceName`): los mapas importados no traen zonas.

## Minimapa (`cg_minimap`)
- Recuadro de 217 px en (26, 22), gira con el jugador. **5,2 px por metro**: medido registrando el plano cuadro a cuadro (37,5 px/s en sprint táctico, a 7,2 m/s).
- El plano sale de la geometría: trazas verticales cada 20 cm. Techo con más de 1,8 m de aire abajo = interior (relleno y borde blanco); macizo alto = rayado; 0,45-1,7 m = borde gris. Terreno, plantas y alambre se descartan por el nombre del material.
- En Armistice cuesta 10 ms por bloque, así que va horneado: `cg_minimapBake [radio=100]` → `Content/_main/ui/minimap/<mapa>.mm` (184 KB, 6 s). **Volver a hornear si cambia el mapa.** En un mapa plano o con techo va un segundo número, la altura desde donde mira hacia abajo: `cg_minimapBake 60 560` en King y Killhouse (si no, sale el techo del galpón) y `60 1500` en Shipment. Con ese número además usa cuatro trazas por celda y reconoce las paredes huecas de madera (10-15 cm), y el agua o un foso de al lado no bajan el piso. En los demás niveles se arma al vuelo con 1,2 ms por cuadro como máximo.
- Los enemigos aparecen en rojo donde dispararon por última vez (2 s) y como rombo rojo sobre la brújula. Los compañeros, con una flecha celeste que marca para dónde miran. Los maniquíes no disparan.
- Con límites de partida, lo de afuera va tapado con una trama roja que se apaga en 95 px y una línea de 2 px (225, 85, 50), medido en el mismo video. Los límites son `AreaMin`/`AreaMax` de `AMW19GameState`.

## Munición
Ícono de 150 × 75 centrado en (1569, 988,5). Cargador en negrita de 26 px contra x = 1748, reserva fina de 18 px. Rojo con 30 % o menos, y ahí aparece «R RECARGAR» a 94,5 px bajo la mira.
Con el cargador bajo y sin reserva, en ese mismo lugar «POCA MUNICIÓN» en amarillo (226, 204, 52), como en el video (883-1037 px de ancho contra 880-1039). «SIN MUNICIÓN» en rojo cuando no queda nada: el color es propio, no sale en ninguna captura.

## Nombre del enemigo (`cg_enemyNames`)
Rombo y nombre en rojo cuando está bajo la mira (canal Bullet, 60 m).

## Puntaje por baja (`cg_scoreFeed`, `cg_scoreKill`)
Número grande que se achica, óvalo de 250 × 25 px detrás (aparece en 2 cuadros, aguanta 2, se va en 12) y las líneas a la derecha.
El óvalo está hecho de los mismos cuadraditos de 3 px que las fichas del menú. **Es un pedido de Ghost**: en el video comprimido no se distinguen.

El puntaje sale 0,2 s después del hitmarker (medido en el video), también en práctica.

## Hitmarker
`cg_hitmarkerStyle` 0 = MW19 (sigue la apertura de la cruz), 1 = MWII. Variables `cg_hm19*`.

## Muerte
El HUD entero se esconde en la cámara de muerte. Esa cámara busca un lado libre (`FindDeathCameraSpot`): antes, contra un mueble, quedaba adentro del cuerpo.

## Letal, táctica y aviso de granada (`cg_grenadeIndicator`)
Táctica en (1776, 984), letal en (1849, 984). Aviso rojo a 112,5 px del centro, con flecha a 153,5 px, late cada 0,6 s. Medidas en `EQUIPMENT.md`.

## Nombres de compañeros
Marca y nombre celestes (`cg_teamNames`). Si dos nombres se tapan, el de más atrás queda solo con la marca; detrás de una pared o a más de 50 m, también. Al apuntar se aclaran cerca de la mira.

## Teclas y telemetría
Las teclas dibujadas son las que la persona tiene puestas, y pasan a las del mando cuando lo usa (`MW19Keys`). FPS, latencia y pérdida de datos van arriba a la izquierda si se prenden en Opciones.

## Lo que falta porque no existe el sistema
Medidor de mejora de campo, zonas con nombre.

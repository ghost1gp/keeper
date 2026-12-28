# Nivel frontend: inicio, operadores, armería y campo de tiro (2026-12-28)

Mapa: `/Game/Maps/frontend/L_Frontend`. Un solo nivel con cinco zonas separadas por oscuridad; la cámara salta de una a otra.
Referencias: las 4 capturas de Ghost (loadout, PRIMARY WEAPON SELECT, variantes, M4A1 GUNSMITH) y el menú real de MW19 (`mp_frontend10`).

| Zona | Qué es | Etiquetas |
|---|---|---|
| Inicio | Escuadra de maniquíes en el hangar de `mp_frontend10` | `FE.Cam.Inicio` |
| Operadores | Maniquí solo sobre negro (la luz de las fotos de materiales) | `FE.Cam.Operadores` |
| Armería | Banco con las bolsas de arena, arma acostada | `FE.Cam.Armeria`, `FE.Cam.Arma`, `FE.Arma` |
| Armero | Arma de perfil en el vacío negro | `FE.Cam.Armero`, `FE.Armero` |
| Campo de tiro | Sala con puesto, blancos y dummies; ahí se juega de verdad | — |

## Código
- `MW19Frontend.{h,cpp}`: estados, foco, cámaras, arma expuesta, equipo guardado, entrada al campo de tiro.
- `MW19FrontendDraw.cpp`: todo el dibujo (Canvas). `MW19FrontendShared.h`: tarjetas y medidas del armero.
- `MW19UIPaint.h`: piezas compartidas con el HUD: rejilla de cuadraditos, óvalo de luz, filetes, tecla, disco.
- `MW19MenuPaint.h`: piezas de cualquier página del menú: ficha, foto, fila con flechas (`Row`), cartel de dos botones (`Dialog`).
- `MW19MatchSetup.{h,cpp}`: los valores de la página «Partida con bots» (mapa, jugadores, nivel, límites).

## Páginas
- **JUGAR** (la primera): Duelo por equipos, Todos contra todos, Campo de tiro, Opciones, Salir. Esc pregunta antes de cerrar. El juego arranca acá (`GameDefaultMap`).
- **OPCIONES:** la misma página que en la pausa (`OPTIONS.md`), sobre la escena desenfocada.
- **PARTIDA CON BOTS:** cinco filas y COMENZAR; Tab cambia de modo. Sale a negro en 0,3 s y abre el mapa con su pantalla de carga (`MATCH.md`).
- `MW19WeaponActor`: piezas por ranura (`SetPartOverrides`); `AMW19Character::SetLoadout / GiveWeaponWithParts` (replicado); el arma del piso conserva sus piezas.

- **Aviso de conexión:** si el anfitrión se va o la red se corta, se vuelve acá con «SE PERDIÓ LA CONEXIÓN» (`AMW19Frontend::Register`).

## Manejo
Ratón, teclado (flechas o WASD, con repetición) y mando; el pie muestra las teclas de lo último que se usó. Volver: Esc, F3 o B. En el armero, arrastrar o la palanca derecha gira el arma. En el campo de tiro, Esc abre la pausa, que tiene «Volver al menú».

## Consola
`cg_menu 0-3 | equipo | arma [0|1] | armero [0|1] | opciones | partida [tdm|ffa] | comenzar | arriba|abajo|izq|der|ok|atras|tab | foco n | clase n | pieza DA_wp_… | quitar | quitartodo | jugar | reset`; el puntero de prueba es `cg_menuMouse` (`OPTIONS.md`).
`cg_giveWeapon AR15|Kastov762|MP5 [DA_wp_… …]` entrega el arma con esas piezas.

## Los cuadraditos y el óvalo (medido en las capturas)
- Celda de **3 px**: cuadrado de 2×2 y línea oscura de 1 px. Va alineada al píxel de pantalla, si no parpadea.
- Ficha elegida = degradé vertical + óvalo de luz cos² cuantizado a la celda + dos filetes que brillan más en el centro y derraman 7 px afuera.
- Hay tres paletas, una por pantalla (`LookList`, `LookLoadout`, `LookSmith`): MW19 no usa el mismo azul en todas.
- La fuente sin hinting (`EFontHinting::None`): con hinting el texto chico quedaba con las letras separadas.

## Cámaras del banco
Ajustadas por mínimos cuadrados contra las capturas: error de 2 px en las dos puntas del arma. `FE.Cam.Arma` FOV 33,66; `FE.Cam.Armeria` 27,6.

## Rehacer desde cero (en este orden)
1. `python Scripts/frontend/fe_convert.py` (campo de tiro: modelos y texturas).
2. `fe_materials.py` (commandlet).
3. `Scripts/map_import/ue_import_map.py` con `MAPIMPORT_MAP=mp_frontend10`, `MAPIMPORT_PHASES=meshes`.
4. `import_agent_anims.py` (editor completo).
5. `python parts_stage.py`, luego `import_parts.py` (editor completo), `fix_parts_materials.py`, `setup_parts.py`, `fix_mp5_icon.py`.
6. `import_ui_sounds.py` (commandlet con `-AllowCommandletAudio`).
7. `build_level.py` (commandlet; rehace el nivel entero, se puede repetir).

## Gotchas de los `.cast`
- El importador de IWToUE **suelda vértices que coinciden**: los cargadores traen dos copias encimadas (`j_mag1` y `j_mag2`, el de la recarga) y quedaban estirados. `parts_stage.fix_cast` corre la segunda 0,004 cm.
- Los de la MP5 (MW19) traen las **caras al revés** de sus normales: se veían negras. `fix_cast` las da vuelta.
- En MW19 el normal+gloss va en la semántica `0x9`; `IW9_Base` lo espera en `0x4` (`fix_parts_materials.py`).

## Qué es criterio propio y no dato de IW
- Los multiplicadores de cada accesorio y las barras de estadísticas del armero. La recarga no se toca (1,0 en todas las piezas).
- Sin piezas importadas: miras, silenciadores, láser, acople y ventaja aparecen como ficha vacía. Variantes desactivadas, como pidió Ghost.

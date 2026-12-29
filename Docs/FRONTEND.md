# Nivel frontend: inicio, operadores, armería y campo de tiro (2026-12-28)

Mapa: `/Game/Maps/frontend/L_Frontend`. Un solo nivel con las zonas separadas por oscuridad; la cámara salta de una a otra.
Referencias: las 4 capturas de Ghost del armero (loadout, PRIMARY WEAPON SELECT, variantes, M4A1 GUNSMITH), las 3 del menú (CUSTOMIZE MIL-SIM de MW19,
OPERATORS de MWIII, LOADOUTS de Warzone), la ficha KNIFE [MELEE] y el menú real de MW19 (`mp_frontend10`).

| Zona | Qué es | Etiquetas |
|---|---|---|
| Inicio | Escuadra de cuatro en el galpón de King (`mp_m_king`): el operador elegido en el medio y otros tres de su facción | `FE.Cam.Inicio`, `FE.Escuadra` |
| Facciones | Los dos elegidos delante de la lámina de SPECGRU / KORTAC | `FE.Cam.Facciones`, `FE.Op.Faccion` |
| Aspecto | Operador de cuerpo entero en el depósito del galpón | `FE.Cam.Operadores`, `FE.Op.Aspecto` |
| Armamentos | Operador con el arma en foco delante de una calle fuera de foco | `FE.Cam.Clase`, `FE.Op.Clase` |
| Armería | Banco con las bolsas de arena, arma acostada; también cuchillo y granadas | `FE.Cam.Arma`, `FE.Arma` |
| Armero | Arma de perfil en el vacío negro (así son las capturas del armero) | `FE.Cam.Armero`, `FE.Armero` |
| Campo de tiro | El de MWII: cabina, túnel de 60 m y blancos sobre rieles; ahí se juega de verdad (ver "Campo de tiro") | tres capturas de Ghost |

## Código
- `MW19Frontend.{h,cpp}`: estados, foco, cámaras, arma expuesta, equipo guardado, entrada al campo de tiro.
- `MW19FrontendOperators.cpp`: el operador de exhibición (`AMW19DisplayOperator`), las páginas de facciones y aspectos, y `cg_portrait`.
- `MW19FrontendSheet.cpp`: la ficha del arma (daño por zona y números, contra el arma de fábrica).
- `MW19Operator.{h,cpp}`: Data Asset del operador (`/Game/_main/operators/DA_Oper_*`), lo elegido en el menú y cómo se viste el personaje en la partida (cuerpo, cabeza y brazos; las zonas de daño siguen siendo las de siempre).
- `MW19FrontendDraw.cpp`: el dibujo de las demás páginas (Canvas). `MW19FrontendShared.h`: tarjetas y medidas del armero.
- `MW19UIPaint.h`: piezas compartidas con el HUD: rejilla de cuadraditos, óvalo de luz, filetes, tecla, disco.
- `MW19MenuPaint.h`: piezas de cualquier página del menú: ficha, foto, fila con flechas (`Row`), cartel de dos botones (`Dialog`).
- `MW19MatchSetup.{h,cpp}`: los valores de la página «Partida con bots» (mapa, jugadores, nivel, límites).

## Páginas
- **JUGAR** (la primera): Duelo por equipos, Todos contra todos, Campo de tiro, Opciones, Salir. Esc pregunta antes de cerrar. El juego arranca acá (`GameDefaultMap`).
- **OPERADORES:** dos facciones con sus retratos. Enter equipa; sobre el que ya está puesto abre sus aspectos (también G). F marca la facción favorita: es la que se usa en el campo de tiro y en Todos contra todos; en Duelo por equipos la LEALTAD y la COALICIÓN usan cada una la suya. Los bots se reparten todos los aspectos.
- **ARMERÍA:** diez armamentos propios y cinco de fábrica (F cambia de lista); la estrella es con el que se aparece. Principal, secundaria, cuerpo a cuerpo, táctica y letal. G abre el armero, I la ficha.
- **OPCIONES:** la misma página que en la pausa (`OPTIONS.md`), sobre la escena desenfocada.
- **PARTIDA CON BOTS:** cinco filas y COMENZAR; Tab cambia de modo. Sale a negro en 0,3 s y abre el mapa con su pantalla de carga (`MATCH.md`).
- `MW19WeaponActor`: piezas por ranura (`SetPartOverrides`); `AMW19Character::SetLoadout / GiveWeaponWithParts` (replicado); el arma del piso conserva sus piezas.

- **Aviso de conexión:** si el anfitrión se va o la red se corta, se vuelve acá con «SE PERDIÓ LA CONEXIÓN» (`AMW19Frontend::Register`).

## Manejo
Ratón, teclado (flechas o WASD, con repetición) y mando; el pie muestra las teclas de lo último que se usó. Volver: Esc, F3 o B. En el armero, arrastrar o la palanca derecha gira el arma. En el campo de tiro, Esc abre la pausa, que tiene «Volver al menú».

## Consola
`cg_menu 0-3 | equipo | arma [0|1] | armero [0|1] | opciones | partida [tdm|ffa] | comenzar | arriba|abajo|izq|der|ok|atras|tab | foco n | clase n | aspectos | favorita | previa | fabrica | ficha | objeto 2-4 | pieza DA_wp_… | quitar | quitartodo | jugar | reset`; el puntero de prueba es `cg_menuMouse` (`OPTIONS.md`).
`cg_wear Ghost|GhostClasico|MilSim|Barrage|Jabber|Thirst|Scorch|Bale|BBQ` cambia de operador en el acto; `cg_operator <clave>` (al arrancar: `-dpcvars=cg_operator=Thirst`) fuerza el de esta máquina; `cg_operators 0` deja a todos con el cuerpo del Blueprint.
`cg_giveWeapon AR15|Kastov762|MP5 [DA_wp_… …]` entrega el arma con esas piezas.

## Los cuadraditos y el óvalo (medido en las capturas)
- Celda de **3 px**: cuadrado de 2×2 y línea oscura de 1 px. Va alineada al píxel de pantalla, si no parpadea.
- Ficha elegida = degradé vertical + óvalo de luz cos² cuantizado a la celda + dos filetes que brillan más en el centro y derraman 7 px afuera.
- Hay tres paletas, una por pantalla (`LookList`, `LookLoadout`, `LookSmith`): MW19 no usa el mismo azul en todas.
- La fuente sin hinting (`EFontHinting::None`): con hinting el texto chico quedaba con las letras separadas.

## Campo de tiro (2026-12-29, copiado de tres capturas de MWII)

- **Medidas** sacadas de las capturas por puntos de fuga (ojo a 152 cm): túnel de 812 cm de ancho, goma hasta 325, franja roja de 18 cm a 278 de alto, pantallas de techo con el labio a 286 cada 430 cm (labios a 5,7 y 10,0 m), marco con cuatro vidrios de 203, repisas a 69 y 119 cm. Los números del piso, 10, 25 y 50, son metros reales desde el marco.
- **Coordenadas:** `build_level.py` usa `N(x, y, z)`: x hacia la derecha del tirador (0 a 812), y pista abajo (0 = marco). Las mallas `rg_*` de `campo_convert.py` ya vienen giradas para ponerse en `N(0, y)` sin rotar.
- **Blancos** (`AMW19RailTarget`): van y vienen por el riel con su foco propio (2,55 m a cada lado; 95, 110 y 130 cm/s), pegan por zonas como un jugador (`BoneAt`), caen hacia atrás al quedar sin vida y se levantan a los 2,4 s. Sonidos `trial_target_*` de MW19.
- **Portones** (`AMW19SwingGate`): el jugador los empuja con el cuerpo y vuelven solos.
- **Maniquíes** de todas las posturas: apagados; tecla F en la página CAMPO DE TIRO (`[MW19.Campo] Maniquies`). Llevan la etiqueta `FE.Maniqui`.
- **Consola:** `cg_railMove 0|1`, `cg_railPark <índice|todos> <-1..1>`, `cg_menu maniquies [0|1]`.
- **Costo** (1080p, RTX 3070, parado en el puesto): GPU 18,3 ms el campo viejo, 14,6 ms este. Los operadores del menú duermen mientras se juega (`SetAsleep`): su piel costaba 1,1 ms por cuadro.
- **Dos fallas viejas:** 40 mallas del campo y de la mesa del armero nunca habían recibido su material (se veían con el damero de Unreal), y las texturas DXT1 de IW, que no traen alfa, se leían como 100 % metal. Las mallas `.cast` traen los triángulos en sentido horario: `campo_convert.py` los da vuelta según las normales.
- **Comparación con las capturas** (mismo encuadre, brillo medio de 24 recuadros): pared derecha 56,58,61 → 48,50,53; pantalla oscura 66,68,69 → 61,63,64; pantalla clara 93,97,100 → 85,88,90; hormigón 164,174,172 → 165,167,163; vidrio de arriba 27,39,38 → 25,41,37.

## Cámaras del banco
Ajustadas por mínimos cuadrados contra las capturas: error de 2 px en las dos puntas del arma. `FE.Cam.Arma` FOV 33,66; `FE.Cam.Armeria` 27,6.

## Rehacer desde cero (en este orden)
1. `python Scripts/frontend/fe_convert.py` (campo de tiro: modelos y texturas de IW). Después, las piezas propias: `python Scripts/frontend/campo_convert.py`, y `campo_import.py` y `campo_sounds.py` en un commandlet (`RG_ONLY=mat` = solo materiales; `RG_MASTERS=1` rehace los materiales base).
2. `fe_materials.py` (commandlet).
3. `Scripts/map_import/ue_import_map.py` con `MAPIMPORT_MAP=mp_frontend10`, `MAPIMPORT_PHASES=meshes`.
4. `import_agent_anims.py` (editor completo).
5. `python parts_stage.py`, luego `import_parts.py` (editor completo), `fix_parts_materials.py`, `setup_parts.py`, `fix_mp5_icon.py`.
6. `import_ui_sounds.py` (commandlet con `-AllowCommandletAudio`).
7. Galpón y objetos: `props_convert.py`, `props_import.py` (King entra con `Scripts/map_import`, `MAPIMPORT_MAP=mp_m_king`).
8. Operadores: `python -I operators_stage.py`, `operators_import.py` (editor completo), `import_menu_clips.py`, `operators_setup.py`.
9. Láminas: `python faction_plate.py`, `python street_plate.py`, `python Scripts/ui/body_sheet.py`, y `plates_import.py` (commandlet).
10. Retratos: `cg_portrait <clave>` y `cg_portrait tomar <clave>` en el menú, `python portraits.py <Saved/Retratos> <Saved/MapImport/fe_ops>`, `portraits.py` (commandlet) y otra vez `operators_setup.py`.
11. `build_level.py` (commandlet; rehace el nivel entero, se puede repetir).

## Gotchas de los `.cast`
- El importador de IWToUE **suelda vértices que coinciden**: los cargadores traen dos copias encimadas (`j_mag1` y `j_mag2`, el de la recarga) y quedaban estirados. `parts_stage.fix_cast` corre la segunda 0,004 cm.
- Los de la MP5 (MW19) traen las **caras al revés** de sus normales: se veían negras. `fix_cast` las da vuelta.
- En MW19 el normal+gloss va en la semántica `0x9`; `IW9_Base` lo espera en `0x4` (`fix_parts_materials.py`).

- Los brazos de MWII cuelgan las clavículas de `j_spineupper` y los de MWIII de `j_spine4`. ABP_Arms solo corre en su propio esqueleto: `reparent_cast` los iguala antes de importar y `operators_setup.py` les pone el esqueleto de los brazos del maniquí (`cg_shareSkeleton`). Sin eso los brazos y el arma desaparecían en primera persona.

## El cierre al cargar un mapa (placa colgada)
Una de cada seis o siete cargas terminaba con `DXGI_ERROR_DEVICE_HUNG` en el primer cuadro (`RenderVirtualShadowMaps(Nanite) / NodeAndClusterCull`). Es una falla conocida de Unreal 5.5 con las RTX 30 y 40: ese recorte choca con Lumen corriendo en la cola de cálculo paralela
([1](https://forums.unrealengine.com/t/2655968), [2](https://forums.unrealengine.com/t/2661642), [3](https://forums.unrealengine.com/t/2649934)).
`Config/Windows/WindowsEngine.ini` arranca con `r.Lumen.AsyncCompute=0` y `MW19GpuGuard.cpp` lo prende 90 cuadros después de cada carga (dejarlo apagado siempre cuesta 1,2 ms por cuadro en Armistice). Epic apunta a un problema del controlador de NVIDIA que se habría corregido en la 621.01.

## Qué es criterio propio y no dato de IW

- **Campo de tiro:** cómo oscilan, caen y se levantan los blancos, los portones que se empujan, la sala de atrás (queda a espaldas de la cámara en las capturas) y las piezas que no están en los modelos de IW: marco, vidrios, mamparas, portones, techo de la sala, espaldón, alfombras y bolsas.
- Los nombres de los aspectos «Dorado», «Agent Orange» y «Rasp» salen de las carpetas de los modelos; las descripciones son mías. **BBQ va en KorTac para equilibrar** (en MWIII es de SpecGru); Scorch no está confirmado.
- La ficha: el diseño es el de la captura del cuchillo; la radiografía está hecha con el maniquí de IW.
- Los tintes verde oliva de cajas, redes y mochila.
- Los multiplicadores de cada accesorio y las barras de estadísticas del armero. La recarga no se toca (1,0 en todas las piezas).
- Sin piezas importadas: miras, silenciadores, láser, acople y ventaja aparecen como ficha vacía. Variantes desactivadas, como pidió Ghost.

# Entrada, opciones y pausa (2026-12-28)

Un solo camino para todo lo que toca la persona: `AMW19PlayerController::PostProcessInput` → `AMW19Character::TickInput`, una vez por cuadro y antes de girar la vista.
Enhanced Input no se usa más: las teclas salen de `MW19Keys`, y se cambian en Opciones.

## Código
| Archivo | Qué hace |
|---|---|
| `MW19Keys.{h,cpp}` | 23 acciones con tecla principal, alternativa y botón; nombres en español; `[MW19.Teclas]` |
| `MW19Options.{h,cpp}` | La tabla de opciones: rango, valor de fábrica, cómo se aplica; `[MW19.Opciones]` (solo lo que cambia) |
| `MW19CharacterInput.cpp` | Teclado, ratón, palancas, ayuda para apuntar, vibración |
| `MW19MenuInput.{h,cpp}` | Lector único de los menús (teclado con repetición, ratón, mando), sonidos y texto tipeado |
| `MW19OptionsPage.{h,cpp}` | La página de opciones: la misma en el menú principal y en la pausa |
| `MW19Pause.{h,cpp}` | Pausa, elegir armamento, cambio de equipo, aviso de clase, telemetría |

Todo se guarda en `Saved/Config/…/GameUserSettings.ini`. Las corridas con `cg_autoTest` usan los valores de fábrica y **no escriben** ese archivo; con `-UserOptions` sí.

## Ratón (la escala de MW19)
- **0,0066° por punto y por unidad de sensibilidad.** Fábrica 6,00 = 0,0396°/punto.
- El proyecto giraba antes 0,1176°/punto (medido) = **17,8** de esta escala.
- Al apuntar, escalado relativo con coeficiente 1,33: a FOV 90 gira ×0,768 de la cadera. Antes no se escalaba; un multiplicador de 1,30 devuelve lo de antes.
- Fuentes de la constante: [SteamDB](https://steamdb.com/en/tools/sens-converter/call-of-duty), [GamingProMax](https://gamingpromax.com/tools/sensitivity-converter/modern-warfare-2019/).
- Nombres y rangos: los de los perfiles de MWII y MWIII de Ghost.

## Mando
| Medido en el juego | Valor |
|---|---|
| Palanca a fondo desde la cadera, sensibilidad 6 | 416 °/s |
| Palanca a fondo apuntando | 144 °/s |
| Ayuda para apuntar sobre un enemigo | 75,8 → 30,0 °/s (40 %) y lo sigue |

- Botones de fábrica: [guía oficial de MW19 en PS4](https://blog.activision.com/call-of-duty/2019-10/Getting-Started-in-Modern-Warfare-Controls-and-Settings). Teclas: [guía oficial de PC](https://blog.activision.com/call-of-duty/2019-10/Getting-Started-in-Modern-Warfare-Controls-and-Settings-PC).
- Velocidades de giro: [dvars de la época de MW2](https://www.se7ensins.com/forums/threads/mw2-vars.1870610/).
- **Criterio propio:** cómo se reparte la escala de 1 a 20, los exponentes de las curvas, la zona muerta de 0,15, los tipos «Precisión» y «Enfoque», y cuchillo/puños en la cruceta.

## Pausa (medida en el video 2026-12-26 22-41-39, 142,2–147,5 s)
- Abre en **un cuadro**, sin fundido, con el mundo desenfocado detrás (`M_PP_MenuBlurH/V`).
- Página principal: lista a la izquierda, mapa aéreo con el plano encima, modo y descripción. Armamentos: 10 propios y 5 de fábrica.
- La clase elegida en partida entra en la próxima aparición; en la cuenta regresiva, la práctica y el campo de tiro, al instante.
- Cambiar de equipo intercambia con el bot de menos bajas y no cuenta como muerte.
- La foto aérea de cada mapa sale de `Scripts/match/aerial.py`.
- La página de opciones sigue la de **MWII** (`Videos`, menú de pausa): no hay captura de la de MW19.

## Límites de cuadros (medidos)
Sin límite 10,7 ms · «En partida 60» 16,6 ms · menú principal 16,7 ms (60 de fábrica) · ventana en segundo plano: 30 de fábrica.

## Sonido
`Volumen de los efectos` baja `SMX_World`; `de la interfaz`, `SMX_Direct`; `general`, la salida final. Con efectos en 50: −4,3 LU en el disparo propio (no llega a −6 porque el disparo satura la salida, como en la captura de MW19).

## Consola
- `cg_opt` lista todo; `cg_opt <clave>` muestra una; `cg_opt <clave> <valor>` la cambia.
- `cg_menuMouse <x> <y> [clic] | clic | arrastrar <dx> <dy>` mueve un puntero de prueba (píxeles a 1080p); sin nada, vuelve el ratón de verdad.
- `cg_menuType <texto>` escribe en el campo abierto. `-ExecCmds` corta en cada coma: los decimales, con punto.

## Gotchas
- `EKeys::AnyKey` figura como apretada con cualquier tecla: hay que saltarla al capturar.
- F1 es el modo alambre del motor y Esc corta el PIE: la pausa abre con Esc o **F3**.
- `FMixerSubmix::SetOutputVolume` va de 0 a 1. `ApplyNonResolutionSettings` pisa el límite de cuadros: `CommitVideo` lo vuelve a poner.
- Varias muestras del mismo eje de mando en un cuadro se **suman**, y el valor queda hasta la próxima.
- En `cg_autoTest`, `fire@0` no dispara: usar `fire@0.1` o `key=LeftMouseButton@0.1`.

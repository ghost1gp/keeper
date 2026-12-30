# Partida: modos, bots, apariciones y lo que se ve (2026-12-28)

Duelo por equipos y todos contra todos, con bots en los lugares que no ocupa una persona. El modo práctica (abrir un mapa sin `?mode=`) sigue como siempre.
Reglas: scripts mp de MW19 1.64.5 (`war.gsc`, `dm.gsc`, `gamelogic.gsc`, `events.gsc`, `spawnfactor.gsc`, `spawnscoring.gsc`, `outofbounds.gsc`).

## Empezar una partida
- **Desde el menú:** JUGAR → Duelo por equipos / Todos contra todos → COMENZAR. Lo elegido queda en `GameUserSettings.ini`, `[MW19.Partida.tdm]` y `[MW19.Partida.ffa]`.
- **Desde la consola o el acceso directo:** `/Game/Maps/mp_br_tut/mp_br_tut?mode=tdm?players=12?diff=1`

| Opción | Qué es | Sin poner |
|---|---|---|
| `mode` | `tdm` o `ffa` | práctica |
| `players` | total, con las personas (máx. 24) | 12 / 8 |
| `diff` | bots: 0 recluta, 1 regular, 2 curtido, 3 veterano | 1 |
| `score` | bajas para ganar; 0 = sin límite | 75 / 30 |
| `time` | segundos; 0 = sin límite | 600 |
| `pre` | cuenta regresiva | 5 |

En red: `?listen` en el que hace de anfitrión; el otro entra con la IP. El nombre se cambia con `cg_name <nombre>` y la tarjeta en `[MW19.Perfil] Tarjeta`.

## Código
| Archivo | Qué hace |
|---|---|
| `MW19Match.{h,cpp}` | `AMW19GameMode` (fases, reglas, medallas), `AMW19GameState`, `AMW19PlayerState` |
| `MW19MatchSpawns.cpp` | mapa de navegación, puntos para recorrer, apariciones |
| `MW19Bot.{h,cpp}` | un bot; maneja al personaje con las mismas funciones `Input_*` que una persona |
| `MW19RemoteFire.cpp` | cómo se ven y suenan los disparos de los demás |
| `MW19HUDMatch.{h,cpp}` | marcador, bajas, carteles, tabla, final |
| `MW19MatchSetup.{h,cpp}` | tabla de mapas, opciones guardadas, `Open` / `OpenMenu` |
| `MW19LoadingScreen.{h,cpp}` | pantalla de carga |
| `MW19Loadout.{h,cpp}` | equipo de cada uno (armas, piezas, letal, táctica, cuchillo) |

**Fases:** `Loading` (navegación y apariciones) → `Prematch` (todos quietos) → `Playing` → `Ended` 4,5 s → `Results` 12 s → otra vez `Prematch`.

## Mapas
| Mapa | Jugadores | Bajas en 80 s con bots regulares | Puntería de los bots |
|---|---|---|---|
| Shipment (el que sale primero) | 12 | 71 | 13-28 % |
| Killhouse | 12 | 48 | 7-23 % |
| King | 6 | 8 en 35 s | 9-19 % |
| Armistice, Prototipo | 12 | | |

La puntería sube en mapas chicos porque se pelea a pocos metros (Armistice daba 8,7 %). Armistice queda en la lista, reservado para el tutorial.

## Agregar un mapa
1. Una línea en `FMW19MatchSetup::Maps()` (`MW19MatchSetup.cpp`).
2. Su zona en `Config/DefaultGame.ini`, `[/Script/keeper.MW19GameMode] +PlayAreas`: centro y medio tamaño en cm. Sin eso se usa un cuadrado de 80 m alrededor del PlayerStart.
3. Su foto de carga (`Scripts/match/loading_pictures.py`), su foto aérea para la pausa (`aerial.py`) y su minimapa (`cg_minimapBake`).
4. Si trae mallas chicas muy densas: `Scripts/map_import/collision_density.py` (ver Rendimiento).

La navegación se arma sola al empezar (1,5 s en Armistice). `cg_spawnDebug [segundos]` dibuja la zona, lo caminable y las apariciones.

## Apariciones
- Se reparten 48 lugares por la zona. Cada uno se puntúa con los factores de MW19: distancia a enemigos y compañeros, última muerte, quién lo usó y hace cuánto.
- Quedan descartados los que ve un enemigo, los que están a menos de 12,7 m de uno, los que tienen una granada viva y los del otro lado de la línea del medio.
- **Estimado:** todos los factores pesan igual. Los pesos están en el motor, no en los scripts.

## Puntos y medallas
- Baja 125 (del video, un duelo por equipos). Primera sangre y a quemarropa, 25 (de los videos).
- **Estimado:** las demás medallas también valen 25; la ayuda 20, doble con 35 de daño y triple con 70.
- Fuera de la zona: 5 s (el script da 3, pero con bordes puestos a mano; acá la zona es un recorte).

## Bots
Ven con ángulo y demora, oyen pasos y disparos, recuerdan 8 s dónde vieron a uno, se cubren, recargan, tiran granadas y trepan.
La tabla `GBotSkill` (`MW19Bot.cpp`) tiene los números de cada dificultad. **Son estimados**: los de MW19 están en el motor.

Medido en Armistice con 12, sin contar a la persona:

| | Bajas por segundo | Puntería | Vida (mediana) |
|---|---|---|---|
| Recluta | 0,16 | 6,7 % | 39 s |
| Regular | 0,27 | 8,7 % | 28 s |
| Curtido | 0,40 | 12 % | 15 s |
| Veterano | 0,41-0,51 | 18-20 % | 15 s |

Antes de ajustarlos, los regulares hacían 0,41-0,47 bajas por segundo con 24-26 % de puntería: mataban en 0,2 s. Lo que más cambió fue el temblor de la mira (`Shake`), que ahora va encima del resorte y crece con la ráfaga.

**Probar:** `cg_botTune <0-3> [campo valor]…` cambia la tabla en vivo, `cg_botLevel <0-3>` cambia a todos, `cg_matchStats` muestra la puntería, `cg_watchBot <n>` mira por los ojos de uno, `cg_botDebug 1` dibuja el camino, `cg_botLog 1`, `cg_bots 0`, `cg_botFire 0`. Cada baja deja una línea `[KILL]` con distancia y duración.

## Disparos de los demás
- Fogonazo, casquillo y luz hasta 25 m; trazadora fina de 4,1 m (largo de `cg_tracerlength`; el grosor es estimado).
- Sonido por capas según la distancia (sonidos `npc` de cada arma). Contra el disparo propio: −4 a −6 dB a 3 m, −12 a 25 m, −23 a 100 m. En los videos solo hay un disparo enemigo para comparar (escopeta a 6 m).
- `snd_testShot <metros> [arma] [grados]` prueba uno.

## Lo que se ve
Medido en `2026-12-26 21-04-33.mp4`: marcador abajo a la izquierda, lista de bajas, «N.ª BAJA», franja y tarjeta del que cae, puntaje 0,2 s después del hitmarker, rombos rojos en la brújula.
**Sin captura de referencia** (hechos con las texturas, los sonidos y los tiempos de los scripts): tabla (Tab), cuenta regresiva, final, pantalla de carga y aviso de fuera de zona.

## Pausa en partida
Esc o F3: armamentos (la clase nueva entra en la próxima aparición), cambio de equipo y opciones. La partida no se detiene. Detalles en `OPTIONS.md`.

## Pantalla de carga
La primera parte la dibuja Slate en su hilo (MoviePlayer), porque el juego está detenido; la segunda, el HUD. Las dos usan `MW19Loading::Paint` y el mismo reloj.
Los mapas con World Partition se cargan enteros ahí (`cg_loadWholeMap`): si no, faltaban zonas al empezar y un cliente quedaba congelado 8 s.
La foto queda puesta hasta que llegan las texturas (`cg_holdLoading`, `MW19Loading::TickHold`; 1,9 s en proto, 2,8-4,2 s en Armistice, 6 s como mucho). Antes el nivel, los brazos y el arma aparecían borrosos hasta 2 s. Recién ahí se abre desde negro y se levanta el arma.
Los brazos, las armas que se llevan y el equipo tienen siempre las texturas enteras (`HeldTextures`, 159 a 323 MB). Cargar enteras las de todo el mapa se probó y no va: 2,6 GB y paradas de segundos.
Las pruebas automáticas no esperan (con `-dpcvars=cg_holdLoading=2`, sí).

## Armas en el piso
- El que muere suelta el arma con las balas que tenía de verdad, también un cliente: las informa al servidor hasta 5 veces por segundo (`Server_ReportAmmo`). No suelta nada el que se mata solo ni quien tiene el cargador vacío (`weapons.gsc`).
- Pasar por encima de un arma igual a la que llevas te da sus balas, hasta la reserva con la que apareces; el sobrante queda en el piso y, si se vacía, el arma desaparece.
- Suenan al caer según el piso (`PlayWeaponDrop`), al recogerlas y al sacarles las balas. Los volúmenes son estimados.

## Rendimiento (12 jugadores, Armistice, 1080p, RTX 3070)
- Cuadros de más de 25 ms en 50 s de partida: 54 de 1330 al empezar, 0 de 3549 ahora (mediana 13,5 ms, la marca la placa de video).
- Reaparecer costaba 321-362 ms de congelamiento; ahora 5-8 ms.
- **La primera vez que pasaba cada cosa** (agacharse, disparar, morir) se congelaba 20-170 ms: Windows leía el código del motor del disco recién al ejecutarlo, y el motor está en un disco mecánico (11 ms por vuelta). `MW19Prefetch` lo lee todo seguido al arrancar: 212 MB en 2,6 s, en un hilo aparte.
- La física paraba hasta 129 ms cuando un cuerpo caía sobre basura muy densa: 88 mallas de Armistice llevan colisión más liviana (366.382 → 98.250 triángulos). Lo que se dibuja no cambia.

**Encontrar un tirón:** `cg_hitchProbe 25` escribe `[HITCH]` con lo que hacía el juego en cada cuadro de más de 25 ms. Un «hueco» largo es el proceso entero parado: casi siempre, disco.

## Gotchas
- `TActorIterator<AMW19Character>` arma una lista nueva en cada uso: en lo que corre por cuadro va `FMW19Characters`.
- Con el mapa abierto desde la línea de comandos el registro de assets todavía está leyendo: antes de `GetAssetsByPath` va `ScanPathsSynchronous`.
- `IsLocallyControlled()` es verdadero para los bots en el servidor. Para «la persona de esta máquina» va `IsLocalHuman()`.
- Un RPC de cliente llamado sobre el cuerpo de un bot corre en el servidor: preguntar antes si lo maneja un `APlayerController`.
- El perfil de un cliente llega cuando terminó de cargar: se lo espera hasta 30 s para que no aparezca con el arma de fábrica.
- La búsqueda de caminos del motor se corta a los 4096 nodos: los puntos para recorrer salen de un relleno propio sobre `GetPolyNeighbors`.
- `SetForwardShadingPriority` recorta a 0. El sol auxiliar del cuerpo en primera persona escribe el campo directo (−2) para no competir con el del mapa.

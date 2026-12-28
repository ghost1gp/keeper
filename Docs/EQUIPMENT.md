# Equipo arrojadizo (letal y táctica)

**Estado al 2026-12-28: terminado.** Las seis andan jugando solo y en red (servidor + cliente). Lo aceptado como está figura al final.

## Cómo anda

- Teclas: **G** o rueda = letal, **Q** = táctica (mando R1 / L1). Se sostiene apretada y sale al soltar. Una de cada una por vida.
- Letales (fragmentación, semtex, cuchillo): dos manos, el arma se guarda. Tácticas (cegadora, aturdidora, humo): gesto del brazo izquierdo, el arma sigue en la derecha.
- La de fragmentación se cocina desde que sale la anilla y ya no se puede guardar. Las otras se cancelan cambiando de arma.
- El que tira ve la suya al instante; el servidor valida, hace volar la que vale y reparte el daño. Las dos copias se juntan por número de tiro.

| Archivo | Qué tiene |
|---|---|
| `MW19Equipment.h` | datos de cada objeto (`DA_Equip_<Nombre>`) |
| `MW19CharacterEquipment.cpp` | la mano: fases, tiempos, cegado y aturdido, RPC |
| `MW19Grenade.cpp` | vuelo, piques, pegarse, mecha, daño |
| `MW19BurstFX.cpp` | explosión, humo, chispas |
| `MW19AudioEquipment.cpp` | piques, explosión por capas y distancia, oído apagado |
| `MW19HUDEquipment.cpp` | iconos, aviso de granada, aro de cocinar |
| `MW19Look.cpp` (`SetBlast`, `CaptureGhost`) | pantalla blanca, imagen pegada, doble y borroso |

## Números

| | Fragmentación | Semtex | Cuchillo | Cegadora | Aturdidora | Humo |
|---|---|---|---|---|---|---|
| Mecha (s) | 3,5 desde la anilla | 2,0 desde el tiro | — | 1,5 | 1,5 | 1,5 |
| Daño centro / borde | 140 / 75 | 140 / 75 | 150 directo | 10 directo | 10 directo | 10 directo |
| Radio (m) | 8 | 8 | — | 13,7 | 13,0 | 8,4 |
| Toque corto: aparece la mano → arranca el tiro (s) | 0,40 | 0,40 | 0,35 | 0,47 | 0,50 | 0,50 |
| Arranca el tiro → suelta (s) | 0,30 | 0,30 | 0,10 | 0,30 | 0,30 | 0,33 |

De dónde sale cada cosa:

- **Daño, radio y mecha de fragmentación y semtex:** tabla de Warzone 2020 (motor de MW19), <https://mein-mmo.de/en/cod-warzone-the-best-grenade-for-every-situation-details-tips-for-use,528565>.
- **Mechas y duración del humo:** video MWII 2022 `E7stg5wlWf4` (tácticas 1:22:29, letales 1:27:18), que las confirma.
- **Cegadora:** `flash_grenade.gsc`. Hasta 65 puntos por distancia en 540 u, +35 si la mirabas, −30 si es tuya; 4 + 2·puntos/100 s; el HUD vuelve medio segundo antes.
- **Aturdidora:** `concussion_grenade.gsc`. 3 + 3·cercanía s en 512 u (tuya: 2 + 2, hasta 256 u).
- **Humo:** tapa desde 1 s después y por 8,25 s, 330 u de radio. **Temblor:** 0,45 por 0,7 s en 800 u.
- **Tiempos de la mano:** marcas de los clips de IW y la captura de abajo.
- **Estimado por mí:** empujón hacia arriba (330 cm/s), velocidad del cuchillo (38 m/s), rebotes, cuánto frena el aturdimiento. El aro de cocinar usa las texturas de IW, pero ninguna captura lo muestra.

## Captura de referencia: `2026-12-26 22-41-39.mp4`, 145–150 s (semtex, MW19)

Imagen (el sonido de la captura va 0,12 s atrasado respecto de la imagen):

| Momento | Captura | keeper |
|---|---|---|
| tecla → suelta | 0,83 s | 0,82 s |
| suelta → vuelve la retícula | 0,435 s | 0,45 s |
| suelta → asoma el arma | 0,44 s | 0,39–0,46 s |
| suelta → arma en su lugar | 0,54–0,60 s | 0,56–0,60 s |
| suelta → explota | 1,94 s | 2,00 s |

- Titila en rojo: 33 ms cada 0,15 s, desde 0,17 s después de soltar.
- Aviso: icono rojo a 112,5 px del centro, flecha a 153,5 px, late cada 0,6 s.
- HUD: táctica en (1776, 984), letal en (1849, 984), número de 16 px; gastada = icono oscuro sin número.
- Explosión a 8 m: fogonazo un cuadro, naranja a 0,07 s, solo humo a 0,13 s, gris claro a 0,4 s, nada a 0,7 s.
- Muerte propia: cámara fija 7–8 m atrás y a ras del piso, tinte rojo 0,2 s, tarjeta "Ejecutor" con tu nombre, 1,76 s.
- Sonidos ubicados por correlación con sus archivos: anilla en el cuadro 1 del clip a −6,3 dB (coincidencia 0,68), tiro en el cuadro 9 a −11,8 dB (0,38), titilar a −19 dB (0,78).

## Sonido

- Explosión por capas según la distancia (`UMW19AudioComponent::PlayExplosion`): transitorio, cuerpo, chasquido, graves y soplido hasta 35–85 m; medio, lejos y muy lejos después. Llega con la velocidad del sonido.
- Sale por su propio bus, `SMX_Blast`, con limitador (`MW19BlastLimiter`: techo 0,95, ataque 2 ms, vuelta 80 ms). Sin él recortaba.
- Contra la captura, por banda de octava: −2,0 / −1,2 / −1,1 / −0,9 / +2,0 / +2,6 / −5,5 dB.
- **Un bus apagado es mudo y no avisa.** Los sonidos de clase Master van a `AudioSettings.EQSubmix`, no a `BaseDefaultSubmix`; por eso los dos apuntan a `SMX_World`. Y `SMX_World` tiene `auto_disable = False`: apagado no engancha a los hijos que se registran después. `snd_dumpBuses` los lista: uno con «padre -» no se oye.
- Para mandar un sonido a un bus hay que poner **las dos** cosas: `bEnableBaseSubmix = true` y `SoundSubmixObject`.
- `au.streamcache.SoundWaveDefaultLoadingBehavior=1`: los sonidos quedan cargados. Sin eso las capas de la primera explosión salían desparramadas.

## Rehacer los assets

`equip_stage.py` (Python del sistema) → `equip_import.py` → `fx_materials.py` → `blast_material.py` → `setup_equipment.py` (commandlet, con `-AllowCommandletAudio`), todos en `Scripts/equipment/`. Los iconos: `Scripts/ui_stage.py` → `import_ui_stage.py`.

## Probar

- `cg_giveEquip <Frag|Semtex|ThrowingKnife|Flash|Stun|Smoke>`, `cg_equipInfinite 1`, `cg_blind <Flash|Stun|Frag> [cm]`, `cg_fx <frag|semtex|flash|stun|smoke> [cm]`.
- Registros: `cg_equipLog 1`, `cg_grenadeDebug 1`, `snd_explosionLog 1`.
- En `cg_autoTest`: `lethal` / `tactical` mantienen la tecla todo el paso; `lethal@0.3` es un toque.

## Probado en red (dos instancias)

Semtex pegada a un jugador (1 cm de diferencia entre las dos copias) y mata; cuchillo directo 150; cegadora y aturdidora a otro jugador; humo en las dos pantallas; fragmentación que se le cae al que muere con ella en la mano, con lo que le quedaba de mecha.

## Aceptado como está

- La copia del cliente de la de fragmentación no choca con personas: puede quedar corrida hasta que llega el lugar final del servidor.
- El aro de cocinar, la pantalla blanca y el aturdimiento no tienen captura para comparar; tampoco el nivel de la cegadora, la aturdidora y el humo.
- La onda de refracción del primer cuadro de la explosión no está.
- El cuchillo se clava en cualquier superficie.

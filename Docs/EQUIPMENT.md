# Equipo arrojadizo (letal y táctica)

**Estado al 2026-12-28: a medias.** Compila y se tiran la de fragmentación y la semtex jugando solo. Lo que falta está al final.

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
| suelta → arma en su lugar | 0,76 s | sin medir |
| suelta → explota | 1,94 s | 2,00 s |

- Titila en rojo: 33 ms cada 0,15 s, desde 0,17 s después de soltar.
- Aviso: icono rojo a 112,5 px del centro, flecha a 153,5 px, late cada 0,6 s.
- HUD: táctica en (1776, 984), letal en (1849, 984), número de 16 px; gastada = icono oscuro sin número.
- Explosión a 8 m: fogonazo un cuadro, naranja a 0,07 s, solo humo a 0,13 s, gris claro a 0,4 s, nada a 0,7 s.
- Muerte propia: cámara fija 7–8 m atrás y a ras del piso, tinte rojo 0,2 s, tarjeta "Ejecutor" con tu nombre, 1,76 s.
- Sonidos ubicados por correlación con sus archivos: anilla en el cuadro 1 del clip a −6,3 dB (coincidencia 0,68), tiro en el cuadro 9 a −11,8 dB (0,38), titilar a −19 dB (0,78).

## Rehacer los assets

`equip_stage.py` (Python del sistema) → `equip_import.py` → `fx_materials.py` → `blast_material.py` → `setup_equipment.py` (commandlet, con `-AllowCommandletAudio`), todos en `Scripts/equipment/`. Los iconos: `Scripts/ui_stage.py` → `import_ui_stage.py`.

## Probar

- `cg_giveEquip <Frag|Semtex|ThrowingKnife|Flash|Stun|Smoke>`, `cg_equipInfinite 1`, `cg_blind <Flash|Stun|Frag> [cm]`, `cg_fx <frag|semtex|flash|stun|smoke> [cm]`.
- Registros: `cg_equipLog 1`, `cg_grenadeDebug 1`, `snd_explosionLog 1`.
- En `cg_autoTest`: `lethal` / `tactical` mantienen la tecla todo el paso; `lethal@0.3` es un toque.

## Falta

Fallas vistas en la primera prueba:

1. El cuerpo sale **hacia** la explosión en vez de alejarse: `PickDeathClip` usa `HitNumpad` (de dónde vino) y esos clips van numerados por hacia dónde salen, o sea `10 - HitNumpad`. En los de corriendo es al revés.
2. Al morir con la propia no aparecen ni la vista de atrás ni la tarjeta: `TakeDamage` deja `K.Killer` vacío cuando el atacante es uno mismo (`MW19CharacterHealth.cpp`).
3. El polvo de la explosión queda más marrón y dura más que en la captura (a 1,1 s sigue denso; en MW19 ya no está).

Sin probar todavía: las tres tácticas y el cuchillo en la mano, cegado y aturdido, el humo jugando, todo en red (dos instancias), lo que ven los demás, el nivel de las explosiones contra los disparos, marcas en paredes, y las suites de movimiento, postura y armas con estos cambios.

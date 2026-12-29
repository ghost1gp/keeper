# Playbook de pulido 1:1 con MW (keeper)

Resumen de cómo se pulió la Kastov 762 para que se sienta como en MW19/MWIII, para repetirlo con otras armas
sin rehacer el proceso ni pedir aprobaciones. Todo lo que está acá ya está implementado y commiteado.

---

## 1. Método (siempre igual)

1. **Medir la referencia en números, no a ojo.** De cada video de MW se sacan cuadros y audio y se mide:
   posición en píxeles, ángulos, tiempos y dB. Si no se puede medir, se compara lado a lado en la MISMA
   situación (mismo pitch, mismo momento del clip, misma resolución).
2. **Medir lo nuestro con la misma herramienta.** Mismo tamaño de imagen (640x360 para medir), mismo
   seguimiento, mismo cálculo. Solo así los números son comparables.
3. **Preguntarse siempre:** ¿es igual a la referencia? → si es parecido, ¿qué falta para que sea igual?
   → si no es igual, ¿qué falta? → si es igual, comparar de nuevo. Iterar hasta cerrar la diferencia.
4. **Cambiar valores en vivo antes de compilar.** Casi todo es una variable de consola (`cg_*`, `bg_*`):
   se prueban varias en una sola corrida con `set=<cvar>=<valor>` y se elige la que coincide.
5. **Cada cambio va a git** con un mensaje que dice qué se midió, qué se cambió y el resultado.
   Los assets `.uasset` quedan en solo lectura después de cada commit (Git LFS `lockable`): quitar el flag
   antes de guardarlos desde un script.
6. **Autonomía:** si el cambio se puede revertir con git, se hace sin preguntar; se compara, se commitea y
   se muestra una demo que se cierra sola.

## 2. Reglas del pipeline (no romper)

- **Animaciones → MDA → RefPoseConvert, siempre.** Los clips de brazos se importan crudos (como IWToUE) y el
  ABP los convierte. Nunca bakear la conversión en clips de brazos.
- **Las acciones entran después de los Two Bone IK y antes del RefPoseConvert**; el IK solo se aplica a
  locomoción/ADS (en recarga/inspect el alpha del IK va a 0).
- **Nodos procedurales nuevos van al final**, después del RefPoseConvert (antes de Output Pose), en espacio de
  componente. Un Modify Bone antes del IK pasa por el RefPoseConvert y se rompe (la mano se despega).
- **La mano izquierda queda fija en el arma y lo que se mueve es el brazo** (hombro, codo, antebrazo). Si se
  gira el hombro hay que devolver la mano con un IK final Y conservar la rotación de la muñeca respecto del
  arma (si no, los dedos se meten en el guardamanos).
- **El cañón apunta al crosshair** (es donde van las balas). En poses extremas el arma gira para que el
  cañón pase por el centro de la pantalla.
- **Clips del arma** (receiver y cargador) se importan bakeados sobre su propio esqueleto y se reproducen al
  mismo tiempo que la acción de los brazos (`ActionTimeElapsed`).
- **Todas las stats del arma viven en su Data Asset** (`DA_Weapon_<arma>`); el tiempo de recarga lo da la
  animación.

## 3. Herramientas creadas

| Herramienta | Qué hace |
|---|---|
| `cg_importWeaponAnims <carpeta> <malla o esqueleto> <destino>` | Importador propio de `.seanim`. Carpeta sin espacios. |
| `cg_importRaw 1` | Importa crudo como IWToUE (para brazos). `0` = bakeado (arma y cargador). |
| `cg_importOnly a,b,c` | Importa solo esos clips. |
| `cg_importRotMode 4` | Rotaciones en cuaternión (espejo exacto, sin gimbal lock). Por defecto. |
| `cg_importSmooth 1` | Suavizado 1-2-1 por cuadro: quita el ruido de los xanims que hace temblar el arma a 60 fps. |
| `cg_addShoulderIK`, `cg_addWristFix` | Editan `ABP_Arms` por script (agregan nodos al final). |
| `cg_autoTest <acciones> <seg>` | Simula input: `walk_*`, `turn_*`, `look_*`, `ads`, `fire`, `release`, `reload`, `inspect`, `firemode`, `shot` (captura), `rec`, `arec`/`arecstop=<n>` (graba audio), `set=<cvar>=<v>`, mediciones `grip`, `gunline`, `sight`, `handmag`. |
| Demo en pantalla | `UnrealEditor.exe keeper.uproject /Game/proto -game -windowed -ResX=1600 -ResY=900 -ExecCmds="cg_autoTest ...,cg_autoTest quit"`. |
| Capturas sin tirones | Agregar `-benchmark -fps=60` (paso fijo) y un `shot` por paso. |
| Audio del juego | Lanzar con `-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0` o graba silencio. |
| Cuadros y audio del video sin ffmpeg | APIs de Windows (WinRT `MediaComposition` y `MediaTranscoder`) desde PowerShell; análisis en C# por `Add-Type`. |

**Prueba de esfuerzo de controles:** combinaciones al azar de 2 a 5 teclas encimadas y, después de cada una, `cg_stateDump` escribe `[ESTADO]` (movimiento, cápsula, acción, arma, mano).
`cg_autoTestFile <archivo>` corre una lista larga de comandos, uno por línea. En 280 combinaciones (170 al aire libre, 110 contra un muro trepable) nada quedó trabado.

Las notas de tiempo de los `.seanim` (notetracks `ps_wfoly_*`, `show_full_magazine`, `ik_out_*`...) se leen
del archivo y dan el momento exacto de cada sonido de foley.

## 4. Valores calibrados (Kastov 762) y por qué

**Cámara / FOV**
- `cg_fov 90`: es el FOV con el que Ghost juega MW (los videos se grabaron así).
- `ADSZoomFOV 71.4` (DA): en el video la escena se agranda ×1.39 al apuntar; con 71.4 el nuestro da ×1.39.
- FOV del arma: cadera 70 (BP), ADS 42 (DA, pedido de Ghost).

**Disparo**
- 600 rpm exactos (100 ms medidos en el audio). El temporizador arrastra el sobrante del frame; si se resetea a
  0 la ráfaga queda irregular ("clunky").
- Recoil (DA): `AimKickScale 0.446`, `ADSRecoilScale 0.626`, `HorizontalBiasRatio 0.36` (derecha, rampa 5
  tiros), `RecoveryFraction 1.0`, control vertical 42 °/s. Medido con seguimiento de cuadros: un cargador sube
  115 px en ADS (video 114) y 135 en cadera (131), y la mira vuelve sola en ~0.4 s como en el video.
- `cg_adsFireLockScale 0.35`: en MW el arma se mueve un poco al disparar en ADS.

**Movimiento del arma**
- Stride: `cg_weaponStrideScale 0.2`, atrás 0.1, ADS `0.2` (en MW la mira se mueve ±1-2 px al caminar apuntando).
- Mira alineada en ADS: la referencia alza/guión se guarda por arma en `Config/DefaultGame.ini`
  `[Keeper.ADSSightRef]` y nunca se toma durante la transición (si no, entrando a ADS en strafe queda torcida).
- Sway idle de cadera: `cg_hipIdleSwayDeg 0.15` desde el 2026-12-27 (antes 0.84). Sumado a la respiración y a la deriva de
  la delantera daba 10-17 px en 1 s, contra 1-5 del video 2026-12-26 22-41-39.
- Mirar arriba/abajo: `cg_viewmodelPitchUp/DownOffset/Rot`, `cg_viewmodelPitchAim` (cañón al crosshair),
  `cg_viewmodelPitchUpStart 0.35` (arriba casi no cambia hasta ~30°), `DownStart 0` (abajo ya se adelanta a
  -30°). Hombro izquierdo mirando abajo `cg_leftShoulderPitchDown 20 0 -25`.
- Codo izquierdo con retraso (resorte sobre el objetivo del codo del IK): `cg_leftElbowLag*`.

**Sonido**
- Capas: estampido + LFE + mecánica (hip/ADS) + primer tiro + últimas 5 balas + último tiro + dry fire,
  cada una con variación al azar sin repetir la anterior.
- Reflexiones del jugador (`weap_refl_ar_urb_ext_*`) según distancia a paredes (frente/costado/atrás,
  cerca < 8 m, medio < 25 m, lejos < 60 m) + cola lejana. Más una reverb de submix (decay 2.5, gain 1, wet 0.3).
  La cola grabada queda dentro de ~3 dB del video hasta 0.8 s.
- Foley: 34 cues desde los notetracks (recarga, vacía, inspect, raise, drop, selector) y ADS in/out.

## 5. Errores que tuvimos y cómo se resolvieron

| Síntoma | Causa | Solución |
|---|---|---|
| Crash en `SyncWeaponAnimation` (PIE) | instancia single-node nula en el primer frame | `PlayClipOnComponent` con chequeos |
| Mano no agarra el cargador en recarga | el cargador se re-anclaba con el offset de Leader Pose | al usar su clip, anclar con la referencia propia del hueso |
| No había recarga en vacío | siempre se usaba la táctica | acción `ReloadEmpty` + clip `_reload_empty` por nombre |
| Recoil "igual en pantalla pero raro" | zoom de ADS distinto al de MW | medir el zoom (×1.39) y fijar `ADSZoomFOV` |
| Mira torcida al entrar a ADS caminando | referencia de alineación tomada a mitad de la transición | referencia persistente por arma |
| Arma muy ladeada al mirar arriba/abajo | ladeo fijo que no apuntaba | girar el arma para que el cañón pase por el crosshair |
| Mano despegada al girar el hombro | nodo antes del IK, pasaba por el RefPoseConvert | nodos al final + IK final |
| Pulgar dentro del guardamanos | la muñeca heredaba el giro del hombro | conservar la rotación de la muñeca respecto del arma |
| Tembleque a 60 fps en inspect | ruido cuadro a cuadro en el propio `.seanim` | suavizado 1-2-1 al importar y reimportar |
| Guardar un asset falla ("read only") | Git LFS `lockable` | quitar el flag antes de guardar |
| Guardar falla ("partially loaded") | reimportar encima de un asset cargado | borrar el `.uasset` antes de reimportar |
| Audio grabado en silencio | volumen sin foco en 0 | `UnfocusedVolumeMultiplier=1.0` |
| Editor-Cmd tocaba un nodo del usuario | buscar nodos solo por hueso | marcar los nodos propios (p. ej. `Translation 0,0,0.123`) |

## 6. Pasos para una arma nueva

1. Pedir/ubicar sus `.seanim` (brazos + arma) y copiarlos a una carpeta sin espacios.
2. Importar: brazos con `cg_importRaw 1`, receiver y cargador con `cg_importRaw 0` (suavizado y cuaternión
   quedan por defecto). Apuntar `WeaponClipsFolder` del AnimSet a la carpeta del arma.
3. Recoil y sensación de disparo, en este orden (cada paso con su commit; detalle de campos en `Docs/GUN_FEEL.md`):
   1. **Panel de MW → Data Asset** (`Scripts/<arma>_stats.py`, como `m4_stats.py`): cadencia, cargador, daño por
      tramo y zona, velocidad de bala, tiempos de ADS/sprint/subida/bajada, movilidad, sway, `RecoilDegPerSecond`
      (retroceso vertical del arma al apuntar, °/s), `Horizontal/VerticalRecoilControlDegPerSec` y
      `FlinchResistance` = 1 − "estremecimiento recibido". Si el arma se crea duplicando otra, **revisar con un
      script de comparación (como `Scripts/recoil/m4_panel_diff.py`) que no quede ningún valor copiado**.
      El retroceso y control desde la cadera del panel todavía no tienen campo.
   2. **Zoom de ADS antes que el recoil:** medir el ×zoom del video y fijar `ADSZoomFOV` (si no, el recoil da
      "igual en pantalla pero raro").
   3. **Cuánto sube:** cargador entero sin compensar, en cadera y en ADS, seguido cuadro a cuadro a 640x360.
      Cadera → `AimKickScale`; ADS → `ADSRecoilScale`; corrimiento lateral → `HorizontalBiasRatio` (ADS) y
      `HipHorizontalBiasRatio` (cadera, -99 = igual que ADS).
   4. **Cómo sube y cómo vuelve:** ráfaga corta en ADS a 60 fps → `StartingKickBullets/Percent` (arranque),
      `ViewKickMaintainFraction` (lo que queda arriba), tiempo de vuelta → `RecoverRampSec`/`RecoverTauSec` y el
      recoil control.
   5. **Flinch del tipo:** `FlinchWeaponScale` (rifles 0,05, pistola 0,25, DMR 0,2, k98 0,08, tirador 0,85).
   6. **Feel:** arrancar del arquetipo con `cg_feelPreset smg|ar|sniper`, ajustar en vivo con las `cg_*`
      (resortes, impulso por bala, golpe de cámara, hundimiento del poste `cg_adsSightSag*`, forma del kick
      `cg_kickSpring*`) y pasar los valores elegidos al campo `Feel` del Data Asset. Las variables vuelven a -1.
   7. **Verificar:** grabar con `Scripts/recoil/run_burst.ps1` (en `/Game/proto`: Armistice puede colgar
      la GPU en `-game`) y resumir con `node analyze.js <log>`: subida por bala, vuelta, parte que queda, poste en px
      y mayor kick en un cuadro. Comparar con el video en la misma situación. `cg_feelDump` muestra el feel en uso y
      `cg_testFlinch <daño>` mide el flinch.
4. Sonidos: importar sus capas `fire_plr_*`, `fcg_*`, reflexiones de su clase y foley; armar las cues con los
   notetracks de sus `.seanim`.
5. Pose: ADS caminando (stride), mirar arriba/abajo (cañón al crosshair), sway idle, comparando lado a lado
   con su video en la misma situación.
6. Medir a 60 fps recarga e inspect (manos vs arma con `grip`) para encontrar temblores o despegues.
7. Commit por cada paso y demo que se cierre sola.

## 7. M4 y sistema de armas en el piso (2026-11-27)

- **M4 armada igual que la Kastov:** `Scripts/setup_m4.py` crea `DA_wp_M4_*` (piezas por socket), `DA_Anims_M4`
  (mismo layout que la Kastov; renombres `ads_fire→fire_ads`, `ads_fire_last→fire_last_ads`,
  `ads_up_additive→ads_additive`, `recoil→recoil_additive`), `DA_Weapon_M4` (stats PROVISIONALES: 800 rpm, 28/23/20 de
  daño, kick ×0.8, recarga = animación) y los sonidos (`/Game/_main/audio/mike4`, foley por los notetracks
  `ps_wfoly_*` de los `.seanim`). Clips: 54 `vm_p01_ar_mike4_*` importados de `Saved/ref/mike4_anims` (brazos crudos,
  receiver y cargador bakeados con `tag_mag_attach` en ref).
- **Miras abatibles:** receiver `tag_sight_on/off`, cañón `tag_sight_on2/off2`. Sin óptica se ve la levantada (on) y
  se oculta la plegada (off); con una pieza en el slot `Optic`, al revés (`AMW19WeaponActor::UpdateIronSights`).
  Una pieza con Leader Pose no puede ocultar huesos: el cañón con miras propias va sin Leader Pose. Prueba:
  `cg_forceOptic 1`.
- **Cargador de la M4:** un solo `bullet_additive` de 31 cuadros (cuadro 30 = vacío); el `empty_additive` no tiene pistas.
- **Inventario MW19:** slots primaria/secundaria replicados (servidor manda). `1`/`2`/rueda/Y cambian (drop + raise,
  cada arma guarda su munición). Mantener `F` ~0.3 s sobre un arma del piso: reemplaza la de la mano y la tuya cae
  con su munición (si hay slot vacío va ahí). Aviso en HUD con la silueta `HUDIcon` del Data Asset.
  Armas del piso: `AMW19WeaponPickup` (replicada, física en el servidor con CCD, tope de 16 soltadas).
- **Pruebas:** `cg_spawnWeapon <M4|Kastov762> [dist] [balas] [reserva] [all]`, `cg_pickupDebug 1`, y en
  `cg_autoTest`: `interact`, `switch`, `slot1`, `slot2`, `spawn=<arma>:<dist>[:all]`, `inv`. En red: servidor con mapa
  `/Game/proto?listen`, cliente con mapa `127.0.0.1` (los pasos del cliente esperan a que aparezca su personaje).
- Lanzar demos desde PowerShell, no desde Git Bash: Bash convierte `/Game/proto` en `C:/Program Files/Git/Game/proto`
  y el juego crashea al no encontrar el mapa.

## 8. Detalles de fidelidad al importar un arma (pedido de Ghost, 2026-11-28)

Cada arma nueva se importa con estos detalles, sin pasos opcionales:

1. **Cartucho del cargador.** IW no pesa geometría a los huesos `j_ammo_NN` del cargador: el cartucho va
   aparte, escondido dentro de otro modelo del arma (M4: en el receiver de greyhound, atrás donde va la culata,
   material `weapon_wm_mike4_bullet_hide`; AK47 de MW19: arriba del cargador, vaina y bala por separado).
   Buscarlo con `Scripts/weapon_import/extract_round.py <modelo.XMODEL_EXPORT> --list` (o `find_rounds.py`),
   aislarlo con `extract_round.py <modelo> <salida.obj> x,y,z [x,y,z]` (eje +X hacia la punta, origen en el medio;
   `--origin` con el hueso j_bullet si lo hay) y ver la silueta antes de importar. Importar el OBJ con
   `Interchange.FeatureFlags.Import.OBJ 0` en `/Game/_main/fx/rounds`, material `MI_Round_<calibre>` (padre
   `M_Round`, con la textura del modelo de origen) y ponerlo en `MagRoundMesh` del Data Asset.
   `AMW19WeaponActor::SetVisibleRounds` pone uno en cada `j_ammo_NN`: los de `j_mag1` según la munición
   (01 = el de arriba), los de `j_mag2` (cargador nuevo de la recarga) llenos y sólo cerca del arma.
   Ojo: el material de cualquier malla que vaya pegada al viewmodel necesita un nodo **First Person Output**
   (sin él no recibe la proyección de primera persona y se dibuja corrido y negro), y los triángulos de
   XMODEL_EXPORT vienen en sentido horario (el script ya los da vuelta).
2. **Casquillo del calibre correcto.** Sale del mismo cartucho: `extract_round.py ... --keep 0.78 --casing`
   (corta la bala y deja la vaina parada en Z con la base en 0) → `SM_Casing_<calibre>` en `CasingMesh` del Data
   Asset. Si el arma no trae cartucho, se recorta una vaina de las pilas de casquillos del mapa
   (`Saved/MapImport/<mapa>/meshes/shell_casings_*.obj`) con `Scripts/weapon_import/extract_casing.py` (escala al
   largo real: 7,62x39 = 3,87 cm, 5,56x45 = 4,5 cm, 9 mm = 1,9 cm) y material `MI_vfx_shell_ar_no_thermal`.
3. **Sonidos de casquillo.** `CasingSoundPrefix` del Data Asset (p. ej. `blt_case_bounce_556`); los wav salen de
   `greyhound/.../sounds/foley/casings/<calibre>` y se importan en `/Game/_main/audio/casings` con el nombre
   original (`<prefijo>_cement_close_lrg_01`...). Superficies: cement, dirt, metal, wood_hard, grass, sand.
4. **Expulsión.** El casquillo sale de `tag_brass` del receiver; el fogonazo de `tag_flash` del cañón.
5. **Velocidad de la bala.** `BulletVelocity` (m/s) en las stats del arma: la balística la usa directo.
6. **Texturas de efectos de IW** (`D:\Unreal Assets\VFX`) vienen en BC1/BC4 que Unreal no importa: se
   decodifican a PNG (decoder propio) antes de importarlas.

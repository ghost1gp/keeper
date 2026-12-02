# keeper: contexto activo para el agente que continúa

Escrito el 2026-11-29, actualizado el 2026-11-30. Este documento es para un agente que ejecuta. Seguí los pasos tal cual están escritos. No
rediseñes, no inventes valores, no "mejores" cosas que nadie pidió. Si un paso falla de una forma que este documento no
explica, frená y avisale al usuario con el error exacto.

---

## 1. Qué es el proyecto

- **keeper** es un shooter en primera persona hecho en **Unreal Engine 5.5.4**, en C++ con algunos Blueprints.
- El objetivo es que **se sienta igual a Call of Duty: Modern Warfare 2019 (MW19)**: movimiento, retroceso, animaciones
  de las armas, sonido y cámara. Todo se calibra **midiendo videos de MW19 y comparando con keeper**.
- El usuario se llama **Ghost**. Habla español rioplatense. Respondele en español, corto y claro.
- Armas que existen: **Kastov 762** (arma principal, es la AK de MWII) y **M4** (arma secundaria; se cambia con `slot2`).
  **No agregues armas nuevas** salvo que Ghost lo pida.
- Mapas: `/Game/proto` (mapa de pruebas, abierto, con muros) y `/Game/Maps/mp_br_tut/mp_br_tut` (Armistice de MW19,
  importado). **Las pruebas automáticas se hacen en `/Game/proto`**: Armistice colgó la GPU en modo `-game`.

---

## 2. Reglas de trabajo (obligatorias)

1. **Autonomía**: Ghost dio permiso general. Editá código, Data Assets y Blueprints sin preguntar. Hacé commit de cada
   cambio terminado para poder revertir.
2. **Comparar siempre contra la referencia**: cada cambio de sensación (feel) se mide en el juego y se compara con el
   video o la imagen de MW19, en la misma situación. Informá los números de antes y después.
3. **Medir antes de decir que algo está arreglado.** Si no lo pudiste medir, decilo.
4. **Git**: rama `main`, sin remoto. **Nunca** crees ni empujes a un remoto. Cada mensaje de commit termina con:
   `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` (o el modelo que seas, con el mismo formato).
5. **Nunca cierres procesos de UnrealEditor que no lanzaste vos**: el editor de Ghost puede estar abierto.
6. Archivos modificados que **no son tuyos** (aparecen en `git status`): **no los incluyas en tus commits.**
   Ejemplos: `Content/Maps/...`, `BP_MW19Character.uasset`, materiales de `placeholder/...`, `Content/_tmpcmp/`,
   `Arms_AnimGraph*.txt`. Agregá a cada commit solo los archivos que tocaste, por nombre (`git add <archivo>`).
   **Nunca uses `git add -A` ni `git add .`**.
7. Nada de `rm -rf` ni borrados masivos.
8. **Pruebas fijas** (`Scripts/tests/`, ver su `README.md`): **no edites nada de esa carpeta** (suites, `run_tests.ps1`,
   `baseline.json`, grabaciones). Antes de decir que terminaste una tarea, corré:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File "D:\Unreal Projects\keeper\Scripts\tests\run_tests.ps1"
   ```
   y pegá en tu respuesta la línea `Resultado:` y la ruta del informe. Si algo falla y tu cambio no debía tocar eso, el
   error es tuyo: arreglalo. Si el cambio **debía** mover esa métrica (por ejemplo, calibraste el retroceso), decilo
   con los números de antes y después: Opus revisa y actualiza la línea base. Nunca uses `-UpdateBaseline`.
9. **Cambios en el editor al final**: si una tarea necesita tocar algo en el editor de Unreal (Blueprints, el
   AnimBlueprint, Data Assets a mano), hacé primero todo lo de código y scripts, y dejá lo del editor para el final.

---

## 3. Rutas

| Qué | Ruta |
|---|---|
| Proyecto | `D:\Unreal Projects\keeper` (`keeper.uproject`) |
| Motor | `D:\Program Files\Epic Games\UE_5.5` |
| Código C++ | `Source/keeper/Public/*.h`, `Source/keeper/Private/*.cpp` |
| Documentación del proyecto | `Docs/GUN_FEEL.md` (la más importante), `Docs/POLISH_PLAYBOOK.md`, `Docs/ANIM_TRANSITIONS.md`, `Docs/MAP_IMPORT.md` |
| Scripts Python de Unreal (editan assets) | `Scripts/*.py` |
| **Batería de pruebas (la que valida todo)** | `Scripts/tests/run_tests.ps1`, guía en `Scripts/tests/README.md`. Grabar sesiones: `Scripts/tests/grabar_sesion.bat` |
| Scripts viejos de la mano izquierda | `Scripts/tests/lhand_combo.ps1`, `lhand_combo.awk`, `lhand_pops.awk` (reemplazados por la suite `hands`) |
| Logs del juego | `Saved/Logs/<nombre>.log` |
| Capturas de pantalla | `Saved/Screenshots/WindowsEditor/` |
| Sonidos de MWII (wav sueltos) | `D:\Unreal Assets\Sounds` (`wpn/ar_mike4`, `wpn/ar_akilo`, `wpn/iw8_mike4`, `wpn/iw8_ak`, `wpn/atmo/...`) |
| Export de MW19 (Greyhound) | `D:\greyhound\exported_files\modern_warfare_4` (`sounds`, `xanims`, `xmodels`, `xrawfiles`) |
| Video de referencia de MW19 | `C:\Users\gusty\Videos\2026-11-28 01-50-59.mp4` (sin audio). M4 en ADS: 25,25-27,63 s y 33,3-35,6 s. M4 desde la cadera: 40-60 s (el mouse se mueve: no sirve para medir). Kastov en ADS: 64-100 s. Kastov desde la cadera: 100-105 s |

Data Assets principales (en `Content/_main/`):
- `DA_Weapon_Kastov762`, `DA_Weapon_M4`: stats, sensación (`Feel`), sonidos (`FireSounds`), ADS, etc.
- `DA_Anims_Kastov762`, `DA_Anims_M4`: animaciones de cada arma.
- `BP_MW19Character`: el personaje. `ABP_Arms` (`Content/_main/placeholder/anim/agent/ABP_Arms`): el AnimBlueprint de los brazos.

---

## 4. Cómo hacer cada cosa

### 4.1 Compilar (después de cada cambio en C++)

Desde **PowerShell**:

```powershell
& "D:\Program Files\Epic Games\UE_5.5\Engine\Build\BatchFiles\Build.bat" keeperEditor Win64 Development "-Project=D:\Unreal Projects\keeper\keeper.uproject" -WaitMutex 2>&1 | Select-String -Pattern "error|Total execution" | Select-Object -Last 8
```

- Si dice `Total execution time` y ninguna línea con `error`: compiló.
- Si dice `Unable to build while Live Coding is active`: Ghost tiene el editor abierto. Pedile que lo cierre. No lo cierres vos.
- Error `C4456 ... oculta la declaración local`: renombrá tu variable nueva (los warnings cuentan como errores).

### 4.2 Probar en el juego sin el usuario (prueba automática)

El comando de consola `cg_autoTest` simula input. Cada llamada agrega un paso; los pasos corren en orden. Lanzalo
**siempre desde PowerShell** (Git Bash rompe la ruta `/Game/proto`):

```powershell
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList '"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -log=MIPRUEBA.log -ExecCmds="cg_autoTest idle 6,cg_autoTest fire 1.0,cg_autoTest quit"' -PassThru; $p.WaitForExit(300000) | Out-Null
```

Formato de un paso: `cg_autoTest <acción>[+<acción>...] <segundos>`. Acciones útiles:

| Acción | Qué hace |
|---|---|
| `idle` | Espera. **Empezá siempre con `idle 5` o `idle 6`** (carga del mapa) |
| `walk_forward`, `walk_back`, `walk_left`, `walk_right` | Moverse |
| `sprint` (y `super_sprint`) | Esprintar (camina hacia adelante solo) |
| `ads` | Apuntar mientras dura el paso |
| `fire` | Mantener el gatillo |
| `reload`, `inspect`, `jump`, `crouch` | Una pulsación al empezar el paso |
| `crouch@0.9`, `jump@1.35`, `sprintpress@0.3` | Pulsación en ese segundo del paso. `crouch` esprintando = **slide**. `jump` en el slide = **cancel slide con salto**. `sprintpress` en el slide = **cancel slide a sprint** |
| `slot2` | Cambiar a la M4 (dejale 3 s) |
| `turn_right`, `turn_left` | Girar (90°/s) |
| `shot` | Captura de pantalla al empezar el paso |
| `exec=<comando>` | Ejecuta un comando de consola; `~` = espacio. Ej.: `exec=cg_handIK~0` |
| `quit` | Cierra el juego. **Ponelo siempre al final** |

Mediciones que se agregan a una acción con `+`:
- `+lhand`: muñeca izquierda en espacio del arma por cuadro (línea `[LHAND]`). Agarre bueno de la Kastov ≈ `(4.43,-4.41,-4.07)`; de la M4 ≈ `(0.00,-4.43,-2.57)`.
- `+sight`: distancia de la mira al ojo (`[SIGHT] profundidad guion=… alza=…`).
- `+trace`, `+grip`, `+barrel`: otras mediciones de la muñeca y el arma.

Leer resultados: abrí `Saved/Logs/MIPRUEBA.log` y buscá `[AUTOTEST]`, `[LHAND]`, `[SIGHT]`.
Para contar los sonidos que suenan a la vez: `exec=au.DumpActiveSounds` (busca `Active Sound Count` en el log).
Para probar en ADS con sonido: agregá `-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0` a los argumentos.

### 4.3 Editar Data Assets por script (sin abrir el editor)

1. Escribí un script en `Scripts/<tema>_<fecha>.py` siguiendo el modelo de `Scripts/kastov_ads_view_1129.py`.
   Los nombres de las propiedades en Python van en snake_case: `KickBackADS` → `kick_back_ads`.
2. Sacale el atributo de solo lectura al asset (git lo deja así después de cada commit):
   ```powershell
   Set-ItemProperty "D:\Unreal Projects\keeper\Content\_main\DA_Weapon_M4.uasset" -Name IsReadOnly -Value $false
   ```
3. Correlo:
   ```powershell
   & "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript -script="D:\Unreal Projects\keeper\Scripts\MI_SCRIPT.py" -nullrhi -unattended 2>&1 | Out-Null
   ```
4. Confirmá en `Saved/Logs/keeper.log` la línea que tu script escribe con `unreal.log(...)`.

### 4.4 Probar valores sin recompilar

Casi todo el feel tiene una variable de consola (cvar). Con `-1` usa el valor del Data Asset; con otro valor, lo pisa
para todas las armas. Ejemplo dentro de una prueba: `cg_autoTest exec=cg_vmKickBackADS~3 0.1`. La lista completa está
en `Docs/GUN_FEEL.md`.

### 4.5 Medir un video de MW19 (no hay ffmpeg)

- Fotogramas: API de Windows `Windows.Media.Editing.MediaComposition.GetThumbnailAsync` desde PowerShell 5.1
  (~0,4 s por cuadro). `Clips.Add` hay que llamarlo así: `[System.Collections.Generic.ICollection[Windows.Media.Editing.MediaClip]].GetMethod("Add").Invoke($comp.Clips, @($clip))`.
- Recortes y tiras: `System.Drawing` cargado con `Add-Type`.
- Las medidas de tamaño (anillo del alza, guión) se toman a ojo en recortes a 1:1 o x4.
- El método completo para calibrar un arma contra el video está en `Docs/GUN_FEEL.md`, secciones
  "Retroceso hacia el ojo en ADS" y "Cómo calibrar un arma nueva contra MW19". **Seguilo tal cual.**

---

## 5. Mapa del código

| Archivo | Qué tiene |
|---|---|
| `MW19Character.cpp/.h` | El personaje: input, disparo, sonido de disparo (`PlayFireSounds`, `PlayReflections`), resortes del arma (`AddGunKickImpulse`, `ApplyGunKick`), ADS (`UpdateArmsADSAlignment`), pared (`UpdateWallObstruction`), slide/salto (`Input_SlideOrCrouch`, `Input_JumpOrMantle`), inspect (`Input_Inspect`) |
| `MW19WeaponAnimInstance.cpp/.h` | Animación de los brazos: acciones (`TriggerAction`, `PlayAction`), estado de locomoción (`ComputeLocomotionState`, `TryPlayLocomotionTransition`), IK de la mano izquierda (`UpdateLeftElbowLag`: agarre `LeftWristInGun`, IK final `LeftFinalIK`, `cg_leftHandPin`), mezcla inercial (`bPendingActionInertia`) |
| `MW19WeaponActor.cpp/.h` | El arma: piezas, animación de piezas (`SyncPartAnimations`, clips precargados en `PrewarmedPartClips`), balas del cargador |
| `MW19WeaponComponent.cpp/.h` | Disparo, cadencia, recoil de la mira (patrón de IW), recarga |
| `MW19MovementComponent.cpp/.h` | Movimiento: sprint, super sprint, slide, cancel slide, prone, mantle |
| `MW19CameraComponent.cpp/.h` | Cámara: FOV, ADS (`GetADSAlpha`), golpe de cámara por tiro |
| `MW19AutoTest.cpp` | La prueba automática `cg_autoTest` y sus mediciones |
| `WeaponStats.h` | `FWeaponBaseStats` (panel de MW) y **`FWeaponFeelStats`** (sensación: resortes, golpe, cámara) |
| `MW19WeaponSounds.h` | `FMW19WeaponFireSounds` (capas de sonido de disparo) y `FMW19WeaponReflections` (ecos) |
| `WeaponReceiverDataAsset.h` | El Data Asset del arma (`Stats`, `Feel`, `FireSounds`, `ADSViewmodelFOV`, `ADSViewmodelDepthCm`, ...) |

---

## 6. Estado de cada sistema (lo que ya está hecho)

### 6.1 Retroceso hacia el ojo en ADS (hecho y medido)
- En ADS cada tiro mueve el arma de golpe hacia el ojo, con un tope suave; un resorte propio la devuelve sin rebote
  (2,2 Hz, amortiguamiento 1).
- Stats en `FWeaponFeelStats`: `KickBackADS`, `ADSKickBackMaxCm`, `ViewmodelPosFreqHzADS`, `ViewmodelPosDampingADS`,
  `FireAnimADSDepthLock`.
- M4 (valores por defecto): 4,7 / 5,6. Kastov (Data Asset): 2,45 / 2,7, más `ADSViewmodelFOV` 75 y `ADSViewmodelDepthCm` -7,77.
- Resultado: la mira crece ×1,51 con el primer tiro en la M4 (video ×1,48) y ×1,15 en la Kastov (video ×1,16).
- **Atención**: en la Kastov la pieza que se ve (cara del alza) está a ~17,7 cm del ojo, no en `tag_align_gun`. Siempre
  medí la distancia de la pieza que se ve, no la del hueso.

### 6.2 Sonido de disparo (hecho, con wav de MWII)
- Cadena de capas igual a MW19 (sacada de `xrawfiles/weapon_ar_*.all.sabs.csv`): estampido + mecánica + grave + aire
  del ambiente (adentro) + reflexiones y cola (afuera). Primer tiro: + clic. Último tiro: estampido y mecánica propios
  (`LastShotFire`, `LastShotMech`). Gatillo en vacío: `DryFire`.
- Voces: el perfil de audio permite 128 (`Config/DefaultEngine.ini`, `[/Script/Engine.AudioSettings]`). Antes eran 32
  y en full auto se perdía el eco.
- Los `.sabs` de Greyhound son **bancos de audio**, no stats. Los disparos del jugador de MW19 solo están adentro de
  los `.sabs` (no se exportaron como wav).
- 2026-11-30, medido contra MW19 con audio del juego: **leé `Docs/WEAPON_AUDIO.md`** antes de tocar cualquier sonido
  (cómo es un tiro de MW19, para qué es cada capa, receta para un arma nueva, herramientas). Reflexiones 0,35, cola
  lejana 0,5, ancho 0,05 (mono); capas cercanas en PCM. La M4 iguala a MW19; la Kastov queda 2-5 dB alta en la cola
  temprana por su set de wavs de MWII.

### 6.3 Mano izquierda (hecho y medido; queda trabajo, ver §7.1)
- El IK del principio del grafo **no** corrige la muñeca. Lo que la clava al arma es el **IK final** (`LeftFinalIK`,
  al final del grafo) con el agarre guardado. Está activo siempre, salvo cuando la mano suelta el arma: recarga,
  inspect, golpe, sacar o guardar el arma, gestos. Se apaga con `cg_leftHandPin 0`.
- Cualquier **mezcla inercial (Dead Blending)** va después del IK final: mientras dura (0,2 s) puede despegar la mano.
- Inspect: no se reinicia si se aprieta de nuevo; se corta al esprintar, deslizarse o saltar.
- La pose de super sprint solo se usa con super sprint de verdad (antes el slide la activaba por velocidad).

### 6.4 Gun feel general, recoil, cámara, efectos
- Todo por arma en el Data Asset. Leé `Docs/GUN_FEEL.md` antes de tocar cualquier valor de sensación.
- Balas: proyectil simulado. Efectos sin Niagara (`MW19SpriteFX`, `MW19Effects`, `MW19Casing`).
- OpenSpec está instalado (`openspec/`), con las specs `weapon-recoil` y `weapon-feel`.

### 6.5 Sway caminando en ADS (hecho y medido, 2026-11-29)
- Campos `ADSStrideSideScale`, `ADSStrideForwardScale` y `ADSStrideUpDeg` en `Feel`. La tabla y el método están en
  `Docs/GUN_FEEL.md` ("Sway caminando en ADS"). En la batería es la suite `sway_ads`.
- La métrica `ads_*` de la Kastov (que no tiene hueso de alza) usa un punto fijo al arma, a 17,7 cm del ojo, tomado
  una vez por paso. Al primer tiro da ×1,16, igual que el video.

### 6.6 Sway quieto en ADS (hecho y medido, 2026-11-29)
- La vista deriva (período 4,7 s horizontal, 2,9 s vertical) y el arma gira en contra de esa deriva filtrada
  (`IdleSwayGunLagSec`, `IdleSwayGunLagScale`, `IdleSwayGunLagScaleY` en `Feel`). Sin respiración del arma en ADS.
  Detalle y valores en `Docs/GUN_FEEL.md` ("Sway quieto en ADS"). Pasos `k_quieto` / `m_quieto` en la suite `sway_ads`.
- Para un arma nueva: `Scripts/video/idle_calib.ps1` mide keeper igual que el video.

### 6.7 Cruz de cadera en movimiento (Kastov, hecho y medido, 2026-11-29)
- Misma lógica para todas las armas: el Data Asset tiene los valores del panel de MW y el código los convierte
  (`cg_hipSpreadStandScale` 0,891, `cg_hipSpreadMoveScale` 1,69, calibrados con la Kastov). Kastov y M4 (panel 7,7 /
  8,8): cruz 46 px quieto y 99 px caminando, como el video. La cruz se esconde también en el inspect. Detalle en
  `Docs/GUN_FEEL.md` ("Cruz de cadera en movimiento"). Suite `hip_spread`.
- Para un arma nueva: cargar los valores del panel en `Spread`, sin convertir a mano.

### 6.8 Cuerpo a tierra: animaciones de postura de IW (hecho, 2026-11-29)
- Para rifles, IW no tiene animaciones de brazos para tirarse/arrastrarse: las genéricas (`vm_iw9_default_prone_drop`,
  `vm_iw8_default_prone_crawl_in/f/l/r`) solo mueven `tag_ads` (el viewmodel entero) y `tag_camera` (la cámara).
  `Scripts/anim/seanim_to_inl.ps1` las vuelca a `Source/keeper/Private/MW19StanceAnimData.inl` (cm, ejes de Unreal);
  `AMW19Character::UpdateStanceAnims` las reproduce (tirarse al entrar a cuerpo a tierra; crawl_in + loop por dirección
  al arrastrarse) y `ApplyGunKick` / la cámara las aplican.
- Validado con capturas contra el video (`Scripts/anim/prone_shots.ps1`): `cg_stanceAdsSign 1` (el arma sigue a
  tag_ads) y `cg_crawlLoopMode 1` (el loop se suma encima del final de crawl_in). Con -1 el arma se venía a la cara;
  con modo 0 se iba de pantalla.
- Los pesos por dirección se suavizan: sin eso el arma saltaba 19 cm al frenar. Lo que queda (4-5 cm por cuadro
  arrastrándose) es de los datos de IW. Suite `stance`. Fuentes de animaciones: carpeta de MWII/MWIII en la memoria
  (`D:\Unreal Assets\xanims - 24.08.24 - MWIII SP MP S5R (LATEST)\xanims`).

### 6.9 Agacharse: tiempo y pose del arma (hecho y medido, 2026-11-29)
- Tiempo: MW19 tarda ~0,25 s (10-90 % en 0,16 s, curva S); Ghost lo pidió 10-15 % más corto ->
  `CrouchTransitionTime` 0,22 s con curva S (`cg_crouchTime`). Antes era exponencial con cola de ~0,9 s. Solo en el piso
  y sin slide: el slide y los saltos siguen con la exponencial (con la curva rápida los combos de slide doblaban los saltos
  de la mano). Medir: `Scripts/anim/crouch_log.ps1` ([CAMLOG] con `cg_testCamLog 1`).
- Pose agachado, igual para todas las armas, parado sin cambios: `cg_crouchGunY/Z/Pitch/Yaw` (-0,41 cm, -1,27 cm,
  0,27°, -0,32°) sobre el viewmodel, con peso que sigue a la cápsula y se apaga en ADS y cuerpo a tierra. Calibrado con
  `Scripts/anim/crouch_pose_calib.ps1` (poste y alza en pantalla; sin respiración, que mete ruido). Video: poste (-18,+21),
  alza (-25,+42); Kastov (-20,+23)/(-28,+44), M4 (-18,+21)/(-24,+36). La muñeca no se puede igualar (los brazos de MW
  tienen el reloj más cerca de la cámara). Capturas lado a lado: `Scripts/anim/crouch_shots.ps1`.
- Giro al apuntar (61,85 s), confirmado: la cámara NO se inclina (las rejillas del fondo quedan a 0° ± 0,5°); el arma se
  cantea en sentido horario sobre la línea de mira, ~0,3° al llegar al ADS y ~1,65° a los 0,3 s (ángulo del borde superior
  del alza, `[Orient]` en `Scripts/video/ana.cs`). keeper: `cg_adsCantDeg` 1,65 / `cg_adsCantTime` 0,3, todas las armas;
  sentido verificado con canteo exagerado (`Scripts/anim/ads_cant_shots.ps1 -Extra "cg_adsCantDeg 15"`).
- Caminar agachado desde la cadera (47-61 s): en MW19 el arma oscila 14-27 px a 1080p y sube y se corre a la izquierda
  (~-13, -18 px) en cualquier dirección. keeper usaba el loop de trote (~95 px): ahora agachado usa el de caminar
  (`cg_crouchWalkAnim`), stride x0,15 (`cg_crouchStrideScale`) y `cg_crouchMovePitch` 0,28 / `cg_crouchMoveYaw` -0,43.
  Kastov: error 9,8 px por dirección (adelante queda ~9 px corto). La M4 da distinto por su propia animación de
  caminar (son clips de cada arma). Excluye slide y cuerpo a tierra. Medir: `Scripts/anim/crouch8_calib.ps1`.
  Efecto en la batería: los combos de slide + salto bajaron sus saltos (gun_pop 5,5-10,5 -> 1,9 cm); en
  `c1_air_ads_fire` la mira de la Kastov queda más baja (+44 -> +120 px), más centrada en x.
- Falta: saltar/agacharse/tumbarse/slide (sin medir) y que el punto central se corra al girar rápido.

---

## 7. Próximos pasos (en este orden)

### 7.A Hallazgos de la batería de pruebas (2026-11-29), sin arreglar

- **Mano izquierda en la sesión grabada de Ghost** (`replays.rec_sesion_20261129_055835`): `hand_max` 15,5 cm y
  `rel_pop` 10 cm (la mano se despegó del arma 10 cm en un cuadro). Pasa con paso fijo, así que es de animación, no de
  tirones. Para encontrar el momento: `cg_autoTest idle 6`, `cg_autoTest replay=sesion_20261129_055835+lhand 0.1` y
  buscá en el log la línea `[LHAND]` donde la muñeca cambia más de 5 cm de un cuadro al siguiente. Anotá qué acción
  (`accion=`) y movimiento (`mov=`) había en ese cuadro y avisá a Opus antes de cambiar nada.
- **Super sprint no entra en la prueba**: `movement.super_sprint.move_speed_max` da 610, igual que el sprint. Revisá
  en `MW19AutoTest.cpp` cómo se pulsa el segundo sprint (`super_sprint`, a los 0,3 s) y en `MW19MovementComponent.cpp`
  qué pide el super sprint (ventana de doble pulsación, `IsSuperSprintEnabled`). Si en el juego real funciona, el
  problema es de la prueba: avisá a Opus para que la corrija.
- **Gatillo en vacío de la Kastov**: `weapon.k_dry.snd_dry` da 0 (la M4 da 1). Revisá si la Kastov recarga sola al
  vaciarse o si su `DryFire` está vacío en el Data Asset.
- **`tag_align_gun` de la Kastov llega a 0,26 cm de la cámara** en ráfaga ADS (el plano de recorte cercano está a
  1 cm). Sacá una captura a mitad de ráfaga ADS (`cg_autoTest ads 0.6`, `cg_autoTest ads+fire+shot 0.5`) y fijate si
  se ve el arma cortada. Si no se ve nada raro, es un punto de referencia sin geometría y no hay que hacer nada.


### 7.0 Resultado de la verificación del 2026-11-29 (ya hecha; el commit incluye estos arreglos)

Corrida `combo_*_d.log`, con el arreglo de carga:
- **M4**: ningún salto de más de 8 cm. Recarga en el aire: de 10,7 cm a 4,4 cm. Ya no hay cargas bloqueantes en los combos.
- **Kastov**: los dos saltos grandes (22-31 cm) venían de cuadros lentos (carga de una zona del mapa, 100-240 ms): en ese
  cuadro las mezclas de animación y la pose del slide avanzaban entero de golpe. Arreglado el 2026-11-29 con un tope del
  tiempo de cuadro (`cg_maxFrameTime` 0,05 s en `AMW19Character::BeginPlay`) y el paso del slide recortado a 1/30 s.
  También: la mano saltaba 43 cm al empezar una recarga mirando apenas hacia abajo (IK final de "mirar abajo" que se
  apagaba de golpe). Resultado (`combo_kastov_laps4.log`, dos vueltas): peor salto 12 cm (inspect cortado por el
  sprint); el resto son 8-10 cm del arma entera al apuntar y disparar en el aire, no de la mano.
- **Siguiente paso posible**: el inspect cortado por el sprint (10-12 cm). Buscá el comentario `El inspect se corta al
  esprintar` en `MW19WeaponAnimInstance.cpp` y probá bajar el peso del inspect en 0,15 s en vez de cortarlo. Medí con
  `lhand_combo.ps1 -Laps 2` y compará el paso `sprint+lhand+crouch.8`. Si no mejora, dejalo como está.
- Cargas que quedan (normales, una sola vez): el primer disparo (efectos) y la primera recarga en vacío.

### 7.1 Cómo se verificó el arreglo de los tirones de 100 ms (para repetirlo)

**Contexto**: en combos rápidos (slide, cancel, salto, recarga en el aire) el arma saltaba 10-30 cm en un cuadro.
La causa: `AMW19WeaponActor::SyncPartAnimations` cargaba del disco, de forma bloqueante, el clip de cada pieza
(`LoadObject`) en el cuadro en que arrancaba cada acción, aunque el clip no existiera. Eso hacía cuadros de ~100 ms.
**El arreglo ya está escrito y compila, pero NO está medido ni commiteado**: ahora los clips de piezas que existen se
cargan todos juntos una vez (Asset Registry, `PrewarmedPartClips`), y el clip del receiver se carga solo si existe
(`FPackageName::DoesPackageExist`). `keeper.Build.cs` suma el módulo `AssetRegistry`.

Pasos:
1. Compilá (§4.1). Tiene que compilar sin errores.
2. Corré las pruebas de combos de las dos armas (cada una tarda ~4 min). Desde PowerShell:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File "D:\Unreal Projects\keeper\Scripts\tests\lhand_combo.ps1" -Weapon kastov -Tag e
   powershell -NoProfile -ExecutionPolicy Bypass -File "D:\Unreal Projects\keeper\Scripts\tests\lhand_combo.ps1" -Weapon m4 -Tag e
   ```
   (Si ya existen `Saved/Logs/combo_kastov_d.log` y `combo_m4_d.log` de después del arreglo, podés usar esos.)
3. Analizá cada log desde Git Bash:
   ```bash
   cd "/d/Unreal Projects/keeper/Saved/Logs"
   gawk -f "../../Scripts/tests/lhand_combo.awk" combo_kastov_e.log
   gawk -v TH=6 -f "../../Scripts/tests/lhand_pops.awk" combo_kastov_e.log
   ```
   Lo mismo con `combo_m4_e.log`.
4. Verificá:
   - En el log ya **no** aparecen líneas `[WEAPON ANIM] pieza ... no encontrado` (ahora son Verbose) ni
     `FlushAsyncLoading` durante los pasos de combo. Sí tiene que aparecer una línea
     `[WEAPON ANIM] N clips de piezas cargados de ...` al principio.
   - En la salida de `lhand_pops.awk` **no** hay saltos de más de 15 cm.
   - Valores de referencia de la corrida anterior al arreglo (`combo_*_c.log`): Kastov, saltos de 23 y 31 cm en
     `sprint+lhand+crouch@0.8` y en `sprint+lhand+crouch@0.9+jump@1.35`; M4, 10,7 cm en `walk_forward+reload+lhand`.
5. (Ya hecho el 2026-11-29, commit "Combos tryhard: ...". Para un arreglo nuevo, mismo formato.) Commit con
   `git add Source/keeper/Private/MW19WeaponActor.cpp Source/keeper/Public/MW19WeaponActor.h Source/keeper/keeper.Build.cs Source/keeper/Private/MW19WeaponAnimInstance.cpp Source/keeper/Public/MW19WeaponAnimInstance.h Source/keeper/Private/MW19AutoTest.cpp Scripts/tests/lhand_combo.ps1 Scripts/tests/lhand_combo.awk Scripts/tests/lhand_pops.awk keeper/active-context.md`
   y un mensaje que diga qué se arregló y los números de antes y después. Esos archivos también llevan los arreglos de
   inspect, super sprint, mezcla inercial en slide/ADS/transiciones y la mano clavada en ADS, que todavía no tienen
   commit: nombralos en el mensaje.
6. Si siguen los saltos grandes: buscá en el log, alrededor del cuadro del salto, líneas `FlushAsyncLoading` o
   `LoadObject`, y anotá qué se carga. No sigas sin decirle a Ghost qué encontraste.

Resultados de la prueba anterior (corrida `c`, sin el arreglo de carga), para comparar:
- Base, disparo, ADS, inspect entero: la mano queda fija (0,00-0,06 cm de media).
- Inspect cortado por sprint (`sprint+lhand` después de inspect): máximo 25 cm (Kastov) y 17 cm (M4) durante la mezcla
  de salida. ADS después de inspect en la M4: máximo 38 cm. **Revisá si siguen después del arreglo**; si siguen, son el
  siguiente problema a atacar (la mano suelta durante el inspect vuelve al arma mientras dura la mezcla de 0,2 s).
- Saltos de 6-8 cm por cuadro durante el sprint después del slide: son el sprint mismo (el arma se mueve rápido), no
  un error.

### 7.2 Disparo desde la cadera (pendiente, falta referencia)
Falta un video de MW19 disparando desde la cadera **sin mover el mouse**. Cuando Ghost lo pase: medí el golpe y el
resorte de cadera (`KickBackHip`, `ViewmodelPosFreqHz`, `ViewmodelPosDamping`) con el método de `Docs/GUN_FEEL.md`.
Sin video, no toques esos valores.

### 7.3 FOV del mundo en ADS de la Kastov (pendiente)
Solo se igualó el arma. Falta comparar cuánto se agranda el fondo al apuntar (`ADSZoomFOV`) contra un objeto de
tamaño conocido en la misma escena. Necesita una captura de MW19 y una de keeper en el mismo lugar.

### 7.4b ADS más brillante (pendiente, decide Ghost)
En MW19 el tiro en ADS casi no sube de volumen pero gana agudos (+2 a +5 dB arriba de 4 kHz); keeper sube 1,5-2,5 dB
por las capas `_ads`. Haría falta un EQ que se active en ADS. Detalle en `Docs/WEAPON_AUDIO.md` §4. No lo empieces sin
que Ghost lo pida.

### 7.4 Sonido original de MW19 (pendiente, depende de Ghost)
Cuando Ghost exporte desde Greyhound los disparos del jugador que están dentro de los `.sabs`: reemplazá los wav de
MWII en `FireSounds` con un script como `Scripts/fire_sound_layers_1129.py`, siguiendo la cadena del `.csv`
(`weap_mike4_fire_plr` → `_mech` → `_lfe`; `fire_first_plr`; `fire_last_plr`; `fire_plr_atmo` de exterior e interior).

### 7.5 Escuchar y revisar (depende de Ghost)
- Kastov: confirmar si el clic del último tiro (`deadtrig`) y el del gatillo en vacío (`fcg_dryfire`) están en su lugar.
  Si Ghost dice que están cambiados, intercambialos en el Data Asset.
- Balance de capas de sonido: se ajusta con `snd_atmoScale` y los volúmenes de `FMW19WeaponFireSounds`.

---

## 8. Trampas conocidas

- `.uasset` en **solo lectura** después de cada commit: sacá el atributo antes de guardar desde Python (§4.3).
- Git Bash convierte `/Game/proto` en una ruta de Git: lanzá el juego desde PowerShell.
- `r.SetNearClipPlane` no baja de 1 cm; el near clip del viewmodel se fija en C++.
- En `-game` los materiales de IWToUE ya no salen grises (arreglado); si vuelven a salir grises, mirá `Docs/MAP_IMPORT.md`.
- La primera prueba de `walk_forward` a veces no avanza: empezá con `idle 5` o `idle 6`.
- Las respuestas de otros modelos (Gemini) sobre los videos tenían números inventados: medí vos.
- Los `[AUTOTEST] Corte X cm (dt Y ms)` del log marcan saltos de la muñeca. Si `dt` es ~100 ms, el problema es un
  cuadro lento (carga bloqueante), no la animación.
- Volumen: los wav de IW vienen normalizados a 0 dB; el balance lo dan los campos `*Volume` del Data Asset.

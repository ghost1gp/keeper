# Mantle (trepar obstáculos)

`UMW19MantleComponent` (5 tiers: 24/32/48/64/72"+, 21 anims en `Content/_main/Anims/`) conectado a `AMW19Character` y
`UMW19BodyAnimInstance`. 2026-12-06.

## Flujo
- **Entrada**: `Input_JumpOrMantle` → si no está agachado, `TryStartMantleFromInput()` (CanMantle + `StartMantle(Full)`) antes
  del salto normal, en suelo o en el aire. El viejo `UMW19MovementComponent::TryMantle` ya no se usa.
- **Modos de conducción** (`EMW19MantleDrive`):
  - `Full`: el dueño local mueve la cápsula (Flying, `MaxFlySpeed` 0 para que el input no la empuje).
  - `FollowClient`: el servidor, para un cliente remoto. Flying + colisión QueryOnly; la posición la manda el cliente.
    Termina a ≤15 cm del destino o a duración + 4 s.
  - `Visual`: proxies simulados. Solo reloj y clips, sin tocar movimiento ni colisión.
- **Curva de la cápsula**: sigue el tag_origin del clip de cuerpo (33 muestras, datos crudos bajo WITH_EDITOR porque el
  comprimido da ceros la primera vez). `cg_mantleClipCurve 0` vuelve a la curva vieja.
- **VM**: igual que el gesto del slide. El clip izquierdo va por `SetGesture`; el delta de tag_weapon del clip `_rhand` va a
  `SlideWeaponDelta` + `VMHandOffset` × ventana de apoyo (0,05–0,65). Entra en 0,08 s (`cg_mantleVMBlend`), sale en 0,12 s. (Desde 2026-12-07 `VMHandOffset` ya no se suma; ver Pulido (2) y (3).)
  Disparo y ADS bloqueados; si estaba en ADS lo suelta.
- **Cuerpo FP**: se oculta durante el mantle (`cg_mantleFPBody 0` por defecto) para que piernas y pecho no entren en cámara.
  `SyncMeshToCapsule` no se toca (solo depende del alto de la cápsula).
- **TP** (`cg_tpMantle`): clip de cuerpo completo escalado a la duración, `MantleW` entra en 0,08 s y sale en 0,2 s. Con peso:
  cg_tpUpperVM × (1−MantleW), sin foot lock, sin clamp de yaw del pecho, sin piso de pies. Offset de manos TP con IK de dos
  huesos (`NudgeArms`); offset Z de pies en la última parte del clip.

## Red
- Cliente → `Server_StartMantle(D)` (rechaza destino a >400 cm) → `FollowClient`. Al terminar, `Server_EndMantle()`.
- `MantleRep {Seq, Tier, bVault}` con `COND_SkipOwner` → `OnRep_MantleRep` → `StartMantleVisual` en los demás.
- Mientras el cliente trepa (+0,3 s de gracia) el servidor activa `bIgnoreClientMovementErrorChecksAndCorrection` y
  `bServerAcceptClientAuthoritativePosition`.
- **Guarda de vuelo**: 2 s después del mantle, si quedó en Flying se pasa a Walking (en todos los roles).

## Gotchas
- Un struct replicado en su valor por defecto no manda OnRep inicial: no usar "primer OnRep" como guarda. Se usa tiempo desde
  `CreationTime` < 1 s.
- Si el cliente queda parado sobre un actor que existe solo en el cliente, el servidor interpreta la posición relativa a la base
  como absoluta y lo teletransporta ("Unable to resolve default guid"). Las cajas de prueba usan el mismo nombre en ambos lados +
  `SetNetAddressable()`, y el servidor tiene que crear la suya antes de que el cliente trepe.
- Si el cliente se traba (p. ej. con una captura), el servidor puede adoptar movimientos Flying atrasados → por eso existen
  `Server_EndMantle` y la guarda de vuelo.

## Herramientas
`cg_spawnMantleBox h [dist=120] [grosor=200] [ancho=300] [remote]`, `cg_dumpClipBones /Game/ruta [t]`,
`cg_mantleLog 1|2`, `cg_tpVMLog 1` (agrega `[TPMANTLE]`).

## Pulido 2026-12-06 (2)
- **Mano izquierda FP sobre el borde** (`UMW19ArmsMeshComponent::PlantLeftHandOnLedge`, `cg_mantleHandPlant`):
  - Es un IK de dos huesos al final de la malla de brazos, el mismo que pega la mano al arma.
  - La palma se arma con j_wrist_le y los nudillos j_metaindex/metamid/metapinky_le_1. La piel queda `cg_mantleHandSkin` 2,2 cm debajo.
  - La mano queda boca abajo, con los dedos hacia adentro del muro.
  - Objetivo: la posición lateral del clip, la profundidad acotada a `cg_mantleHandDepth` (6–14 cm) desde la cara del muro y la altura LedgeTop + `GetCurrentVMHandOffset().Z` (0,1 cm). X/Y del offset corren el objetivo adentro del muro y al costado.
  - Ventana de apoyo: `cg_mantlePlantIn 0.08 0.2` y `cg_mantlePlantOut 0.45 0.62` (en alfa del clip).
  - **FOV del viewmodel**: los brazos se dibujan con FirstPersonFieldOfView (70°), mientras que el mundo usa 90°. Para que la palma se VEA sobre el borde, el objetivo se acerca al eje de la cámara por tan(70/2)/tan(90/2) a la misma profundidad (`cg_mantleHandFovComp`). Con 0 queda al ras en el mundo (0,10 cm), pero en pantalla aparece corrida.
  - Medido: el clip deja la palma 23–32 cm arriba del borde en el tier 3 y 30–41 cm abajo en los tiers 4 y 5. Con el IK queda a 1–9 px del borde en pantalla.
  - En los tiers 1 a 4 el borde queda debajo del cuadro (y > 1) casi todo el apoyo, así que la mano no se ve. Pasa lo mismo con el clip solo.
  - `GetCurrentVMHandOffset` ya no se suma al delta de tag_weapon (movía el arma entera).
- **Pies TP al final** (`cg_tpMantleFootBlend 0.18`):
  - En los últimos 0,18 s y mientras se desvanece el clip, la pose sube o baja para que la suela del pie más bajo quede a `GetCurrentTPFootOffsetZ` (0,1 cm) del piso que tiene debajo. Se traza bajo cada pie.
  - Después, `cg_footFloor` arranca desde esa corrección, sin salto.
  - Nota: los 13–20 cm de antes eran la altura del tobillo; la suela quedaba a 1–3 cm.
- **Vault que cruza**:
  - Detección: con muro delgado, una traza horizontal desde atrás busca la cara de atrás y mide el grosor.
  - Después la cápsula de pie baja del otro lado, a `VaultLandingClearanceCm` 30 de la cara de atrás. Acepta hasta `MaxVaultDropCm` 150 bajo el piso de partida y exige piso caminable.
  - También se pide lugar libre arriba del muro. Si falta algo, se sube encima.
  - El aterrizaje es `TargetCapsuleLocation`, y `VaultThicknessCm` va en la detección: llega por RPC al servidor.
  - Movimiento (`VaultPos`):
    - sube frenando hasta que la base de la cápsula pasa `VaultArcClearanceCm` 4 cm sobre el borde;
    - cruza por arriba con una loma de 3 cm;
    - cae acelerando.
  - Los tramos salen de cuando el tag_origin del clip _over_ está sobre el 85 % de su altura máxima.

## Pulido 2026-12-07 (3): cámara del clip y arma en tiers 4-5
- **Jerarquía IW** (`cg_dumpClipBones <clip> serie [n]`): tag_camera → tag_cambone → tag_view → tag_origin, y tag_weapon → tag_torso →
  tag_ads → … → tag_view. La cámara es tag_view · tag_camera y el arma cuelga de tag_view, así que en pantalla el arma se mueve
  respecto de la cámara solo por tag_camera (la bajada de tag_view mueve las dos juntas).
- **Cámara** (`cg_mantleCam "giro bajada"`, por defecto `1 1`):
  - `MantleViewOffset` = tag_view (la cabeza): se suma a la posición del componente de cámara, como la de postura, y el viewmodel baja con ella.
  - `MantleCamLocal` = tag_camera respecto de tag_view: solo en `UMW19CameraComponent::GetCameraView`; el viewmodel no gira y queda
    contra-girado en pantalla, como en el clip. La palma del borde usa esa vista real para la corrección de FOV.
  - Se resta la recta entre el primer y el último cuadro del clip (los gunless terminan con la cabeza 3,9 cm abajo; el 32_over
    arranca con 0,27 cm) y todo va por el peso del gesto: arranca y termina en 0 sin salto. El control (mouse) no se toca.
  - Medido: tier 1 (del clip) roll -2,1 / +1,5° y tag_camera sube 2,3 cm. Tier 2 (vault) pitch -2,8° (mira abajo al pasar por encima), roll -1,3°. Tier 3 roll
    hasta -7,95°, pitch +1,8°, cabeza -14,4 cm justo cuando la cápsula sube más rápido (la vista queda casi quieta ~0,1 s, el
    "tirón" de los brazos). Tiers 4-5 roll hasta -5°, cabeza +7,6 / -10,9 cm.
- **Arma en tiers 4-5** (clips gunless): en IW esos clips esconden el arma (el _rhand gira j_gun hasta 56° y tag_weapon hasta -49°
  de roll), por eso aplicado tal cual dejaba el arma cruzada tapando media pantalla.
  - `cg_mantleGunlessDelta 0`: el delta de tag_weapon del _rhand no se aplica en los gunless.
  - `cg_mantleGunStow "-60 20 -25"` + `cg_mantleGunStowMove "-6 4 -6"`: en `FinalizeBoneTransform` el brazo derecho (j_shoulder_ri y
    todo lo que cuelga, más el subárbol de j_gun, que en esta malla no cuelga del brazo) gira alrededor del hombro y baja el arma fuera
    de cuadro por abajo a la derecha. Tramos `cg_mantleGunStowWindow "0 0.2 0.7 0.95"` (alfa del clip): baja al empezar y vuelve al final.
  - La palma izquierda sigue con su IK; el pegado al arma está apagado durante el gesto.

## Salto contra mantle (2026-12-07)
- El salto sube 73 cm: `GravityScale` 1,65 (g = 1617 cm/s²) y `JumpZVelocity` = sqrt(2·g·h) = 486 cm/s, unos 0,3 s hasta lo más alto.
  Antes era 650 cm/s con gravedad x2: 108 cm, y se subía saltando a todo lo que hoy es mantle.
- `UMW19MovementComponent::JumpApexHeight` (73) recalcula la velocidad cada tick con la gravedad del componente. Con `cg_jumpHeight <cm>`
  se prueba otra altura en juego (-1 = la del componente). `MaxStepHeight` 45: hasta ahí se sube caminando.
- Medido en /Game/proto: base de la cápsula de 92,15 a 165,12 (72,97 cm). Una barrera de 80 cm entra como mantle tier 2.

## Tirones al saltar y trepar (2026-12-07)
- **Causa**: el primer mantle de cada tier hacía en el cuadro del salto `LoadSynchronous` de los 3 clips, las 33 muestras
  crudas del tag_origin para las curvas y, en el cuerpo TP, el horneado del clip entero (todos los huesos x cuadros con datos
  crudos). Medido (`cg_mantleHitchLog 1`, `[MANTLEDT]`): arranque 42,3 / 23,7 ms y cuadros de 50 / 42 / 27 ms.
- **Arreglo**:
  - `PreloadClips`: carga asíncrona de los clips de todos los tiers en `BeginPlay` (`cg_mantlePreload`). Al terminar se
    sacan las curvas de cada clip de cuerpo y quedan en `CurveCache`.
  - El cuerpo TP hornea los clips precargados de a uno por cuadro (`MantlePrewarmIndex`).
  - En el viewmodel, los extremos de la cámara del clip (primer y último cuadro, 4 cadenas de huesos con datos crudos) se
    cachean por clip; antes se evaluaban cada cuadro.
  - La colisión de la cápsula solo se cambia si hace falta.
  - Medido después: arranque 0,16 / 0,13 ms; peor cuadro 11,4 ms (el resto ~7-10).
- **Entrada y salida**:
  - Arrastre de entrada `cg_mantleEntryCarry` 0,1 s: la cápsula sigue con la velocidad de llegada hacia el muro, que decae
    exponencial y sin pasar la cara del muro (`EntryGap`). Antes `StopMovementImmediately`: a 605 u/s la velocidad horizontal
    caía a 176 en un cuadro; ahora ~460 -> 350 -> 243 en 0,1 s.
  - Salida `cg_mantleExitCarry 1`: sale con la velocidad horizontal que traía la cápsula si es mayor que
    `ExitForwardBoostSpeed` (tope 600).
  - Cuerpo TP: `cg_tpMantleBlendIn` 0,12 / `cg_tpMantleBlendOut` 0,22 s con curva en S (antes 0,08 / 0,2 lineal).
  - Viewmodel: `cg_mantleVMBlend` 0,12 (antes 0,08).

## Pendiente
- Tiers 1-4: durante el apoyo el borde queda debajo del cuadro, así que la mano no se ve (igual con el clip solo).
- Al terminar, la cápsula queda 2 cm más baja que la altura de caminar (la CMC la sube sola).

## Herramientas extra
- `cg_mantleShotAtPlant 1`: saca una captura cuando la palma termina de apoyarse.
- `cg_mantleLog 2`: palma antes y después del IK y posición en pantalla de la palma y del borde; `[MANTLECAM]` cabeza, giro,
  altura de la vista y peso del arma baja. Ojo: en el cuadro que sigue a una captura la altura del log puede verse corrida (lee el
  componente antes del tick de la cámara); la vista que se dibuja no.
- `cg_dumpClipBones <clip> serie [n]`: tabla en el tiempo de tag_camera/tag_view/tag_weapon/tag_torso/j_gun (local y espacio del clip).

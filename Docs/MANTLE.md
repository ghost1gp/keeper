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
  `SlideWeaponDelta` + `VMHandOffset` × ventana de apoyo (0,05–0,65). Entra en 0,08 s (`cg_mantleVMBlend`), sale en 0,12 s.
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

## Pendiente
- Clips "gunless" (tiers 4 y 5): el delta de tag_weapon del _rhand deja el arma cruzada abajo en pantalla. Hay que revisar contra video.
- Los clips _rhand traen movimiento de cámara (tag_camera: roll hasta -7,6°; tag_view: Z hasta -10 cm) que todavía no se aplica.
- Al terminar, la cápsula queda 2 cm más baja que la altura de caminar (la CMC la sube sola).

## Herramientas extra
- `cg_mantleShotAtPlant 1`: saca una captura cuando la palma termina de apoyarse.
- `cg_mantleLog 2`: palma antes y después del IK y posición en pantalla de la palma y del borde.

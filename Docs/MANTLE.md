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

## Pendiente
- FP: la mano izquierda muestra la palma abierta y no cae justo en el borde (sincronía cámara/clip). Sin video de referencia
  no se puede calibrar el contacto.
- TP: al desvanecerse el clip los tobillos quedan 13–20 cm sobre el borde.
- Vault: el componente pone el destino arriba del obstáculo; no lo cruza.

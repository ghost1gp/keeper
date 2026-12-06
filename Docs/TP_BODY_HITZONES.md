# Cuerpo en tercera persona, daño por zonas, muerte y ragdoll

## Cuerpo TP (`UMW19BodyAnimInstance`)
- AnimInstance nativa en C++ (sin AnimGraph). El personaje la asigna en `BeginPlay`; `cg_tpBodyAnim 0` vuelve al `AnimClass` del BP. `ABP_Body` queda sin uso (apuntaba al esqueleto de ghost y solo tenía un idle: por eso el cuerpo y su sombra estaban quietos).
- Los clips se hornean por frame y se mapean por nombre de hueso, así que sirven para cualquier agente de IW.
- Clips en `/Game/_main/placeholder/anim/tp`, importados sobre el esqueleto de white_dummy con `cg_importWeaponAnims` + `cg_importKeepGun 1` (anima `j_gun` y `tag_origin`).
- Fuente: `D:\Unreal Assets\xanims - 24.08.24 - MWIII SP MP S5R (LATEST)\xanims`. Las `iw9_mp_*` sirven para FP y TP.
- Prioridad de búsqueda por acción: `wm_` → `iw9_mp_` → iw8 (`sdr_mp_` / `mp_`) → iw9 genérico de la M4 → `vm_` (solo dedos). En IW los `wm_` son props (ascensor, C4), no el cuerpo con arma.
- Locomoción por postura, fundidas entre sí (0,22 s; 0,45 s si entra o sale cuerpo a tierra). La velocidad de reproducción sale del avance de `tag_origin`, que después se quita de la pose:
  - De pie: `iw9_mp_stand_idle_pose`, `iw9_mp_strafe_walk/run` en 8 direcciones y `iw9_mp_strafe_sprint_ar` (7/8/9).
  - Agachado: `sdr_mp_crouch_idle`, `sdr_mp_strafe_crouch_walk` (146 cm/s) y `_jog` (305 cm/s). No hay versión iw9 ni iw8 en la librería.
  - Cuerpo a tierra: `sdr_mp_prone_idle_1` (bucle de 19 s) y `sdr_mp_prone_strafe_fast` (85 cm/s).
  - Prioridad estricta por prefijo en cada lista: `wm_` -> `iw9_` -> `iw8_` -> `sdr_`.
- Salto: despegue -> aire en bucle -> aterrizaje.
  - Quieto: `iw9_mp_stand_jump_takeoff` / `sdr_mp_stand_jump_air` / `iw9_mp_stand_jump_land`.
  - Corriendo (más de 150 cm/s), por dirección: `iw9_mp_strafe_jog_jump_takeoff_N` (el 6 solo existe como `_6_l`) / `sdr_mp_strafe_jog_jump_air_N` / `iw9_mp_strafe_jog_jump_land_N`. Corriendo, el aterrizaje se corta a los 0,35 s.
  - En red se ve por el modo de movimiento replicado (`IsFalling`).
- Las acciones (recarga, inspect, subir y bajar arma, disparo no aditivo) solo mandan de `j_spineupper` para arriba: las piernas siguen la postura y el andar. Cuerpo a tierra no se aplican.
- ADS: aditivo `iw9_mp_addoff_ar_mike4_ads`. Pitch repartido en columna, cuello y cabeza (`cg_tpPitchSign`, `cg_tpPitchScale`).
- Acciones: recarga normal y vacía, inspect, subir y bajar arma, disparo. Disparar o apuntar corta el inspect.
- **Formato:** `iw9_mp_stand_fire_*` y `iw9_mp_addoff_*` son ADITIVOS aunque el `.seanim` diga "rel". Se importan con `cg_importRaw 1`. Cada tiro arranca una capa nueva y las anteriores se apagan en 0,1 s.
- Red: `FMW19TPAnimState` (acción, número de secuencia, contador de tiros, ADS, sprint, postura). El dueño lo manda por RPC no confiable cuando cambia y lo reenvía cada 0,5 s. El servidor lo replica con `COND_SkipOwner`.
- Log: `cg_tpAnimLog 1` → `[TPANIM]`.

## Cuerpo en primera persona (truco de MW19)
- `FPBodyMesh` es la misma malla del cuerpo, visible solo para el dueño, sin sombra ni colisión.
- Su `UMW19BodyAnimInstance` no anima: copia la pose del cuerpo TP sin el pitch de la mira (`SetPoseSource`, con prerequisito de tick).
- Arco hacia atrás (`ApplyFPArch`), en vez de encoger el torso (dejaba un corte hueco):
  - `j_spineupper` 15°, `j_spine4` y sus ayudantes fuera de esa cadena (`j_proc_spineupperlift`, `j_proc_dummy_spinelift`, `j_sling_clavicle`) 65°, `j_neck` 45°. Giro sobre el eje derecho del actor, de abajo hacia arriba.
  - Clavículas hacia atrás (`cg_fpClavBack` 0,8 ≈ 39°) y brazos estirados hacia atrás y 35° hacia abajo (`cg_fpArmDown`), abiertos 0,25 (`cg_fpArmSpread`).
  - Mirando abajo se ve abdomen y pecho continuos hasta los pies; cuello, hombros y brazos quedan detrás de la cámara. La cabeza es otra malla (oculta al dueño).
  - Ajustes en vivo: `cg_fpArchUpper`, `cg_fpArchChest`, `cg_fpArchNeck` (grados).
- Cuerpo a tierra (y mientras la cápsula baja o sube de cuerpo a tierra) la malla FP se apaga: el torso queda horizontal bajo la cámara y las piernas detrás.
- `GetMesh()` y la cabeza siguen enteros, ocultos para el dueño y con `bCastHiddenShadow`: la sombra y los reflejos tienen brazos y cabeza.
- `FPBodyOffset` (-6 cm en X) corre la malla hacia atrás. `cg_fpBody 0` lo apaga.

## Malla y cápsula al agacharse
- La cápsula se achica (de pie 90, agachado 40, cuerpo a tierra 34) y `TickCapsuleHeight` baja el actor para dejar la base en el piso. La malla cuelga de la cápsula y se hundía lo mismo.
- `UMW19MovementComponent::SyncMeshToCapsule` (cada cuadro, todos los roles) pone la Z de la malla y de `BaseTranslationOffset` en la de pie + lo que bajó el centro. Es absoluta porque `OnStartCrouch` / `OnEndCrouch` del motor las resetean a la del CDO.
- `cg_fpBodyLog 1`: altura de pies y tobillos sobre la base de la cápsula. Medido: de pie 1,9 cm, agachado 1,6-2,8 cm.

## Daño por zonas
- Canal `Bullet` = `ECC_GameTraceChannel1` (`Config/DefaultEngine.ini`). Pawn, Trigger, InvisibleWall, OverlapAll y los demás perfiles de trigger lo ignoran. La cápsula lo ignora; el mesh lo bloquea con su Physics Asset.
- `FireTraceChannel` del BP tiene que ser Bullet (el personaje avisa en el log si no lo es).
- `cg_addHitBodies <mesh>` agrega esfera en `j_head`, cápsula en `j_neck` y tobillos, y deja todos los cuerpos como simple-as-complex.
- Caída por distancia: `DamageRanges` (tramos de metros y daño base) en `FWeaponBaseStats`.
  - Daño = tramo en que cae la distancia recorrida por la bala x zona (`AMW19Character::ComputeShotDamage`).
  - Por defecto (arma nueva): 30 / 24 / 21 a 0 / 37 / 58 m.
  - M4: 34 / 31 / 26 a 0 / 40 / 58 m. Kastov: 34 / 27 / 25 a 0 / 41 / 53 m.
  - `cg_damageTable [m...]` imprime la tabla del arma equipada.
- `BoneToHitZone` mapea los huesos IW (se ignora `_le`/`_ri` y `j_proc_`). Multiplicadores: los del panel de cada Data Asset. No tocar los defaults del struct.
- Prueba: `cg_spawnDummy [cm]` pone un red_dummy. Log `[DUMMY]` / `[HIT]` con distancia, daño base y final; texto en pantalla. Kastov de cerca: cabeza 50, torso superior 36, resto 34; dos tiros a la cabeza lo matan.
- Al morir cae en ragdoll con cuerpo y cabeza juntos (la cabeza va por leader pose) y a los 2,5 s se levanta. Si el Physics Asset no tiene restricciones suficientes, se oculta entero.
- `cg_addHitBodies` también crea las restricciones de los cuerpos agregados (cabeza -> cuello -> `j_spine4`, tobillo -> rodilla).
- Maniquí para ver el cuerpo TP de frente: `cg_dummyStance 0|1|2`, `cg_dummyMove <cm/s>`, `cg_dummyMoveYaw <grados>`, `cg_dummyAir 0|1`.

## Muerte y ragdoll
- Clips: no hay muertes `iw9_mp_` ni iw8 de cuerpo entero en la librería (las `iw9_` son de vehículos). Se usan 168 `sdr_mp_` en `/Game/_main/placeholder/anim/tp`:
  - De pie: `sdr_mp_exposed_stand_deathNN_{head_med_D | torso_med_D[_center] | lleg_med_D | rleg_med_D}`.
  - Agachado: `sdr_mp_exposed_crouch_deathNN_{head_med_D | torso_med_D[_center] | leg_D | leg_left | leg_right}`.
  - Cuerpo a tierra: `sdr_mp_exposed_prone_deathNN_{head_med_D | torso_med_D[_center] | leg_med}`.
  - Corriendo (más de 250 cm/s): `sdr_mp_strafe_jog_R_deathNN_{torso_med_D | lleg_med[_D] | rleg_med[_D]}`, R = dirección de la carrera.
  - En el aire: `sdr_mp_death_inair_{head | torso}_D`.
- D = de dónde vino el tiro (numpad respecto del cuerpo). `cg_probeDeathDir` lo confirmó: `_8` = de frente (cae hacia atrás 150 cm), `_2` = por la espalda, `_4` = desde su izquierda. `cg_deathDirFlip 1` lo invierte.
- Elección (`PickDeathClip`): postura -> zona (brazos usan torso, cuello usa cabeza) -> dirección más cercana -> torso. Variante al azar (`FMW19DeathInfo::Variant`, igual en todas las máquinas).
- El clip manda sobre todo el cuerpo, con el desplazamiento de `tag_origin`. A los `cg_deathAnimTime` (0,6 s, como mucho el 70 % del clip) pasa a ragdoll (`MW19Ragdoll::Start`):
  - Cada cuerpo arranca con la velocidad de su hueso en el clip (`FMW19RagdollTracker`, tope 600 cm/s, `cg_ragdollInherit`).
  - Impulso de la bala: 320 cm/s en el cuerpo impactado (`cg_ragdollHitImpulse`) y 70 cm/s a todos (`cg_ragdollPush`).
- Physics Assets (`cg_tuneRagdoll <malla>`, ya aplicado a white_dummy y red_dummy):
  - Masas por segmento, 79,7 kg en total. Amortiguación lineal 0,05 y angular 0,35. Depenetración inicial con tope de 80 cm/s.
  - Codo y rodilla como bisagra (0-145°, eje medido de la referencia). Cadera: flexión -15..110°.
  - Columna 22-30° de cono, cuello 35°, cabeza 30°, hombro 85/80, muñeca 55/35 con 60° de giro, tobillo 35/25.
  - Fricción articular: drive de velocidad SLERP con objetivo 0 (amortiguación 1-4). Proyección activada.
  - Sin colisión entre cuerpos del mismo ragdoll: cuerpo a tierra, los brazos bajo el pecho se repelían con el torso y lo lanzaban un metro.
- Diagnóstico: `cg_ragdollLog 1` (dummy: altura de cadera y cabeza cada 0,1 s) y `cg_ragdollLimitLog 1` (ángulo de cada articulación contra su límite al soltar).
- Dummy: el clip sale de `cg_dummyStance` / `cg_dummyMove` / `cg_dummyAir`, la zona y la dirección del tiro.
- Jugador:
  - Vida en el servidor (`Health`, replicada). Al llegar a 0: `Multicast_Die` con `FMW19DeathInfo` (postura, aire, zona, dirección, punto, hueso, velocidad, variante).
  - El dueño pierde el control y ve su cuerpo desde una cámara de muerte (atrás y arriba de la cadera, sin meterse en paredes).
  - A los `RespawnDelay` (5 s) el servidor reaparece al jugador (`RestartPlayer`) y el cuerpo queda 10 s más.
  - Un cliente que pega a otro jugador manda el daño al servidor (`Server_ApplyBulletDamage`).
  - Prueba: `cg_killSelf [head|torso|legl|legr|arml|armr] [grados desde donde viene el tiro]`.

## Iluminación del viewmodel
- Iluminación estándar: el viewmodel y el cuerpo están en el canal de luz 0 con el sol del mapa. La sombra del cuerpo puede caer sobre el arma. (Se quitó el canal 1 con sol propio, `cg_vmLightChannel`.)

## Gotcha del commandlet
Reimportar sobre un `.uasset` que ya existe crashea ("partially loaded"): borrar el asset antes.

## Munición (ammo_spent / ammo_unspent)
- Modelos sueltos de MWIII en `D:\greyhound\exported_files\modern_warfare_5\xmodels`: `ammo_unspent_<calibre>` (cartucho entero) y `ammo_spent_<calibre>` (vaina servida).
- 5,56 = `556n` (M4), 7,62x39 = `762s` (Kastov).
- Conversión: `Scripts/weapon_import/extract_round.py <modelo.XMODEL_EXPORT> <salida.obj> --all`, con `--casing` para la vaina (eje Z, base en 0). Va a `Saved/AmmoImport`.
- Importados en `/Game/_main/fx/rounds`: `SM_AmmoUnspent_*`, `SM_AmmoSpent_*`, `MI_Ammo_*` (padre `M_Round`) y `T_Ammo_*_c`.
- En el Data Asset: `MagRoundMesh` = unspent (un cartucho en cada `j_ammo_NN` del cargador y en la recámara); `CasingMesh` = spent (casquillo que sale de `tag_brass`).

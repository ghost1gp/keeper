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
- ADS (solo con `cg_tpUpperVM 0`): aditivo `iw9_mp_addoff_ar_<arma>_ads`.
- Pitch repartido en columna (70 %), cuello y cabeza (30 % más, total 100 %) y clavículas (30 % cada una: hombros, brazos y arma siguen el 100 % del pitch). `cg_tpPitchSign`, `cg_tpPitchScale`. Para el jugador local sale de la rotación de control (`GetBaseAimRotation` toma la vista de la cámara activa, que con `cg_debugCam` o la cámara de muerte no es la mira).
- Pies al piso (`ApplyFootFloor`, `cg_footFloor`): la cápsula de CharacterMovement flota ~2 cm. Se traza el piso y `j_mainroot` sube o baja hasta apoyar la suela más baja (tobillo - 8,78 cm, bola - 1,97 cm, medidos sobre los vértices). Quieto corrige todo; andando usa un mínimo que baja rápido y sube despacio (sin rebote). En el aire o muerto vuelve a 0. Va antes del pitch, así la malla FP también lo toma.
- Acciones: recarga normal y vacía, inspect, subir y bajar arma, disparo. Disparar o apuntar corta el inspect.
- **Formato:** `iw9_mp_stand_fire_*` y `iw9_mp_addoff_*` son ADITIVOS aunque el `.seanim` diga "rel". Se importan con `cg_importRaw 1`. Cada tiro arranca una capa nueva y las anteriores se apagan en 0,1 s.
- Red: `FMW19TPAnimState` (acción, número de secuencia, contador de tiros, ADS, sprint, postura). El dueño lo manda por RPC no confiable cuando cambia y lo reenvía cada 0,5 s. El servidor lo replica con `COND_SkipOwner`.
- Log: `cg_tpAnimLog 1` → `[TPANIM]`.

## Mitad de arriba desde el viewmodel (`cg_tpUpperVM`, por defecto 1)
- El esqueleto TP se divide en `j_spine4`: de ahí para abajo (pelvis, piernas, columna baja) manda la locomoción TP compartida por todas las armas; de ahí para arriba (clavículas, brazos, manos, dedos y el arma) mandan **los mismos clips `vm_` del arma equipada** (`UWeaponAnimSet` del Data Asset: idle, ADS idle, sprint, disparo/ADS, recarga normal y vacía, inspect, subir, bajar). Nada de clips TP por arma ni de la M4 por defecto.
- Los `vm_` son deltas de IW: el ABP de brazos suma Base + PoseL + PoseR (nodo MDA, modo Add) y los convierte con `RefPoseConvert` (traslación = referencia + delta; rotación = la del clip, salvo identidad = la de referencia). `SampleVM` hace lo mismo sobre la pose de referencia de la malla de brazos (`vm_c_jup_mp_mike_28`); muestrear el clip crudo daba el arma a 1,8 m.
- Mapeo: la `tag_camera` del viewmodel se pone en `j_head` del cuerpo, con el yaw del actor y el pitch de la mira (`cg_tpVMOffX/Y/Z` corren ese anclaje). De ahí salen:
  - `j_gun` del cuerpo (donde está pegada el arma TP): el arma queda donde la tiene el viewmodel.
  - Clavículas (rotación del viewmodel, `cg_tpVMClav` 1).
  - Muñecas por IK de dos huesos hombro-codo-muñeca con el codo del viewmodel como polo. Si el brazo no llega (guardamanos largo de la M4, recarga), la clavícula adelanta el hombro lo que falta (hasta 3 iteraciones).
  - Mano izquierda: IK al `tag_ik_loc_le` del guardamanos del arma TP (el mismo cálculo que en primera persona, con el `tag_weapon_left` del viewmodel). Durante recarga, inspect y cambio de arma el IK se suelta (0,15 s) y la mano sigue al clip.
  - Dedos: rotación local del viewmodel (38 huesos, mismo rig).
- Acciones y disparos replicados (`FMW19TPAnimState`) disparan los clips `vm_`; disparar o apuntar corta el inspect. Muerto se funde a 0 con el clip de muerte.
- Medido (`cg_tpVMLog 1`, Kastov y M4, idle / ADS / disparo / sprint / recarga / inspect / subir / bajar): error de muñeca ≤ 0,02 cm; mano izquierda contra el guardamanos ≤ 0,02 cm con IK activo; cañón contra la mira 0,4-1,8° en idle, ADS y disparo, de -80° a +80° de pitch. En red el cliente ve lo mismo en el jugador del servidor.
- `cg_tpVMLog 2` agrega posiciones (viewmodel en espacio de cámara, cabeza y hombros del cuerpo, arma TP y socket).
- `cg_debugCam` muestra también el arma TP y la cabeza (ocultas al dueño) y apaga la malla FP.
- Pendiente menor: al cambiar de arma, el "bajar" ya usa el clip del arma nueva (el slot replica antes que la acción).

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
- Piernas inclinadas hacia atrás `cg_fpBodyPitchOffset` (era 10°; desde 2026-12-07 vale **0** porque separaba la punta FP 14 cm de la TP y de la sombra) desde la cadera: los tobillos se corren H·tan(ángulo) hacia atrás a la misma altura y con la planta igual, y el IK dobla la rodilla hacia adelante (si la pierna no llega, la pelvis baja lo que falta). Medido: tobillos 14,2 cm más atrás que con 0 (-21,6 -> -35,8 cm de la cápsula), suela a 0,0 cm. Mirando recto abajo los pies quedan debajo de la cadera.
- Slide: la malla FP se corre 45 cm adelante (`cg_slideFPBodyForward`) y gira -24° (`cg_slideFPBodyYaw`), con fundido de 0,15 s / 0,3 s. Con la cámara a -8° la pierna estirada entra por abajo a la izquierda, al costado del arma del gesto de slide (sin el corrimiento la punta del pie quedaba 8° por debajo del borde, y sin el giro, detrás del arma).
- `cg_fpBodyLog 2`: cada 0,1 s, grados bajo el centro y a la derecha de rodillas, tobillos y puntas, contra el borde de la pantalla. `cg_drawGun 0` oculta brazos y arma para mirar el cuerpo.
- Salto: la malla FP copia la pose del salto TP en el mismo cuadro (rodillas flexionadas). Se ven mirando bien abajo (-70° o más): a -30/-50° los pies quedan 58-70° bajo el centro, fuera de cuadro.

## Giro en el sitio (pies anclados)
- Quieto en el piso (de pie o agachado; no cuerpo a tierra, en el aire, deslizando ni muerto), los pies guardan su ángulo en el mundo (`FeetYaw`) mientras la cámara gira. `TurnOffset` = actor - pies.
- `ApplyFootLock` (después de acciones y disparos, antes del pitch):
  1. Gira todo el cuerpo -TurnOffset alrededor del eje de la cápsula (los pies quedan donde estaban).
  2. La pelvis (`j_mainroot`) vuelve el 30 % hacia la cámara (`cg_turnPelvisShare`) y la columna el resto (`j_spinelower` 40 %, `j_spineupper` 30 %, `j_spine4` 30 %): el torso queda alineado con la cámara.
  3. IK de dos huesos (`AnimationCore::SolveTwoBoneIK`) cadera-rodilla-tobillo hacia el tobillo anclado, con la rodilla hacia donde apunta el pie; el tobillo recupera su rotación anclada.
- Medido con `cg_turnLog 1`: girando 0 -> 63° los tobillos no se mueven (0,0 cm en el mundo).
- Umbral `cg_turnThreshold` 67,5°: se reproduce el clip de giro (90°, 0,83 s, a `cg_turnRate` 1,15). Los pies siguen la curva de giro del clip escalada a lo que faltaba al empezar (terminan alineados con la cámara). Si la cámara sigue girando se encadenan; `cg_turnMaxOffset` 100° arrastra los pies girando muy rápido. Caminando, saltando, etc. los pies vuelven con el cuerpo (exponencial 10/s).
- Clips (prioridad iw9_ -> iw8_ -> sdr_): no hay giro de rifle iw9_mp_ ni iw8_mp_ en la librería; se usan `sdr_mp_stand_turn_{l,r}_90` y `sdr_mp_crouch_turn_{l,r}_90`. El giro va entero en `tag_origin` (90°, `j_mainroot` 0°), que no se aplica: la pose del clip pisa sin girar y la orientación la pone `TurnOffset`. Solo se aplica de `j_spineupper` para abajo. `iw9_mp_me_*_turn_*_90` (cuerpo a cuerpo, MWIII) quedan importados como último recurso.
- Malla FP: la copia corrige el pivote (está corrida `FPBodyOffset`) y devuelve la pelvis a la cámara (si no, con el cuerpo torcido entraban las cartucheras); los pies siguen anclados con el mismo IK. Girado ~60° mirando abajo se ve el muslo derecho con la funda: es la pierna que queda adelante.
- `cg_turnInPlace 0` lo apaga.

## Slide (cuerpo TP)
- `FMW19TPAnimState.bSliding` (replicado). Clip `sdr_mp_strafe_slide_{7,8,9}` (0,87 s, se queda en el último cuadro) según la dirección, fundido 0,1 / 0,2 s, sobre todo el cuerpo. `cg_slideBody 0` vuelve a la pose de agachado.
- Pitch de la cámara al empezar el slide (`TickSlidePitchCenter`): si está a más de 5° (`cg_slidePitchCenterMin`) del objetivo (desde 2026-12-07 por altura de ojos, ver la sección "Slide, aterrizajes y mantle"; antes `cg_slidePitchCenterTarget` -8°), en 0,28 s (`cg_slidePitchCenterTime`) se le suma una curva smoothstep hasta el objetivo. Se suma, no se fija: el mouse sigue moviendo la cámara encima. Medido: -31,6° -> -22,2° (0,1 s) -> -6° (0,2 s) -> objetivo (0,3 s).

## Depuración
- `cg_feetLog 1`: `[FEET]` TP y FP cada 0,1 s (suela sobre el piso, tobillos y bolas, postura, velocidad, giro, corrección, tobillos adelante de la cápsula). Medido con la corrección: mediana del apoyo (mínimo cada 0,4 s) de -0,20 a +0,01 cm de pie, agachado, andando, corriendo y girando en el sitio (antes +2,1 cm quieto, +1,4 andando, +0,4 agachado).
- `cg_debugCam [dist] [ángulo] [altura] [follow]`: cámara fija (o que sigue al jugador) mirando el cuerpo TP propio. 0 vuelve a primera persona.
- Autotest `face_other`: apunta al otro jugador más cercano (prueba de red: el cliente le dispara al del servidor; el servidor escribe `[NETDMG] Server_ApplyBulletDamage` y `[LIFE]`).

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
- Al morir la cápsula pasa a `NoCollision` en el primer cuadro (ni bloquea a los vivos ni sostiene el cuerpo en el aire).
- Cápsulas del torso ajustadas a la espalda (`cg_fitTorsoBack <malla> [margen=1.5] [huesos...]`, "mochila invisible"): busca la piel de la espalda en los vértices de referencia dentro de la franja de cada cápsula y la achica por detrás (radio -D/2, centro +D/2) hasta quedar 1,5 cm adentro. Aplicado:
  - white_dummy: `j_proc_spineupperlift` sobresalía 10,4 cm (radio 22,6 -> 16,7), `j_proc_spine4` 9,9 cm (21,2 -> 15,5), `j_mainroot` 7,1 cm (17,0 -> 12,7). `j_spine4` ya estaba 4 cm adentro.
  - red_dummy: `j_spine4` 12,0 cm (23,3 -> 16,6), `j_proc_spineupperlift` 11,2 cm (22,0 -> 15,6), `j_proc_spinelower` 5,4 cm (16,1 -> 12,5), `j_mainroot` 7,4 cm (16,9 -> 12,5).
  - Mismos clips de muerte, boca arriba, asentado: pecho (`j_spine4`) del jugador 28,4 -> 19,9 cm sobre el piso y cadera 18,4 -> 13,4; dummy 29,0 -> 20,3. Hueco entre la cápsula más baja y el piso: 0,0-0,1 cm.
  - Como el canal Bullet usa los mismos cuerpos, los tiros que rozaban el aire detrás de la espalda ya no cuentan.
- El arma cae al morir (`DropWeaponOnDeath`, servidor): pickup físico (`AMW19WeaponPickup`) donde estaba el arma TP, con la munición que tenía (-1 = lleno), la inercia del cuerpo y un empujón en la dirección del tiro; el slot queda vacío y el arma TP se destruye en todas las máquinas. Cualquiera la recoge con la interacción de siempre (probado: el jugador reaparecido levantó la Kastov del muerto con sus 5 + 90 balas). El dummy no tiene arma.
- Diagnóstico: `cg_ragdollLog 1` (dummy y jugador: `[RAGDOLL]` cada 0,25 s con cadera, pecho y cabeza sobre el piso, hueco mínimo de las cápsulas, boca arriba/abajo, velocidad máxima) y `cg_ragdollLimitLog 1` (ángulo de cada articulación contra su límite al soltar).
- Dummy: el clip sale de `cg_dummyStance` / `cg_dummyMove` / `cg_dummyAir`, la zona y la dirección del tiro.
- Jugador:
  - Vida en el servidor (`Health`, replicada). Al llegar a 0: `Multicast_Die` con `FMW19DeathInfo` (postura, aire, zona, dirección, punto, hueso, velocidad, variante).
  - El dueño pierde el control y ve su cuerpo desde una cámara de muerte (atrás y arriba de la cadera, sin meterse en paredes).
  - A los `RespawnDelay` (5 s) el servidor reaparece al jugador (`RestartPlayer`) y el cuerpo queda 10 s más.
  - Un cliente que pega a otro jugador manda el daño al servidor (`Server_ApplyBulletDamage`).
  - Prueba: `cg_killSelf [head|torso|legl|legr|arml|armr] [grados desde donde viene el tiro]`.

## Iluminación del viewmodel
- Iluminación estándar: el viewmodel y el cuerpo están en el canal de luz 0 con el sol del mapa. La sombra del cuerpo puede caer sobre el arma. (Se quitó el canal 1 con sol propio, `cg_vmLightChannel`.)
- La cámara (y el viewmodel, que cuelga de ella) va 12 cm adelante del centro de la cápsula, en el plano (`cg_fpCameraForwardOffset`). Así los brazos FP quedan por delante de la cabeza y el torso TP, que siguen proyectando sombra. El encuadre del arma no cambia.
- Sombra propia (2026-12-28, `MW19OwnShadow.cpp`, `cg_ownShadow`): con `FirstPersonScale` 0,1 el renderer dibuja el VM comprimido a menos de 10 cm de la c�mara, y la sombra se lee ah�: adentro de la cabeza, el pecho y el arma de tercera persona, que est�n ocultos pero proyectan sombra. Mientras el jugador mira por sus ojos, el cuerpo, la cabeza y el arma ocultos usan `M_OwnShadow` (`Scripts/look/own_shadow.py`): en la pasada de sombra del sol, y solo ah�, los v�rtices que quedan a menos de 18 cm (cuerpo) u 80 cm (arma) de la l�nea ojo-sol se corren sobre esa l�nea hasta pasar detr�s de la c�mara. Con luz direccional ese corrimiento no cambia la sombra en el piso. Reemplaza a `cg_headShadowSlide`, que corr�a la cabeza entera y nada m�s: mirando hacia arriba el torso y el arma segu�an oscureciendo ~36 % de los brazos (brillo medio 71,8 -> 49,6 con el sol a 25� atr�s; ahora 72,7, igual que sin sombra propia) y al echarse el arma quedaba negra unos cuadros (hasta 4,4 % de la pantalla; ahora 0,1 %). Al morir, con `cg_photoCam` o con otra c�mara, vuelven los materiales de siempre.
- Los brazos y el arma FP se proyectan sombra entre s� (`cg_vmSelfShadow 1`, 2026-12-28), sin costo medible (11,31 -> 11,32 ms de GPU en Armistice a 1080p). `r.Shadow.Virtual.Clipmap.FirstLevel=4` les saca los dientes al borde. El arma en las manos no estaba en la sombra propia del piso: la malla se creaba antes que la marca del cuerpo.
- `cg_sun <altura> [azimut desde la vista]` mueve el sol del mapa para probar esto con cualquier �ngulo.
- `cg_debugFPCam [dist=110] [ángulo=100] [altura=15]`: cámara de inspección alrededor de la cámara FP, que la sigue. Muestra a la vez VM, cuerpo FP, cuerpo TP, cabeza y arma TP (les saca OnlyOwnerSee/OwnerNoSee mientras dura), con la cámara FP en cian. Desde cada punto del VM (posición aparente, con el FOV y la escala FP) dibuja el rayo al sol: verde si llega, rojo si lo tapa algo propio. `[VMSHADOW]` dice qué hueso lo tapa. `cg_debugFPCam 0` vuelve.
- Slide cancel (2026-12-07): al saltar, la pose TP pasa de recostada a erguida en 3-4 cuadros, antes que la cápsula, y el chaleco tapaba la pantalla ~0,07 s. Con `cg_slideArchSync 1`, al terminar el slide el arco extra (`cg_slideFPArch`) queda entero mientras la cápsula se estira y después se suelta en `cg_slideArchRelease` 0,25 s. El corrimiento hacia adelante no supera la compresión de la cápsula. Distancia mínima del torso a la cámara: 22,6 cm -> 31,9 cm. `cg_fpBodyLog 3` loguea el torso por cuadro (`[FPTORSO]`).
- Sprint + salto (2026-12-07): en el aire los brazos dejan el loop de sprint y pasan a la pose quieta con una mezcla inercial de 0,12 s (`cg_airSprintCut`, `cg_airSprintBlend`, `cg_airSprintDelay` 0,04 s). Al aterrizar, si se sigue esprintando, vuelven directo al sprint (sin clip de transición).
- Pared: `cg_wallAvoidance 0` (default) apaga el repliegue del arma contra la pared y el acercamiento al ojo en ADS. El código queda; con 1 vuelve.
- El cuerpo FP ya no acompaña ese corrimiento (`cg_fpBodyCamFollow 0`, 2026-12-07; antes 0,5 con `FPBodyOffset` -6). Queda en XY/yaw exactos del cuerpo TP y de su sombra.
- Brazos blancos: es el albedo de la placeholder white_dummy, que es un traje y un guante blancos. El material IW9_Base tiene conectados el color, el NOG (normal, roughness y AO por NOGConvert) y la máscara; en juego se ven el relieve y las costuras. Los brazos no se proyectan sombra entre sí (`CastShadow` false).

## Gotcha del commandlet
Reimportar sobre un `.uasset` que ya existe crashea ("partially loaded"): borrar el asset antes.

## Munición (ammo_spent / ammo_unspent)
- Modelos sueltos de MWIII en `D:\greyhound\exported_files\modern_warfare_5\xmodels`: `ammo_unspent_<calibre>` (cartucho entero) y `ammo_spent_<calibre>` (vaina servida).
- 5,56 = `556n` (M4), 7,62x39 = `762s` (Kastov).
- Conversión: `Scripts/weapon_import/extract_round.py <modelo.XMODEL_EXPORT> <salida.obj> --all`, con `--casing` para la vaina (eje Z, base en 0). Va a `Saved/AmmoImport`.
- Importados en `/Game/_main/fx/rounds`: `SM_AmmoUnspent_*`, `SM_AmmoSpent_*`, `MI_Ammo_*` (padre `M_Round`) y `T_Ammo_*_c`.
- En el Data Asset: `MagRoundMesh` = unspent (un cartucho en cada `j_ammo_NN` del cargador y en la recámara); `CasingMesh` = spent (casquillo que sale de `tag_brass`).

## 2026-12-06 (2) — muñecas TP, cambio de dirección, torso FP y cabeza

### Muñecas retorcidas en TP (cg_tpVMArmRoll, cg_tpVMLeftIKRot, cg_tpVMElbowRollShare)
Causas medidas con `cg_tpVMLog 1` (twist puro del antebrazo, codo→muñeca, contra el viewmodel):
1. **Mano izquierda: 103° de torsión.** El IK tomaba la rotación del socket `tag_ik_loc_le` del guardamanos, que no tiene los
   ejes de `tag_weapon_left` del viewmodel (118,6° de diferencia). Ahora del guardamanos sale solo la posición; la rotación de la
   muñeca es la del viewmodel (el arma TP está donde la pone el viewmodel). Twist en idle: 103° → 2,0°.
2. **Hombro y codo con el roll del clip de locomoción.** `AimBone` solo hacía swing mínimo; ahora arrancan con la rotación completa
   del viewmodel y el IK los apunta. Los ayudantes del brazo (`j_shouldertwist`, `j_wristfronttwist1`, `j_elbowdq`, `j_proc_*`;
   13 huesos) copian la rotación local del viewmodel.
3. El twist residual (el hombro del cuerpo no está donde el del viewmodel) lo absorbe a medias el codo girando sobre el eje del
   antebrazo (no mueve codo ni muñeca). Derecho en idle 13° → 6,6°; inspect ≤ 10°.

### Arma TP animada
`AMW19WeaponActor::SyncWeaponAnimationFromClip` (misma ruta que el arma FP) recibe el clip vm_ de la acción/disparo del tren
superior. j_mag1/j_mag2 se mueven en recarga e inspect (medido en local y en el cliente remoto); al terminar vuelven a la
referencia y j_mag2 se oculta.

### Retraso al invertir la marcha (cg_tpDirFromInput, cg_tpDirBlend, cg_vmHoldLocoOnReverse)
- Cuerpo TP: la dirección salía de la velocidad con `Lerp` de vectores; con una inversión exacta (W→S) `Lerp(adelante, atrás)`
  es adelante·(1-2a) y normalizado sigue siendo adelante: nunca giraba hasta que aparecía ruido lateral (D→A: 1,22 s; W→S: no
  llegaba en 1,5 s). La física se alinea en 0,14 s. Ahora la dirección sale del input (aceleración; a los demás va en
  `FMW19TPAnimState::InputDir`, 64 pasos) y gira a 180°/0,12 s: 0,11 s. El andar se sostiene 0,35 s tras la vuelta (vel. suavizada
  mín 167 → 450). Red: el remoto gira 0,13 s después de la tecla en el servidor.
- Viewmodel: la velocidad pasaba por ~0 y la locomoción caía a Idle 13-16 cuadros (parar → arrancar con clips de transición). Con
  input y velocidad contra el input se sostiene el estado: 0 cuadros en Idle. `cg_vmDirLog` / `cg_tpDirLog` (1 local, 2 remotos).

### Torso FP (cg_fpArchLower, cg_fpTorsoYawMax, cg_fpTurnMax, cg_fpTurnHipsStay)
- Arco desde `j_spinelower` (30°) además de spineupper/spine4/neck.
- El pecho del clip de rifle está girado ~27° (postura de perfil): tope 5° respecto de la cámara, repartido en la columna.
- **Causa del chaleco/cinturón al costado tras girar rápido:** la cintura está 29 cm detrás del eje del actor y el anclaje de
  pies gira el cuerpo entero alrededor de ese eje: con 80° quedaba en (0,8; -30) cm, al costado y debajo de la cámara. En FP la
  cadera se queda detrás de la cámara (solo giran los pies anclados) y las piernas giran como mucho 20°.
- Medido con `cg_fpBodyLog 2` (torso de arriba en cuadro, + = grados dentro): viejo hasta +15,3°, nuevo ≤ -2,5° en todos los
  pasos (mirar abajo, strafe, giros rápidos, agachado). `cg_fpHideBone <hueso>` para aislar partes.

### Cabeza (CheckHeadAnchor, cg_headLog)
HeadMesh hija directa de CharacterMesh0, transform relativo identidad, Leader Pose = CharacterMesh0 (C++ y BP; se corrige y
avisa si no). Medido vivo, muerte y ragdoll con física: 0,00 cm / 0,00°.

## 2026-12-06 (3): muñecas en idle, prone, arrastre, columna, slide FP

- **Muñeca rota al volver a idle (causa)**: en recarga/inspect/cambio de arma el IK de la mano izquierda está apagado y manda el
  clip vm_ (bien). Al volver a idle el IK se prendía hacia el socket `tag_ik_loc_le` del cañón del arma TP. Ese socket no es el
  agarre: su posición queda debajo del guardamanos y sus ejes están ~118° girados respecto de `tag_weapon_left`. La mano izquierda
  se iba abajo del guardamanos con la palma abierta y el brazo se retorcía (error de brazo 17-35° contra el viewmodel); en el
  raise/drop los clips vm_ giran la muñeca para sacar el arma de pantalla (en TP se ve quebrada).
  Ahora la mano izquierda va al agarre del Data Asset (`GetLeftHandGrip`, el mismo del IK final de FP): `cg_tpVMLeftGrip 2`
  (1 = socket viejo, 0 = clip puro). La rotación del agarre coincide con la del viewmodel (0,1°). `cg_tpVMRaiseClips 0`: el
  cambio de arma en TP no usa los clips de raise/drop.
- **Pitch cuerpo a tierra**: `cg_pronePitchMin -20`, `cg_pronePitchMax 35`, `cg_pronePitchBlend 0.4` s. Mueve
  `ViewPitchMin/Max` del PlayerCameraManager (UpdateRotation recorta la control rotation cada cuadro): al tirarse mirando a -62°
  la mira sube a -20° en ~0,4 s, sin salto. De pie vuelven los topes del CDO.
- **Arrastre**: `cg_tpProneCrawlArms 1`. Cuerpo a tierra con >5 cm/s, el peso del tren superior del viewmodel baja a 0 en 0,15 s
  y los brazos hacen `sdr_mp_prone_strafe_fast_*` (no existe `prone_crawl` en el proyecto). Las acciones (recarga...) mantienen el
  viewmodel.
- **Columna escalonada**: `cg_tpVMSpine 1`. El giro de j_spine4 del viewmodel respecto de tag_camera (sobre la pose base
  idle/ADS/sprint) se reparte 25 % j_spinelower, 60 % acumulado j_spineupper, 100 % j_spine4, antes del marco de la cabeza. En la
  recarga de la Kastov llega a ~5,6°.
- **Giro lateral**: `cg_spineYawShare "0.6 0.25 0.15"` (antes 0.4/0.3/0.3) para el giro en el sitio, el contra-giro FP y los
  topes de pecho. `cg_tpTorsoYawMax 15`: el idle de rifle tiene el pecho a 26,8° del actor. j_mainroot y el umbral de 67,5° no
  cambian; el anclaje de pies sigue en 0 cm.
- **Piernas FP**: el tope de pelvis de la ronda anterior (atado a `cg_fpTurnMax 20`) recortaba el giro de las piernas en los
  strafe (de 43° a 20°). Ahora es `cg_fpPelvisYawMax -1` (sin tope). Medido mirando a -48°: torso y cintura quedan igual de fuera
  de cuadro con y sin tope.
- **Slide FP**: `cg_slideFPArch 25` agrega arco atrás en j_spinelower con el alfa del slide. El peor punto del torso pasa de
  +0,6° en cuadro a -10°. La pierna sigue visible (+45 cm, -24°).

## 2026-12-07 (2): locomoción TP en 8 direcciones y cuerpo FP sobre la sombra

- **Mezcla de direcciones TP**: `cg_tpDirWeights 1`, `cg_tpDirWeightBlend 0.17` s. La dirección de input/velocidad (`RawDir`) da
  pesos a las dos direcciones vecinas de las 8. Cada peso sigue a su objetivo con un resorte crítico exacto (ω = 6/T, ~0,17 s
  hasta el 98 %, curva suave sin pasarse) y se normalizan. `ApplyStance` mezcla los clips con esos pesos; si un gait no tiene
  esa dirección, usa la de adelante. El peso del sprint pasa por SmoothStep. Con 0, como antes (cambio por cuadrante).
- **FP = TP**: `cg_fpBodyCamFollow 0`, `FPBodyOffset` 0 (el BP heredaba el -6 del C++) y `cg_fpBodyPitchOffset 0`.
  `cg_fpBodyLog 4` loguea `[FPALIGN]` cada 0,1 s (FP − TP de puntas, rodilla y pelvis, en ejes del actor), medido al final
  del tick del mundo. Medido: 55/55 muestras en 0,0 cm (quieto, sprint a 610 u/s, agachado, mirando abajo). Medido en el tick
  del actor daba ±3 cm porque una malla ya tenía la pose del cuadro y la otra todavía no.
- Siguen distintos a propósito: el tope del giro en el sitio FP (`cg_fpTurnMax` 20°) y el adelanto del cuerpo FP en el slide.

## 2026-12-07 (3): slide, aterrizajes

- **Centrado del slide por altura** (`cg_slidePitchCenterMode 1`): el objetivo ya no es -8° fijo (la mira quedaba en el piso
  a ~6 m). Al empezar se calcula la altura real de los ojos agachado (media altura agachado + altura de la cámara sobre el
  centro de la cápsula: 98,6 cm; de pie 148,6) y el pitch que pone la mira a la altura de los ojos de alguien parado a
  `cg_slidePitchCenterDist` (1500 cm): +1,9°. `cg_slidePitchCenterRefZ` cambia la altura de referencia, `cg_slidePitchLog 1`
  loguea `[SLIDEPITCH]`. Medido: -50,4° -> -27,8° (0,16 s) -> +1,9° (0,3 s); desde +17,8° baja a +1,9°.
- **Tope de pitch en el slide** (`cg_slidePitchMin` -22°, `cg_slidePitchBlendOut` 0,3 s): piso con trinquete en el
  PlayerCameraManager. Arranca en el pitch que se tiene al empezar y solo sube siguiendo a la mira hasta -22° (lo sube el
  centrado). Un tope que subiera solo por tiempo empujaba la mira y se sumaba al centrado (se pasaba del objetivo). Medido:
  mouse abajo a 150°/s durante el slide se frena en -22,0°. Al terminar el slide se suelta en 0,3 s.
- **Cancel en el tramo final y sprint después de un slide completo** (`UMW19MovementComponent`):
  - El slide termina solo (tiempo o velocidad) ~0,3 s antes que su animación de salida. Desde ahí el estado era None: saltar
    solo te paraba y agacharse se paraba con el frenado de pararse. Ahora `EndSlide` deja `bCrouchedFromSlide` y una
    ventana `cg_slideExitGrace` (0,45 s) en que `CancelSlide` sigue valiendo: salto = cancel + salto, agacharse = cancel,
    y la salida del arma se apura a `cg_slideCancelTime` (`GetSlideCancelCount`). Medido: salto 0,25 s después del final:
    salta (velZ 408); con `cg_slideExitGrace 0` (antes) solo se paraba.
  - Esprintar desde el agachado del slide pasaba por `TransitionSpeedMultiplier` (0,5 de caminar) mientras la cápsula
    subía y `SettleSpeedMultiplier` (0,75) 0,2 s más: ~0,45 s trabado. Ahora, si el agachado viene del slide, sale como el
    slide cancel (sin esos recortes). Medido: 210 -> 610 u/s en 0,25 s.
- **Doble arranque de sprint al aterrizar quieto** (`cg_vmNoInputStart 1`, `UMW19WeaponAnimInstance`): sprint + salto +
  soltar las teclas. En el aire el sprint se corta a Idle; al tocar el piso quedan ~490 u/s que frenan solos y por velocidad
  salía Idle -> sprint (clip de arranque) y al terminar otro encadenado. Sin input la locomoción ya no arranca desde Idle.
  Medido con `sprintlog`: antes dos clips de transición seguidos (0,76 s + otro desde 0); ahora ninguno.
- **Destello de 8 direcciones al aterrizar** (`cg_tpLandOrder 1`, `UMW19BodyAnimInstance`): el clip de aterrizaje iba
  encima del aire con fundido de entrada x (1 - AirW): en los ~5 cuadros en que el aire se iba se veía hasta 31 % de la
  locomoción (las piernas corriendo). Ahora va debajo, entero, y el aire se funde encima: `[TPLAND]` (`cg_tpLandLog 1`)
  da 0,00 de locomoción visible en todos los cuadros. La salida del aterrizaje a la locomoción pasa a curva en S.

## 2026-12-08: aterrizaje sin input, velocidad por dirección, slide con peso

- **Aterrizaje seco sin input** (`cg_tpLandNoInput 1`, `UMW19BodyAnimInstance`; el cuerpo FP copia esta pose): saltar con W
  y soltarla al caer. La causa no era el orden de capas sino el clip: el aterrizaje se elegía por la dirección del despegue
  (`iw9_mp_strafe_jog_jump_land_8`, que trae pasos de salida) y la velocidad de las piernas quedaba congelada en el aire (448).
  Al bajar de 100 el clip se reproducía entero (1,4 s): las piernas corrían en el lugar. Ahora, si al tocar el piso no hay
  input, va `iw9_mp_stand_jump_land` y la velocidad de la locomoción se sostiene en 0 hasta que vuelva el input o el cuerpo
  frene. `[TPLAND]` suma "piernas en marcha" (lo visible x la velocidad), la velocidad de la locomoción, el input y el clip.
  Medido saltando a 450 u/s y soltando W 30 ms antes de caer: antes jog_land con locomoción a 448 -> 0 en ~0,7 s; ahora
  stand_jump_land y 0 en todos los cuadros.
- **Velocidad por dirección** (`UMW19MovementComponent::GetDirectionalSpeedMultiplier`, `cg_dirSpeed`): por el input, no
  por la velocidad. Adelante 1, costado `Strafe`, atrás `Back`, mezcla por componentes al cuadrado (W+D = 0,5 + 0,5 x
  Strafe). Pisa a caminar y agachado, cadera y ADS; no a sprint, slide, mantle ni cuerpo a tierra. Valores por arma en
  `FWeaponMobilityStats` (0 = default del componente 0,82 / 0,68; ADS en 0 = los de cadera), cargados con
  `Scripts/dir_speed_1208.py`: M4 0,83 / 0,70 (ADS 0,86 / 0,74), Kastov 0,81 / 0,67 (ADS 0,84 / 0,71). Medido con la Kastov
  (caminar 450): atrás 302, costado 364, W+D 407.
- **Debug de velocidad** (`cg_showSpeed 1`, solo el jugador local): velocidad horizontal en u/s y m/s con el tope, dirección
  respecto de donde mira (8 sectores y grados) con el multiplicador por dirección, y estado (quieto, caminando, agachado,
  sprint / super sprint, slide, aire o salto de slide, mantle, cuerpo a tierra, + ADS). `cg_showSpeed 2` agrega lo de antes
  (clamps, velocidades del arma, MaxWalkSpeed).
- **Slide con peso**: `SlideFriction` 0,15 -> 0,35 (el frenado es fricción x 2 x velocidad + `SlideBraking` 250). De 900 u/s:
  antes 496 u/s a los 0,9 s y ~6,5 m; ahora 321 y ~5,3 m, misma duración (~1 s). `cg_slideFriction` / `cg_slideBraking`
  los pisan.
- **Salto desde el slide**: `DoJump` conserva `SlideJumpSpeedScale` (0,82) de la velocidad horizontal y en el aire un tope
  que baja `SlideJumpAirBraking` (420 cm/s²) hasta la velocidad de caminar del arma (el control en el aire volvía a acelerar
  hasta el tope de sprint, por eso es un tope y no un frenado). Antes el aire no frenaba nada (`BrakingDecelerationFalling` y
  `FallingLateralFriction` en 0). Medido saltando a los 0,25 s del slide: antes 786 u/s todo el vuelo y 5,3 m; ahora
  715 -> 542 -> 479 -> 450 y 3,5 m. `cg_slideJumpScale 1` + `cg_slideJumpAirBraking 0` = antes. En red el aviso de salto
  desde slide no viaja en el movimiento guardado: puede haber correcciones chicas en ese salto.

## 2026-12-08 (2): sombra propia sobre el cuerpo FP, arma TP con sombra, piernas FP, centrado del slide

- **Sombra del cuerpo TP sobre FPBody** (`cg_fpBodySelfShadow 1`, `AMW19Character::UpdateFPBodySun`): el renderer de escritorio
  no tiene "no recibir sombras" por malla y los canales de luz solo filtran quién proyecta sombra. FPBody va al canal de luz 1
  y lo ilumina una copia del sol (canal 1, sin sombras, sin atmósfera, sin luz indirecta ni volumétrica) que copia cada cuadro
  rotación, intensidad, color y temperatura del sol del mapa. La sombra del mundo sobre las piernas sale de 4 rayos hacia el
  sol (cadera, rodillas, pie) que ignoran al personaje y sus armas: la copia se apaga en proporción (suavizado). La sombra del
  jugador en el piso la sigue haciendo el cuerpo TP oculto con el sol de verdad. Limitaciones: la sombra del mundo sobre las
  piernas es todo o nada por zona (sin bordes nítidos) y las luces locales del canal 0 no iluminan las piernas FP.
- **Arma TP con sombra** (`UpdateThirdPersonWeapon`): todas las mallas del arma en tercera persona con `CastShadow` y
  `bCastHiddenShadow` (lo fija `UpdateOwnShadow` en cada cuadro).
- **Piernas FP**: `cg_fpBodyPitchOffset` 0 -> 5°: las piernas se inclinan hacia atrás desde la cadera (pies apoyados, ~8 cm
  detrás de la sombra). No se bajó la malla en Z: los pies se meterían en el piso.
- **Centrado del slide solo mirando muy abajo** (`cg_slidePitchCenterMinTrigger` -28°): medido, entrando a -16° el pitch queda
  en -16,1° todo el slide; entrando a -47° centra a +1,9°. `cg_slidePitchLog 1` dice si centra o no. 90 = siempre (antes).
- **Balas doradas junto a las piernas** (mirando abajo): eran las balas del cargador del arma **FP**, que `SetVisibleRounds`
  volvía a mostrar cada frame aunque el cargador estuviera oculto (se veían con `cg_drawGun 0`). Ahora solo se muestran si
  `Mag->IsVisible()`. Además las balas del arma TP siguen `SetOwnerVisibility` (OwnerNoSee para el dueño) y copian
  `bCastHiddenShadow` del cargador.

## 2026-12-08 (3): hitmarkers estilo MW19 (visual + sonido) e impactos en carne IW8

- **Tipos** (`EMW19HitMarker`, MW19HitMarker.h): Normal (torso / extremidades), Headshot (j_head / j_neck = zonas Head y
  Neck), Kill y KillHeadshot (la vida del objetivo llegó a 0 con ese tiro). Solo para personajes y el dummy, y solo si el
  tiro hizo daño (el dummy abatido o un muerto devuelven 0: sin hitmarker).
- **Conexión**: `ResolveBulletHit` (daño local: dummy, host) y `Server_ApplyBulletDamage` calculan el tipo con
  `ComputeHitMarker` después de aplicar el daño; `NotifyHitConfirmed` lo muestra local o manda `Client_OnHitConfirmed`
  (Reliable) al cliente que disparó. Probado en red (net6.ps1): el cliente recibe Normal, Normal, Kill del servidor.
- **HUD** (AMW19HUD::DrawHitMarker, centro exacto, escala con ClipY/1080): cruz diagonal de 4 trazos, apertura 5 -> 8 px en
  el primer 30 % y desvanecido desde el 45 %. Normal blanca 0,16 s; cabeza con un trazo dorado paralelo por fuera 0,2 s;
  baja roja, más gruesa, pulso de 1,35x a 1x en 0,32 s. CVars `cg_hitmarkers` (1/0), `cg_hitmarkerTime`,
  `cg_hitmarkerHeadTime`, `cg_hitmarkerKillTime`, `cg_hitmarkerSize`, log `cg_hitmarkerLog`.
- **Sonido** (UMW19AudioComponent::PlayHitMarker, 2D para el que disparó, pitch 0,98-1,02): tic `mp_hit_marker_v2a/v2c`;
  cabeza + capa `mrk_headshot_5/6`; baja + `iw8_killsound_test_141`. Baja por la cabeza: además el acento 3D
  `blt_imp_flesh_kill_head_accent` (IW9; no existe en IW8) en el punto de impacto. CVars `snd_hitMarkerVolume` 0,8,
  `snd_hitMarkerHeadVolume` 0,9, `snd_hitMarkerKillVolume` 0,9.
- **Carne 3D** (PlayBulletImpactAtLocation, con retardo, oclusión y eco de sala): cabeza `blt_imp_flesh_npc_head` + capa
  `blt_imp_flesh_npc_lyr_head`; torso `blt_imp_flesh_npc_torso` + `lyr_torso` (`snd_fleshLayerVolume` 0,7); extremidades
  `bullet_large_flesh_limb_cls_npc` (IW8 no tiene blt_imp_flesh de extremidades). Los `bullet_large_flesh_*` quedan de respaldo.
- Importación: `Scripts/import_mw19_audio_hitmarkers.py` (IW8 primero, IW9 solo si falta).

## 2026-12-09: hitmarker rehecho contra el video de referencia

Medido cuadro a cuadro en `Videos/2026-12-09 01-00-02.mp4` (MWII, 1080p, 60 fps):

- **Forma:** 4 trazos diagonales en huso (puntas finas). Al golpe el hueco tiene ~25 px de radio y el trazo ~16-17 px de largo, con ~3 px de ancho máximo.
- **Ciclo:**
  - aparece al 100 % en el cuadro 0;
  - se queda grande 4 cuadros (~67 ms), o 5 (~83 ms) en la baja;
  - se contrae en ~55 ms a un hueco de ~8 px mientras baja a ~55 % de opacidad;
  - queda chico y tenue hasta ~0,42 s (la baja ~0,6 s);
  - cada impacto lo reinicia.
- **Color de baja:** el núcleo rojo del video da ~#F53E24. Se usa #E62222, como se pidió. Con el render verificado, sale exacto, con el borde oscuro de 1 px.

| CVar | Valor |
|---|---|
| `cg_hitmarkerGapStart` / `GapEnd` | 25 / 8 px |
| `cg_hitmarkerLen` | 16 |
| `cg_hitmarkerThick` | 3 |
| `cg_hitmarkerExpandMs` / `ExpandPx` | 30 / 1,5 (micro-expansión) |
| `cg_hitmarkerHoldMs` / `KillHoldMs` | 67 / 83 |
| `cg_hitmarkerContractMs` | 55 |
| `cg_hitmarkerDimAlpha` | 0,55 |
| `cg_hitmarkerTime` / `HeadTime` / `KillTime` | 0,42 / 0,48 / 0,6 |
| `cg_hitmarkerKillPulse` / `KillPulseMs` | 1,25 / 60 (pulso del trazo) |
| `cg_hitmarkerHeadCore` | 0,4 (núcleo claro sobre el eje; 0 = cruz ámbar lisa) |

Cabeza (2026-12-09): ya no hay chevrón exterior (`cg_hitmarkerHeadAngle` se sacó). Es la misma cruz a 45° en ámbar #FFB330 con un trazo fino #FFF2D0 sobre el mismo eje. Baja por la cabeza: cruz roja #E62222 con núcleo ámbar.

**Audio:**

- Volúmenes: `snd_hitMarkerVolume` 1, `snd_hitMarkerHeadVolume` 0,8 y `snd_hitMarkerKillVolume` 0,85.
- Prioridad de voz 4.
- Duck del bus del arma: `snd_hitMarkerDuck` 0,3 (-3 dB), `snd_hitMarkerDuckHoldMs` 30 y `snd_hitMarkerDuckReleaseMs` 120.
- Los WAV vienen normalizados a 0 dBFS, pero el tiro pasa sumado y comprimido por su bus.

## 2026-12-09: brazos TP en ADS y cambio de arma

**Temblor de manos en ADS.** El idle vm_ del Kastov (`vm_p04_ar_akilo_idle`, que también es la base en ADS) dura 3 cuadros (0,067 s). En bucle saltaba entre poses que difieren ~0,5° a 15 Hz: antebrazos 9,4° / 9,1° y 13,3° / 12,8° alternando. Los bucles base de menos de `cg_tpVMShortLoopHold` 0,25 s quedan fijos en el cuadro 0. Medido después: 9,0° / 12,7° fijos.

**Bajar / subir el arma** (`cg_tpVMRaiseClips` 2): clips TP en la mitad de arriba (desde j_spineupper), encima del viewmodel, con su peso restado al del viewmodel.

- Bajar: `sdr_mp_lower_2_chest_ar_mike4`; queda en el último cuadro hasta que entra subir (tope 1 s).
- Subir: `sdr_mp_raise_first_stand_ar_akilo47` / `iw9_mp_ar_mike4_raise_first_stand`, sin fundido desde la pose baja.
- `cg_tpSwitchMatchFP` 1: se aceleran al largo del raise / drop de primera persona (x2,16 / x1,88 / x0,86).
- 1 = clips vm_ (muñeca quebrada en TP), 0 = sin animación.

## 2026-12-09 (2): daño por distancia y ragdoll con peso

**Daño por distancia — auditoría.** La cadena de unidades está bien: `GetBracketDamageAtDistance` divide cm/100,
los tramos de los DA están en metros reales y el mapa importado ya convirtió pulgadas ×2,54. Los DA coinciden con
el panel de MW (Kastov 34/27/25 a 0/41/53 m, cabeza ×1,47; M4 34/31/26 a 0/40/58 m, cabeza ×1,206).
La incoherencia era la **referencia de distancia**: el daño usaba el recorrido de la bala desde la boca/mira
(en ADS ~70 cm delante del ojo) y el dummy mostraba la distancia desde el centro del actor tirador → cerca del borde
de un tramo no coincidían (medido: 44,1 m en el daño contra 44,9 m en el dummy). Ahora ambos usan ojo→impacto en línea recta
(`cg_damageDistFromEye 1`) y `cg_damageLog 1` imprime
`[DMG] actor: bala X m | tramo i/N (desde A hasta B m): base D | hueso (Zona) xM = daño`. Verificado: [DMG] 34,79 m /
[DUMMY] 34,8 m → tramo 1, 34 × 1,059 = 36; 19,71 m cabeza → 50.

**Ragdoll con peso (`MW19Ragdoll.cpp`, capa en tiempo de ejecución, sin tocar los Physics Assets).**
- `cg_ragdollGravityScale 1,6` (solo a cuerpos en el aire), `cg_ragdollMassScale 1,25`, CCD activado.
- Tono muscular: drive SLERP de orientación hacia la pose con que murió, modo aceleración,
  `cg_ragdollMuscleStiff 140 → cg_ragdollMuscleStiffEnd 25` en `cg_ragdollMuscleDecay 1,2` s (curva en S), damping 12 → 6.
- Material físico propio: restitución 0 (Min), fricción 1,1 (Max).
- Al apoyarse cada cuerpo: damping lineal 1,2 / angular 2,5; rebote cortado al 20 % solo en el primer cuadro de contacto.
- Rescate: cápsula > 3 cm dentro del piso → velocidad justa para salir (el tono podía sostener un pie enterrado).
- El hueco al piso se mide por cápsula, con el piso bajo cada una (el AABB incluye formas de solo impacto y un cordón
  bajo la pierna se leía como penetración de 17 cm).
- Resultado (`cg_ragdollLog 1`): sin capa vmax a 1,75 s = 13-29 cm/s (sigue moviéndose); con capa 2-9 cm/s quieto
  desde ~1,25 s, hueco -0,1 a -0,5 cm, rebote 0.

## Muertes en todas las posturas (2026-12-27)
- Contextos (`EMW19DeathContext`): normal, deslizándose y trepando. Aire, agachado, cuerpo a tierra y corriendo salen de la postura.
- Deslizándose pasa a ragdoll a los 0,22 s con la inercia del slide; trepando a los 0,10 s y se despega de la pared.
- Medido en el jugador: parado, agachado, cuerpo a tierra (3 direcciones), en el aire, slide (inercia 570 cm/s) y mantle. Todos quedan quietos antes de los 3,3 s (0-5 cm/s) y apoyados (hueco -0,3 a -0,7 cm).
- Los cadáveres no chocan entre sí (`ECC_PhysicsBody`): muriendo encima de otro cuerpo, el nuevo salía despedido.
- `cg_deathMatrix` recorre las posturas con maniquíes. En el campo de tiro hay uno de cada.
- Prueba del slide: `sprint+crouch@0.8 1.05` y después `exec=cg_killSelf~torso~180`. Mantle: `cg_spawnMantleBox~120~100`, `walk_forward+jump@0.1 0.45`, `cg_killSelf`.

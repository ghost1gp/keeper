# Cuerpo en tercera persona, daño por zonas y luz del viewmodel

## Cuerpo TP (`UMW19BodyAnimInstance`)
- AnimInstance nativa en C++ (sin AnimGraph). El personaje la asigna en `BeginPlay`; `cg_tpBodyAnim 0` vuelve al `AnimClass` del BP. `ABP_Body` queda sin uso (apuntaba al esqueleto de ghost y solo tenía un idle: por eso el cuerpo y su sombra estaban quietos).
- Los clips se hornean por frame y se mapean por nombre de hueso, así que sirven para cualquier agente de IW.
- Clips en `/Game/_main/placeholder/anim/tp`, importados sobre el esqueleto de white_dummy con `cg_importWeaponAnims` + `cg_importKeepGun 1` (anima `j_gun` y `tag_origin`).
- Fuente: `D:\Unreal Assets\xanims - 24.08.24 - MWIII SP MP S5R (LATEST)\xanims`. Las `iw9_mp_*` sirven para FP y TP.
- Prioridad de búsqueda por acción: `wm_` → `iw9_mp_` → iw8 (`sdr_mp_` / `mp_`) → iw9 genérico de la M4 → `vm_` (solo dedos). En IW los `wm_` son props (ascensor, C4), no el cuerpo con arma.
- Locomoción: `iw9_mp_strafe_walk/run` en 8 direcciones y `iw9_mp_strafe_sprint_ar`. La velocidad de reproducción sale del avance de `tag_origin`, que después se quita de la pose.
- ADS: aditivo `iw9_mp_addoff_ar_mike4_ads`. Pitch repartido en columna, cuello y cabeza (`cg_tpPitchSign`, `cg_tpPitchScale`).
- Acciones: recarga normal y vacía, inspect, subir y bajar arma, disparo. Disparar o apuntar corta el inspect.
- **Formato:** `iw9_mp_stand_fire_*` y `iw9_mp_addoff_*` son ADITIVOS aunque el `.seanim` diga "rel". Se importan con `cg_importRaw 1`. Cada tiro arranca una capa nueva y las anteriores se apagan en 0,1 s.
- Red: `FMW19TPAnimState` (acción, número de secuencia, contador de tiros, ADS, sprint). El dueño lo manda por RPC no confiable cuando cambia y lo reenvía cada 0,5 s. El servidor lo replica con `COND_SkipOwner`.
- Log: `cg_tpAnimLog 1` → `[TPANIM]`.

## Daño por zonas
- Canal `Bullet` = `ECC_GameTraceChannel1` (`Config/DefaultEngine.ini`). Pawn, Trigger, InvisibleWall, OverlapAll y los demás perfiles de trigger lo ignoran. La cápsula lo ignora; el mesh lo bloquea con su Physics Asset.
- `FireTraceChannel` del BP tiene que ser Bullet (el personaje avisa en el log si no lo es).
- `cg_addHitBodies <mesh>` agrega esfera en `j_head`, cápsula en `j_neck` y tobillos, y deja todos los cuerpos como simple-as-complex.
- `BoneToHitZone` mapea los huesos IW (se ignora `_le`/`_ri` y `j_proc_`). Multiplicadores: los del panel de cada Data Asset. No tocar los defaults del struct.
- Prueba: `cg_spawnDummy [cm]` pone un red_dummy (log `[DUMMY]` / `[HIT]`, texto en pantalla, se reinicia solo). Kastov: cabeza 50, torso superior 36, resto 34; cae en 3 tiros.

## Luz del viewmodel
- UE 5.5 no tiene `WorldSpaceRepresentation` ni exclusión de sombra por receptor.
- El viewmodel va solo en el canal de luz 1, con un sol propio que copia al del mapa y se apaga a la sombra. El cuerpo sigue en el canal 0, así que proyecta sombra en el mundo y sale en reflejos, pero no sombrea el arma.
- Luces locales y fogonazo: canales 0+1.
- `cg_vmLightChannel 0` desactiva el sistema. `cg_vmSunShadowDistance` regula la distancia de sombra.
- Límite: una luz local que proyecte sombra sí puede dejar la del cuerpo sobre el viewmodel.

## Gotcha del commandlet
Reimportar sobre un `.uasset` que ya existe crashea ("partially loaded"): borrar el asset antes.

# Caras y vida al estar quieto

## Cara (`UMW19FaceMeshComponent`)

- La cabeza copia los huesos del cuerpo (como un Leader Pose) y anima los suyos, unos 125 (párpados, pestañas, ojos, mandíbula, labios), con los
  clips `iw9_mp_facial_*` de IW. Escucha `OnBoneTransformsFinalized` del cuerpo: también anda en ragdoll.
- Ocho estados (`EMW19Mood`): quieto, apuntar, disparar, recargar, correr, dolor, enojo y muerte. Los elige `AMW19Character::UpdateMood`
  (MW19CharacterIdle.cpp) con el estado de tercera persona replicado, así que cada máquina ve lo mismo. La cara de la muerte la pone `HandleDeath`.
- Los clips que no pestañean llevan un pestañeo encima (cuadros 22 a 35 de `iw9_mp_facial_idle_1`) cada 2,2 a 5,5 s; el 15 % son dobles.
- En el menú, la actuación de la cara está dentro del clip del operador: `SetPerformance` usa el clip del mismo nombre en `anim/face`.
- Los maniquíes del campo de tiro no animan la cara.
- Consola: `cg_face 0|1`, `cg_faceDistance <cm>` (3000), `cg_faceMood -1..7`, `cg_headLog 1`, `cg_opClip <clip>` (menú).
- Importar: `Scripts/face/import_face_anims.py`. Sin suavizado (`cg_importSmooth 0`): un pestañeo dura 2 a 4 cuadros.

## Cuerpo parado (`UMW19BodyAnimInstance::UpdateIdleLife`)

Los `sdr_mp_stand_idle01` a `04` de MW19 empiezan y terminan en la pose quieta que ya se usaba (`iw9_mp_stand_idle_pose`).

| Clip | Dura | Qué hace | Cuándo |
|---|---|---|---|
| 04 | 3,5 s | respira | siempre, en bucle; cada jugador en otro punto |
| 02 | 5,1 s | mira a los costados (cabeza 36°) | 30 % de los turnos |
| 03 | 5,0 s | cambia el peso de pierna | 28 % |
| 01 | 33 s | se acomoda, mira dos veces | 12 % |

- Turnos de 7 s sacados de la hora del servidor y el número de jugador: el gesto es el mismo en todas las máquinas. Los porcentajes y el turno son
  estimados. Hace falta estar 2,5 s de pie, sin moverse, apuntar, disparar, girar ni hacer otra cosa; cualquier acción lo corta en 0,2 s.
- El propio jugador solo respira (su sombra y sus piernas no miran para los costados). Los maniquíes quedan quietos.
- Los brazos y el arma siguen el 60 % del vaivén del pecho, hasta 4° (`cg_tpIdleGunSway`); apuntando, nada: el cañón marca la mira.
- `cg_tpIdleLife 0|1|2` (2 = seguido, también el propio, con log `[IDLE]`).

## Manos en primera persona (`AMW19Character::UpdateFidget`)

- Clips `vm_p01_ar_mike4_fidget_{small,large}_{01..03}` y sus versiones `_ads` (en esas solo se mueven los dedos: la mira no se corre). Se guardan en el
  juego de animaciones del arma: `Fidgets`, `FidgetsLarge`, `FidgetsADS`.
- `UMW19ArmsMeshComponent::AddFidget` suma, hueso por hueso, lo que el clip se aparta de su primer cuadro a la pose ya terminada. Por eso los de la M4
  sirven para la Kastov.
- Primer gesto a los 5 a 9 s quieto y después cada 7 a 14 s; apuntando, 3 a 6 s y 4 a 8 s; uno de cada cuatro es grande (tiempos estimados). Se corta en
  0,1 s con cualquier acción.
- Sonidos `wfoly_ar_fidget_{large,small}` en el cuadro de cada nota del clip, volumen 0,35 (estimado).
- La MP5 no lleva: IW no trae gestos ni sonidos de subfusil. Cuchillo y puños, tampoco.
- `cg_fidget 0|1|2|3` (en las pruebas automáticas hace falta 2; 3 = todos en orden, con log `[FIDGET]`).

Importar cuerpo, manos y sonidos: `Scripts/face/import_idle_life.py` (commandlet con `-AllowCommandletAudio`).

## Costo

Armistice con 12 jugadores, 1080p: la animación del hilo de juego pasa de 3,55 y 3,66 ms (todo apagado) a 3,54 y 3,87 ms (todo prendido).

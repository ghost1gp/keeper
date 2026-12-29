# Cuerpo a cuerpo: culatazo, puños y cuchillo (2026-12-27)

Código: `MW19Melee.h` (datos), `MW19CharacterMelee.cpp` (todo el golpe), envión en `MW19MovementNet.cpp`. Datos: `Melee` de cada `DA_Weapon_*`.

## Controles
E, Mouse 5 o R3: golpe con lo que haya en la mano. 3 o cruceta derecha: cuchillo. 4 o cruceta abajo: puños. Todo se cambia en Opciones (`OPTIONS.md`). Con cuchillo o puños, clic izquierdo pega y clic derecho hace el ataque alterno
(en el cuchillo, la puñalada). La rueda vuelve a la última arma de fuego. Con una ranura de arma vacía, cambiar da los puños.

## De dónde sale cada número

| Arma | Daño | Alcance parado / agachado / cuerpo a tierra | Entre golpes | Pega a los | Fuente |
|---|---|---|---|---|---|
| Cuchillo | 150 | 1,27 / 1,22 / 0,91 m | 0,8 s (alterno 1,1) | 0,25 s | tabla de sym.gg y ficha de Ghost |
| Culatazo | 50 | 1,27 / 1,22 / 0,91 m | AR15 0,90, MP5 0,97, Kastov 1,00 s | 0,233 s | tiempos: marcas de los clips de IW; **daño y alcance estimados** |
| Puños | 50 | 1,27 / 1,22 / 0,91 m | 0,6 s | 0,233 s | tiempos: clips; **daño estimado** |

Movimiento del cuchillo (y de los puños, que no tienen ficha): 5,16 m/s, sprint 6,216, sprint táctico 7,46 durante 3,5 s, costado x0,70, atrás x0,77,
sacar 600 ms, guardar 533 ms, pegar saliendo del sprint 120 ms (táctico 180).

## Cómo pega
1. Al apretar se busca a quién: la línea de la mira con 24 cm de ancho contra el cuerpo (cápsula de 20 cm), sin pared en el medio.
2. Clip según lo que va a pasar: falla, conecta o mata. Los puños alternan izquierda y derecha.
3. Envión: si hay alguien a menos de 1,27 m se cierra el hueco hasta 58 cm justo cuando llega el golpe. Va dentro de la predicción de movimiento.
4. En `HitTime` se vuelve a medir y recién ahí hay daño. Entra al torso, como `MOD_MELEE` en MW19.
5. Al que lo recibe la vista le salta 14° para arriba y 10° al costado (`meleestagger`, `damage.gsc`).

El golpe corta la recarga y el ADS; mientras dura no se esprinta. Apretar de nuevo antes de que termine deja uno en espera.

## Red
El golpe se decide en la máquina del que pega y el servidor lo revisa (`Server_MeleeHit`): ritmo ≥ 60 % del tiempo entre golpes, distancia ≤ alcance + 1,5 m y
sin pared. Los demás lo ven por `TPAnimState.ActionVariant` (variante en los 4 bits de abajo, resultado en los de arriba) con los clips de cuerpo de IW.

## Assets
- `Scripts/melee/melee_stage.py` → `melee_import.py` → `setup_melee.py`: clips, sonidos, modelos y data assets.
- El reposo de puños y cuchillo lleva `vm_fists_zero_additive` en la segunda capa: en los estados de locomoción del ABP una capa vacía suma la pose de
  referencia entera y las manos se van de la pantalla.
- Clips de puños: en primera persona los impares son la mano izquierda; en tercera, los pares. La variante (desde 0) coincide en los dos.

## Pruebas
- `cg_melee [alt]`, `cg_meleeDebug 1` (línea del golpe y `[MELEE]` en el log), `cg_meleeCam` (multiplica a `cg_clipCam`, 0,62: cuánto del giro de `tag_camera` se ve, como en MW19), `cg_meleeTurn`, `snd_meleeVolume`.
- `cg_autoTest`: `melee`, `melee_alt`, `slot3`, `slot4`, `melee@0.3`. En red: `signal=<nombre>` y `waitsignal=<nombre>` sincronizan las dos instancias.

FOV de cadera de cuchillo y puños: `HipViewmodelFOV` 85 (antes 70), así entran las dos manos. Esprintando asoman de a una y un instante por
paso; es lo que hace el clip de MWIII y no hay video de referencia para compararlo.

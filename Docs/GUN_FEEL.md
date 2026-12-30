# Sensación de disparo (gun feel): resortes por arma

Todo lo procedural del disparo sale de `FWeaponFeelStats` (`Source/keeper/Public/WeaponStats.h`), un campo `Feel`
del Data Asset del arma (`UWeaponReceiverDataAsset`, categoría *Sensacion*). El patrón de recoil por bala de IW
(curvas, rampa, postura, recuperación, compensación) sigue en `FWeaponRecoilStats`: no se duplica acá.

Los valores por defecto son los calibrados con la M4 contra el video de MW19 (2026-11-28/29). La M4 los usa tal
cual; el Kastov también, salvo `KickBackADS` y `ADSKickBackMaxCm`, que tiene propios en su Data Asset. Para un arma
nueva se arranca de uno de los presets de abajo y se calibra con el método de "Cómo calibrar un arma nueva contra
MW19".

## Campos y variable de consola equivalente

Cada campo tiene una variable de consola. Si vale -1 (por defecto) manda el stat del arma; si vale otra cosa, la
variable pisa el stat para todas las armas (para probar en vivo).

| Campo | Variable | M4 / AR (default) | Qué hace |
|---|---|---|---|
| AimKickSpread | cg_kickSpread | 1,1 | Fracción del intervalo entre tiros en que se reparte el kick de la mira (0 = resorte viejo) |
| AimKickPunch | cg_kickPunch | 0,35 | Golpe al inicio de cada tramo (0 parejo, 1 seco) |
| AimKickSpring | cg_kickSpring | 0,8 | Rigidez del resorte del kick (omega = valor / KickSmoothingMs). Solo cuenta con AimKickSpread 0 y en el giro del flinch |
| AimKickSpringJitter | cg_kickSpringJitter | 0,12 | Variación al azar del ritmo de cada tiro (±12 %, tope 0,5): la ráfaga deja de verse mecánica |
| AimKickMinTimeSec | cg_kickMinTime | 0,06 s | Duración mínima del tramo de un tiro (pesa con cadencias altas) |
| ADSSightSagPerShotDeg / MaxDeg | cg_adsSightSagPerShot / cg_adsSightSagMax | 0,02° / 0,21° | ADS: cuánto baja la mira por tiro y tope (M4 ~10 px a 1080p). El límite cg_adsFrontPostMaxPx (10 px) va arriba de todo |
| ADSSightSagReturnSec | cg_adsSightSagReturn | 0,15 s | ADS: constante de tiempo de la vuelta al centro al soltar (en ráfaga 1,5 s fijo) |
| ViewmodelPosFreqHz / Damping | cg_vmPosFreq / cg_vmPosDamping | 7 Hz / 0,72 | Resorte de posición del arma en cadera |
| ViewmodelPosFreqHzADS / DampingADS | cg_vmPosFreqADS / cg_vmPosDampingADS | 2,2 Hz / 1,0 | Resorte de posición en ADS (se mezcla con el de cadera por el alpha del ADS; 0 = usar el de cadera). Ver "Retroceso hacia el ojo en ADS" |
| ViewmodelRotFreqHz / Damping | cg_gunKickFreq / cg_gunKickDamping | 9 Hz / 0,75 | Resorte de rotación del arma |
| ADSStiffnessMultiplier | (solo stat) | 1 | Multiplica las frecuencias en ADS (culata apoyada); la de posición solo si ViewmodelPosFreqHzADS = 0 |
| KickBackHip | cg_vmKickBack | 1,2 cm | Cadera: impulso de velocidad hacia el hombro (el pico real es ~0,45 x el valor) |
| KickBackADS | cg_vmKickBackADS | M4 4,7 / Kastov 2,45 cm | ADS: golpe seco hacia el ojo, en cm de desplazamiento real del primer tiro |
| ADSKickBackMaxCm | cg_vmKickBackADSMax | M4 5,6 / Kastov 2,7 cm | ADS: tope suave de cuánto se acerca el arma al ojo (lineal hasta el 75 %) |
| KickUp | cg_vmKickUp | 0,12 cm | Salto hacia arriba |
| KickRotHip / KickRotADS | cg_gunKickHip / cg_gunKickADS | 1,4° / 0,8° | Pitch arriba + yaw de la tabla de dispersión de la ráfaga |
| KickRollHip / KickRollADSScale | cg_vmKickRoll | 1,2° / x0,3 | Roll al azar |
| CameraKickPitch / Yaw | cg_shotShakePitch / Yaw | 0,35° / 0,45° | Golpe de cámara por tiro (MW19 ADS medido ~0,3 / ~0,45) |
| CameraKickFreqHz / Damping / HipScale | cg_shotShake* | 11 Hz / 0,85 / 1 | Resorte del golpe de cámara |
| CameraRollIntensity / Max / FreqHz | cg_camTurnRoll* | 0,0025 / 0,8° / 2,5 Hz | Roll de cámara por inercia de giro |
| SwayFreqHz / SwayDamping | cg_swaySpringFreq / Damping | 3,5 Hz / 0,55 | Atraso del arma al girar (peso) y overshoot al frenar |
| BreathDeg / BreathADSScale / BreathRate | cg_vmBreath* | 0,25° / 0,25 / 0,25 Hz | Respiración + Perlin + latido |
| ElbowCompression | cg_elbowCompression | 4 | Corrimiento del codo izquierdo por cm de compresión |
| FlinchViewmodelScale | cg_flinchViewmodel | 1 | Sacudida del arma al recibir daño |
| FireAnimADSLock | cg_adsFireLockScale | 0,35 | En ADS, cuánto del movimiento de la mira que trae la animación de disparo se cancela (de costado y en altura) |
| FireAnimADSDepthLock | cg_adsFireDepthLock | 1 | Lo mismo en profundidad: con 1 la distancia mira-ojo la maneja solo KickBackADS |

## Recuperación (en `FWeaponRecoilStats`, no en `Feel`)

La vuelta de la mira la calcula el componente de arma con las stats de recoil, así que estos dos campos viven en
`Stats.Recoil` (categoría *Recoil|Recuperacion*). No se mezclan al cambiar de arma y los presets no los tocan.

| Campo | Variable | M4 / Kastov (default) | Qué hace |
|---|---|---|---|
| RecoverRampSec | cg_recoilRecoverRamp | 0,07 s | Arranque suave de la vuelta hasta la velocidad del recoil control |
| RecoverTauSec | cg_recoilRecoverTau | 0,11 s | Cola exponencial al llegar al punto de partida (más alto = llega más suave) |

## Flinch (en `FWeaponRecoilStats`)

Al recibir daño la mira gira `clamp(daño x bg_viewKickScale, bg_viewKickMin, bg_viewKickMax) x FlinchWeaponScale x
(1 - FlinchResistance)` y vuelve sola con la recuperación del recoil. El arma además recibe un impulso en sus resortes
(`FlinchViewmodelScale` del feel, proporcional al daño crudo).

| Campo | Variable | Valor | Qué es |
|---|---|---|---|
| FlinchWeaponScale | cg_flinchWeaponScale | 0,05 (rifles) | Escala del tipo de arma de los GSC de MW19: pistola 0,25, DMR 0,2, k98 0,08, tirador 0,85 |
| FlinchResistance | (solo stat) | Kastov 0,7 / M4 0,77 | Del panel: "flinch recibido 0,3x" = 0,7 |

Con 34 de daño: Kastov 0,102°, M4 0,078° (medido con `cg_testFlinch 34` y `log LogKeeper Verbose`, línea `[FLINCH]`).

`cg_feelBlendTime` (0,25 s): constante de tiempo con la que los parámetros pasan a los del arma nueva al cambiar.

## Presets de referencia

Se prueban sin tocar assets con `cg_feelPreset smg|ar|sniper|off`. No hay SMG ni tirador en el proyecto todavía: son
puntos de partida, no calibrados contra video.

| Campo | SMG liviano | AR (M4, calibrado) | Tirador / precisión |
|---|---|---|---|
| ViewmodelPosFreqHz / Damping | 9 / 0,72 | 7 / 0,72 | 5 / 0,8 |
| ViewmodelRotFreqHz / Damping | 11 / 0,75 | 9 / 0,75 | 6 / 0,8 |
| KickBackHip / ADS (cm) | 0,8 / 3 | 1,2 / 4,7 | 3 / 5 |
| ViewmodelPosFreqHzADS | 3 | 2,2 | 1,8 |
| KickUp (cm) | 0,12 | 0,12 | 0,4 |
| KickRotHip / ADS (°) | 1,1 / 0,6 | 1,4 / 0,8 | 4 / 2,5 |
| KickRollHip (°) | 1,6 | 1,2 | 2 |
| CameraKickPitch / Yaw (°) | 0,25 / 0,4 | 0,35 / 0,45 | 1,2 / 0,3 |
| CameraKickFreqHz / Damping | 11 / 0,85 | 11 / 0,85 | 7 / 0,9 |
| SwayFreqHz / Damping | 4,5 / 0,6 | 3,5 / 0,55 | 2,5 / 0,5 |
| BreathDeg / ADSScale | 0,2 / 0,25 | 0,25 / 0,25 | 0,35 / 0,5 |
| AimKickSpread / Punch | 1,1 / 0,25 | 1,1 / 0,35 | 0,5 / 0,7 |
| ADSStiffnessMultiplier | 1 | 1 | 1,2 |
| FireAnimADSLock | 0,35 | 0,35 | 0 |
| AimKickSpring / Jitter / MinTimeSec | 0,8 / 0,12 / 0,06 | 0,8 / 0,12 / 0,06 | 0,5 / 0,06 / 0,1 |
| ADSSightSag PerShot / Max (°) / Return (s) | 0,02 / 0,21 / 0,15 | 0,02 / 0,21 / 0,15 | 0,08 / 0,35 / 0,25 |

## Qué pasa en cada tiro

1. `FireShot` del componente de arma calcula el kick de la mira por bala (patrón de IW). El Character lo guarda como
   un tramo y lo reparte en `AimKickSpread` x intervalo entre tiros (`StepShotKicks`, en el Tick). Los tramos se
   solapan, así que en ráfaga la mira sube en cada cuadro.
2. `AddGunKickImpulse` inyecta velocidad a los resortes del viewmodel: posición (atrás, arriba) y rotación (pitch, yaw
   de una tabla de dispersión armada al empezar la ráfaga, roll). Los impulsos se suman en cualquier punto del ciclo
   del resorte: la ráfaga se acumula sola y la variación bala a bala sale de ahí. La excepción es el eje hacia el ojo
   en ADS: ahí el tiro mueve la posición directamente (ver la sección siguiente).
3. El componente de cámara recibe su propio impulso (golpe de cámara) en otro resorte, con otra frecuencia.
4. La animación de disparo de IW se sigue reproduciendo entera: cerrojo, cargador, dedos y el golpe corto inicial.

## Retroceso hacia el ojo en ADS

### Qué se ve en MW19

En ADS el arma entera se acerca al ojo con cada tiro: el alza (la pieza de la mira más cercana al ojo) se agranda
mucho y el guión (lejos) casi no cambia. Medido en el video `2026-11-28 01-50-59.mp4`:

| | M4 | Kastov |
|---|---|---|
| Alza en reposo → primer tiro | 62 → 92 px (x1,48) en un solo cuadro | 110 → 128 px (x1,16) en un solo cuadro |
| Alza durante la ráfaga | 84-100 px (x1,35-1,61) | 115-128 px (x1,05-1,16) |
| Intervalo entre tiros | 75 ms (800 RPM) | 108 ms (~555 RPM) |
| Rebote al volver | No se ve | No se ve |

El golpe tarda menos de un cuadro en llegar y bastante más en volver. Un resorte que recibe un impulso de velocidad
no puede hacer las dos cosas (su pico llega a `1/omega` = 70 ms con 2,2 Hz), así que en ADS el tiro **mueve la
posición** y el resorte solo hace la vuelta.

### La lógica (`AMW19Character::AddGunKickImpulse` y `ApplyGunKick`)

Por tiro, con `a` = alpha del ADS (0 cadera, 1 ADS) y `X` = desplazamiento del arma hacia el ojo en cm (positivo):

```
Cadera:  velocidad += KickBackHip x (1 - a) x azar(0,85..1,15) x omega      (impulso, como antes)
ADS:     X = Tope( X + KickBackADS x a x azar , ADSKickBackMaxCm x a )         (golpe seco)
         la velocidad que iba hacia el ojo se anula (el golpe ya la absorbió)

Tope(D, M) = D                                      si D <= 0,75 M
           = 0,75 M + 0,25 M x (1 - e^-(D - 0,75 M) / (0,25 M))   si no   (nunca pasa de M)
```

Entre tiros, el resorte masa-amortiguador devuelve `X` a 0 con:

```
omega = 2 pi x mezcla(ViewmodelPosFreqHz, ViewmodelPosFreqHzADS, a)
zeta  = mezcla(ViewmodelPosDamping, ViewmodelPosDampingADS, a)
```

Con `zeta = 1` (críticamente amortiguado), partiendo de `X0` sin velocidad: `X(t) = X0 x (1 + omega t) x e^(-omega t)`.
Sin rebote: la mira nunca pasa del punto de reposo.

Además, en cada cuadro hay un **tope duro**: `X` no pasa de `ADSKickBackMaxCm` en ADS (x3 en cadera, para no cortar el
golpe de cadera). Así un impulso de otro lado (flinch, `AddViewmodelImpulse`) tampoco mete la óptica en la cámara.
La animación de disparo en ADS no mueve la profundidad (`FireAnimADSDepthLock` = 1): si no, su cola empuja el arma
después de soltar el gatillo. El codo toma solo un 10 % de `X` en ADS (en cadera, el 100 % x `ElbowCompression`).

**Equivalencia con `VectorSpringInterp`** (masa 1): `Stiffness = (2 pi f)²` y `CriticalDampingFactor = zeta`.
2,2 Hz son 191 de rigidez; los 7 Hz de cadera, 1934.

### Por qué se mide el tamaño del alza

El tamaño en pantalla es inversamente proporcional a la distancia al ojo. Si el alza está a `d` cm del ojo en reposo y
se ve `r` veces más grande, el arma se acercó:

```
Desplazamiento = d x (1 - 1/r)
```

Sale igual con cualquier FOV o resolución, porque `r` es una relación. Para comprobar que es una traslación (no un
giro ni un zoom), el guión, a `d_f` cm, tiene que crecer `d_f / (d_f - Desplazamiento)`: en la M4 da x1,09, y se mide
~x1,1. `d` se lee en keeper: `cg_autoTest ads+sight` escribe `[SIGHT] profundidad guion=… alza=…` (alza con
`ADSRearSightBone` del Data Asset, o `tag_align_gun`). M4: alza 14,59 cm, guión 57,34.

**`d` tiene que ser la distancia de la pieza que se midió, no la del hueso.** En la M4 el anillo del alza está en
`tag_align_gun`. En el Kastov no: `tag_align_gun` queda sobre la tapa del cajón (a 5,49 cm del ojo con la calibración
final) y la cara del alza, que es lo que se mide en el video, está a ~17,7 cm. Si la pieza no tiene hueso, su distancia
se saca midiéndola en dos estados con distinta `ADSViewmodelDepthCm` (paso 0).

## Cómo calibrar un arma nueva contra MW19

Hace falta un video de MW19 con el arma en ADS, quieta, disparando una ráfaga larga sobre un fondo claro.

**Antes de todo: el agarre de la mano izquierda.** Correr `Scripts/anim/learn_grip.ps1 -Asset <DA del arma> -Slot <n>`.
Mide dónde pone la animación de IW la muñeca izquierda respecto de `j_gun` y lo escribe en el Data Asset
(`bHasLeftHandGrip`, `LeftHandGripLocation`, `LeftHandGripRotation`). `MW19ArmsMeshComponent` pega la mano ahí al final de
cada cuadro, después de todo el ABP, así la mano no se despega ni flota (M4 en sprint: de 6,5 a 0,01 cm). No usar el tag
de IK del arma: queda a 5-7,5 cm de donde IW pone la mano. Una pieza con otro agarre (grip vertical) lleva el suyo en su
Data Asset (`bOverridesLeftHandGrip`) y tiene prioridad. Verificar con `Scripts/anim/hand_glue_check.ps1 -Weapon <arma>`:
fuera de recarga/inspect la muñeca no se tiene que correr más de ~0,5 cm de su agarre.

**0. Igualar primero las miras en reposo** (`ADSViewmodelFOV` y `ADSViewmodelDepthCm` del Data Asset). Si no se ven
del mismo tamaño en reposo, ningún golpe se va a ver igual. En pantalla, el ancho de una pieza es
`ancho real / (distancia x tan(FOV/2))`. El FOV escala todas las piezas igual; acercar la mira agranda mucho más el alza
(cerca) que el guión (lejos). Por eso, con dos piezas se despejan las dos perillas:

1. Captura de keeper en ADS quieto a 1920x1080 (`cg_autoTest ads+shot+sight`) y un cuadro del video a 1920, sin
   disparar. Medir en los dos el ancho del alza (`A`) y del guión o su aro (`G`), en recortes x4.
2. Con `kA = A_keeper / A_video` y `kG = G_keeper / G_video`, y las distancias actuales `dA` y `dG`, el corrimiento
   `D` sale de `((dA + D) / dA) / ((dG + D) / dG) = kA / kG`, y el FOV de `tan(FOV'/2) = tan(FOV/2) x kG x dG / (dG + D)`.
3. Aplicar, volver a medir y repetir hasta quedar a ±3 % (1 px en el guión ya es un 3 %). Si `dA` no se conoce
   (pieza sin hueso), dos mediciones con distinto `D` la dan: `A1 / A2 = (dA2 / dA1) x (tan2 / tan1)`.

| | M4 | Kastov |
|---|---|---|
| `ADSViewmodelFOV` / `ADSViewmodelDepthCm` | 56 / 4,7 | 75 / -7,77 (antes 42 / 0) |
| Alza / guión en reposo (video / keeper, px a 1920) | — (calibrado antes) | 137,5 / 135,5 y 32,5 / 31,8 |

`Scripts/kastov_ads_view_1129.py` tiene las cuentas y las iteraciones del Kastov.

**1. Medir en el video.** Sacar fotogramas a 60 fps de la ráfaga y medir el ancho del alza en recortes a tamaño real
(anillo de la M4, bloque del alza de la Kastov, carcasa de la óptica en un arma con mira):

- `S0`: en reposo, antes del primer tiro.
- `S1`: en el cuadro del primer tiro.
- `Smax` y `Smin`: el más grande y el más chico durante la ráfaga, ya estable (después de 3-4 tiros).
- `T`: tiempo entre tiros (60 / RPM).
- Si el alza queda más chica que `S0` después de soltar, hay rebote (zeta menor que 1).

**2. Leer `d` en keeper** con `cg_autoTest ads+sight` (línea `[SIGHT]`, valor `alza`), o la distancia de la pieza
medida si no es ese hueso (paso 0).

**3. Calcular los stats:**

| Stat | Fórmula | M4 | Kastov |
|---|---|---|---|
| `KickBackADS` | `d x (1 - S0/S1)` | 14,59 x (1 - 1/1,48) = **4,7** | 17,7 x (1 - 1/1,16) = **2,45** |
| Desplazamiento pico en ráfaga `Dp` | `d x (1 - S0/Smax)` | 5,53 | 2,44 |
| Desplazamiento valle en ráfaga `Dv` | `d x (1 - S0/Smin)` | 3,78 | 0,8-1,5 |
| `ADSKickBackMaxCm` | el mayor entre `Dp` y `KickBackADS / 0,9` | **5,6** | **2,7** |
| `ViewmodelPosFreqHzADS` | despejar `u` en `(1 + u) e^-u = Dv / Dp`; `f = u / (2 pi T)` | 2,4 | 2,6 |
| `ViewmodelPosDampingADS` | 1 si no hay rebote; si lo hay, bajar hasta igualarlo | **1,0** | **1,0** |

Tabla para despejar `u`:

| `Dv / Dp` | 0,3 | 0,4 | 0,5 | 0,6 | 0,7 | 0,8 |
|---|---|---|---|---|---|---|
| `u` | 2,44 | 2,02 | 1,68 | 1,39 | 1,10 | 0,82 |

La frecuencia sale aproximada: no cuenta el tope suave ni el azar de ±15 %. Las dos armas dan 2,4-2,6 Hz por fórmula,
y 2,2 Hz es lo que mejor iguala la ráfaga ya simulada en el juego (paso 4). Parece ser el mismo resorte para todos los
rifles de MW19, así que para un arma nueva conviene arrancar con 2,2 Hz y cambiar solo `KickBackADS` y el tope.

**4. Verificar en keeper**, siempre contra el video:

```
cg_autoTest idle 6, cg_autoTest ads+sight 1.5, cg_autoTest ads+fire+sight 1.0, cg_autoTest ads+sight 1.0
```

De la columna `alza` del log: `r = alza_reposo / alza` en cada cuadro. El primer tiro y el rango de la ráfaga
tienen que dar las mismas `r` que el video. Resultado actual:

| | Primer tiro (video / keeper) | Ráfaga (video / keeper) |
|---|---|---|
| M4 | x1,48 / x1,51 | x1,35-1,61 / x1,28-1,59 |
| Kastov | x1,16 / x1,15 | x1,05-1,16 / x1,08-1,16 |

Para probar valores sin recompilar ni tocar el asset, usar `cg_vmKickBackADS`, `cg_vmKickBackADSMax` y
`cg_vmPosFreqADS` (pisan el stat de todas las armas mientras valgan algo distinto de -1). Cuando coinciden, se
escriben en el Data Asset con un script como `Scripts/kastov_ads_view_1129.py`.

**Cuidados:**

- El arma de prueba tiene que tener la cadencia del video, porque el valle depende de `T`. La M4 (800 RPM) y la
  Kastov (~555 RPM) dan rangos de ráfaga distintos con los mismos stats.
- No medir la vuelta al final de un cargador: el arma cambia a la pose de cargador vacío y el tamaño del alza miente.
- `d` es del arma de keeper, no de MW19: si un arma tiene otra distancia de ADS (`ADSViewmodelDepthCm`), hay que
  volver a leerla. El desplazamiento en cm cambia, pero lo que se ve (`r`) es lo que se iguala.

### Sway caminando en ADS (8 direcciones)

Referencia: `M4-Kastov-ADS-Sway-8dir.mp4`. En MW19, apuntando y caminando, la mira se corre en contra del paso
(caminando a la derecha la mira va a la izquierda) y sube un poco; la M4 se corre ~11 px y la Kastov ~3 px.

| Campo (`Feel`, "Caminar ADS") | Consola | Qué hace | M4 | Kastov |
|---|---|---|---|---|
| `ADSStrideSideScale` | `cg_adsStrideSide` | Escala el stride lateral (gun_offset/view_offset) en ADS | 0,77 | 0,33 |
| `ADSStrideForwardScale` | `cg_adsStrideForward` | Escala el stride adelante/atrás en ADS | −0,1 | 0 |
| `ADSStrideUpDeg` | `cg_adsStrideUp` | Grados de cabeceo hacia arriba a la velocidad máxima de ADS | 0,11 | 0,07 |

Con la consola en 999 se usa el Data Asset. Para calibrar, `Scripts/video/sway_calib.ps1 -Weapon m4|kastov [-Side x -Fwd y -Up z]`
corre las 8 direcciones y las compara con la tabla del video (corrimiento medio y oscilación p10–p90, en px a 1080p).
Error medio por dirección: la M4 bajó de ~9 a 1,8 px; la Kastov quedó en 2,2 px. En la Kastov quedan dos cosas: un
corrimiento común de ~2 px a la izquierda, que probablemente viene del punto de medición (está 36 px debajo del
centro y se mueve con el balanceo), y una oscilación vertical un poco fuerte (3–3,8 px contra 1,5–3). En la batería
esto es la suite `sway_ads`, con las métricas `sight_*`.

### Desfase de miras caminando en ADS (alza contra poste)

Mismo video (`M4-Kastov-ADS-Sway-8dir.mp4`), con el poste y el anillo trasero seguidos por separado
(`Scripts/video/sight_gap_video.awk`; en keeper `Scripts/video/sight_gap_keeper.ps1`, que usa el punto `rear2` de
`[POSELOG]`: el poste corrido `cg_testRearDist` cm hacia atrás por el eje del arma). En la M4 de MW19 el poste casi no se
mueve (±2 px, oscila 1–7) y es el anillo el que se corre (~15 px de costado) y se balancea alrededor del poste (17–20 px en x,
12–15 en y). keeper movía alza y poste juntos (desfase ~0): el poste se iba ±8 px.

El arreglo usa el límite del poste que ya existía (el viewmodel gira alrededor del alza para que el poste no pase de N px),
ahora por arma: `Feel.ADSFrontPostMaxPx` (`cg_adsFrontPostMaxPx`, -1 = el del arma). **Los dos quedaron en 10 px** (2026-12-01):
con 2 px en la M4 el límite frenaba también el sway quieto y el del caminar y el ADS se sentía plano (error medio de `sway_calib`
2,97 px M4 / 1,41 Kastov con 10). La prueba de la M4 con 2 px (anillo-poste -15,2 de costado, video -14,9) quedó descartada. Kastov 10: su poste ya se mueve
poco (±3) y con 2 perdía el balanceo calibrado. Disparando, el límite vuelve a `cg_adsFrontPostMaxPxFire` (10 px) para no
frenar el despegue del poste por el hundimiento, y se cierra en 0,4 s después del último tiro.

### Sway quieto en ADS

Referencia: `kastov-m4-sway-ads.mp4`, apuntando quieto sin tocar el mouse (Kastov 4–27 s, M4 35–59 s). Se siguió el
fondo (dónde mira la cámara) y la mira (dónde está el arma en pantalla) cuadro a cuadro (`Scripts/video/sway_fit.awk`,
`sway_reg.awk`):

- **La vista** dibuja una figura repetible: período horizontal ~4,7 s y vertical ~2,9 s (relación 1,6, no el 8 de 1:2).
  Kastov ±8,8 px horizontal y ±4,6 px vertical, M4 rango 13,5 x 9,3 px. → `r_scope_relief_sway_freq_x/y` 0,85 / 1,38
  (antes 1,3 / 1,1), `cg_idleSwayYRatio` 0,6 (antes 0,5 fijo) e `IdleADSSwayDegPerSec` por arma (Kastov 0,51, M4 0,40).
- **La mira** repite la vista invertida, más chica y atrasada: Kastov −0,31 × vista con 0,4 s de atraso (r −0,98),
  M4 −0,46 × vista sin atraso. → el arma gira en contra de la deriva filtrada: `IdleSwayGunLagSec` (filtro),
  `IdleSwayGunLagScale` / `IdleSwayGunLagScaleY` (fracción). Kastov 0,45 s / 0,36 / 0,52; M4 0,1 s / 0,34 / 0,16.
  Ojo: la escala se ve más grande en la mira que en el fondo porque el arma se dibuja con otro FOV; se calibra midiendo.
- **Sin respiración del arma en ADS** (`BreathADSScale` 0): en el video la mira se explica entera por la deriva.
- **Caminando** el sway quieto baja a 0,25 (`bg_weaponmotion_idle_max_move_factor`, MW dice 1): con 1 la oscilación de la
  Kastov caminando en ADS quedaba en 7 / 4,7 px contra 5,5 / 2,2 del video.

Resultado (video → keeper): Kastov mira −0,31 / 0,40 s → −0,29 / 0,38 s en x y −0,38 → −0,35 en y; M4 −0,46 → −0,46 y
−0,21 → −0,21. Para medir: `Scripts/video/idle_calib.ps1 -Weapon kastov|m4 [-Extra "cvar valor;..."]` (escribe
`[SIGHTLOG]` con `cg_testSightLog 1`). En la batería: pasos `k_quieto` / `m_quieto` de la suite `sway_ads`.

Con la respiración fuera de ADS el reposo de la M4 quedó centrado (antes 2,8 px a la derecha por la respiración), y en
el sway caminando aparece un corrimiento común de ~2 px contra el video. Viene de en qué momento del sway quieto se tomó
el reposo en el video, no del stride: `sway_calib.ps1` ahora da también el error sin ese corrimiento (M4 1,5 px,
Kastov 0,9 px).

### Cruz de cadera en movimiento (Kastov)

Referencia: `kastov-hip-spread-in-movmnt.mp4`. Se midió la cruz cuadro a cuadro (`[Cross2]` en `Scripts/video/ana.cs`:
ubica el punto central y mide del punto al borde interno de cada raya, px a 1080p):

| Estado | Video | keeper antes | keeper ahora |
|---|---|---|---|
| Quieto | 46 px | 52 | 46,0 |
| Caminando | ~100 px | 58 | 99,2 |
| Girando rápido, quieto | 47–48 px (girar no abre) | 52 | 46,0 |
| Arranque: 90 % de la apertura | ~0,2 s | — | ~0,33 s (sigue la aceleración) |
| Frenado: vuelve | ~0,25 s | — | ~0,2 s |
| Inspect y recarga | la cruz desaparece entera | solo en recarga | en los dos |

La cruz muestra `MinSpreadFraction` (0,4) × el máximo de la postura, proyectado con el FOV de cadera (90):
tan(0,4 × S) × 960 = px. Para la Kastov hace falta S = 6,86 quieto y 14,87 caminando; el panel dice 7,7 / 8,8 (caminando
abre mucho más de lo que dice el panel).

**Regla común a todas las armas** (pedido de Ghost: misma lógica, valores propios de cada una): el Data Asset guarda los
valores del panel de MW de cada arma y `ComputeTargetHipMaxDeg` los convierte con `cg_hipSpreadStandScale` 0,891
(`StandingDeg`, y todo lo que cae en el valor de pie) y `cg_hipSpreadMoveScale` 1,69 (`MovingDeg`, y el sprint sin valor
propio). La M4 tiene en el panel los mismos 7,7 / 8,8, así que da la misma cruz. Saltar, deslizarse, agacharse y
tumbarse no aparecen en el video: usan su valor del panel sin convertir.
El punto central se corre hasta ±20 px al girar rápido (la cruz sigue al arma); keeper no lo hace todavía.
Para medir: `Scripts/video/spread_calib.ps1 -Weapon kastov`; en la batería, suite `hip_spread` (métrica `spread_px`).

### Temblor tiro a tiro ("láser") y sway durante el disparo

Referencia: `2026-11-28 01-50-59.mp4` (M4 en ADS 25,25-27,55 s; AK en ADS 84,95-88,85 s). Ojo: ese video repite 1 de
cada 3 cuadros (~40 fps reales), así que se mide en ventanas de 50 ms.

- **Qué es**: en MW19 cada bala da un salto seco de la vista (~15-20 px a 1080p en un cuadro) con un rebote parcial al
  cuadro siguiente; de costado alterna. Se mide con `Scripts/video/shot_jitter.awk`: el movimiento de la vista por
  ventana de 50 ms, sin la tendencia lenta (media de 5 ventanas = subida + compensación con el mouse), RMS del resto.
- **MW19**: M4 28 / 14 px (costado / vertical), AK 17 / 15. Quieto en ADS: ~0-3.
- **keeper antes**: M4 1,2 / 1,7, Kastov 1,5 / 2,6 (el golpe se reparte suave entre tiros: 10-20 veces menos).
- **Ajuste**: golpe de cámara por tiro (visual, no mueve las balas), `Feel.CameraKick*`: M4 pitch 1,55 / yaw 5,0, Kastov
  1,45 / 3,0, los dos a 16 Hz con amortiguación 0,3 (`Scripts/shot_shake_1130.py`). keeper: M4 28,1 / 14,4, Kastov
  16,0 / 15,1. Medir en keeper: `Scripts/anim/burst_log.ps1 -Weapon m4` (ráfaga ADS con `[CAMLOG]`) y el mismo awk.
- **Sway durante el disparo**: el sway quieto y el arrastre por giro miraban la rotación de la vista, que incluye el
  retroceso: al disparar el juego creía que girabas y bajaba el sway a la mitad. Ahora solo cuenta el giro del jugador
  (`cg_swayPlayerTurnOnly 1`), así que el balanceo sigue de fondo durante la ráfaga, como en MW19.

### Qué falta medir con este mismo método

| Grupo | Qué medir en el video | Estado |
|---|---|---|
| Golpe y resorte de cadera (`KickBackHip`, `ViewmodelPosFreqHz/Damping`) | Seguimiento de una pieza del arma, cadera, sin mover el mouse | Pendiente: hace falta una toma disparando desde la cadera sin mover el mouse (en el video actual se mueve todo el tiempo) |
| Hundimiento de la mira en ráfaga ADS (`ADSSightSag*`) | Altura del guión respecto del centro | Medido con la M4 (~10 px a 1080p) |
| Golpe de cámara (`CameraKick*`) | Seguimiento del fondo cuadro a cuadro | Medido con la M4 en ADS (~0,3° / ~0,45°) |
| Kastov en cadera, otras armas | Lo mismo por arma | Pendiente |
| FOV del mundo en ADS de la Kastov (`ADSZoomFOV`) | Cuánto se agranda el fondo al apuntar, contra un objeto de tamaño conocido en la misma escena | Pendiente: solo se igualó el arma; en el video y en keeper las escenas son distintas |

## Orden de capas en cada cuadro (sin doble recoil)

No hay nodos nuevos en el AnimGraph ni Control Rig. Los resortes se aplican después de evaluar la animación, en el
tick `PostArmsAnimationUpdate` del Character, sobre la transformación del viewmodel (cuelga de la cámara). Equivale a
una capa aditiva después del slot del montage:

1. **ABP de brazos:** locomoción → acción (fire, reload… por MDA) → Two Bone IK (solo locomoción/ADS) → RefPoseConvert.
   El codo izquierdo se mueve escribiendo el JointTarget del IK de `j_wrist_le` (`UpdateLeftElbowLag`), con la
   compresión del retroceso sumada.
2. **`UpdateArmsADSAlignment`:** alinea `tag_weapon_focus` al centro en ADS. Cancela `FireAnimADSLock` del movimiento
   de la mira que trae la animación de disparo: atenúa el recoil visual sobre el receptor sin tocar la mecánica interna.
3. **`ApplySlideWeaponDelta`:** pose del slide.
4. **`ApplyGunKick`:** resortes del viewmodel y respiración, girando alrededor del fulcro. En cadera el fulcro es
   `j_shoulder_ri`; en ADS es `tag_weapon_focus`, así que el poste casi no se mueve y la retícula no pierde el ojo.
   Encima va el hundimiento de la mira en ráfaga ADS.
5. **`ApplyViewmodelInertia`:** suavizado de saltos de pose.
6. **Cámara (`UMW19CameraComponent::TickComponent`):** golpe de cámara por tiro y roll por giro.

El atraso del arma al girar (`UpdateWeaponSway`) corre en el Tick del Character, antes de la animación.

Todos los resortes son masa-amortiguador con subpasos de 4 ms y `DeltaTime` recortado a 0,033 s: dan lo mismo a 60 y a
144 fps, y no explotan en un enganche.

## Arma al saltar y aterrizar

Medido en `Call of Duty® 2026-11-27 00-07-40.mp4` (46,9-48,2 s, salto en el lugar; poste delantero contra el fondo,
480 px de ancho). MW19: al despegar el poste baja +44 px (pico a los 0,1 s), vuelve a cero a los 0,25 s, en el aire
queda arriba (-17 px) hasta tocar el piso, y al aterrizar baja +27 px (pico a los 0,17 s) y vuelve en ~0,35 s.

En MW19 el arma responde a la aceleración del cuerpo, no a la velocidad vertical. El modelo viejo (desfase proporcional
a la velocidad) dejaba el arma abajo casi toda la subida. Ahora (`cg_weaponZInertial 1`, `MW19WeaponMotion.cpp`) hay un
resorte vertical (1,5 Hz, amortiguación 0,38) con:

- un empujón hacia abajo al despegar (`cg_weaponJumpImpulse` 6,5 cm/s por m/s);
- un objetivo de +0,7 cm (arriba) en el aire (`cg_weaponZAirUp`);
- un golpe hacia abajo al aterrizar (`cg_weaponLandImpulse` 4).

Encima van las animaciones genéricas de MW19 `iw8_vm_default_jump` (0,4 s) y `iw8_vm_default_land` (0,77 s), que
solo mueven tag_ads (`MW19StanceAnimData.inl`, `UpdateStanceAnims`). El aterrizaje se escala con la velocidad de caída
(`cg_landAnimRefSpeed` 13 m/s, que da la mitad en un salto normal; entero hace un pico rápido que MW19 no muestra). En
ADS las dos se apagan (`cg_jumpAnimAds` 0).

Resultado: RMS del poste contra MW19 de 15,5 px (antes) a 5,1 px. Medir con `Scripts/anim/jump_log.ps1 -Tag x` y
comparar el paso `j1`: `gawk -v STEP=j1 -f Scripts/anim/jump_score.awk Scripts/anim/jump_mw19_ref.txt <log>` (tiempos de aire
alineados). `jump_fit.awk` ajusta el resorte offline contra la misma curva.
Queda: MW19 corre el arma ~14 px a la izquierda en el aire; keeper, solo ~10 px y vuelve antes.

## Slide

Medido en `Call of Duty® 2026-11-27 00-10-11.mp4`. **Ojo:** la pose con el arma acostada y el cañón a la izquierda
(4,3-5,0 s, 6,6-7,0 s) es el **sprint**, no el slide; antes se tomó como slide. El slide es el tramo con el arma hacia
adelante (5,6-6,5 s y 7,2-8,1 s, ~1 s cada uno): la cámara está ~0,45 m más baja (medido contra las barreras de
concreto, que en esos cuadros suben en pantalla respecto de los cuadros de pie). En 6,0 s (M4): alza ~(752, 885) y
guion ~(862, 650) a 1080p.

- Animaciones: `iw9_vm_gesture_slide_in/loop/out` y `_rhand` (MWII/MWIII, importadas con `cg_importRaw 1`). El
  `tag_weapon` del `_rhand` mueve todo el viewmodel (cm, ejes de `tag_torso`). La mano izquierda queda clavada al guardamanos
  (`cg_slideGestureLeft` 0): el brazo del clip la aleja 47-70 cm en la entrada y en el video no la suelta.
- Corrección fija encima del clip: `cg_slidePoseRot` "-1 2 -12" y `cg_slidePoseOffset` "0 -6.7 -0.5". keeper (M4):
  alza (781, 877), guion (863, 640).
- Disparo: desde la cadera recién a partir de `cg_slideFireTime` (1 s); apuntando no se bloquea. Al disparar el arma
  sale del gesto a la pose de cadera en `cg_slideFireExit` (0,15 s). El slide dura 1 s (`SlideDuration`), así que el
  primer tiro sale justo cuando termina.
- Corriendo y en el slide la cruz esconde las rayas y deja solo el punto.

Ciclo medido cuadro a cuadro (00-10-11 slide, 00-10-29 slide cancel):

| Fase | MW19 | keeper |
|---|---|---|
| Entrada (sprint -> arma adelante) | 0,1-0,17 s | ~0,25 s (`cg_slideInRate` 1,8; antes ~0,5 s) |
| Empieza a volver | 0,74-0,78 s | 0,75 s (`cg_slideOutStart`) |
| Salida normal | ~0,3 s | 0,3 s (`cg_slideOutTime`; antes 0,8 s) |
| Salida cancelada | 0,13-0,23 s | 0,17 s (`cg_slideCancelTime`) |
| Cámara baja | ~0,4 s, ojo a ~0,6 de la altura de pie | 0,4 s (`cg_slideDownTime`), 150 -> 100 cm |

Cancela: salto, sprint o apretar agacharse otra vez. El sprint ya es la pose acostada
de MW19 (ver "Sprint: orden de las capas", al final). Con `cg_slideInDip` < 1 se ve la
culata cruzar la cámara por esa misma razón.

## Lo que queda global a propósito

Estas variables no van al Data Asset porque no dependen del arma (o son interruptores de prueba):

| Variable | Valor | Por qué es global |
|---|---|---|
| bg_viewKickScale / Min / Max | 0,2 / 5 / 90 | Base del flinch del motor IW, igual para todas las armas (lo del arma es `FlinchWeaponScale`) |
| bg_recoil_viewkick_scale / gunkick_scale | 1 | Dvars globales de MW que escalan todo el recoil |
| cg_adsFrontPostMaxPx | 10 px | Límite de pantalla del poste en ADS (lo que ve el jugador), no una propiedad del arma |
| cg_adsFireFromSight | 1 | Regla del juego: en ADS la bala sale del poste |
| cg_feelBlendTime | 0,25 s | Cuánto tarda la mezcla al cambiar de arma, igual para todas |
| cg_recoilShakeRoll | 0,12 | Micro-roll de cámara por tiro, chico y común |
| cg_vmPivotADSFocus / cg_vmBreath | 1 | Interruptores de prueba (fulcro en el poste, respiración encendida) |
| cg_fireLog, cg_kickSpread=0 | — | Herramientas de medición y modo viejo |

## Diferencias con la especificación original

- La especificación pedía que la cámara fuera más blanda que el arma, en relación 2:1. Acá el golpe de cámara es más
  rígido (11 Hz contra 7-9 Hz), porque así lo mide el video de MW19: la vista salta en el cuadro del tiro y vuelve rápido.
- No se usó `VectorSpringInterp` de Blueprint: los resortes están en C++ con la misma física, por arma.
- La retícula flotante de holo/reflex queda para cuando haya ópticas montadas. Los tags `tag_holo` y `tag_reflex`
  existen en los receivers.
- Solo hay IK de la mano izquierda en el ABP. El brazo derecho sigue al fulcro del hombro.

## Recoil y golpe de cámara más suaves, Kastov patea más que la M4 (2026-12-01)

Pedido de Ghost: la M4 pateaba mucho más que la Kastov (debía ser al revés), y el recoil y el golpe de cámara eran demasiado.
Medido con `Scripts/video/fire_recoil_log.ps1` (`cg_fireLog 1`, ráfaga de 1,5 s, recoil de la mira por tiro, grados):

| | M4 antes | M4 ahora | Kastov antes | Kastov ahora |
|---|---|---|---|---|
| Cadera, \|v\| medio por tiro | 1,10 (1.er tiro 2,37) | 0,70 (1.er tiro 1,04) | 1,07 | 0,99 |
| ADS, \|v\| medio por tiro | 0,245 | 0,146 | 0,39 | 0,35 |

Cambios (script `Scripts/recoil_soften_1201.py`; todo es `Feel` salvo la primera fila, que es `Stats.Recoil`):

| Campo | M4 antes -> ahora | Kastov antes -> ahora |
|---|---|---|
| `AimKickScale` / `StartingKickPercent` | 0,848 / 2,3 -> 0,57 / 1,5 | 0,598 / 1,0 -> 0,54 / 1,0 |
| `AimKickPunch` | 0,35 -> 0,2 | 0,35 -> 0,2 |
| `KickBackHip` / `KickUp` | 1,2 / 0,12 -> 0,8 / 0,08 | 1,2 / 0,12 -> 1,1 / 0,11 |
| `KickBackADS` / `ADSKickBackMaxCm` | 4,7 / 5,6 -> 1,7 / 2,1 | 2,45 / 2,7 (igual) |
| `KickRotHip` / `KickRotADS` / `KickRollHip` | 1,4 / 0,8 / 1,2 -> 0,95 / 0,5 / 0,8 | 1,4 / 0,8 / 1,2 -> 1,3 / 0,75 / 1,0 |
| `CameraKickPitch` / `Yaw` (x recoil del tiro) | 1,8 / 4,86 -> 1,2 / 3,4 | 1,8 / 3,06 -> 1,5 / 3,0 |
| `CameraKickHipScale` / `FreqHz` / `Damping` | 1 / 13 / 0,6 -> 0,5 / 11 / 0,75 | igual que la M4 |

El crecimiento del alza de la M4 con el primer tiro en ADS ya no sigue el video (x1,48): ahora ~x1,13 (`KickBackADS` 1,7 sobre
14,59 cm); la Kastov queda en x1,16. Dispersión de cadera del panel -50 % en las dos (`StandingDeg` 7,7 -> 3,85, `MovingDeg`
8,8 -> 4,4, `JumpingDeg` 13 -> 6,5, `SlidingDeg` 10 -> 5).

## Recarga en ADS

Referencia: `Saved/ref/2026-12-02 03-11-31.mp4` (Kastov 26,8-30 s, M4 57,6-59,6 s). En MW19 se puede recargar apuntando:
la vista sigue en ADS, la mira queda centrada y se ve el fondo del cajón en el medio mientras la mano izquierda cambia el
cargador fuera de cuadro.

- `cg_reloadADS 1` (0 = como antes: la recarga saca el ADS). Recargando apuntando, los brazos usan el clip
  `<recarga>_ads` de IW (y `<recarga_empty>_ads` en vacío); se busca por nombre en la misma carpeta que el de cadera, así
  sirve para cualquier arma nueva que importe esos clips (el del arma, `weapon/<mismo nombre>`, va solo).
- Apuntar o soltar a mitad de la recarga no la corta: pasa a la otra variante en el mismo punto de avance, con el mismo
  tiempo total y una mezcla inercial de 0,2 s (`cg_actionInertia`).
- Las capas PoseL/PoseR de la recarga de cadera no se aplican sobre el clip `_ads` (`cg_reloadADSLayers 0`); el alineado
  de ADS sigue al clip como siempre (si se congela, el arma se va a la derecha y no se parece al video).
- Capturas: `Scripts/anim/ads_reload_shots.ps1 -Weapon kastov|m4`.
- Distancia al ojo (`ReloadADSDepthLock`, `cg_reloadADSDepth`, 0,7): el clip `_ads` aleja el arma ~15 cm y parecía un FOV trabado.
  0 = clip entero, 1 = distancia normal del ADS (el cajón de la Kastov tapa la mira). 0,7 iguala el tamaño del video.
- Inclinación (`ReloadADSSightLock`, `cg_reloadADSSightLock`, 0,5): cuánto se endereza el giro del clip `_ads`. Con 0 el cajón de
  la Kastov tapaba la mira al entrar el cargador (~1,4-1,9 s); con 1 no se ve el fondo del cajón como en el video. La causa
  era que `ApplyADSSightLock` tomaba la pose de la recarga como referencia del ADS quieto; ahora la ignora. El M4
  (`bADSAlignRearToFront`) sigue siempre a 1.
- El foco fijo del disparo (`FireAnimADSDepthLock`) ya no toma como referencia una pose de recarga o de cadera: usa la del
  ADS quieto del arma (se mide sola; valores iniciales en `[Keeper.ADSFocusRef]` de `Config/DefaultGame.ini`).

### Pulido cuadro por cuadro (2026-12-07)

Medido con `cg_testCamLog 1` → línea `[RELADS]` por cuadro (poste/alza/cargador/muñeca en px, giro del arma, profundidad,
pesos y acción). Prueba: `ads 1.2;ads+fire 0.5;ads 0.5;ads+reload+name=rn 4.5;...;ads+fire+name=ef 4.6;ads+name=re 3.5`.

| Kastov | antes normal | ahora normal | antes vacía | ahora vacía |
|---|---|---|---|---|
| roll máx. (°/s) | 355 (salto de 2,5° en 1 cuadro al empezar) | 32 | 147 (14° → 1°) | 41 |
| profundidad al terminar (cm/s) | 72 (3 cm en 0,12 s) | 31 | 54 | 17 |
| alza respecto del poste (px/s) | 177 | 74 | 172 | 70-84 |
| alza − poste mínimo (px; idle ≈ +8) | −3,1 (tapa el pie del poste) | +4,9 | −2,9 | +3,5 |

- **Roll filtrado** (`ReloadADSRollScale` 0,7, `ReloadADSRollSmooth` 0,12 s; `cg_reloadADSRollScale`/`cg_reloadADSRollSmooth`):
  el roll del arma pasa por un resorte crítico y queda el 70 % del giro respecto del de antes de recargar. Gira alrededor del
  eje de la vista por el guión: la mira delantera no se mueve.
- **Salida de 0,4 s** (`cg_reloadADSBlendOut`): al terminar el clip el ABP volvía a la rama del ADS con la mezcla corta de su
  nodo. Ahora se pide una mezcla inercial de 0,4 s en el Dead Blending, **un cuadro después** (en el mismo cuadro gana la más
  corta). Mientras dura, el peso de profundidad sigue en 1 (`ReloadADSHoldTimer`); si no, el arma se alejaba 0,8 cm antes de volver.
- `ReloadADSTiltWeight` entra en 0,3 s (antes 0,15) y sale en 0,15 s.
- Kastov `ReloadADSSightLock` 0,5 → **0,75**: con 0,5 el alza subía por encima del poste en 0,9-1,7 s (normal) y 0,4-0,6 s (vacía).
  Con 0,75 el poste se ve entero toda la secuencia y se sigue viendo el fondo del cajón. La M4 no cambia.

## Juego de la mano derecha / culata

`Play*` en `FWeaponFeelStats` (`cg_play*`, escala general `cg_gunPlay`, 0 = apagado). Capa visual al final de
`ApplyGunKick`: retroceso, cabeceo y roll con resorte propio (6,5 Hz / 0,45). El punto fijo es la boca en cadera y el poste
de la mira en ADS, y el retroceso va por la línea ojo-punto fijo: ese punto no se mueve en pantalla ni cambia la bala.
Usa su propio generador al azar. En ADS el movimiento al caminar va solo en roll para no despegar alza y guión.
Retroceso por tiro: `PlayBackHip` 1,2 cm (antes 0,9) y `PlayBackADS` 0,6 cm (antes 0,35).

**Parte delantera** (`PlayFront*`, `cg_playFront*`, 2026-12-03): segunda capa con el punto fijo atrás (`j_gun` en cadera, el
alza en ADS), para que el guardamanos, el poste y la boca no queden clavados. Golpe al azar por tiro (8 Hz / 0,35, no se
acumula en ráfaga) más una deriva lenta que en ADS se apaga al caminar. La mano izquierda va pegada al arma (el IK final es
relativo a `j_gun`), así que la acompaña. La bala sigue al poste. Default 0 (M4 igual); Kastov 0,6 / 0,3 por tiro y 0,5 / 0,3
de deriva, cadera / ADS (`Scripts/kastov_ads_zoom_front_1203.py`). Poste en ráfaga ADS: rango 3 -> 12 px a 1080p.

## Correcciones del 2026-12-03

- **Zoom ADS de la Kastov**: `ADSZoomFOV` 71,4 -> 63,5.
- **Doble disparo**: `FireShot` arrastraba al tiro siguiente todo el tiempo de más desde el anterior; con clics cada 100-200 ms
  la segunda bala salía 16 ms después. Ahora arrastra como mucho un cuadro. Además `Input_Fire` exige el gatillo apretado.
- **Canteo en ADS**: `cg_adsCantDeg` 1,65 -> 0 (pedido de Ghost; 1,65 era lo medido en MW19).
- **Sonidos de recarga en ADS**: los cues van con el nombre del clip de cadera; `<clip>_ads` ahora los comparte.

## Techo vertical en ráfaga de cadera (primer tiro aparte)

El primer tiro usa `HipWristRiseStackMax` (muñeca) y `HipRiseStackMax` (giro del brazo + Z) enteros. Desde el segundo, el
techo baja con exp(-0,5 n) hasta `HipWristBurstRiseMax` (`cg_hipWristBurstMax`) y `HipRiseBurstMax`
(`cg_hipRiseBurstMax`); la muñeca con rodilla suave. El default (1,15 / 0,6) no hace nada y es el del M4; la Kastov lleva
0,4 / 0,15 en su Data Asset (`Scripts/kastov_hip_burst_1202.py`). Los resortes de vuelta no cambian.

Kastov, pantalla de 360 px (reposo ~221, centro 180): boca sostenida 198 -> 210. Aporte a la subida antes del cambio: clip de
disparo de IW ~11 px, giro del brazo ~9 px, muñeca ~4 px. El clip no se tocó (`cg_fireClipWeightPerDegHip`).

## Golpe de cámara por tiro (2026-12-02)

`CameraKickHipPitchScale` 1,18 (`cg_shotShakeHipPitch`, nuevo, solo hacia arriba en cadera), `CameraKickADSPitchScale`
0,8 -> 0,95 y `CameraKickADSRollScale` 0,35 -> 0,45. El yaw al azar y las frecuencias no cambian (ADS ~4 Hz; cadera
9 rad/s = ~1,4 Hz).

## FOV del viewmodel en ADS y fuego sostenido en cadera (video 2026-12-02 03-11-31)

- **FOV vm ADS** (tan(F'/2) = tan(F/2) x tamaño keeper / tamaño video): Kastov alza 88/68 px -> 90 grados; M4 anillo 67/50 px -> 71 grados. Cadera sigue en 70. Script: `Scripts/ads_vm_fov_1202.py`. Tras el cambio la mira coincide en posicion y tamaño con el video (los `sight_y` ADS de los tests bajan ~9 px a proposito).
- **Cadera, fuego sostenido**: en el video el arma llega al tope hacia el hombro y se queda fija, solo rotan camara/arma. Antes el clip de disparo se rebobinaba en cada tiro (oscilacion +-8 px, periodo 0,1 s). Ahora `cg_fireHoldTime` (0,3 s): el clip avanza hasta ese segundo y se queda mientras lleguen tiros (<0,18 s entre ellos); al soltar sigue y vuelve suave (~0,3 s). `0` = comportamiento anterior. ADS no cambia.
- Herramientas: `Scripts/video/chain_track.ps1`, `scale_track.ps1`, `Scripts/anim/hip_burst_seq.ps1`, `ads_enter_seq.ps1`, `ads_settled.ps1`.
- **Empuje hacia el hombro ligado al recoil** (video 2026-12-02): el clip de recoil de IW (capa Pose L de Fire/ADSFire) iba con peso fijo 0,3, por eso en cadera solo se movia el cañon. Ahora el peso = kick de camara del tiro (grados, `FireShot`: stats del panel x rampa x postura) x `cg_fireClipWeightPerDegHip` (1,0) / `...ADS` (0,86), suavizado a 12/s. Muñeca en cadera, 1 s de fuego sostenido: Kastov 9,53 -> 7,51 cm (-2,0 cm hacia el hombro), M4 15,81 -> 14,96 (-0,8 cm). El tope del clip (`cg_fireHoldTime`) se recorta para no entrar al fundido de salida (duracion - ActionBlendOutTime - 0,01).
- **Correccion del FOV de ADS (Kastov)**: el 90 salia de un solo rasgo (guion) y dejaba el arma trasera chica, sin el arco de la tapa del receiver. Con dos rasgos (guion = lejos, tapa/arco = cerca; el arco depende mucho de la profundidad porque el alza esta a ~5,5 cm del ojo) la Kastov queda FOV 78 / profundidad -3 cm (`Scripts/ads_vm_fov_1202b.py`). M4 sigue con 71 (salio del aro trasero, rasgo cercano: falta recalibrarla con el guion).
- **Cadera, pivote del sacudon** (`cg_hipWristPivotLeft`, 1): el viewmodel gira alrededor de la muñeca IZQUIERDA (la que sostiene el guardamanos y aguanta el retroceso); la derecha queda suelta y oscila. Antes giraba alrededor de la derecha y la izquierda cargaba todo el golpe.
- **Sway de ADS inmediato** (`cg_idleSwayDelay` 0): arranca apenas se apunta (sin ADS completo ni IdleSwayDelayMs), rampa de 0,1 s.
- **M4 vuelve a FOV 56** (`Scripts/ads_vm_fov_1202c.py`): con 71 el desfase alza/poste caminando en ADS (referencia `Call of Duty 2026-11-27 00-07-40.mp4`, suite sway_ads) bajaba ~25 %. Kastov con 78 / -3 queda dentro de tolerancia en `sight_osc`; `sight_y` +2,5 px.
- Espejo de codigo: https://github.com/ghost1gp/keeper (privado, solo codigo; `Scripts/sync_code_repo.ps1`, hook post-commit).
- Hook post-commit del espejo de codigo corre en primer plano.

## Segunda ronda del 2026-12-03

- **Zoom de ADS de la Kastov**: `ADSZoomFOV` 63,5 ya se aplicaba al equipar (FOV del mundo). Lo que Ghost ajustaba por consola
  era `cg_viewmodelFovADS` (tamaño del arma en ADS), que pisa `ADSViewmodelFOV` (78). Ahora los dos en 63,5
  (`Scripts/kastov_ads_vm_fov_1203.py`). La profundidad sigue en -3.
- **Desfase dinámico alza/poste**: `cg_adsSightLock` alineaba el alza con el poste en cada cuadro; caminando el desfase
  quedaba en 0,1-0,3 px (Kastov y M4). Ahora el bloqueo se afloja al caminar (`ADSSightLockMoving`, `cg_adsSightLockMove`;
  vuelve entero disparando o recargando) y al girar el arma se atrasa alrededor del poste con el resorte del sway
  (`ADSTurnGapDeg` por 100 grados/s y `ADSTurnGapMaxDeg`; `cg_adsTurnGap`, `cg_adsTurnGapMax`). El poste y la bala no se
  mueven. Sin canteo. Medido con `[POSELOG]` (alza - poste, px a 1080p), MW19 caminando 17-20 x / 12-15 y:
  Kastov 0,35 / 0,10 / 0,14 -> caminando 18,5 x 8,2, girando 6-8 px a 60 grados/s y 17,6 a 180;
  M4 0,75 / 0,05 / 0,075 -> caminando 18-29 x 9-11, girando 6,8 y 16,9 (`Scripts/ads_sight_gap_1203.py`).
- **Inspect**: el arma nunca se separa del `j_gun` de los brazos (`cg_gripLog`, desvío 0). Las capas procedurales
  (respiración, `Play*`, delantera) mecían todo el viewmodel 0,4-0,8 grados de media (hasta 2) sobre pivotes que el clip
  mueve: durante el inspect se apagan en 0,2 s y el sway de giro queda a la mitad (`cg_inspectProcOff`). Las mallas del
  arma (receiver, cargador) se evalúan después de sincronizar su clip con los brazos (`cg_weaponTickAfterArms`): el
  temblor del cargador contra la mano bajó 10-14 %. Los saltos de muñeca contra el arma que quedan son del clip.
- **Foley de la M4**: los tiempos eran los notetracks de `vm_p01_ar_mike4_*.seanim` (MWII), pero los .wav estaban
  asignados por orden de nombre. Con el cargador y el cerrojo medidos en el juego: inspect corrido un lugar (magout en 02,
  magin 03, magbump 04, charge 05, return 06, mvt2 07) y recarga con 02/03 cambiados (mvt1 / magout). La recarga en vacío
  ya coincidía. `Scripts/m4_foley_sync_1203.py`.

## Pulido del 2026-12-04

- **Juego de la delantera para todas las armas**: los defaults de `PlayFront*` (`WeaponStats.h`) pasan de 0 a
  0,75 / 0,36 grados por tiro (cadera / ADS) y 0,65 / 0,38 de deriva (plantilla para armas nuevas). M4 con los defaults;
  Kastov 0,85 / 0,42 / 0,7 / 0,42 (`Scripts/front_shoulder_1204.py`). Consola: `cg_playFront*`.
- **2026-12-07: delantera 7 % más firme solo en ADS** (x0,93 en `PlayFrontADS` y `PlayFrontSwayADS`; cadera igual). Defaults
  0,3348 / 0,3534 (M4 igual). Kastov 0,3906 / 0,3906.
- **Golpe al hombro**: desde `d89aff3` el retroceso en X de cadera (`KickBackHip`) usa el resorte lento de la vuelta de
  cadera (`HipRecoveryOmega` 6,5 rad/s, ~1 Hz) y además la rigidez baja durante la espera: llegaba al pico en ~150 ms y en
  ráfaga quedaba como un corrimiento fijo. Antes usaba el resorte de posición (7 Hz). En vez de tocar ese techo de
  cadera (calibrado), hay un golpe aparte: `ShoulderKickHip/ADS` (cm), `ShoulderKickFreqHz` 12, `ShoulderKickDamping`
  0,55 (`cg_shoulderKick*`), por la línea ojo -> boca (cadera) u ojo -> poste (ADS), así el punto de mira no se corre.
  Cada tiro reemplaza la velocidad (no se acumula). M4 1,3 / 0,65, Kastov 1,6 / 0,8. Medido con `fire_recoil_log.ps1`
  (`vkx`/`sk` en `[FIRELOG]`): Kastov cadera -1,25 cm extra en el cuadro del tiro y de vuelta en ~50 ms, ADS -0,62; el
  recoil por tiro queda idéntico (0,975 / 0,344 grados, misma semilla).
- **Sway caminando en ADS, 8 direcciones** (`M4-Kastov-ADS-Sway-8dir.mp4`, 30 cuadros/s, `[Sway]::Run` sobre el poste y
  el alza; keeper con `Scripts/video/sway8_keeper.ps1` + `sway8.awk`, px a 1080p):

  | | Video M4 | keeper M4 antes -> ahora | Video Kastov | keeper Kastov antes -> ahora |
  |---|---|---|---|---|
  | Período x / y (s) | 0,73-0,83 / 0,37-0,40 | sin período / 0,77 -> 0,77 / 0,38 | 0,77-0,83 / 0,40 | sin período / 1,0 -> 0,80 / 0,40 |
  | Poste osc x / y | 17,5-23,6 / 8-9,4 | 5-13 / 4-5,5 -> 14-22 / 8,4-10 | 5-6,5 / 3-3,8 | 6-10 / 3-4,7 -> 6,4-7,2 / 3-3,3 |
  | Desfase alza-poste osc x / y | 12-19 / 9-14 | 21-31 / 9-12 -> 9-25 / 4,5-9 | 4,1-4,6 / 1,2 | 2,1-3,2 / 1,0-1,4 -> 3,3 / 1,5 |

  - El ritmo del bob estaba atado a la velocidad de ADS: la mitad que en MW19. Nuevo `ADSBobRateScale` (`cg_adsBobRate`):
    M4 2, Kastov 2,5 (camina más lento en ADS). `ADSBobAmpScale` (`cg_adsBobAmp`): M4 2, Kastov 1.
  - El desfase de más de la M4 no venía del bloqueo sino del tope del poste (`ADSFrontPostMaxPx` 10): al llegar al tope el
    arma gira alrededor del alza. Con bloqueo entero y tope 40 el desfase era 0,2 px. M4: tope 14 y `ADSSightLockMoving` 0,94.
  - La Kastov tiene el alza pegada al poste: en MW19 el desfase es ~4 px, no los 17-20 de la M4 que se usaron el 03.
    Medido con su alza real (`rear` de `[POSELOG]`, no `rear2`): `ADSSightLockMoving` 0 da 3,3 / 1,5.
  - Pendiente: el tramo "adelante" de `sway8_keeper.ps1` sale roto (cientos de px; algún cuadro proyecta el poste detrás
    de la cámara). Se usa "calent" (también adelante). `Scripts/sway8_calib_1204.py`.

## Martillazo en ADS (2026-12-02)

Ghost: "no se aprecia que retroceda el martillazo". `[SIGHTLOG]` ahora trae como ultima columna `VmKickPos.X` (cm, negativo =
hacia el ojo). Rafaga ADS de 2 s: Kastov max -2,67 cm, M4 -2,08 cm. Se subio `KickBackADS`/`ADSKickBackMaxCm`
(`Scripts/ads_hammer_1202.py`): Kastov 2,45/2,7 -> 2,9/3,3, M4 1,7/2,1 -> 2,8/3,4. Resultado: max -3,95 cm en las dos; el alza
crece x1,20 (Kastov, video x1,16) y x1,27 (M4, video x1,48, que se habia bajado a x1,15). Con 3,4/3,6 el pop de mano subia a 3,4
(umbral 1,5), por eso el valor intermedio. Efecto colateral: `sight_y` Kastov en rafaga ADS +5 px (arma mas cerca del ojo).

Pops de recarga (`m_mag.rel_pop` etc.): el salto de la muneca (4 cm en 3 cuadros, t~2,87 s) ocurre en `ReloadEmpty` cuando la mano
izquierda va al cargador; el baseline de `m_dry` ya tenia 4,78. No es el pivote (con `cg_hipWristPivotLeft 0` es igual): el paso
`m_mag` ahora llega a la recarga antes de acabar los 3 s, asi que mide el salto que antes no veia. No se toco.

## Sway global y FOV de la Kastov (2026-12-07)

- `cg_swayScale` (0,8): multiplicador final del sway de movimiento, del atraso al girar (rotación y roll que se aplican, no el
  estado del resorte), del sway de caminar en gun play y de la deriva idle en ADS. No toca `FWeaponFeelStats` ni los DA.
  No escala el empuje hacia adelante de `PlayFrontSway*` ni el retroceso.
- Kastov `ADSZoomFOV` vuelve a 71,4 (igual que la M4). El 63,5 queda solo en `ADSViewmodelFOV`.

## Bob sobre el jog y head bob (2026-12-08)

- El `jog_loop` de IW ya balancea el arma en sus huesos; el bob procedural (`UpdateWeaponBob`) se sumaba encima con su propia
  fase por distancia (un ciclo vertical cada ~0,5 s, el clip pisa cada ~0,3 s): doble balanceo fuera de paso. Ahora:
  - `cg_vmJogBobScale` (0,4): parte del bob procedural que queda en cadera mientras la locomoción del arma es Jog (de 0,39 /
    0,18" a 0,15 / 0,07"). ADS, agachado y sprint no cambian.
  - `cg_vmBobSync 1`: la fase del bob procedural sigue las pisadas del clip (la bajada cae en la pisada).
- Pisadas del clip (`AMW19Character::GetStepPhase`): el ABP reproduce los bucles con nodos MDA, no con reproductores de
  secuencia, así que no hay fase que leer. Se mide en vivo la altura de las muñecas en el espacio del componente de los brazos
  (sin el bob procedural, que mueve el componente): mínimos con histéresis de 0,1 cm = pisadas, período por promedio. Solo en
  el piso, en cadera y sin acciones. Medido: jog 0,29-0,30 s por paso, sprint ~0,26.
- **Head bob** (`cg_headBobScale` 1): bajada de 0,3 cm en cada pisada (`cg_headBobZ`), vaivén lateral de 0,12 cm (un lado por
  paso, `cg_headBobSide`), cabeceo de 0,1° (`cg_headBobPitch`) y roll de 0,15° (`cg_headBobRoll`), a velocidad de caminar.
  Sprint x1,4 (`cg_headBobSprintScale`), ADS x0,3, agachado x0,6, fundido de 0,15 s. Sin pisadas medidas usa la fase del bob
  procedural. Va directo a la cámara (sin el suavizado de la postura). `cg_headBobLog 1` = `[HEADBOB]`.
- El head bob viejo de la cámara (seno propio, `bEnableHeadBob` con `WalkBobAmplitude` 2 cm en el BP) queda apagado:
  `cg_headBobLegacy 1` lo vuelve a prender.

## Ataque del golpe e inspección (2026-12-08)

- `cg_kickAttackMs` (18): los impulsos de velocidad de cada tiro (punch de la mira, giro/posición/roll del viewmodel, muñeca de
  cadera) entraban enteros en el cuadro del disparo; ahora se reparten con smoothstep en ~2-3 cuadros (`ReleaseKickAttacks`).
  Mismo total, mismos resortes y tiempos (135 ms, 6,5 / 0,82 sin tocar). `cg_kickOrganic` (0,04): ruido suave por índice de
  tiro (Perlin, media 1) sobre la amplitud y la duración del ataque: tiros seguidos varían poco entre sí. Medido en ráfaga de
  cadera: total de kick de la mira 17,02° contra 17,06° antes; la velocidad de la mira en los primeros 20 ms sube en escalones
  de ~1,2 °/s por 10 ms (antes ~2,5).
- `cg_inspectPitchOff 1` / `cg_inspectPitchBlend` 0,15 s: durante Inspect se apagan con curva S las correcciones por pitch:
  hombro / codo / muñeca izquierda (UpdateLeftElbowLag), giro del arma hacia la mira (ApplyPitchAim) y pose del viewmodel por
  pitch (cg_viewmodelPitch*).

## Pulido del recoil: control activo, desfase por eje, cerrojo y asentamiento ADS (2026-12-08)

Sin tocar FWeaponFeelStats ni los tiempos base (cadera 135 ms, ω 6,5, ζ 0,82 en pitch). Todo con CVars para comparar en vivo.

- **Control activo** (`cg_counterRecoilDamp` 1, `cg_counterRecoilRef` 5 °/s, `cg_counterRecoilRelease` 0,25 s; MW19WeaponComponent):
  el tirón del mouse hacia abajo frena el reloj de la recuperación del pitch en proporción (entra en ~30 ms, suelta en 0,25 s).
  Se suma al descuento que ya existía (`KickOpposedInputScalar`). Medido con tirón de 1,5 °/s: la recuperación durante el
  tirón baja de 1,34° a 0,80° (ADS) y de 2,90° a 1,80° (cadera); el total recuperado es el mismo (3,01° / 5,70°).
- **Desfase por eje** (`cg_recoilAxisPhase` 1, `cg_recoilAxisLateral` 0,85, `cg_recoilAxisShoulder` 1,25): yaw y roll a 0,85x
  de frecuencia (~18 % más lentos) en PendingAimKick, recuperación de yaw, GunKick/VmKickRoll, roll de GunPlay y yaw/roll del
  golpe de cámara; el golpe axial al hombro a 1,25x. Los impulsos se escalan con la frecuencia: mismo pico. El pitch no cambia.
- **Cerrojo** (`cg_boltCycleKick` 0,11, `cg_boltCycleDelayMs` 47, `cg_boltCycleAttackMs` 10): solo en automático, réplica del 11 %
  de la amplitud del golpe visual del tiro (viewmodel por la cola de ataque, pitch/roll de cámara). Nunca la mira.
- **Asentamiento ADS desde sprint/slide** (`cg_adsSettleFromMove` 1, `cg_adsSettleTime` 0,2, `cg_adsSettleWindow` 0,3,
  `cg_adsSettleAt` 0,7, `cg_adsSettlePitch` 0,4°, `cg_adsSettleRoll` 0,5°, `cg_adsSettleDrop` 0,15 cm, log `cg_adsSettleLog`):
  oscilación amortiguada (ζ 0,3) solo del viewmodel, arranca con la transición de ADS al 70 %: baja 0,39° a ~45 ms, rebota
  0,15° y se apaga a ~220 ms. No toca la vista, el punto de impacto ni el disparo.
- **Medición** (semilla fija, 60 fps, todo apagado = código anterior): trepada idéntica (ADS 6,711°, pico 7,142°; cadera
  7,341°, pico 8,683°); recoil por tiro idéntico. Asentamiento del arma en cadera 0,533 s sin el cerrojo (igual que antes),
  0,550 s con él.

## 2026-12-09: movimiento en cadera (strafe y baile en ráfaga)

Es global, por CVar. No toca FWeaponFeelStats ni la recuperación de la mira (135 ms, ω 6,5, ζ 0,82). Con la misma semilla, la mira es idéntica cuadro a cuadro con `cg_hipDance` en 1 y en 0. Referencia: `Saved/ref/kastov-hip-spread-in-movmnt.mp4`.

**Strafe** (`cg_strafeMotion` 1):

- El roll de costado (PlayMoveRoll) vale x`cg_strafeRollHip` 1,6 en cadera y vuelve a 1 en ADS.
- Lo empuja la velocidad lateral filtrada (`cg_strafeVelTau` 0,07 s).
- Inercia lateral en un resorte subamortiguado (`cg_strafeLagFreq` 3,2 Hz, `cg_strafeLagDamping` 0,5): el arma se queda `cg_strafeLagCm` 0,45 cm atrás y la boca gira `cg_strafeLagYaw` 1,1° con pivote en la culata. Al cambiar A/D cruza al otro lado.
- Medido a 364 cm/s: roll ±2,0-2,4° (antes ±1,45°), inercia ±0,55 cm / ±1,34°.

**Baile en ráfaga** (`cg_hipDance` 1):

- Yaw por tiro de `cg_hipDanceYaw` 0,85° de pico, con pivote en la culata.
- Alterna de lado con probabilidad `cg_hipDanceAlternate` 0,7.
- El roll de muñeca sigue ese lado con probabilidad `cg_hipDanceRollCouple` 0,75.
- Usa el mismo resorte lateral del juego (PlayFreq x `cg_recoilAxisLateral`, PlayDamping) y se apaga en ADS. Medido: ±0,8° alternando.
- Los sorteos del juego mantienen su orden: el resto del golpe no cambia.

Para registrar: `cg_hipMotionLog 1` escribe [HIPMOTION].

## 2026-12-09: 8 direcciones, recarga en sprint y slide

**Inercia de movimiento en 8 direcciones** (cadera, mismo resorte del strafe):

| CVar | Valor |
|---|---|
| `cg_strafeLagCm` / `cg_strafeLagYaw` / `cg_strafeRollHip` | 1,6 cm / 2,5° / 2,2 (antes 0,45 / 1,1 / 1,6) |
| `cg_moveFwdLagCm` / `cg_moveFwdPitch` | 0,7 cm hacia la cámara / -1,4° |
| `cg_moveBackLagCm` / `cg_moveBackPitch` | 0,5 cm hacia adelante / +1,8° |
| `cg_moveDropCm` | 0,4 cm abajo moviéndose |
| `cg_moveSprintScale` | 0,35 de todo esto esprintando |

Valores a 300 cm/s. Medido adelante a 450: 1,05 cm, -2,1°, 0,6 cm abajo.

**Recarga en sprint** (`cg_sprintReload` 1): recargar no corta el sprint, esprintar no cancela la recarga y la auto-recarga en vacío entra esprintando. 0 = antes.

**Slide**: `SlideFriction` 0,23 (antes 0,35), `SlideJumpSpeedScale` 0,92 (antes 0,82), `SlideJumpAirBraking` 220 (antes 420). El BP hereda los defaults. Medido: 856 -> 373 u/s en 1 s; el slide cancel sale a 663 u/s.

## 2026-12-09 (2): canteo de strafe y contra-sway de giro en cadera, contra video

Referencias: `Saved/ref/kastov-hip-spread-in-movmnt.mp4` (2-14 s, parches de mira delantera y reloj) y
`Saved/ref/keeper_video_25-11-13-33.mp4` (12,5-19,5 s; el yaw sale de la brújula del HUD, ~6,84 px/° a 960 px).

**Strafe (MW):** mira delantera ~13-20 px de lado, roll 4-6°, al frenar se pasa a ~-2° y vuelve en ~0,15 s.
En keeper la animación de paso lateral sola ya corre el arma ~40 px; la inercia vieja (1,6 cm / 2,5°) sumaba
otros 26-40 px (≈3× el video). Quedó:
- `cg_strafeLagCm` 1,6 → **0,5**, `cg_strafeLagYaw` 2,5 → **1,0** (a 364 cm/s: -0,61 cm / -1,2°).
- `cg_strafeRollHip` 2,2 → **2,6**, ahora en su propio resorte (`cg_strafeRollSpring 1`, `cg_strafeRollDamping 0,15`):
  pico 4,2-4,4° y al frenar se pasa ~-1° al otro lado (0,35 casi no se pasaba: el frenado es una rampa).

**Giro con el mouse (MW):** a 150-300°/s el arma se corre ~15-20 px (reloj) y hasta 27-32 px (alza) contra el
giro: la mira se mueve 1,3-1,6× la muñeca → hay rotación además de traslación. Vuelve 50 % en 0,1 s y 75 % en 0,2 s.
En keeper el contra-sway estaba muerto por tres causas:
1. `BP_MW19Character` pisa `SwayYawStrength 0,12` / `SwayPitchStrength 0,2` (el header dice 1,5) y `cg_swayScale 0,8`.
2. El objetivo usaba el delta crudo del mouse por cuadro → dependía de los FPS (a 144 fps 2,4× menos que a 60).
3. Lo que se veía (21-24 px a 200°/s) era casi todo el stride de MW (`cg_weaponStrideTurnFactor`); sin él quedaban 2-7 px.

Arreglo: el input se acumula por cuadro y se normaliza a 60 fps, y hay un resorte nuevo de giro con pivote en la
culata: `cg_turnSwayYaw 0,7` (° por cada 100°/s), `cg_turnSwayPitch 0,5`, `cg_turnSwayFreq 2,6` Hz,
`cg_turnSwayDamping 0,5`, `cg_turnSwayMax 3`. Medido con `cg_hipMotionLog`: girando a 200°/s → -1,4° de yaw del arma,
vuelve ~70 % en 0,1 s con un pequeño pase (+0,2°).

## 2026-12-09 (3): pulido fino — A-D-A-D en ADS, salto en ADS, ráfagas cortas e inversión del ADS

Sin tocar FWeaponFeelStats base ni la recuperación (135 ms, ω 6,5, ζ 0,82). Medido con `cg_autoTest` a 60 fps
(scripts del scratchpad: jerk.js sobre `[SIGHT]`, burst.js / adst.js / trans.js sobre `[CAMLOG]`).

**Saltitos del guión en A-D-A-D (ADS).** Causa: la deriva Perlin de la delantera (`PlayFrontSwayADS`) se apaga al
caminar con `(1 - A·min(rapidez/150, 1))`, y la rapidez era la cruda: al invertir A↔D cae 193 → 0 en 3 cuadros, la
deriva volvía entera de golpe y el resorte de la delantera (8 Hz, ζ 0,35, subamortiguado) pegaba un tirón de ~4 px
que iba y volvía en 8 cuadros. Lo mismo, más chico, en la compuerta del bloqueo alza/poste (`ADSMoveGapWeight`).
Arreglo: `MoveGateSpeed`, rapidez "de compuerta" con piso de 150 cm/s mientras hay input de movimiento
(`cg_moveGateInputFloor`) y resorte crítico de 16 rad/s (mitad en ~0,1 s, `cg_moveGateFreq`; 0 = como antes).
Jerk del guión (2.ª diferencia por cuadro): máx 2,16 → 0,50 px, p95 1,29 → 0,37; desfase alza-guión máx 2,21 → 0,54.

**Sway delantero en ADS −10 %.** `PlayFrontSwayADS` default 0,3534 → 0,31806; Kastov 0,3906 → 0,35154; M4
0,3534 → 0,31806. Ojo: la M4 tenía el valor default, que Unreal no guarda en el DA → al recompilar ya cargaba el
nuevo default; escalarla otra vez la dejaba en −19 % (corregido).

**Cajón de la Kastov tapando la mira al saltar en ADS.** Causa: el resorte inercial del salto mueve el arma entera en
vertical (+ pitch 1,5°/cm) y en ADS quedaba 0,35. El alza/cajón está a 10 cm del ojo y el poste a 62: el mismo
centímetro es 6× más ángulo atrás. Flotando en el aire el cajón subía 71 px hasta quedar a 13 px del poste
(reposo 84). Arreglo: en ADS la SUBIDA usa `cg_weaponZAdsUpScale 0,08`; la bajada sigue con 0,35 (no tapa nada).
Ahora el alza no pasa de 72 px del poste; el poste se mueve ±0,3°.

**Ráfagas cortas seguidas.** Al volver a disparar en plena vuelta, `TimeSinceLastShot = 0` apagaba la recuperación
en el mismo cuadro y además `RecoveryVelocity *= 0,25`: la caída frenaba en seco antes de subir. Ahora la caída se
desliza y se apaga en `cg_recoilRefireCoast 0,025` s y lo que la cámara bajó de más se devuelve en
`cg_recoilRefireRepay 0,04` s sin tocar el recoil acumulado → patrón idéntico (pico 3,26° → 3,24°, inicio de cada
ráfaga 1,03/1,90/2,43 → 1,03/1,88/2,41, dentro de la variación al azar del primer tiro). Una primera versión sin
devolución bajaba el pico a 2,92° (descartada).

**Entrada/salida de ADS.** Tiempos sin cambios (Kastov 283 ms entrar, 383 ms salir). Al soltar y volver a apuntar a
mitad de camino la velocidad del ADS se invertía en un cuadro (poste 7,7 → 3,0 px/cuadro con vuelta atrás); ahora pasa
por 0 en `cg_adsReverseBlend 0,05` s. Queda una fuente de micro-escalones que no es de código: las animaciones de
brazos están keyeadas a 30 Hz con interpolación lineal (el arma avanza en pares de cuadros iguales a 60 fps; con
`a.URO.Enable 0` sigue igual). Arreglarlo exige re-muestrear las xanims a 60 Hz con interpolación cúbica.

## 2026-12-09 (4): animaciones VM a 60 Hz, wallbang, casquillos con física y recoil por postura

**Re-muestreo a 60 Hz (`cg_resampleAnims <carpeta> [hz=60] [prefijo=vm_]`, MW19EditorTools.cpp).** Las xanims de IW vienen a
30 Hz y el motor interpola lineal entre keys: a 60 fps la velocidad del arma cambia cada 2 cuadros. Cada clip vm_ de
`anim/wp/kastov762` y `anim/wp/mike4` (brazos, arma y cargador; 88 + 126 clips) se re-muestreó con Catmull-Rom (rotación:
cuaternión alineado y normalizado). Las keys originales quedan exactas (error 0 cm / 3e-8 en el cuaternión, precisión de
float), la duración no cambia y los notifies/curvas (por tiempo) tampoco. Los ciclos (idle, walk/jog/sprint_loop,
retracted_idle) usan los vecinos del otro extremo para empalmar; el resto (recargas, raise, inspect) su propia tangente.
También se sube `PlatformTargetFrameRate` a 60: si no, la compresión vuelve a muestrear a 30. Los fire de la M4 ya
estaban a 60 Hz y los clips de 1 cuadro (poses, offsets aditivos) se dejan.
Medido caminando en cadera (`[CAMLOG]`, `step2.js`: cuánto se concentra el jerk en una de cada dos cuadros, 1 = parejo):

| | Kastov antes | Kastov ahora | M4 antes | M4 ahora |
|---|---|---|---|---|
| guion X / Y | 5,5x / 11,0x | 1,08x / 1,43x | 25,1x / 9,1x | 1,05x / 1,23x |
| arma pitch / yaw / roll | 9,9x / 6,5x / 4,5x | 1,46x / 1,20x / 1,38x | 13,6x / 21,1x / 16,1x | 1,22x / 1,27x / 1,20x |

El jerk medio no cambia (mismo movimiento, sin escalones). ADS sigue en 283 / 383 ms.
Trampa: los .uasset son `lockable` en Git LFS y quedan de solo lectura; el editor no puede guardarlos hasta sacarles el
atributo (como "Make Writable").

**Wallbang (`FWeaponPenetrationStats` en `Stats.Penetration`, `AMW19Character::TryPenetrate`).** Poder en "cm de yeso":
cada capa cuesta grosor real x resistencia (tela 0,1, vidrio 0,15, follaje 0,2, yeso 0,9, madera 1, chapa 1,6, ladrillo
2,6, tierra/grava 3, arena 3,2, concreto 3,6, metal grueso 7). Kastov 7,62x39: 38; M4 5,56x45: 26 (default). Hasta 2
capas, daño = Lerp(0,35, 1, poder que queda / poder total), desvío al azar de hasta 1,5° y algo de velocidad perdida. La
salida se busca con una traza inversa contra el mismo componente (desde adentro-lejos hacia la entrada); si arranca dentro
de un sólido más grueso de lo que alcanza el poder, no hay salida. Entrada y salida hacen polvo/chispas y sonido (con
oclusión y retardo). Cuerpos (mallas esqueléticas) y terreno no se atraviesan. Superficie: etiqueta de componente
`surf_<x>` > material físico con nombre > nombre del material. Prueba: `cg_spawnWall <superficie> <grosor> [dist]` +
`cg_spawnDummy`. Medido a 6 m (cabeza):

| Pared | Kastov | M4 |
|---|---|---|
| yeso 12 cm | pasa, x0,82 (40,8 de daño) | pasa, x0,73 (29,9) |
| concreto 10 cm | pasa justo, x0,38 (19,2) | frena |
| ladrillo 25 cm | frena | frena |
| yeso 12 + madera 4 | pasa las dos, x0,75 (37,3) | pasa las dos, x0,63 (25,8) |
| metal 3 cm | pasa, x0,64 (32,0) | (no medido; cuesta 21 de 26: pasaría x0,48) |
| vidrio + yeso + madera | frena en la 3ª capa (máximo 2) | |

**Casquillos (AMW19Casing).** Cápsula física del tamaño de la malla (CCD, 12 g, latón: rebote 0,35, fricción 0,55) que
solo choca con WorldStatic/WorldDynamic: ignora al jugador, las balas y a los otros casquillos. Sonido por superficie en
OnComponentHit (máximo `cg_casingMaxSounds` 3, volumen por velocidad normal / 260 cm/s). Vive `cg_casingLife` 60 s; al
quedar quieto 0,2 s se congela (sin física, sin colisión, sin tick). Tras el primer toque gana resistencia a rodar (una
cápsula ideal rodaba hasta el corte de 4 s). Medido (30 casquillos): todos quietos en 1,25-2,2 s, 1-2 rebotes con sonido
cada uno, como mucho 10 simulando a la vez. Log: `cg_casingLog 1`.

**Recoil por postura.** `CrouchRecoilMultiplier` 0,88 y `ProneRecoilMultiplier` 0,75 (antes CrouchKickFactor 0,85 /
ProneKickFactor 0,7; CoreRedirects en DefaultEngine.ini). Multiplican el kick de cada tiro; la recuperación no cambia.
`cg_recoilShotLog 1` muestra el factor de cada tiro.

## 2026-12-10: MP5 (mpapa5) y movimiento de cadera contra mp5-movement.mp4

### MP5
- Se arma con `Scripts/setup_mp5.py` (commandlet con `-AllowCommandletAudio`: sin eso el import de .wav se cae por el
  decodificador BINKA). Piezas barrel / mag / stock sin pistolgrip (accesorio futuro), 45 clips `vm_sm_mpapa5_*` re-muestreados
  a 60 Hz, sonidos de disparo por capas y foley en los cuadros de los notetracks.
- Stats del panel: 800 RPM, 513 m/s, cargador 30, daño 30/22/17 (0 / 15,2 / 40,6 m), cabeza 1,6×, torso y cuello 1,13×,
  miembros 1×. ADS 211 ms, sprint-to-fire 110 ms, cambio de arma 433 + 733 ms (los clips drop/raise). Velocidades 5,0 / 5,6 /
  7,2 / 2,1 / 3,3 m/s, costado 0,88 y atrás 0,76. (Desde el 2026-12-29 el sprint es 6,33 y el táctico 7,55: `Docs/MOVEMENT_SPEEDS.md`.)
- Recoil: gun kick 48,91 °/s y control 33,70 / 11,89 °/s; patrón `Curve_MP5_RecoilVertical/Horizontal` (30 claves): sube en
  diagonal a la derecha ~16 tiros y después vira hacia arriba a la izquierda. Las curvas se importan como CSV **sin cabecera**
  (con cabecera el importador la toma como una clave en t = 0 y valor 0).
- Vaina de 9 mm: la 5,56 acortada con `CasingScale` del Data Asset (nuevo; escala local de la malla del casquillo).
- Encuadre de cadera: `HipViewmodelFOV` por arma (nuevo; 0 = el de la cámara, 70). En el video (cg_fov 90) el vector guion→alza
  mide 1,3× menos que en keeper con 70 y tiene el mismo ángulo (24°): es la misma pose más lejos. La MP5 queda en 85.
  M4 y Kastov no cambian.
- Prueba: `cg_giveWeapon MP5 [slot] [all]` la pone en la mano (servidor).

### Movimiento de cadera (todas las armas)
Medido con `Scripts/video/MaskTrack` (ana.cs: plantilla fija con máscara de los píxeles oscuros del arma; los parches
normales se enganchan al fondo que se ve por el anillo) sobre el bloque del alza, ciclo promedio con `cyclefold.awk` y
armónicos con `harm.awk`. En keeper: `hipmv_keeper.ps1` + `harm.sh` / `cant.sh` / `roll.sh` (rear2 con cg_testRearDist 34).

| | ciclo lateral | x 1× | y 2× | y 1× |
|---|---|---|---|---|
| video MP5 | 0,75 s | 16,8 px | 11,0 @ -160° (U) | 2,6 |
| keeper antes | 0,60 s | 20,9 | 17,0 @ 108° | 9,2 |
| keeper ahora | 0,73-0,75 s | 16,9 | 11,0 @ -155° (U) | 3,8 |

- Ritmo: el jog_loop de IW a velocidad nativa da 0,60 s por ciclo (pisadas cada 18 cuadros a 30 fps); en MW19 tarda 0,75 s.
  `cg_vmJogLoopRate 0.8` escala `GlobalAnimRateScale` de los brazos solo con el jog a la vista, sin acción corriendo y fuera
  de ADS (escala también el DeltaSeconds del AnimInstance: recarga, disparo e inspección quedan a velocidad normal porque en
  ese momento vale 1). Ojo: `CurrentAction` queda en la última acción aunque haya terminado; se mira `IsActionRunning` y el peso.
- Arco: el arma baja al cruzar el centro del vaivén y sube cerca de los extremos (una "U" por paso, vertical al doble de
  frecuencia). El jog_loop trae una vertical de 1× (un lado sube, el otro baja) y su 2× en otra fase; el bob procedural la
  corrige solo en cadera: `cg_vmBobHipScaleX 1.364`, `cg_vmBobHipScaleY 2.94`, `cg_vmBobVertPhase -1.62`,
  `cg_vmBobVert1x 0.71`, `cg_vmBobVert1xPhase -2.09` (resuelto con fasores a partir de 4 corridas de prueba). La fase de la
  vertical no se puede mover con `bob_client_vertical_cycle_offset`: la sincronía con las pisadas (cg_vmBobSync) la cancela.
- M4 y Kastov con los mismos valores: ciclo 0,75 s, 2× en fase "U" (-128° / -141°) y la 1× vertical bajó a menos de la mitad
  (27 → 11,6 px y 21 → 9,3).
- Canteo: el roll del arma sale casi todo del clip (1×: 2,4-2,6°); el borde del cajón en el video oscila 1,7° de 1× (mezcla roll
  y giro). El roll del bob (bg_weaponBobAmplitudeRoll) casi no lo mueve: se dejó como estaba.
- Amortiguación: en el video no hay paradas (siempre se mueve). Los cambios strafe ↔ adelante tardan 0,6-0,8 s y pasan
  2-3 px de ~130 (≈2 %). En keeper el arma llega al reposo en ~0,3 s al frenar, sin sobrepaso; la inversión derecha ↔
  izquierda tarda ~1,5 s por la desaceleración del personaje y los clips de parada/arranque (no por los resortes de strafe:
  con cg_strafeMotion 0 es igual). Los resortes de strafe quedan como se calibraron el 2026-12-09.

## 2026-12-10 (2): correcciones de la MP5 tras probarla en el editor

- **Cadera solo en la MP5.** El ritmo de 0,75 s (`cg_vmJogLoopRate` 0,8) y el arco "U" (`cg_vmBob*`) se aplican solo en armas con
  `bHipJogArc` en el Data Asset (la MP5). M4 y Kastov vuelven a su movimiento anterior. Medido con `hipmv_keeper.ps1 -Extra "cg_fov 90"`
  + `harm.sh`:

  | arma | x1 | y2 | y1 |
  |---|---|---|---|
  | M4 antes | 53,5 | 28,7∠130 | 27,0 |
  | M4 ahora | 53,5 | 28,4∠130 | 23,8 |
  | Kastov antes | 72,1 | 24,5∠146 | 21,4 |
  | Kastov ahora | 72,6 | 24,0∠147 | 18,8 |
  | MP5 calibrada (P6) | 16,9 | 11,0∠-153 | 4,2 |
  | MP5 ahora | 17,2 | 10,2∠-150 | 5,1 |

- **Recoil de cadera.** Nuevo `FWeaponRecoilStats::HipRecoilScale`, que multiplica el kick de la mira fuera de ADS.
  - Antes la MP5 subía 48,91 × AimKickScale 0,57 = 27,9 °/s en cadera, contra 5,4 °/s en ADS (× 0,194).
  - Con 0,5 sube 13,9 °/s.
  - Gun kick de cadera (Feel), antes → ahora:

    | campo | antes | ahora |
    |---|---|---|
    | KickRotHip | 0,95 | 0,6 |
    | KickBackHip | 0,8 | 0,55 |
    | KickUp | 0,08 | 0,05 |
    | KickRollHip | 0,8 | 0,5 |
    | HipRiseStackMax | 0,6 | 0,4 |
    | HipRiseBurstMax | 0,6 | 0,25 |
    | HipWristBurstRiseMax | 1,15 | 0,45 |

- **ADSViewmodelFOV** de la MP5: 56 → 60. El poste sigue centrado en el anillo.
- **Sonidos de MW19** (alias de `xrawfiles/weapon_sm_mpapa5.all.sabs.csv`).
  - Se importaron:
    - LFE de iw8_mpapa5.
    - first_plr 6 + 6 (también LastShot).
    - Atmo smg ext1 / int1 6 + 6 (`AtmoExterior/Interior`, antes vacíos).
    - Vacío: deadtrigger de mpapa7, 6 + 6.
  - **No están exportados** en Greyhound ni en ninguna otra carpeta del disco:
    - weap_mpapa5_fire_plr_01..06
    - _fire_plr_mech_01..06
    - _disconnector_plr_01..06
    - foley wfoly_pi_mpapa5_reload_empty_boltopen / magin_v2 / boltclose / cloth / end

    Shot, Mech y LowAmmo siguen con los de sm_mpapa5 (MWII) hasta exportarlos.
- **Foley contra la manija de carga.** j_charging_handle de los clips del arma (`Scripts/anim/measure_mp5_bolt.py`):
  - Recargas: va atrás entre 0,17 y 0,27 s y vuelve de golpe entre 2,33 y 2,42 s.
  - raise_first: golpe adelante entre 0,58 y 0,67 s.
  - Cada cue = instante del tope − ataque del .wav (`Scripts/audio/wav_onset.ps1`).
  - El cierre usa la palmada de MW19 (`raise_first_closebolt_01`).
  - Comprobado en juego con `cg_foleyBoltLog 1` ([BOLT]):
    - Recarga vacía: el ataque del cierre cae en 2,421 s y la manija llega a 0,14 cm en 2,433.
    - Apertura: el ataque cae en 0,26 s, con la manija a 5,05 cm de 5,67.
- **Mano izquierda.**
  - La MP5 no tenía agarre en el Data Asset. Sin agarre aprendido (recién sacada con raise_first y moviéndose), el pin no actuaba: en sprint la animación separa la mano hasta 10 cm.
  - Agarre medido con `cg_leftGripFromAsset 0` ([LGRIP]): (1,19, −4,72, −0,80) cm y (−11,9°, 30,8°, −128,1°).
  - Después de raise_first, en jog, sprint y quieto la muñeca queda a ≤ 0,06 cm del agarre.
- `cg_giveWeapon <arma> first` saca el arma con raise_first (prueba).
- Todo en `Scripts/fix_mp5_1210.py`, que `setup_mp5.py` llama al final.

## 2026-12-27: movimiento por tiro, reposo, trazadoras y recarga apuntando, contra el video 22-41-39

Video con M4, MP5 y AK-47 de MW19. Valores en px a 1080p. Herramientas en `Scripts/video/shot_match`.

**Movimiento por tiro (`MW19ShotMotion.cpp`, `cg_shotMotion 1`).**
- Antes lo hacían resortes subamortiguados: al soltar el gatillo el arma seguía oscilando.
- Ahora cada tiro suma el clip `fire` de IW, un clip sostenido en ráfaga y un golpe instantáneo que vuelve con un resorte
  crítico, sin rebote. `cg_shotMotion 0` vuelve a los resortes.
- Los valores por arma son los campos "Tiro MW19" del Data Asset, cargados con `Scripts/weapon_shot_motion_1226.py`. Las
  curvas están en `MW19ShotMotionData.inl` (las genera `Scripts/anim/shot_motion_inl.py`).

| | MW19 | keeper |
|---|---|---|
| Kastov en ADS, escala en el pico | 1,44-1,51 | 1,476 |
| Kastov en ADS, cada 33 ms | 1,35 / 1,24 / 1,17 / 1,10 | 1,34 / 1,23 / 1,17 / 1,14 |
| MP5 en cadera, pico | +78 | +70 |
| AR-15 en cadera, pico | +58 a +81 | +75 |

La Kastov en cadera (+26 px) no tiene referencia en el video.

**Reposo (`Scripts/weapon_idle_1227.py`).**
- En MW19 el arma casi no se mueve quieta en cadera. Los clips de reposo son una pose fija: tampoco se mueven los dedos.
- `BreathDeg` 0,25 → 0,06, `PlayFrontSwayHip` 0,65-0,70 → 0,12, `cg_hipIdleSwayDeg` 0,84 → 0,15.
- La subida de la respiración (`VmBreathPos`) estaba dividida por `BreathDeg`, así que bajarlo no la achicaba. Ahora es
  proporcional (0,32 cm por grado: los mismos 0,08 cm con 0,25).
- Medido: movimiento máximo en 1 s, AR-15 17 → 3,4 px, MP5 1,7 y Kastov 2,2 (MW19 3-5). En 2 s el AR-15
  hace 5,2 px.

**Trazadoras.**
- Son todas las balas (`cg_tracerRounds all`). Con `10,20,30` vuelven a ser tres por cargador.
- El tamaño se da en píxeles: ~8 al nacer, ~4 a 0,5 s, ~2 desde 1 s, y se apaga a 1,4 s (`cg_tracerPx`, `cg_tracerPxMin`,
  `cg_tracerPxTau`, `cg_tracerLife`).
- Sin impacto, el trazo termina a los 300 m de `MaxFireRange` y la trazadora se apagaba a los ~0,35 s. Ahora sigue de largo.
  Es solo visual: la bala sigue llegando a 300 m.

**Recarga apuntando.**
- En MW19 la mira se mueve ±5-15 px con cada golpe de la mano; en keeper quedaba clavada.
- `ReloadADSLife` (`cg_reloadADSLife`) deja pasar la parte rápida del movimiento del clip `_ads` y se apaga en 0,2 s al
  terminar. Kastov 1,0, AR-15 1,8, MP5 1,0. Con 0 queda clavada como antes.

**Cargador que parpadeaba.**
- El re-muestreo a 60 Hz ponía cuadros intermedios donde IW teletransporta `j_mag1` o `j_mag2`, y Catmull-Rom se pasaba
  9,7 cm en los vecinos: el cargador aparecía un cuadro delante de la mira.
- `cg_fixAnimTeleports <carpeta> [aplicar=0] [ocultarCm=45] [prefijo=vm_]` corrige los clips.
- **Correrlo siempre después de `cg_resampleAnims`.** Hecho en kastov762, mike4 y mpapa5.

**Suites (2026-12-27: weapon, hands, hands_m4, sway_ads, hip_spread).**
- 221 fallos contra la línea base del 2026-12-01. Con estos cambios apagados por cvar son 218: vienen de antes.
- Propios: seis métricas `gun_pop`/`hand_pop` de la Kastov disparando apuntando (de ~1 a ~6,8 cm por cuadro; en el aire, de ~7
  a ~8,9). Es el golpe del tiro, que en MW19 llega entero en el primer cuadro. La séptima es `k_mag.recoil_yaw_end`,
  1,28 → 1,37°, apenas fuera de tolerancia.
- No se actualizó la línea base.

## Miras delantera y trasera al caminar apuntando (2026-12-27)

En MW el poste casi no se mueve y el aro se balancea alrededor. keeper tenía lo contrario desde la calibración del 2026-12-04.
- **Causa.** Esa calibración medía el desfase con `rear2`, un punto sintético que en la AR15 cae a ~7 cm del ojo (el aro real está a
  14,6 cm): daba el doble del desfase real. Para "corregirlo" se subió el tope del poste a 14 px y el bloqueo a 0,94: miras soldadas.
- **Se mide sobre la imagen**: `Scripts/video/shot_match/swp.ps1` + `swr.py`. `[POSELOG] rear` sigue siendo válido en la Kastov.
- **Nuevo** `ADSRearRiseMovePx` (`cg_adsRearRiseMove`): caminando, cuánto más arriba que el poste queda el aro (MW ~13 px).
- `ADSSightLockMoving` acepta negativos: agranda el desfase que trae el paso (−0,5 = ×1,5). Solo la Kastov.

| Oscilación p10–p90 x/y (px a 1080p) | Poste | Aro | Desfase | Aro sobre poste |
|---|---|---|---|---|
| MW M4 | 4,3–5 / 4–5,7 | 22 / 12 | 20 / 14 | 13 |
| AR15 antes | 12–14 / 7 | 20 / 10 | 7,5 / 2,5–3 | −1 |
| AR15 ahora, de costado | 5–5,6 / 4–5 | 26 / 12,5 | 20,5 / 8,6 | 9–10 |
| AR15 ahora, adelante | 10,7 / 5,3 | 31 / 15 | 21 / 10 | 10 |
| MW Kastov | 5–6,5 / 3–3,8 | | 4,1–4,6 / 1,2 | |
| Kastov antes → ahora | 5,3 / 2,8 (igual) | | 2,8 / 1,3 → 4,3 / 1,9 | |

- Falta: desfase vertical de la AR15 (8,6 contra 14) y poste caminando hacia adelante.
- MP5: no hay video de MW caminando apuntando. Va con el criterio de la M4 (`ads_front_post_max_px` 5,5, lock 0,88, subida 9). Medida
  con 0,84 / 13: poste 16,5 → 8, desfase 9 → 23.
- Valores: `Scripts/ads_sight_gap_1227.py`. Respaldo: `Saved/Backup_sights_1227`.

## Polvo de los impactos y primera marca (2026-12-29)
- El polvo de bala, el de los golpes y el humo de boca tenían un gris fijo: casi negros al sol y claros en un lugar oscuro. Ahora los dibuja `M_FX_Dust` (`Scripts/equipment/dust_material.py`),
  que recibe la luz del lugar, también la del fogonazo. Se apaga contra las paredes en 7 cm, sin corte.
- La primera marca de bala de cada sesión salía un cuadro como un cuadrado negro: el motor arma el material de una calcomanía recién cuando la dibuja. `MW19Effects::WarmMarks` dibuja una de cada
  clase en el aire, donde no se ve, al aparecer.
- El fogonazo alumbra también las piernas en primera persona, y la luz de las piernas toma el color del sol después de cruzar la atmósfera (proto: 0,90 / 0,79 / 0,63; antes, blanca).

## Sprint: orden de las capas y cámara de los clips (2026-12-29)

**Orden.** Los clips `*_loop`, `*_offset_additive` y `*_to_*` de IW se componen reposo × offset × ciclo. `ABP_Arms` los sumaba reposo ×
ciclo × offset (el nodo MDA suma en el orden de sus pines). Los estados Walk, Jog, Sprint y SuperSprint se dieron vuelta con
`cg_abpLoopOnOffset` (`cg_abpLoopOnOffset mirar` solo los lista); las transiciones, en `UpdateLocomotionTransition` /
`GetActionLayerWeight`; el cuerpo de tercera persona, en `SampleVM`.

Aro de la MP5 contra MW19 (`2026-12-26 21-04-33.mp4`, 44,8-46,7 s, cg_fov 90; px a 1080p desde el centro de la pantalla):

| | x | y | error medio del recorrido |
|---|---|---|---|
| MW19 | -515 a -158 | 277 a 382 | |
| antes | -490 a -113 | 244 a 536 | 105 |
| orden de IW | -564 a -154 | 304 a 413 | 49 |
| + sin stride al esprintar + ritmo 0,93 | -540 a -152 | 287 a 392 | 33 |

- `cg_weaponStrideSprint` 0: al esprintar el arma la lleva el clip solo; el desfase del stride la corría 27 px a la izquierda y 25 abajo.
- `cg_vmSprintLoopRate` 0,93 (armas con `bHipJogArc`, la MP5): igual que `cg_vmJogLoopRate` 0,8. Las dos son la velocidad del jugador
  sobre ~6,1 m/s.
- Trote: el salto vertical de un paso sí y otro no (y 1×) casi desaparece solo: M4 23,8 → 4,2 px, Kastov 18,8 → 3,6. La MP5 se volvió a
  resolver contra el video (x1 16,8 / y2 11,0∠-160 / y1 2,6): `cg_vmBobHipScaleX` 1,57, `ScaleY` 2,25, `VertPhase` -1,53, `Vert1x` 0,52,
  `Vert1xPhase` -1,21.

**Cámara de los clips.** En IW la cámara es tag_view × tag_camera y el arma cuelga de tag_view.
- *Avance.* Los `sprint_loop` y `super_sprint_loop` de MWIII (M4, Kastov, cuchillo, puños) mueven la cámara hasta 7,7 cm junto con el
  arma; sin descontarla el arma se paseaba eso de más. `Scripts/anim/bake_clip_camera.py` la pasa a tag_ads con el signo cambiado.
- *Giro.* Recargar, inspeccionar, sacar y guardar traen hasta 7° de giro que keeper no mostraba. MW19 muestra el 62 %: medido con el
  fondo de `mp5-all-basics.mp4` (79-82,5 s, recarga en vacío de la MP5), 0,61 / 0,62 / 0,62 en guiñada, cabeceo y roll, error 0,15°.
  `cg_clipCam` 0,62 (`UpdateActionCamera`); vale también para los golpes, que antes iban al 100 %.

`HipViewmodelFOV` 85 también en el cuchillo y los puños: con 70 la mano izquierda quedaba fuera de cuadro.

### Revisión de las pruebas que se movieron (2026-12-29)

- `movement.ads_walk`, `hands*.c3_ads_jump` y `hands_m4.c1_air_ads_fire` cambiaron 3-6 px. **El ADS no cambió**: es el mismo vaivén empezado
  en otro punto. La fase del paso sale de las muñecas en el trote y con el orden nuevo pisan en otro momento. Caminando hacia atrás en ADS, la
  diferencia media del aro es 4,99 px cuadro a cuadro y 0,24 px corriendo la serie 24 cuadros. Con el ABP viejo vuelve el número exacto de antes;
  `cg_clipCam`, `cg_weaponStrideSprint`, `cg_vmSprintLoopRate` y `cg_vmBob*` no influyen. La línea base queda por actualizar.
- Trote de la MP5: `cg_vmBobHipScaleX` 1,53 y `cg_vmBobHipScaleY` 2,35. Medido con 1,55 / 2,37: x1 17,2, y2 11,4 a -166°, y1 1,8 (video: 16,8,
  11,0 a -160°, 2,6).
- Los pasos se detectan en trote y sprint con las cinco armas (período 0,29-0,38 s).
- Comprobación final: con `cg_vmBobSync 0` y `cg_headBobScale 0`, el orden viejo y el nuevo dan los mismos números en `hands` y `hands_m4`, y
  a 0,1 px en la repetición `rec_sesion_20261129_055835`. Línea base actualizada el 2026-12-29.

## Correcciones después de jugar el .exe (2026-12-29)

**Retroceso ("armas ultra láser")**. AR15 y Kastov se volvieron a medir tiro por tiro en video (`Scripts/recoil/recoil_videos_1229.py`).
Curvas nuevas `Curve_{AR15,Kastov762}_Recoil{Vertical,Horizontal}`. **Cadera**: el patrón medido afloja al final, así que se subió un 25-27 %: cargador entero
Kastov 30,5° (antes 29,9), AR15 17,4° (antes 21,4); ráfaga corta Kastov 11,7° (9,3), AR15 11,8° (9,2).

| ADS, cargador entero | Antes (arriba / costado) | Ahora | Referencia |
|---|---|---|---|
| AR15 | 3,7° / 0,5° | **9,4° / 5,7°** | MW19 9,4° / 5,7° |
| Kastov | 9,0° / 2,9° | **15,7° / 6,3°** | videos 12,6-15,3° / 3,5-6,5° |
| MP5 | 11° / 1,5° | 12,3° / 2,2° (sin tocar) | MW19 ~6° / 2,2° |

**La bala va al poste delantero.** El fuego en ADS salía por el eje del arma y el poste visible quedaba hasta ~25 px abajo (AR15).
Ahora la dirección sigue al poste que se ve en pantalla: error máximo 0,06 px en ráfagas de 30 con las tres armas.

**Apuntar tumbado.** Las capas de postura movían el arma respecto del ojo. `cg_stanceAnimADS` y `cg_stanceCamADS` dicen cuánto de esas capas
queda apuntando. Reptando, girando, mirando arriba y abajo y tirando, la mira queda firme.

**Reaparecer bugeado.** Los límites de cabeceo de tumbado quedaban puestos al morir. Ahora salen siempre del valor de la clase y se reponen al
reaparecer: -81° / +81° después de morir tumbado o deslizándose. **Vacío**: `cg_voidFallSec` (4 s cayendo sin piso) o salir del mundo mata y
reaparece en un punto normal.

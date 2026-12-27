# Sistema de alias de IW (sonido de disparo estilo MW19)

Implementado el 2026-12-11 para la MP5 (`iw8_mpapa5`). La referencia es `Saved/ref/2026-12-11 03-21-09.mp4`: MP5 de MW19 en
exterior, con tiros de cadera sueltos, ráfagas de 5, 9 y 13, y en ADS ráfagas de 10 y 12, sueltos y una ráfaga de 3.

Recalibrado el 2026-12-26 con `Videos/2026-12-26 21-04-33.mp4` (MP5 y M4, exterior e interiores), capa por capa. Las
secciones 2, 4 y 5 describen ese estado.

Está **aislado del sistema anterior** (`AMW19Character::PlayFireSounds`, `FMW19WeaponFireSounds`, bus `SMX_WeaponFire`).
Un arma usa este sistema solo si su Data Asset tiene `IWSoundBank` asignado y `snd_iwFire` vale 1, que es el valor por
defecto. Con `snd_iwFire 0` todas las armas vuelven al sistema anterior, lo que sirve para comparar A/B.

## 1. Piezas

| Pieza | Dónde | Qué hace |
|---|---|---|
| `UIWWeaponSoundBank` | `Public/IWWeaponSoundBank.h` | Data Asset con la lista de alias del `.sabs` del arma, sirve para cualquier clase |
| `UIWWeaponAudioComponent` | `Public|Private/IWWeaponAudioComponent.*` | Reproduce el banco del arma del jugador local por su propio bus |
| `SMX_IWWeaponFire` | `/Game/_main/audio/mix` | Bus propio. Los efectos se arman en tiempo de ejecución: mezclador exacto → EQ → compresor (apagado) |
| `FIWShotMixerCore` | `Public|Private/IWShotMixer.*` | Mezcla las capas del disparo a la muestra, dentro del bus (ver 5) |
| `SB_IW_MP5`, `SB_IW_M4` + wavs | `/Game/_main/audio/iw/...` | Bancos y wavs originales de MW19, importados como PCM + ForceInline |
| `iw_bank_lib.py` | `Scripts/audio/` | Generador: lee la tabla de alias de IW, importa los wav, arma el banco con la plantilla y asigna el DA |
| `iw_weapon_bank.py`, `iw_bank_m4.py` | `Scripts/audio/` | Un script corto por arma (commandlet). El de la MP5 además importa el casquillo de 9 mm |
| `iw_bank_dump.py` | `Scripts/audio/` | Vuelca un banco a texto, para comparar antes/después de regenerarlo |
| Enganche | `MW19Character.cpp`: `PlayIWFireSounds` / `PlayIWDryFireSound` | Si el arma tiene banco, suena el sistema IW; si no, el anterior |

## 2. Estructura del banco (para AR, SMG, LMG, pistola, sniper, escopeta...)

Cada alias del `.sabs` (`weapon_<clase>_<arma>.all.sabs.csv`) se vuelve un `FIWSoundAlias` con estos campos:

- **Papel** (`Role`). Es solo informativo, para el registro y los contadores de prueba. Valores: Fire, Mech, LFE,
  FirstShot, LastShot, LowAmmo, Atmo, Reflection, DryFire.
- **Cuándo suena**:
  - `Trigger`: EveryShot, FirstShotOfPull, FollowUpShot, LastRound, LowAmmo o DryFire.
  - Filtros: `bSkipOnLastRound`, `Space` (exterior/interior según haya techo a menos de `IndoorCeilingDistance`) y
    `FireMode` (semi/auto).
- **Cómo suena**:
  - `Volume` y `VolumeADS`, más `VolumeRandomDb`.
  - `PitchMin` y `PitchMax`; `PitchMinADS` y `PitchMaxADS` (0 = los de cadera). MW19 sortea el tono en cada disparo.
  - `AttackSec`: segundo del wav donde está el ataque. Ese punto se alinea sea cual sea el tono.
  - `BurstDropDb` y `BurstDropDbADS`: caída en ráfaga, que llega al total en `BurstRampShots` disparos separados por menos
    de `BurstGapSec`.
  - `StartOffsetSec`: recorte exacto a la muestra.
  - `HighPassHz`: pasa-altos por voz (0 = no). Lo usa el aire exterior de la M4, porque el genérico trae ~8 dB de más en
    50-100 Hz.
  - `DelaySec`: retardo del ataque de la capa respecto del estampido (negativo = antes, como el clic: −9 ms).
- **Voces**: `MaxVoices`, y `VoiceStealFadeSec`, el fundido con que se corta la voz más vieja.
- **Variaciones**: `Variations` y `VariationsADS` (las `_ads`). Se elige al azar sin repetir la anterior.

Además, `bMonoFullLevel` pone los wav mono a nivel completo en los dos canales. Sin eso, el upmix Linear del proyecto los
baja 6 dB por canal.

`BusEQ` es una lista de bandas de ecualizador de campana (frecuencia, dB, ancho en octavas). Se aplica al bus antes del
compresor mientras suena ese banco, y da el color final de la mezcla del juego, que los wav sueltos no traen (ver 4).

Cadena de la MP5 (`weapon_sm_mpapa5`) y de la M4 (`weapon_ar_mike4`, la usa el AR-15). Valores lineales, cadera / ADS:

| Alias | MP5 volumen | MP5 caída ráfaga (dB) | M4 volumen | M4 caída (dB) | Retardo |
|---|---|---|---|---|---|
| clic del primer tiro | 0,42 / 0,47 | — | 0,53 / 0,58 | — | −9 ms |
| estampido | 0,774 / 0,764 | 3,7 / 2,8 | 0,85 / 0,56 | 4,5 / 2,6 | 0 |
| mecánica | 0,439 / 0,532 | 3,6 / 3,6 | 0,28 / 0,40 | 2,5 / 2,3 | 0 |
| sub | 0,290 / 0,384 | 3,6 / 3,8 | 0,45 / 0,85 | 3,5 / 3,2 | 0 / 1 ms |
| aire exterior | 0,449 / 0,419 | 9,5 / 8,4 | 0,85 | 6,5 / 6,0 | 17,5 ms |
| aire interior | 0,50 / 0,47 | 7,3 | 0,60 / 0,50 | 5,4 | 1 ms / 34 ms |

Los rangos de tono están en `TIMING` y `ATMO` de `iw_bank_lib.py`. El `BusEQ` es **del arma**: la MP5 tiene el hueco en
200-600 Hz y la M4 es casi plana. El volumen del banco es 1,0, porque el mezclador propio no pasa por el headroom de −3 dB.

**Regla de clase**: cada arma lleva solo los alias de su clase. Un subfusil no lleva nada `_ar_`; si una capa no existe en
versión SMG, se deja fuera. El atmo sale de `D:\Unreal Assets\Sounds\wpn\atmo\exterior\<clase>` (`smg`, `ar`, `lmg`, `pistol`,
`sniper`...).

### Agregar otra arma

El generador `Scripts/audio/iw_bank_lib.py` hace casi todo solo. Por arma alcanza con un script de pocas líneas, como
`iw_bank_m4.py`:

```python
L.build_bank("mike4", "SB_IW_M4", unreal.IWWeaponClass.ASSAULT_RIFLE, da_path="/Game/_main/DA_Weapon_AR15",
             substitutes={"weap_ar2_fire_plr_atmo_ext1": "weap_ar_fire_plr_atmo_ext1"})
```

Qué hace `build_bank`:

1. Busca `weapon_*_<código>.all.sabs.csv` en `D:\greyhound\exported_files\modern_warfare_4\xrawfiles` y toma los alias
   de disparo del jugador (`weap_<código>_fire_*`, `dryfire`, `disconnector`; nada `npc` ni `sup`).
2. Busca cada wav con el nombre y la calidad que pide la tabla. Primero en los originales de Cordycep
   (`mw_2019/sounds/weapons`), después en los volcados de greyhound.
   - Lo que falta lo avisa en el registro.
   - `substitutes` lo cambia por otro de la **misma clase**.
   - Si el aire no es de la clase del arma, avisa "OJO clase".
3. Importa los wav del arma en `/Game/_main/audio/iw/<código>`. Los compartidos (aire de la clase, gatillo de otra arma)
   van a su carpeta y se reusan si ya existen, porque otro banco los referencia.
4. Arma el banco con la **plantilla**: volúmenes, caídas en ráfaga y voces de la tabla de arriba, que son los de la MP5
   calibrada, y el `BusEQ` de la MP5 (medir el de cada arma: el de la M4 es otro). `overrides={"fire_plr": {"volume": 0.9}}` cambia campos por alias.
5. Si el arma tiene cadena de última bala (`fire_last_plr` → `fire_last_fire_plr` → `fire_last_plr_mech`), esa bala no
   toca el estampido ni la mecánica normales, y baja en ráfaga igual que ellos.
6. Pone el banco en el DA (`IWSoundBank`). `FireSounds`, el sistema anterior, no se toca: `snd_iwFire 0` vuelve a él.

Pasos:

1. Exportar con Cordycep `weapons/iw8_<arma>` a `D:\Cordycep-2.9.5.0\exported_files\mw_2019\sounds\weapons`.
2. Copiar `iw_bank_m4.py` y cambiar el código del arma, el nombre del banco, la clase y el DA.
3. Correrlo:
   `UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=<ruta> -nullrhi -AllowCommandletAudio -unattended`.
   El resumen queda en `Saved/Logs/<script>.txt`.
4. Probarlo en juego: `Scripts/video/iw_fire_rec.ps1 -Weapon <arma> -Tag a`.
5. Si hay video del arma, calibrar contra él (ver 6): primero cada capa sola con `snd_iwSolo`, después la mezcla. Lo
   medido va a `overrides`.

Qué se puede y qué no:

- **Armas de MW19**: sí, son las que tienen tabla de alias en greyhound.
  - Hecho: MP5 y M4, las dos calibradas con video. AK-47 (`akilo47`), calibrada apuntando y en exterior.
  - Para reaplicar valores sin reimportar los wav: `iw_bank_retune.py`.
  - Su `weap_ar2` exterior no está en ningún volcado: usa el `weap_ar` de rifle.
- **Armas de MWII**: no directamente, sus tablas son de otro juego (iw9). La Kastov 762 usa el banco del AK-47 de MW19,
  que es el arma equivalente (sección 9).

## 3. Cvars

| Cvar | Defecto | Uso |
|---|---|---|
| `snd_iwFire` | 1 | 0 = todas las armas con el sistema anterior (A/B) |
| `snd_iwVolume` | 1 | Escala general |
| `snd_iwBurstScale` | 1 | Escala de la caída en ráfaga (0 = sin caída) |
| `snd_iwDebug` | 0 | 1 = registra cada alias que suena (`[IWSND]` en el log) |
| `snd_iwSolo` | vacío | Solo suenan estos papeles: `fire`, `mech`, `lfe`, `first`, `last`, `lowammo`, `atmo`, `refl`, `dryfire`. Separados por `,` o `/`; dentro de `cg_autoTest` usar `/`. Vacío o `all` = todos |
| `snd_iwEQ` | vacío | Calibración: reemplaza el `BusEQ` del banco. Bandas `frecuencia:dB:octavas` separadas por `/` (p. ej. `550:-3:1.5/80:4:1.5`). `off` = plano |
| `snd_iwRoleGain` | vacío | Calibración: dB extra por papel, sin rearmar el banco (p. ej. `atmo:2/fire:-1`) |
| `snd_iwExact` | 1 | 1 = mezclador exacto a la muestra; 0 = PlaySound2D / Quartz (ver 5) |
| `snd_iwForceSpace` | 0 | Calibración: 1 = siempre exterior, 2 = siempre interior |
| `snd_iwComp` | 0 | 1 = bus con compresor y limitador (así era hasta el 2026-12-26) |
| `snd_iwCompThreshold / Ratio / Attack / Release / Gain` | −16 dB / 4 / 10 ms / 40 ms / 0 | Compresor del bus |
| `snd_iwLimitThreshold / Attack / Release / Lookahead` | +6 dBFS / 1 / 50 / 5 ms | Limitador. Con +6 no limita en la práctica (ver 4) |
| `snd_iwSched` | 0 | 1 = cadencia exacta con Quartz, con ~60 ms de retardo (ver 5) |
| `snd_iwSchedLeadMs` | 0 | Margen del agendado (0 = automático: 2 búferes + 1,5 cuadros + 5 ms) |

## 4. Mezcla y bus: lo medido

- **Método**: en cada disparo del video se busca el wav original exacto, su tono y su instante (filtro adaptado), y las
  ganancias salen por mínimos cuadrados. Después se compara la energía en tercios de octava (50 Hz-12,5 kHz).
- **El video está recortado a 0 dBFS antes del AAC**: los picos quedan clavados en 1,0-1,2 y la cresta es de 5,8 dB, contra
  9,5 dB de sus propias capas. Lo que pasa de 1,0 es rebote del códec. **Para comparar hay que pasar keeper por lo mismo**:
  `clip(1,05 · x)` y AAC a 192 kb/s. Sin eso, los picos de keeper parecen 5 dB más altos y no lo son.
- **Compresor apagado**: las caídas en ráfaga del banco ya incluyen la dinámica de MW19.
- **Resultado en la MP5 exterior** (diferencia media por tercio de octava, dB; grabaciones `n4` y `n5`):

  | | ataque | cuerpo | cola |
  |---|---|---|---|
  | cadera suelto | 1,1 | 1,0 | 0,6 |
  | cadera ráfaga | 0,9 | 1,2 (antes 2,9) | 2,0 |
  | ADS suelto | 0,7 | 1,1 | 1,5 |
  | ADS ráfaga | 1,0 | 1,3 (antes 3,8) | 1,2 |
  | MW19 contra MW19 (dos videos, suelto / ráfaga) | 0,9 / 0,8 | 0,6 / 0,9 | 1,0 / 2,7 |

  La última fila es el piso: MW19 sortea wav y tono en cada disparo, así que por debajo de ~1 dB no hay nada que ajustar.
- **Interior**: las ganancias por capa coinciden. A la grabación con el arma sola le faltan 3-6 dB de cola, y no hay que
  subir el aire: con impactos y casquillos activos (`iw_fire_rec.ps1 -World`) la diferencia desaparece. No es reverb: una
  respuesta al impulso ajustada con parte de los tiros no predice el resto (`rev.py`).
- **Headroom de Windows**: `PlatformHeadroomDB=-3` se aplica por voz del motor. La vía de PlaySound2D lo compensa en código.

## 5. Cadencia: mezclador exacto y Quartz

PlaySound2D arranca cada voz en el siguiente búfer de audio (1024 muestras = 21,3 ms): una ráfaga de 75 ms salía a
64/64/85 ms (desvío de 10,3 ms, contra 1,5-3,5 ms en MW19).

**`snd_iwExact 1` (defecto)**: `FIWShotMixer` es el primer efecto del bus y mezcla las capas dentro del búfer que se está
renderizando. Cada tiro de la ráfaga cae en `ancla + n · intervalo`. El margen contra el temblor es `LeadSec` (30,5 ms), el
silencio que los wav de IW ya traen antes del ataque, así que no agrega retardo. Si un pedido llega tarde, el tiro se corre
lo justo y se ancla de nuevo (`[IWMIX] ... CORRIDO` con `snd_iwDebug 1`): 2 de 660 tiros, 2,8 ms cada uno.

Lo que sigue es la vía anterior (`snd_iwExact 0`), que queda para comparar.

Con `snd_iwSched 1`, cada disparo de una ráfaga se agenda en un tick absoluto de un reloj Quartz de 1 ms
(`ancla + n · 60/RPM`), y todas sus capas caen en el mismo tick, exactas a la muestra. A cambio:

- **Retardo**: el `PlayQuantized` de UE tarda 3-4 búferes en llegar al reloj, así que hace falta ~60 ms de margen. Con
  menos margen se pierden comandos.
- **Disparo fantasma**: con `TransportRelative`, un comando que llega tarde no se descarta; Quartz lo pasa al siguiente
  múltiplo del tick, o sea segundos después. Por eso cada disparo agendado (`UIWScheduledShot`) se cancela si no arrancó
  a su hora + 0,25 s (`SweepPendingShots`, que registra "no arrancó a su hora").
- Verificado con margen automático: 1 comando perdido en 60 disparos. Un búfer de 256 da más pérdidas y underruns, así
  que no se recomienda.
- **Queda apagado por defecto**: 60 ms de retardo en el disparo propio pesan más que el galope.

`PrimeBank` precarga todos los wav del banco al equipar el arma. Ayuda, pero por sí solo no evita las pérdidas del primer
uso.

## 6. Cómo medir de nuevo

- **Grabar con la misma secuencia que el video**: `Scripts/video/iw_fire_rec.ps1 -Tag <x>`. Sale en
  `Saved/AudioRec/iwfire_MP5_<x>.wav` y el log en `Saved/Logs/iwfire_MP5_<x>.log`. Opciones:
  - `-Extra "cmd;cmd"`: los espacios pasan a `~`. **No usar `,` ni `+` en los valores**, porque `cg_autoTest` corta los
    comandos en `,` y las acciones en `+`.
  - `-Cmd`: argumentos extra de línea de comando.
  - `-Short`: solo 3 tiros sueltos.
  - `-World`: con impactos y casquillos, mirando al frente. Usarlo con `snd_iwVolume 1`, que no escala los impactos.
- **Análisis capa por capa** (Python 3.12, `Scripts/video/iw_calib/layers`): extraer el audio a estéreo float junto a los
  scripts, `match2.py <nombre> 0.45` (tiros, wav y tono), `full.py` (capas y ganancias), `stat2.py` (tabla por grupo) y
  `compare.py` (contra MW19 con el mismo recorte y AAC). Los wav de IW salen de `Saved/IWAudioImport`.
  - Grabar con `-Extra "snd_iwVolume 0.25"` y multiplicar por 4: el grabador es de 16 bits y recorta en 1,0.
- **Calibrar capas sueltas**: `Scripts/video/iw_fire_calib.ps1` (por ejemplo `snd_iwSolo~fire/lfe`).
- **Mirar al cielo**: el grabador hace `look_up 1`. `cg_impactFX 0` solo apaga los efectos visuales; los impactos igual
  suenan, así que se apunta a donde no hay nada que golpear.
- **La grabación pierde los silencios**: el submix principal se apaga solo cuando no suena nada
  (`AudioMixerSubmix.cpp`, auto-disable), así que la grabación salteaba los silencios y comprimía la línea de tiempo.
  `arec` lo desactiva mientras graba y `arecstop` lo vuelve a activar (`MW19AutoTest.cpp`).
- **Comparar el color**, además de los niveles: tercios de octava por grupo y ventana. Es la medición que encontró el sonido
  "enlatado"; con 7 bandas anchas no aparecía. Para medir:
  `Scripts/video/iw_calib/score.ps1 -Tags <tag1>,<tag2> [-Detail]`. Usa `ana2.cs` y `spec.cs`; el audio del video está en
  `Saved/ref/2026-12-11 03-21-09_audio16.wav`. Para probar variantes sin recompilar:
  `iw_fire_rec.ps1 -Tag x -Extra "snd_iwEQ 550:-3:1.5/80:4:1.5"`.
- **Comparar**: buscar cada estampido (subida de agudos), medir 7 bandas alrededor del ataque y promediar por grupo
  (cadera suelto, 1º de ráfaga, ráfaga ≥ 4, ADS...). La métrica del clic (agudos 16-4 ms antes) es frágil: un clic fuerte
  puede detectarse como estampido.

## 7. Casquillos de la MP5

Para la MP5, `iw_weapon_bank.py` asigna:

- la malla `SM_AmmoSpent_9p` (`ammo_spent_9p` de MWII, con su textura);
- los rebotes `blt_case_bounce_9_*` de MW19: 8 por superficie (cemento, tierra, metal, madera, pasto, arena),
  renumerados seguidos porque `RandomSound` corta en el primer número que falta.

`setup_mp5.py` usa esa vaina si ya existe. Si no, usa la de 5,56 acortada.

## 8. Pendiente o sin verificar

- La cadencia de la MP5 pasó de 833 a 800 rpm el 2026-12-26 (los videos dan 75,0-75,5 ms). La del AR-15 (811) ya coincidía.
- El volumen del gatillo en vacío sigue sin medir: en el video 22-41-39 ningún clic coincide con seguridad (0,50 como máximo).
- El sistema anterior hace sonar el chasquido de bala (crack) del propio disparo del jugador. Este sistema no.

## 9. AK-47 en la Kastov y M4 en exterior (2026-12-27)

Video 2026-12-26 22-41-39. Banco `SB_IW_AK47`, generado con `Scripts/audio/iw_bank_ak47.py` y los valores de
`iw_bank_ak47_values.py`. La M4 suma `fire_plr_atmo:ext` en `iw_bank_m4_values.py`.

| Capa del AK | Volumen cadera / ADS | Caída en ráfaga (dB) |
|---|---|---|
| clic del primer tiro | 0,72 / 0,80 | — |
| estampido | 0,95 / 0,64 | 3,2 / 2,2 |
| mecánica | 0,36 / 0,50 | |
| sub | 0,22 / 0,28 | 1,5 |
| aire exterior (pasa-altos 90 Hz, retardo 26 ms) | 0,70 / 0,70 | |

EQ del bus: +5,5 dB en 60 Hz, −2,5 en 330 Hz, +1,0 en 9 kHz.

Diferencia de nivel con MW19, en dB:

| | Ataque | Cuerpo | Cola |
|---|---|---|---|
| AK en ADS, tiro suelto | −0,4 | +0,1 | +0,2 |
| AK en ADS, ráfaga | +1,0 | +1,0 | −0,2 |
| M4 en cadera, exterior | 0,0 | +0,5 | −0,1 |
| M4 en ADS, exterior | −0,5 | | −2,2 |

Lo que falta:
- AK en cadera y en interior: el video no los tiene. Están estimados con la proporción de la M4.
- La cola aguda del AK queda ~4 dB corta, y el clic del primer tiro 6-8 dB corto entre 800 y 2500 Hz (solo existe la
  variación 01 en los volcados).
- La tabla pide `lfe_01_8ms`, que no está: se usa `lfe_01` alineado por el ataque.
- La cola tardía de la M4 en exterior (150-250 ms) queda 2,5 dB corta.

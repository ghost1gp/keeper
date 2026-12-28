# Sonido de disparo: cómo es en MW19 y receta para cada arma nueva

Medido el 2026-11-30 contra `C:\Users\gusty\Videos\2026-11-30 00-38-53.mp4` (Kastov y M4, exterior urbano, cadera y ADS,
tiros sueltos y ráfagas). Herramientas en `Scripts/video/` (ver "Cómo medir").

## 1. Cómo suena un tiro en MW19 (arma propia)

| Tramo | Qué pasa | Kastov | M4 |
|---|---|---|---|
| 0-15 ms | Chasquido: sube a ~-2 dB en 2 ms, parejo en todas las bandas, poco sub | -2,3 dB | -2,4 dB |
| 15-120 ms | Cuerpo: estampido + **LFE que entra ~15 ms tarde** (el sub salta a su máximo acá) | -4,7 dB | -4,5 dB |
| Corte | El cuerpo dura ~95 ms casi al tope y cae de golpe | -20 dB a 0,12 s | -20 dB a 0,25-0,29 s |
| 0,12-0,4 s | Cola temprana (reflexiones): graves y medios, casi sin agudos | **-16 dB** del golpe | **-13 dB** del golpe |
| 0,4-1,5 s | Cola del entorno | -23 dB | -21 a -27 dB |
| Fin | Cae -40 dB a ~1,0 s (exterior) | | |

- **Mono**: el arma propia, cola incluida, va al centro (correlación L/R 0,99-1,00).
- **Cadencia** (autocorrelación de ráfagas): Kastov 101 ms (594 rpm), M4 75 ms (800 rpm). Iguales en cadera y ADS.
- **ADS vs cadera** (lo que Ghost oye "más fuerte"): casi el mismo nivel (Kastov +1 dB, M4 ~0) pero **más brillante y
  con más sub**: agudos 4-10 kHz +0 a +3,5 dB, aire 10-20 kHz +2,5 a +5 dB, sub +1 a +2 dB. Viene de las capas `_ads`.
- **Primer tiro**: en ráfaga el primero queda ~1 dB arriba del resto (el limitador del juego aplana todo cerca de 0 dB).

## 2. Capas de keeper y para qué sirve cada una

Todas en el Data Asset del arma (`FireSounds`, `Reflections`), ver `Public/MW19WeaponSounds.h`.

| Capa | Archivo IW | Volumen | Nota |
|---|---|---|---|
| Shot | `weap_*_fire_plr_shot_XX` (MWII: `weap_iw9_*_fire_plr_XX` es la cadena completa) | 1,0 | El chasquido y el cuerpo. |
| ShotLFE | `weap_*_fire_plr_lfe` | 1,6 | El sub. No baja en ráfaga. |
| Mech / MechADS | `weap_*_fire_plr_mech(_ads)_XX` | 0,32 | Cerrojo; trae un 2º clic a ~100 ms. |
| FirstShot(ADS) | `weap_*_fire_plr_first_fcg(_ads)` | 0,5 | Solo el 1º del apretón. |
| LowAmmo / LastShot / DryFire | disconnector / last / deadtrig | 0,25-0,5 | Fin de cargador. |
| Reflections | `weap_refl_ar_urb_ext_*` según paredes | `snd_reflScale` **0,35** | Normalizadas a 0 dB en IW: con una pared cerca sonaban tan fuerte como el tiro. |
| Reflections.Distant | `weap_refl_*_dist_*` | `snd_distantScale` **0,5** | Con 1 la cola tardaba 2,4 s en caer 40 dB (MW19: 1,0 s). |
| Ancho de reflexiones | | `snd_reflWidth` **0,05** | MW19 es mono. |
| Atmo | `weap_*_fire_plr_atmo_int1/ext1` | 0,45 | Solo con techo cerca. |
| ADSUp/ADSDown | foley de apuntar | 1,0 | Ya estaba: suena al entrar y salir del ADS. |

## 3. Receta para un arma nueva

1. **Wavs**: buscar sus capas en `D:\Unreal Assets\Sounds` (MWII) o en los `.sabs` (MW19) y cargarlas en `FireSounds` con
   los roles de la tabla (los nombres de rol salen de Greyhound `xrawfiles/weapon_*.all.sabs.csv`).
2. **Importar las capas cercanas sin compresión y cargadas con el nivel** (`Scripts/fire_sounds_pcm_1130.py`: PCM +
   ForceInline). Sin decodificar en tiempo real, sin carga a mitad de partida.
3. **Volúmenes de partida**: los de la tabla. Las reflexiones y la cola ya están bien de forma global (cvars de arriba).
4. **Grabar y comparar contra un video de MW19 del arma**:
   - Video: `Scripts/video/audio_tracks.ps1 -Video <mp4> -OutDir <dir>` (si sale -120 dB: OBS no grabó el juego).
   - keeper: `Scripts/video/keeper_fire_rec.ps1 -Weapon <arma> -Tag a` (5 tiros sueltos en semi, ráfaga, lo mismo en ADS;
     tiempo real, 7.1 mezclado a estéreo por el analizador).
   - Tiros sueltos: `Scripts/video/audio_compare.ps1 -Wav <wav> -From <s> -To <s> -Thr -20` (bloque 0-100 ms, cola
     temprana y larga relativas, caídas). Objetivo: cola temprana -13 a -16 dB, larga -21 a -27 dB, -40 dB a ~1 s.
   - Ráfagas cadera vs ADS: `[AudioAna]::Burst(wav, nombre, t0, t1, periodoMs)` en `audio_ana.cs` (bandas por tiro).
   - Cadencia: `[AudioPeriod]::Run(wav, t0, t1)`.
5. **Si el wav del estampido trae cola larga** (cola temprana muy arriba): `ShotFadeSec` en el Data Asset (o probar en
   vivo con `snd_shotFade 0.25`): corta la cola propia del estampido.
6. **Para ver qué capa suena y cuándo**: `snd_debugLayers 1` escribe `[SNDLAYER]` con cada capa.

## 4. Pendiente / diferencias conocidas

- **Kastov**: su set de MWII (`weap_akilo_*`) tiene el estampido fuerte solo ~40 ms (el AK de MW19, ~95 ms) y una
  joroba a +120-180 ms (LFE + 2º clic de la mecánica): la cola temprana queda ~2-5 dB arriba de MW19 según la variación.
  Es material, no lógica; se arregla con el set de MW19 del AK o retocando LFE/mecánica de esa arma.
- **ADS**: keeper sube 1,5-2,5 dB en ADS (por las capas `_ads` de MWII); MW19 sube menos y más en agudos. Para igualarlo
  hace falta un EQ en ADS (bus del arma).
- **Compresor del arma**: ver sección 5 (activo desde 2026-12-10). Antes (2026-11-30) estaba implementado pero
  apagado. Medido en 100 ms el tiro de MW19 no es más plano que el de keeper, así que no hizo falta.
- Mono: los wavs de la Kastov son estéreo (correlación 0,8-0,97); MW19 ~1,0.

## 5. Bus del arma con DSP nativo (2026-12-10)

Los wavs de IW vienen normalizados a 0 dB y sin la cadena dinámica del motor IW: sumados (estampido + LFE 1,6 + mecánica +
clics) el master pegaba en 0 dBFS y recortaba (M4: ~2400 muestras recortadas en 1 s de ráfaga; MP5: ~12 000 en 5 tiros
sueltos). Ahora todo el disparo propio pasa por un bus con compresor y limitador, más un envío a una reverb de sala.

**Ruteo** (`Scripts/audio/weapon_fire_mix_1210.py` crea los assets y rutea las capas de Kastov, M4 y MP5; en juego
`RouteToWeaponBus` lo asegura para cualquier arma):

```
capas cercanas (Shot, LFE, Mech, First/Low/Last, DryFire, foley, ADS) ─┐
reflexiones (PlayReflectionAt), cola Distant, atmo ────────────────────┼─> SMX_WeaponFire: compresor -> limitador -> master
Shot (y FirstShot a la mitad) ── envío según la sala ─> SMX_WeaponReverb: pasa-altos -> reverb ─┘ (su padre es SMX_WeaponFire)
```

**Árbol de buses:** Master ← `SMX_World` ← {`SMX_WeaponFire` ← `SMX_WeaponReverb`, `SMX_IWWeaponFire`, `SM_WeaponTail`, `SMX_Blast`}. Si un arma suena casi muda, correr `snd_dumpBuses` y leer «Sonido» en `EQUIPMENT.md`: un bus sin padre no se oye y no avisa.

Las cadenas DSP se arman en tiempo de ejecución (`UAudioMixerBlueprintLibrary::AddSubmixEffect`, una vez por dispositivo,
log `[WPNMIX]`): los assets de submezcla quedan vacíos y los parámetros se cambian en vivo por consola.

| Etapa | Parámetro | Valor | cvar |
|---|---|---|---|
| Compresor | umbral / relación / rodilla | -14 dB / 4:1 / 6 dB | `snd_weaponCompThreshold`, `snd_weaponCompRatio`, `snd_weaponCompKnee` |
| | ataque / liberación / lookahead | 4 ms / 70 ms / 2 ms | `snd_weaponCompAttack`, `snd_weaponCompRelease` |
| | detector / enlace / compensación | pico / promedio L-R / +3 dB | `snd_weaponCompGain` |
| Limitador | techo / rodilla | -6 dBFS / 3 dB (suave) | `snd_weaponLimitThreshold`, `snd_weaponLimitKnee` |
| | ataque / liberación / lookahead | 1 ms (mínimo de UE) / 50 ms / 5 ms, envolvente digital | `snd_weaponLimitRelease` |
| Bypass de los dos | | | `snd_weaponComp 0` |
| Reverb de envío | pasa-altos | 250 Hz (state variable, Q 0,7) | `snd_reverbHPF` |
| | interior | decay 0,35 s + 0,08 s/m de pared media (0,45-1,4 s), reflexiones tempranas 0,9, densidad/difusión 0,9 | |
| | exterior | decay 1,9 s (campo abierto) a 1,4 s (cañón urbano), tempranas 0,15, densidad 0,5 | |
| | envío interior | 0,3 × (0,6 a 1 según `EchoGain`) | `snd_reverbSendIndoor` |
| | envío exterior | 0,12 × (1 en cañón urbano a 0,5 en campo abierto) | `snd_reverbSendOutdoor` |
| | apagar / log de sala | | `snd_weaponReverb 0`, `snd_reverbLog 1` (`[WPNREVERB]`) |
| Pitch por tiro | ±2,5 %, el mismo para todas las capas del disparo | | `snd_firePitchVar` |
| Mezcla por capa | LFE 1,6 → 2,26 (+3 dB); mecánica 0,32 → 0,18 (-5 dB) | defaults de `FMW19WeaponFireSounds` | |

**Ojo con el limitador nativo**: no es un techo duro. Con el compresor neutro y el techo en -12 dBFS, el tiro salía con
picos de -6 a -7,6 dBFS (pasa ~5 dB en el transitorio, con o sin modo analógico). Por eso el techo está en -6: los picos
reales del bus quedan en -1 a -3 dBFS.

**Medido** (`keeper_fire_rec.ps1`, proto exterior, tiros sueltos; "limpio" = sin impactos de bala, hitmarker ni casquillos):

| Arma | Antes: cuerpo / pico / recortes ráfaga | Ahora, juego normal | Ahora, limpio: recortes ráfaga |
|---|---|---|---|
| Kastov | -10,3 dB / 0,0 / 685 | -10,7 / -2,7 / 348 | 18 |
| M4 | -8,6 / -0,5..-1,2 / 2449 | -9,2 / -2,1..-3,0 / 1302 | 1 |
| MP5 | -2,9 / 0,0 / 1240 (12 000 en sueltos) | -8,3 / -0,3 / 3 | 1 |

- El nivel medio queda igual o ~0,5 dB abajo, pero sin recortes en el arma: antes el "volumen" salía de saturar el master.
  La cresta del cuerpo es la misma o mayor (M4 en ráfaga 5,9 → 7,0 dB): el golpe se define mejor.
- La reverb suma sobre todo en los canales traseros (MP5: -76 → -38 dB en BL/BR): da la sala sin tapar el estampido.
- Pitch verificado con `snd_debugLayers 1`: tiros seguidos con 1,002 / 0,988 / 1,010, iguales en todas las capas.
- **Pendiente**: en juego normal el master sigue recortando en ráfaga por los **impactos de bala** (3D, wavs a 0 dB, contra
  la pared a pocos metros), el hitmarker y los casquillos, que no pasan por el bus del arma. Hace falta un limitador en el
  master o bajar esas capas. Interior sin medir (proto es exterior).

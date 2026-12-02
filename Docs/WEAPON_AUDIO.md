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
- **Compresor del arma** (`snd_weaponComp`, bus propio con `SubmixEffectDynamicsProcessor`): implementado pero
  apagado. Medido en 100 ms el tiro de MW19 no es más plano que el de keeper, así que no hizo falta.
- Mono: los wavs de la Kastov son estéreo (correlación 0,8-0,97); MW19 ~1,0.

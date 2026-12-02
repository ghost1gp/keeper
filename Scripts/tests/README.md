# Pruebas de keeper

Batería fija para validar cambios. Cada corrida del mismo código da los mismos números: el juego corre con paso de
tiempo fijo (60 Hz) y semilla al azar fija. Los resultados se comparan con `baseline.json`.

**Quién hace qué**
- **Cualquier agente o persona** puede correr las pruebas.
- **Solo Opus** (después de revisar el cambio) actualiza la línea base con `-UpdateBaseline` y edita las suites,
  `run_tests.ps1` o `baseline.json`.
- **Sonnet no toca nada de esta carpeta.** Si una prueba falla, se arregla el juego, no la prueba.

## Correr

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "D:\Unreal Projects\keeper\Scripts\tests\run_tests.ps1"
```

- `-Suite weapon` (o `movement`, `hands`, `hands_m4`, `sway_ads`, `hip_spread`, `stance`, `replays`; varias separadas por coma): solo esas.
- `-RealTime`: sin paso fijo, para ver tirones de carga. No compara contra la base.
- `-UpdateBaseline`: **solo Opus**. Reemplaza en la base las suites que se corrieron.

Tarda unos 10 minutos todo junto. Cierra el juego solo. El informe queda en `Saved/TestReports/report_<fecha>.md`
(primero las que fallan) y el script sale con código 1 si algo falla o falta.

## Qué mide cada suite

| Suite | Qué hace | Métricas principales |
|---|---|---|
| `movement` | Sprint, super sprint, slide, cancel con salto, cancel a sprint, salto, ADS caminando (Kastov) | `move_speed_max`, `move_dist`, `move_rise`, `move_slide_time`, `move_air_time` |
| `weapon` | Ráfaga desde la cadera y en ADS, cargador entero y gatillo en vacío; Kastov y M4 | `recoil_pitch_peak/end`, `recoil_yaw_end`, `shots`, `ads_first/peak/trough`, `snd_*`, `audio_maxch` |
| `hands` | Mano izquierda y fallos de animación: base, inspect entero y cortado, tres combos tryhard, muro (Kastov) | `hand_mean`, `hand_max`, `hand_pop`, `gun_pop`, `rel_pop`, `anim_pop` |
| `hands_m4` | Lo mismo con la M4 | ídem |
| `sway_ads` | ADS caminando en 8 direcciones y quieto 8 s, Kastov y M4 (videos M4-Kastov-ADS-Sway-8dir y kastov-m4-sway-ads) | `sight_x/y` (alza en pantalla, px a 1080p), `sight_osc_x/y` |
| `hip_spread` | Cruz de cadera de la Kastov: quieta, caminando, frenando, girando (video kastov-hip-spread-in-movmnt) | `spread_px`, `spread_px_max` (px a 1080p) |
| `stance` | Cuerpo a tierra: tirarse, arrastrarse adelante y de costado, frenar, levantarse (Kastov) | `hand_*`, `*_pop`, `move_*` |
| `replays` | Cada grabación de `recordings/*.rec` | todas |

Definición de cada métrica: comentario de `ResetStepMetrics` en `Source/keeper/Private/MW19AutoTest.cpp`.
- `hand_*`: cm de la muñeca izquierda a su agarre, solo con la mano en el arma.
- `*_pop`: salto máximo de un cuadro a otro (cm). `rel_pop` = cuánto se despegó la mano del arma en un cuadro.
- `ads_*`: cuánto se agranda el alza en pantalla (distancia en reposo / distancia con el golpe), como en `Docs/GUN_FEEL.md`.

## Grabar una sesión jugando

1. Doble clic en `Scripts/tests/grabar_sesion.bat` (abre `proto` con paso fijo a 60 Hz).
2. Tecla **`´`** (la del acento): empieza a grabar (aparece "GRABANDO" arriba). Jugá. **`´`** de nuevo: termina.
   Se guarda en `Saved/Recordings/sesion_<fecha>.rec`.
   - Si la tecla no responde: consola, `cg_recordKeyLearn 1`, apretá la tecla, anotá el "codigo" que aparece y poné
     `cg_recordKeyCode <codigo>`. También sirven `cg_record start` / `cg_record stop`.
3. Para repetirla: `cg_replay sesion_<fecha>` (en ese momento el teclado y el mouse se ignoran).
4. Para sumarla a la batería: copiar el `.rec` a `Scripts/tests/recordings/` con un nombre en minúsculas (Opus), y
   correr `run_tests.ps1 -Suite replays -UpdateBaseline`.

Una grabación guarda posición, mirada, velocidad, arma, munición, ADS y semilla al empezar, y la repetición arranca
igual. Para que la repetición sea exacta hay que grabar desde `grabar_sesion.bat`; si se graba en el editor, avisa en
pantalla. Probado: repetición contra grabación, 0,04 cm de diferencia en la posición final.

## Agregar una prueba (solo Opus)

Una línea por paso de `cg_autoTest` en `suites/<suite>.txt`. Un paso con `name=<etiqueta>` mide y publica sus
métricas; poné `seed=1` en cada paso medido. Después, `run_tests.ps1 -Suite <suite> -UpdateBaseline`, y revisá el
informe antes de commitear.

## Tirones (cuadros lentos)

Con paso fijo los tirones no cambian los números (el juego avanza 1/60 s por cuadro aunque el cuadro tarde más), así
que la batería no los ve. Para medirlos, una corrida en tiempo real y este análisis del log:

```bash
gawk -f "D:/Unreal Projects/keeper/Scripts/tests/hitches.awk" "D:/Unreal Projects/keeper/Saved/Logs/<log>.log"
```

Lista cada cuadro de más de 40 ms y si coincide con una carga de zona del mapa o una carga bloqueante. Referencia
(2026-11-29, recorrido con esprint, slide, disparo, recarga y cambio a la M4): antes 7 cuadros lentos (peor 1,08 s);
con la precarga de assets y el mapa entero cargado al empezar (`cg_loadWholeMap 1`), ninguno.

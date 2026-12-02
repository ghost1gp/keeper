# Tasks

Para compilar, el editor tiene que estar cerrado (Live Coding bloquea `Build.bat`). Hay un commit por grupo.

## 1. Medición de referencia (antes de tocar código)

- [x] 1.1 Grabar con `cg_autoTest` (`-benchmark -fps=60`, `cg_fireLog 1`) una ráfaga ADS de la M4 de un cargador sin compensar, una ráfaga en cadera y un tiro aislado, 3 veces cada una. Guardar los logs `[FIRELOG]`/`[SIGHTPX]` en `Saved/ref/recoil-por-arma/antes/` y verificar que la subida por bala, la vuelta (~0,5 s) y la parte que queda (~12 %) se pueden leer de los logs.
- [x] 1.2 Lo mismo con la Kastov (ADS y cadera). Verificar que existen los 6 logs de la Kastov en la misma carpeta.
- [x] 1.3 Buscar usos de `cg_kickSpring`, `cg_kickSpringJitter`, `cg_kickMinTime`, `cg_recoilRecover`, `cg_adsSightSag` y `cg_flinchWeaponScale` en `Config/`, `Scripts/`, `Docs/` y las secuencias de autotest. Verificar que hay una lista anotada en la carpeta de referencia (vacía si no hay usos).

## 2. Recuperación por arma (weapon-recoil: "Recuperación con velocidad y forma del arma", "Valores por arma con override de prueba")

- [x] 2.1 Agregar `RecoverRampSec` (0,07) y `RecoverTauSec` (0,11) a `FWeaponRecoilStats` (categoría Recoil|Recuperación) y verificar que compila y que los dos campos aparecen en `DA_Weapon_M4` con esos valores sin re-guardar el asset.
- [x] 2.2 Agregar al WeaponComponent un helper de override equivalente a `FeelOv`, pasar `cg_recoilRecoverRamp`/`cg_recoilRecoverTau` a -1 y leer el stat del arma en la recuperación. Verificar en juego que `cg_recoilRecoverTau 0.3` alarga la vuelta de todas las armas y que con -1 vuelve al valor del arma.
- [x] 2.3 Actualizar la tabla de `Docs/GUN_FEEL.md` (o una sección de recuperación) con los dos campos y sus variables. Verificar que los nombres coinciden con los del código.

## 3. Forma del kick entre tiros por arma (weapon-recoil: "Subida continua entre tiros")

- [x] 3.1 Agregar `AimKickSpring` (0,8), `AimKickSpringJitter` (0,12) y `AimKickMinTimeSec` (0,06) a `FWeaponFeelStats` (categoría Mira) y verificar que compila y que entran en la mezcla de `UpdateWeaponFeel` (log `[FEEL]` o breakpoint al cambiar de arma).
- [x] 3.2 Pasar las tres variables a -1 con `FeelOv` en `StepShotKicks` y en el camino del resorte viejo (`KickSmoothingMs`). Verificar con `cg_fireLog` que con -1 la subida por cuadro de la M4 en ADS es igual a la de 1.1 y que `cg_kickSpring 2.2` la cambia.
- [x] 3.3 Agregar los tres campos a la tabla de `Docs/GUN_FEEL.md` y verificar que los nombres coinciden con el código.

## 4. Hundimiento del poste en ADS por arma (weapon-feel: "Hundimiento de la mira en ráfaga ADS")

- [x] 4.1 Agregar `ADSSightSagPerShotDeg` (0,02), `ADSSightSagMaxDeg` (0,21) y `ADSSightSagReturnSec` (0,15) a `FWeaponFeelStats` (categoría Mira ADS) y pasar `cg_adsSightSag*` a -1. Verificar con `[SIGHTPX]` que en ráfaga ADS de la M4 el poste baja ~10 px como máximo (1080p), igual que en 1.1, y que `cg_adsSightSagMax 0.5` lo hunde más.
- [x] 4.2 Verificar que `cg_adsFrontPostMaxPx` (10 px) sigue limitando el poste con un hundimiento grande (`cg_adsSightSagMax 1`): el poste no pasa de 10 px.
- [x] 4.3 Agregar los campos a `Docs/GUN_FEEL.md` y verificar que los nombres coinciden con el código.

## 5. Flinch por arma (weapon-recoil: "Flinch según el arma")

- [x] 5.1 Agregar `FlinchWeaponScale` (0,05) a `FWeaponRecoilStats`, pasar `cg_flinchWeaponScale` a -1 y aplicar `escala × (1 − clamp(FlinchResistance, 0, 1))` en `ApplyFlinch`. Verificar con el log `[FLINCH]` (Verbose) que 34 de daño da 0,34° con la M4 sin resistencia (`cg_flinchWeaponScale` con resistencia 0), ~0,10° con la Kastov (0,7) y ~0,08° con la M4 (0,77, panel del 2026-11-29).
- [x] 5.2 Actualizar el comentario de `FlinchResistance` en `WeaponStats.h` (ya no "queda guardado") y la sección de flinch de `Docs/GUN_FEEL.md`. Verificar que el texto describe la fórmula implementada.

## 6. Presets y override

- [x] 6.1 En `cg_feelPreset sniper`, poner valores de partida para los campos nuevos de feel (kick más lento, hundimiento mayor), marcados como no calibrados. Verificar que `cg_feelPreset sniper` y después `off` deja el Data Asset intacto (sin cambios en `git status`).
- [x] 6.2 Actualizar en scripts, ini o autotests los usos encontrados en 1.3 que dependían del valor viejo de una variable. Verificar que cada uno sigue dando el mismo resultado (o que ya no hacía falta).

## 7. Receta para armas nuevas

- [x] 7.1 Reescribir el paso 3 de "Pasos para una arma nueva" en `Docs/POLISH_PLAYBOOK.md` con la receta completa: panel → zoom de ADS → px de cadera/ADS (`AimKickScale`, `ADSRecoilScale`, sesgos) → rampa, parte que queda y vuelta → recuperación y flinch del tipo → feel desde `cg_feelPreset` → pasar valores al DA → verificar con `cg_fireLog`/`[SIGHTPX]`. Verificar que cada campo y variable que nombra existe en el código.
- [x] 7.2 Agregar a `Docs/GUN_FEEL.md` la lista de qué queda global a propósito (cadencia de anim, `cg_adsFrontPostMaxPx`, `bg_viewKick*` base) y por qué. Verificar contra las cvars que quedan con default distinto de -1.

## 8. Verificación integral (spec: "Sin regresión en las armas calibradas")

- [x] 8.1 Repetir las grabaciones de 1.1 y 1.2 en `Saved/ref/recoil-por-arma/despues/` y comparar: subida por bala, rampa de las 2 primeras, vuelta y parte que queda, dentro de la variación al azar (promedio de 3). Verificar que no hay diferencias fuera del azar en M4 ni Kastov (salvo el flinch).
- [x] 8.2 Cambiar de M4 a Kastov y al revés en medio del juego. Verificar que el arma no da saltos y que el log de mezcla muestra los campos nuevos yendo al valor del arma.
- [x] 8.3 Probar a 60 y a 144 fps (y con un enganche forzado: `t.MaxFPS 5` un momento en ráfaga). Verificar que el recoil y los resortes no se disparan ni cambian de forma.

## Workflow follow-up

- Archivar el cambio cuando Ghost lo pruebe en juego y confirme el flinch de la Kastov.

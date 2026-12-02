# Design

## Context

Ver `proposal.md` (Why). Estado actual del código:

- **Mecánico** (mueve la mira de verdad): `UMW19WeaponComponent::FireShot` calcula el kick por bala con
  `FWeaponRecoilStats` (copiado desde las stats agregadas del arma en `ApplyStatModifiers`, así que las piezas pueden
  modificarlo). La recuperación corre en el Tick del componente y usa dos cvars globales:
  `cg_recoilRecoverRamp` (0,07 s) y `cg_recoilRecoverTau` (0,11 s).
- **Reparto del kick en el tiempo**: lo hace `AMW19Character::StepShotKicks` con `AimKickSpread`/`AimKickPunch` de
  `FWeaponFeelStats`, pero `cg_kickSpring`, `cg_kickSpringJitter` y `cg_kickMinTime` son globales.
- **Visual**: resortes del viewmodel y de la cámara con `FWeaponFeelStats` (`CurrentFeel`). `UpdateWeaponFeel` mezcla
  **por reflexión todos los float** del struct hacia los del arma nueva (`cg_feelBlendTime`). `cg_feelPreset` arma un
  `FWeaponFeelStats` completo. El hundimiento del poste en ADS (`cg_adsSightSag*`) es global.
- **Flinch**: `ApplyFlinch` = `clamp(daño · bg_viewKickScale, min, max) · cg_flinchWeaponScale` (0,05 global, el
  valor de rifles de los GSC de MW19). `FWeaponRecoilStats::FlinchResistance` se guarda (Kastov 0,7 = "flinch recibido
  0,3x" del panel) pero no se usa.
- Las cvars de feel siguen la convención `FeelOv`: -1 = stat del arma, otro valor = lo pisa.

## Goals / Non-Goals

**Goals:**
- Cada parámetro que cambia de un arma a otra vive en el Data Asset del arma y respeta la convención -1.
- La M4 y la Kastov no cambian de comportamiento en el recoil (la única excepción buscada es el flinch de la Kastov,
  ver Decisiones).
- Cero cambios en el AnimGraph y ningún asset que haya que re-guardar a mano para que compile y funcione igual.

**Non-Goals:**
- Que las piezas modifiquen el feel (el feel sigue fuera de `FWeaponAggregatedStats`).
- Valores calibrados para SMG/tirador: los presets siguen siendo puntos de partida.
- Mezclar los parámetros de recuperación al cambiar de arma (la recuperación no es una señal continua visible: el
  cambio de arma ya corta la ráfaga).

## Decisions

### 1. Qué parámetro va a qué struct: según quién lo lee y si tiene que mezclarse

| Parámetro (cvar actual) | Destino | Por qué |
|---|---|---|
| `cg_kickSpring`, `cg_kickSpringJitter`, `cg_kickMinTime` | `FWeaponFeelStats` (Mira) | Los lee el Character junto a `AimKickSpread`/`AimKickPunch`, que ya están ahí. Al ser float del struct entran solos en la mezcla por reflexión y en los presets. |
| `cg_adsSightSagPerShot`, `cg_adsSightSagMax`, `cg_adsSightSagReturn` | `FWeaponFeelStats` (nueva categoría Mira ADS) | Son del viewmodel en ADS, los lee el Character y conviene que se mezclen al cambiar de arma. |
| `cg_recoilRecoverRamp`, `cg_recoilRecoverTau` | `FWeaponRecoilStats` | Los lee el WeaponComponent, que ya recibe `FWeaponRecoilStats`. Quedan al lado de los controles °/s del panel y una pieza podría tocarlos en el futuro. |
| `cg_flinchWeaponScale` | `FWeaponRecoilStats::FlinchWeaponScale` (nuevo) | Es la escala del tipo de arma de IW (AR 0,05, pistola 0,25, DMR 0,2, sniper 0,85). |

Alternativa descartada: un struct nuevo `FWeaponRecoilTimingStats`. Habría que mezclarlo y exponerlo aparte, y no
gana nada frente a dos structs que ya tienen dueño claro.

Alternativa descartada: meter todo en `FWeaponRecoilStats`. Los parámetros del Character perderían la mezcla
automática al cambiar de arma y los presets.

### 2. Defaults = valores actuales de las cvars

Los campos nuevos toman como default el valor actual de su cvar (0,8 / 0,12 / 0,06 / 0,02° / 0,21° / 0,15 s /
0,07 s / 0,11 s / 0,05). Unreal carga con el default del struct las propiedades que un asset no tiene serializadas,
así que `DA_Weapon_M4` y `DA_Weapon_Kastov762` quedan igual sin re-guardarlos. Las cvars pasan a default -1.

### 3. Flinch = escala del tipo × (1 − FlinchResistance)

`FlinchWeaponScale` reproduce lo de IW por tipo de arma y `FlinchResistance` es el dato del panel de cada arma. Se
multiplican, con `FlinchResistance` recortado a [0, 1]. **Cambio buscado:** cada arma recibe lo que dice su panel. La
Kastov (0,7 = "flinch recibido 0,3x") pasa al 30 % del flinch de hoy y la M4 (0,77 = "estremecimiento recibido x0,23",
captura de Ghost del 2026-11-29) al 23 %. La M4 tenía el 0,7 de la Kastov porque su Data Asset se creó duplicándolo; se
corrigió con `Scripts/m4_panel_1129.py`. Si en juego se siente doble reducción, se corrige con `cg_flinchWeaponScale`
sin tocar el código.

Alternativa descartada: dejar `FlinchResistance` sin uso. Es un dato real del panel que ya está cargado.

### 4. Convención de override uniforme

Todas las cvars movidas usan la misma regla de `FeelOv`: menor que 0 = manda el arma. El WeaponComponent necesita
una función equivalente (hoy `FeelOv` es `static` del Character). Se mantiene el nombre de cada cvar, así los
comandos de prueba que ya se usan (`set=cg_kickSpring=...` en `cg_autoTest`) siguen sirviendo.

### 5. Presets

`cg_feelPreset` ya copia un `FWeaponFeelStats` entero, así que los campos nuevos de feel entran con su default (AR).
Solo se ajusta `sniper`, con un hundimiento de poste mayor y un kick más lento (`KickSpring` más bajo), marcado como
no calibrado. Los parámetros de recuperación no entran en los presets, porque viven en `FWeaponRecoilStats`.

### 6. Verificación contra la medición existente

Se repite la ráfaga ADS de la M4 de `bad9daf`/`9cb537c` con `cg_fireLog` y `[SIGHTPX]` antes y después del cambio.
La curva por cuadro tiene que dar igual dentro del azar (`KickRandomness`, jitter), con el mismo seed del autotest si
está disponible y si no comparando promedios de 3 ráfagas.

## Risks / Trade-offs

- [La cvar sigue con su valor viejo en un `.ini` o en un script de prueba] → buscar `cg_kickSpring`,
  `cg_recoilRecover`, `cg_adsSightSag`, `cg_flinchWeaponScale` en `Config/`, `Scripts/` y en las secuencias de
  `cg_autoTest` antes de cerrar el cambio.
- [Con `cg_adsFireFromSight 1` la bala sale del poste, así que el hundimiento por arma también mueve un poco hacia
  dónde va la bala] → se acepta. Es lo que mide el video y el límite `cg_adsFrontPostMaxPx` (10 px) sigue arriba de
  todo.
- [Con la mezcla por reflexión, un cambio de arma a mitad de ráfaga mezcla también `KickSpring`] → no se puede
  disparar mientras se cambia de arma. No hace falta nada.
- [Doble reducción de flinch en la Kastov] → ver Decisión 3. Se ajusta por cvar y, si hace falta, se cambia la
  interpretación en el DA, no en el código.
- [Más campos en el DA, más difícil de leer] → categorías del editor (Mira, Mira ADS, Recuperación, Flinch) y la tabla
  de `Docs/GUN_FEEL.md` actualizada.

## Migration Plan

1. Agregar los campos con defaults = cvars actuales y pasar las cvars a -1.
2. Compilar con el editor cerrado (Live Coding bloquea `Build.bat`).
3. Medir la M4 antes y después (Decisión 6). Si difiere, revisar ese paso antes de seguir.
4. Actualizar `Docs/GUN_FEEL.md` y `Docs/POLISH_PLAYBOOK.md`.
5. Rollback: revertir el commit. No hay assets re-guardados, así que no hay nada más que deshacer.

## Open Questions

- Qué valores reales tienen las clases nuevas (SMG, tirador, pistola). Se responde con el video de cada arma cuando
  se agregue y no cambia esta estructura.

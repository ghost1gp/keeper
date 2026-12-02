# Proposal

## Why

El recoil, los resortes del viewmodel y el golpe de cámara se calibraron con la M4 contra los videos de MW19, y casi
todo ya vive en el Data Asset de cada arma (`FWeaponRecoilStats` + `FWeaponFeelStats`). Pero todavía quedan
parámetros globales (variables de consola) que se ajustaron a la cadencia y al comportamiento de un AR de ~800 rpm.
Antes de sumar armas de otra clase (SMG, tirador, pistola) hace falta que todo lo que define el recoil sea por arma y
que haya una receta repetible para calibrar cada arma nueva contra su video; si no, cada arma nueva hereda los valores
de la M4 sin que nadie lo note.

## What Changes

- Pasar al Data Asset del arma los parámetros que hoy son globales y dependen del arma:
  - forma del kick entre tiros (`cg_kickSpring`, `cg_kickSpringJitter`, `cg_kickMinTime`);
  - curva de recuperación (`cg_recoilRecoverRamp`, `cg_recoilRecoverTau`);
  - hundimiento del poste en ráfaga ADS (`cg_adsSightSagPerShot`, `cg_adsSightSagMax`, `cg_adsSightSagReturn`);
  - escala del flinch por tipo de arma, usando el campo `FlinchResistance` que hoy se guarda sin uso.
- Las variables de consola de esos parámetros pasan a la convención ya usada por `FWeaponFeelStats`: -1 = manda el
  stat del arma; otro valor lo pisa para probar en vivo.
- Los valores por defecto de los campos nuevos son los actuales: la M4 y la Kastov tienen que dar la misma curva de
  ráfaga medida que hoy (sin regresión).
- Los parámetros nuevos entran en la mezcla al cambiar de arma (`cg_feelBlendTime`) y en `cg_feelPreset`.
- Dejar escrita la receta de calibración de un arma nueva (panel → zoom de ADS → px de cadera/ADS → rampa y retorno →
  feel desde un preset → verificación), con las herramientas de medición (`cg_fireLog`, `[SIGHTPX]`, `cg_autoTest`).
- Sin alcance en este cambio: patrones de recoil por curva (`VerticalPatternCurve`/`HorizontalPatternCurve`), que las
  piezas modifiquen el feel, y agregar armas nuevas o calibrar los presets SMG/tirador contra video.

## Capabilities

### New Capabilities
- `weapon-recoil`: retroceso mecánico por arma: cuánto y cómo se mueve la mira con cada tiro (kick del panel, rampa
  por bala, postura, cadera vs ADS, sesgo lateral), cómo se reparte en el tiempo, cómo se recupera (control, parte que
  no vuelve, compensación del jugador) y el flinch al recibir daño.
- `weapon-feel`: respuesta visual por arma, que no cambia dónde va la bala: resortes del viewmodel, impulso por bala,
  golpe y roll de cámara, atraso al girar, respiración, codo, hundimiento del poste en ADS, mezcla al cambiar de arma
  y la convención de override por variable de consola.

### Modified Capabilities
<!-- Ninguna: el proyecto todavía no tiene specs. -->

## Impact

- Código: `Source/keeper/Public/WeaponStats.h` (`FWeaponRecoilStats`, `FWeaponFeelStats`),
  `Source/keeper/Private/MW19WeaponComponent.cpp` (FireShot, recuperación),
  `Source/keeper/Private/MW19Character.cpp` (StepShotKicks, hundimiento del poste, flinch, mezcla y presets).
- Assets: `DA_Weapon_M4` y `DA_Weapon_Kastov762` (campos nuevos con los valores actuales; hay que quitar el solo
  lectura de Git LFS antes de guardarlos).
- Docs: `Docs/GUN_FEEL.md` y la sección "Pasos para una arma nueva" de `Docs/POLISH_PLAYBOOK.md`.
- Verificación: la ráfaga ADS de la M4 medida (~21 px las 2 primeras balas, ~10 px después, ~12 % que no vuelve)
  tiene que repetirse igual después del cambio.

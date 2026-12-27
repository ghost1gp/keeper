# Vida, daño y muerte (2026-12-27)

Código: `MW19CharacterHealth.cpp`, `MW19HUDDamage.cpp`, `MW19Combat.h`. Números de los scripts mp de MW19 (1.64.5) y de dos videos:
`2026-12-26 21-04-33` (MW19) y `2026-12-09 01-00-02` (MWII, el arco y la tabla de atacantes).

| Qué | Valor | De dónde |
|---|---|---|
| Vuelve la vida | 5 s sin daño, después 40 por segundo | `healthoverlay.gsc` (1/50 cada 0,05 s) |
| Caída que lastima / que mata | 508 cm / 952,5 cm, lineal | `globallogic.gsc` (200 y 375 unidades) |
| Puertas de la muerte | entra < 55 %, sale > 80 % | `scr_br_deathsdoor_enter_pct / exit_pct` |
| Respiración de dolor | a 0,5 s y cada 1,7 s | `playerbreathingpainsound` |
| Arco de dirección | 376 px de la mira, 19 px, ±17° visibles; 3,2 s + 1 s | video MWII |
| Vista de muerte | corte a los ojos mirando al que te mató, cae a 37 cm en 0,2 s, 2,4 s | video MW19, 106,58 s |
| Tinte de muerte | (74, 0, 0) al 84 %, se va en 0,2 s | video MW19 |
| Reaparición | 5 s, o F desde el segundo 1 | del juego |

La altura de la caída sale de la velocidad al tocar el piso (v² / 2g): vale igual para caídas, saltos y saltos desde el slide.

## Imágenes y sonidos
- `Scripts/import_health_assets.py`: `ui_player_pain_*`, `ui_player_death_*` (texturas de MW19) y sonidos de carne y puertas de la muerte.
- `Scripts/ui_stage.py` + `Scripts/import_ui_stage.py`: iconos de partida y equipo (los .dds BC7 pasan a PNG con Pillow).
- El color se apaga por `UMW19LookSubsystem::SetPain`; con `cg_look 0` o en el nivel frontend no cambia.

## Red
La vida la lleva el servidor (`Health` replicada). El dueño recibe `Client_DamageFeedback` (cuánto, de dónde, tipo). `FMW19KillInfo` viaja con
`Multicast_Die`: quién mató, con qué, daño e impactos.

## Bots
En el servidor un bot es "local" para el motor. Para lo que es de la persona de la máquina (HUD, cámara, sonidos 2D) va `IsLocalHuman()`.

## Pruebas
- `cg_hurt <daño> [desde] [zona] [distancia] [otro]`, `cg_hurtOther <daño>`, `cg_drop <cm>`, `cg_killSelf [zona] [desde]`.
- `cg_deathCam 0`: cámara siempre de atrás. `cg_painOverlay`, `cg_damageArc`, `cg_healthRegenDelay`, `cg_healthRegenRate`, `cg_fallDamageMin/Max`.

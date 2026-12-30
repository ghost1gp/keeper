# Velocidad de sprint por arma (2026-12-29)

Ghost: con la MP5 se corría más lento que con la Kastov, y no tiene lógica. Cada arma venía de una tabla distinta:

| Arma | Antes (m/s) | De dónde salía | Ahora | Medido en el juego |
|---|---|---|---|---|
| Kastov 762 | 6,10 | velocidad real | **6,10** | 610 cm/s |
| AR15 | 6,92 | ficha del juego (infla los sprints ~10 %) | **6,18** | 618 |
| MP5 | 5,60 | suelto | **6,33** | 633 |
| Cuchillo | tabla de MWIII, y en el juego quedaba en 5,50 | nunca se calculaba | **6,80** | 680 |
| Puños | igual que el cuchillo | igual | **6,80** | sin medir (mismo camino) |

- Referencia: video de MW19, minimapa registrado cuadro a cuadro (`Scripts/video/minimap_speed.py`), llevado a m/s con la AR15
  a 4,70 trotando. Orden de más lenta a más rápida: rifle de batalla, fusil, subfusil, sin arma.
- Se aplica con `Scripts/movement/sprint_speeds.py` (Data Assets, `Stats.Mobility`). El sprint táctico tiene valores en la misma
  escala pero sigue apagado (`cg_superSprint 0`).
- **Falla de fondo del cuchillo y los puños**: `RecalculateStats()` solo se llamaba al montar una pieza. Un arma sin piezas
  nunca calculaba sus stats y corría con 5,50 por defecto. Ahora se llama siempre en `InitializeWeapon`.
- Para verlo: el registro escribe `[SPEED]` en cada cambio de arma.

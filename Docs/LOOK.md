# Imagen cinematográfica: MW19 / MWII (2026-12-27)

`cg_look 0` sin gradación, `1` MW19 (por defecto), `2` MWII. `cg_lookSet <campo> <valor>` ajusta en vivo. Código: `MW19Look.cpp`.
No modifica los mapas: al arrancar crea un volumen de posproceso y multiplica sol, cielo y rebote. El actor con la etiqueta `MW19Look.Off` lo apaga (el nivel frontend trae su propia luz).

## Por qué MW19 se ve así
1. **Está mucho más oscuro de lo que parece.** La mediana de los videos es 76 de 255; keeper estaba en 152.
2. **Sombras abiertas y de borde blando.** Ver «Ronda 2»: con sol ×1,8 y rebote ×0,5 quedaba contraste de maqueta.
3. **Los negros no llegan a cero** (percentil 1 = 10).
4. **Poco color** (saturación 18 %), sombras casi neutras y luces apenas cálidas.
5. Viñeta, bloom y grano suaves.

## Medición (percentiles de luminancia, Armistice, 6 vistas)
| | p1 | p5 | p25 | p50 | p75 | p95 | p99 | sat % | croma |
|---|---|---|---|---|---|---|---|---|---|
| MW19 (video) | 10 | 20 | 52 | 76 | 105 | 229 | 237 | 18 | 7,0 |
| keeper antes | 23,5 | 41,5 | 114 | 152 | 183 | 216 | 229 | 13,4 | 7,1 |
| ronda 1 (2026-12-27) | 12,5 | 19,1 | 53 | 84 | 124 | 196 | 208 | 17,0 | 7,5 |
| ronda 2 (2026-12-30) | 15,8 | 28,5 | 66 | 91 | 116 | 164 | 180 | 22,4 | 8,6 |
| **ronda 3 (2026-12-30)** | 8,6 | 19,6 | 54 | 80 | 105 | 158 | 176 | 25,5 | 9,0 |

Las luces altas quedan más bajas que en el video porque ahí el cielo es blanco nublado y el de Armistice es azul.

## Ronda 2 (2026-12-30, pedido de Ghost)
| | Ronda 1 | Ronda 2 |
|---|---|---|
| Reflejos (`r.ReflectionMethod`) | 0 | 1 (Lumen) |
| Sol | ×1,8, 5750 K | ×1,2, 5700 K, disco de 2,5° como mínimo (penumbra) |
| Rebote | ×0,5 | ×1,1 |
| Talón de la curva / `Lift` | 0,55 / 0,006 | 0,44 / 0 |
| Exposición local sombras / luces | 0,95 / 0,95 | 0,55 / 0,65 |
| Saturación general / sombras | 0,9 / 1 | 0,87 / 0,90 |
| Bruma (`Mie`) | la del mapa | 0,02 como mínimo |
| Piso de exposición (`EVMin`) | -0,5 | -2 |

- `EVMin` no estaba en el pedido: con el rebote nuevo los interiores tocaban ese piso. Mediana de King 51 → 77 (referencia 68), Killhouse
  51 → 78 (referencia 88). Armistice no cambia.
- A la vista: se ve el detalle en la sombra, el piso ya no parece helado y el arma no sale plateada bajo techo.
- **En números no está más cerca de MW19**: sombras más claras y luces más bajas que el video (p95 164 contra 229). Variante probada que
  acerca hasta p75: `Mie 0.03`, `EV -0.45`, `Slope 1.1`, `Shoulder 0.16` → 9 / 20 / 54 / 79 / 105 / 158 / 175.
- El disco de 2,5° también desdibuja la reja que el tragaluz proyecta en King y Killhouse, nítida en las referencias.
- Costo (12 jugadores, 1080p, editor `-game`): Armistice 15,0 → 16,0 ms por cuadro (p99 20,3 → 23,4); Shipment 16,6 → 17,4.

## Ronda 3 (2026-12-30)
Sobre la ronda 2: `EV -0.45`, `Slope 1.1`, `Shoulder 0.16`, `Mie 0.03`, `EVMin -4`. Talón 0,44 y exposición local 0,55 / 0,65 sin cambios.

| p5 / p25 / p50 / p75 / p95 | MW19 (capturas) | Ronda 2 | Ronda 3 |
|---|---|---|---|
| Shipment | 21 / 49 / 86 / 147 / 213 | 40 / 72 / 95 / 125 / 195 | 30 / 61 / 84 / 115 / 194 |
| Killhouse | 49 / 71 / 88 / 110 / 175 | 28 / 54 / 78 / 102 / 167 | 25 / 52 / 78 / 104 / 181 |
| King | 24 / 44 / 68 / 97 / 170 | 38 / 59 / 77 / 103 / 188 | 33 / 55 / 75 / 104 / 199 |

- Con `EVMin -2` la curva nueva aplastaba el cuarto de madera de Killhouse (píxeles por debajo de 16: de 12 % a 25 %). Más rebote, cielo o
  exposición local movían poco; bajar el piso a -4 lo deja en 6 % y no toca Armistice ni Shipment.
- **No poner en `[RendererSettings]` cvars que maneja la calidad gráfica** (`r.Lumen.Reflections.Allow`, `…ProbeResolution`): ese archivo
  manda sobre la opción elegida y la traba. Se quitaron las dos; comprobado que «Reflejos» en 0 apaga los de Lumen. En Épico (3) valen
  1 y 32, igual que cuando estaban fijas; en Alto (2) las sondas bajan a 16.

## Ronda 4 (2026-12-30): aire, contacto y tono partido
Pedido de Ghost: la imagen se veía "limpia y al vacío". Los valores comunes están en `GDefaults`, los de cada mapa en `GMapLooks` (`MW19Look.cpp`).

| | Todos | Shipment | Killhouse | King |
|---|---|---|---|---|
| Dispersión del sol en la niebla | ×3 | ×2,5 | ×3,5 | ×3,5 |
| Extinción / brillo hacia la cámara | 1,5 / 0,7 | 1,2 / 0,7 | 1,5 / 0,7 | 1,5 / 0,7 |
| Densidad de la niebla del mapa | ×1 | ×0,26 | ×2,5 | ×2,5 |
| Disco del sol | 2,5° | 2,5° | 0,85° | 0,85° |
| Cielo (intensidad, tinte) | ×1,5, neutro | ×1,5, (0,93 1 1,2) | ×2, (0,85 1 1,42) | ×2, (0,85 1,03 1,57) |

Oclusión 0,95 / 120 cm / 2,2; sombra de contacto del sol 0,1; tinte del sol (1, 0,92, 0,80); sombras (0,95 0,98 1,04), luces (1,03 1 0,95).

| p5 / p25 / p50 / p75 / p95 | MW19 | Ronda 3 | Ronda 4 |
|---|---|---|---|
| Shipment | 21 / 49 / 86 / 147 / 213 | 30 / 61 / 84 / 115 / 194 | 26 / 63 / 91 / 122 / 204 |
| Killhouse | 49 / 71 / 88 / 110 / 175 | 25 / 52 / 78 / 104 / 181 | 26 / 55 / 82 / 104 / 173 |
| King | 24 / 44 / 68 / 97 / 170 | 33 / 55 / 75 / 104 / 199 | 36 / 56 / 79 / 115 / 190 |

Azul sobre rojo en sombras / luces: Shipment MW19 0,85 / 0,95, antes 1,10 / 0,91, ahora 0,93 / 0,86. Killhouse MW19 0,91 / 0,90, antes
0,65 / 0,82, ahora 0,81 / 0,84. King MW19 0,79 / 0,80, ahora 0,80 / 0,86. Armistice: mediana 80, igual que antes.

- **`WhiteTemp` 5900 enfría**: en UE por debajo de 6500 la imagen va al azul. El calor sale del tinte del sol.
- **Lumen ignora la oclusión del volumen** salvo con `r.Lumen.ScreenProbeGather.ShortRangeAO=0` y `r.Lumen.DiffuseIndirect.SSAO=1`:
  `UseVolumeAO` los cambia por código. La iluminación global de pantalla (SSGI) y Lumen son excluyentes: quedó Lumen.
- El cielo de Killhouse y King está puesto cálido en el mapa: por eso el tinte frío es más fuerte ahí.
- Costo (editor `-game`, 1080p, sin bots, placa): Shipment 14,4 → 15,4 ms; Killhouse 14,9 → 15,1 (ya tenía niebla volumétrica).
- `cg_lookSet` acepta también `suntint`, `skytint`, `fogtint`, `shadow` y `high` con tres números.

## Nivel frontend
Exposición manual por zona. Con el banco de la armería comparado contra las capturas (p25 / p50 / mesa):
- Equipo: MW19 19 / 40 / 78, keeper 21 / 51 / 74.
- Elegir arma: MW19 31 / 67 / 81, keeper 23 / 57 / 77.

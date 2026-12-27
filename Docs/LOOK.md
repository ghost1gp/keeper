# Imagen cinematográfica: MW19 / MWII (2026-12-27)

`cg_look 0` sin gradación, `1` MW19 (por defecto), `2` MWII. `cg_lookSet <campo> <valor>` ajusta en vivo. Código: `MW19Look.cpp`.
No modifica los mapas: al arrancar crea un volumen de posproceso y multiplica sol, cielo y rebote. El actor con la etiqueta `MW19Look.Off` lo apaga (el nivel frontend trae su propia luz).

## Por qué MW19 se ve así
1. **Está mucho más oscuro de lo que parece.** La mediana de los videos es 76 de 255; keeper estaba en 152.
2. **Contraste sol/sombra fuerte.** El sol sube (×1,8, 5750 K) y el rebote baja (×0,5): la sombra es sombra, sin relleno parejo.
3. **Los negros no llegan a cero** (percentil 1 = 10): hay un piso de luz (`Lift`).
4. **Poco color** (saturación 18 %), sombras casi neutras y luces apenas cálidas.
5. Viñeta, bloom y grano suaves.

## Medición (percentiles de luminancia, Armistice, 6 vistas)
| | p1 | p5 | p25 | p50 | p75 | p95 | p99 | sat % | croma |
|---|---|---|---|---|---|---|---|---|---|
| MW19 (video) | 10 | 20 | 52 | 76 | 105 | 229 | 237 | 18 | 7,0 |
| keeper antes | 23,5 | 41,5 | 114 | 152 | 183 | 216 | 229 | 13,4 | 7,1 |
| **keeper ahora** | 12,5 | 19,3 | 52 | 82 | 123 | 197 | 212 | 17,2 | 7,4 |

Las luces altas quedan más bajas que en el video porque ahí el cielo es blanco nublado y el de Armistice es azul.

## Nivel frontend
Exposición manual por zona. Con el banco de la armería comparado contra las capturas (p25 / p50 / mesa):
- Equipo: MW19 19 / 40 / 78, keeper 21 / 51 / 74.
- Elegir arma: MW19 31 / 67 / 81, keeper 23 / 57 / 77.

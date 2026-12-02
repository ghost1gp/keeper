# Temblor tiro a tiro de la vista en una ráfaga. Entrada: "t vx vy" = movimiento de la vista en ese cuadro (px a 1080p).
# Se agrupa en ventanas de B s (los videos de MW19 repiten 1 de cada 3 cuadros: ~40 fps reales), se saca la tendencia
# lenta (media móvil de W ventanas: subida del retroceso + compensación con el mouse, que son suaves) y se mide el resto.
# Uso: gawk -v T0= -v T1= -v B=0.05 -v W=5 -f shot_jitter.awk serie
{ if ($1 < T0 || $1 > T1) next; k = int(($1 - T0) / B); X[k] += $2; Y[k] += $3; if (k > m) m = k }
END {
  h = int(W / 2); c = 0
  for (i = h; i <= m - h; i++) { mx = my = 0; for (j = i - h; j <= i + h; j++) { mx += X[j]; my += Y[j] } mx /= W; my /= W
    rx = X[i] - mx; ry = Y[i] - my; sx += rx * rx; sy += ry * ry; tx += mx; ty += my; c++ }
  printf "%d ventanas de %.0f ms  temblor (RMS) x %.2f  y %.2f px  |  tendencia x %.2f  y %.2f px por ventana\n", c, B * 1000, sqrt(sx / c), sqrt(sy / c), tx / c, ty / c
}

# Sway al caminar en ADS por dirección, a partir de la salida de [Sway]::Run (columnas: idx t gun dx dy err ...).
# Uso: gawk -v SEGS="nombre:t0:t1;..." -v REST="t0:t1;t0:t1" -v SCALE=1.6875 -f sway_dirs.awk sway.txt
# SCALE pasa de px del video analizado a px de 1080p (640 de ancho -> 1.6875). Por tramo: corrimiento medio de la mira
# respecto del reposo (x + = derecha, y + = abajo) y oscilación (del percentil 10 al 90) en x e y.
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
BEGIN {
  ns = split(SEGS, S, ";"); for (i = 1; i <= ns; i++) { split(S[i], a, ":"); name[i] = a[1]; t0[i] = a[2] + 0; t1[i] = a[3] + 0 }
  nr = split(REST, R, ";"); for (i = 1; i <= nr; i++) { split(R[i], a, ":"); r0[i] = a[1] + 0; r1[i] = a[2] + 0 }
  if (SCALE == "") SCALE = 1
}
{
  t = $2 + 0; x = $4 + 0; y = $5 + 0
  for (i = 1; i <= nr; i++) if (t >= r0[i] && t <= r1[i]) { rx += x; ry += y; rn++ }
  for (i = 1; i <= ns; i++) if (t >= t0[i] && t <= t1[i]) { c[i]++; X[i, c[i]] = x; Y[i, c[i]] = y }
}
END {
  rx /= rn; ry /= rn
  printf "reposo (px del video): x %.2f y %.2f (%d cuadros)\n", rx, ry, rn
  printf "%-12s %8s %8s %8s %8s %6s\n", "tramo", "dx_1080", "dy_1080", "osc_x", "osc_y", "cuadros"
  for (i = 1; i <= ns; i++) {
    n = c[i]; sx = sy = 0
    for (j = 1; j <= n; j++) { xs[j] = X[i, j]; ys[j] = Y[i, j]; sx += xs[j]; sy += ys[j] }
    printf "%-12s %8.1f %8.1f %8.1f %8.1f %6d\n", name[i], (sx / n - rx) * SCALE, (sy / n - ry) * SCALE,
      (pct(xs, n, 0.9) - pct(xs, n, 0.1)) * SCALE, (pct(ys, n, 0.9) - pct(ys, n, 0.1)) * SCALE, n
  }
}

# Desfase alza-poste en el video (M4-Kastov-ADS-Sway-8dir.mp4): une la salida de [Ring]::Run (t ancho cx top fila) con
# [Ana]::Track del poste (idx t ... post dx dy err). Por tramo (SEGS "nombre:t0:t1;...", reposo REST "t0:t1"): (anillo -
# poste) medio respecto del reposo y oscilación p10-p90, en px a 1080p (SCALE: 1280 de ancho -> 1,5).
# Uso: gawk -v SEGS=... -v REST=... -v SCALE=1.5 -f sight_gap_video.awk ring.txt track.txt
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
FNR == NR { t = sprintf("%.3f", $1); if ($2 > 70 && $2 < 100) { RX[t] = $3; RY[t] = $4 + $2 / 2 } next }
{ t = sprintf("%.3f", $2); if (!(t in RX)) next; if ($10 > 18) next; gx = RX[t] - $8; gy = RY[t] - $9; T[++n] = $2 + 0; GX[n] = gx; GY[n] = gy }
END {
  ns = split(SEGS, S, ";"); split(REST, R, ":")
  for (i = 1; i <= n; i++) if (T[i] >= R[1] && T[i] <= R[2]) { bx += GX[i]; by += GY[i]; bn++ } bx /= bn; by /= bn
  printf "reposo (%d cuadros)\n%-10s %16s %16s %6s\n", bn, "tramo", "desfase dx/dy", "osc dx/dy", "n"
  for (s = 1; s <= ns; s++) { split(S[s], a, ":"); c = 0; sx = sy = 0
    for (i = 1; i <= n; i++) if (T[i] >= a[2] && T[i] <= a[3]) { c++; ax[c] = GX[i] - bx; ay[c] = GY[i] - by; sx += ax[c]; sy += ay[c] }
    if (c > 2) printf "%-10s %7.1f/%7.1f %7.1f/%7.1f %6d\n", a[1], sx / c * SCALE, sy / c * SCALE, (pct(ax, c, 0.9) - pct(ax, c, 0.1)) * SCALE, (pct(ay, c, 0.9) - pct(ay, c, 0.1)) * SCALE, c }
}

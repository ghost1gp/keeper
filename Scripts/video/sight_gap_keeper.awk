# De un log de sight_gap_keeper.ps1 (alza = rear2 de [POSELOG], sobre el eje del arma): por paso con nombre, (alza - poste) medio respecto del reposo y oscilación p10-p90,
# más el corrimiento medio del poste. px a 1080p. Se descarta el primer 0,5 s de cada paso (arranque).
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
/AUTOTEST\] Paso:/ { i = index($0, "name="); if (i) { s = substr($0, i + 5); split(s, a, /[+,]/); cur = a[1]; if (!(cur in seen)) { seen[cur] = 1; order[++no] = cur } } else cur = ""; t0 = -1; next }
/\[POSELOG\]/ && cur != "" { i = index($0, "[POSELOG]"); n = split(substr($0, i + 10), a, " "); t = a[1] + 0; if (t0 < 0) t0 = t; if (t - t0 < 0.5) next
  px = a[3]; py = a[4]; rx = a[12]; ry = a[13]; k = ++N[cur]; GX[cur, k] = rx - px; GY[cur, k] = ry - py; PX[cur] += px; PY[cur] += py }
END {
  r = "reposo"; for (k = 1; k <= N[r]; k++) { bx += GX[r, k]; by += GY[r, k] } bx /= N[r]; by /= N[r]
  printf "reposo: alza-poste (%.1f, %.1f) px\n", bx, by
  printf "%-10s %16s %16s %14s\n", "direccion", "desfase dx/dy", "osc dx/dy", "poste dx/dy"
  for (o = 1; o <= no; o++) { d = order[o]; if (d == r) continue; n = N[d]; sx = sy = 0
    for (k = 1; k <= n; k++) { sx += GX[d, k]; sy += GY[d, k]; ax[k] = GX[d, k]; ay[k] = GY[d, k] }
    printf "%-10s %7.1f/%7.1f %7.1f/%7.1f %6.1f/%6.1f\n", d, sx / n - bx, sy / n - by, pct(ax, n, 0.9) - pct(ax, n, 0.1), pct(ay, n, 0.9) - pct(ay, n, 0.1), PX[d] / n - PX[r] / N[r], PY[d] / n - PY[r] / N[r] }
}

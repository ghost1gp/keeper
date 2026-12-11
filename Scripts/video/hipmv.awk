# Métricas del movimiento de cadera por tramo. Entrada: log de keeper ([AUTOTEST] Paso: name=... y [POSELOG]) o la salida
# de hipmv_video.ps1 en el mismo formato. px a 1080p, x + = derecha, y + = abajo, relativos al reposo.
# Por tramo de movimiento (se descarta el primer 0,8 s): corrimiento medio, oscilación p10-p90 de x / y, período dominante,
# arco = correlación de y con (x - media)^2 (+ = los extremos del vaivén quedan más abajo: U invertida, "∩"), canteo
# (ángulo poste-alza, grados, + = horario) medio y oscilación, y correlación canteo-x.
# Por tramo de frenado ("frena_*", "cambio_*"): tiempo hasta quedar a 1 px del valor final, sobrepaso (px más allá del final
# en el sentido contrario al desfase de antes) y cantidad de vaivenes.
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
function per(arr, n, dt,   m, i, L, c, c0, prev, rising) { m = 0; for (i = 1; i <= n; i++) m += arr[i]; m /= n
  c0 = 0; for (i = 1; i <= n; i++) c0 += (arr[i]-m)^2; if (c0 <= 0) return 0; prev = 1; rising = 0
  for (L = 2; L <= 120 && L < n/2; L++) { c = 0; for (i = 1; i + L <= n; i++) c += (arr[i]-m)*(arr[i+L]-m); c = c / c0 * n / (n - L)
    if (c > prev) rising = 1; if (rising && c < prev && prev > 0.15) return (L-1)*dt; prev = c }
  return 0 }
function corr(a, b, n,   i, ma, mb, sab, saa, sbb) { ma = mb = 0; for (i = 1; i <= n; i++) { ma += a[i]; mb += b[i] } ma /= n; mb /= n
  sab = saa = sbb = 0; for (i = 1; i <= n; i++) { sab += (a[i]-ma)*(b[i]-mb); saa += (a[i]-ma)^2; sbb += (b[i]-mb)^2 } return (saa > 0 && sbb > 0) ? sab / sqrt(saa*sbb) : 0 }
/AUTOTEST\] Paso:/ { i = index($0, "name="); if (i) { s = substr($0, i + 5); split(s, a, /[+, ]/); cur = a[1]; if (!(cur in seen)) { seen[cur] = 1; order[++no] = cur } } else cur = ""; t0 = -1; next }
/\[POSELOG\]/ && cur != "" { i = index($0, "[POSELOG]"); split(substr($0, i + 10), a, " "); t = a[1] + 0; if (t0 < 0) t0 = t
  k = ++N[cur]; T[cur, k] = t - t0; PX[cur, k] = a[3]; PY[cur, k] = a[4]; RX = a[12]; RY = a[13]
  C[cur, k] = atan2(PY[cur, k] - RY, PX[cur, k] - RX) * 57.29578 }
END { r = "reposo"; for (k = 1; k <= N[r]; k++) { rx += PX[r, k]; ry += PY[r, k]; rc += C[r, k] } rx /= N[r]; ry /= N[r]; rc /= N[r]
  printf "reposo: poste %.1f, %.1f  canteo %.2f°\n", rx, ry, rc
  printf "%-14s %12s %11s %11s %6s %12s %7s\n", "tramo", "medio dx/dy", "osc x/y", "periodo x/y", "arco", "canteo m/osc", "c~x"
  for (o = 1; o <= no; o++) { d = order[o]; if (d == r || d ~ /^(frena|cambio)/) continue; n = 0; sx = sy = sc = 0
    for (k = 1; k <= N[d]; k++) { if (T[d, k] < 0.8) continue; n++; ax[n] = PX[d, k] - rx; ay[n] = PY[d, k] - ry; ac[n] = C[d, k] - rc; sx += ax[n]; sy += ay[n]; sc += ac[n] }
    if (n < 10) continue; mx = sx / n; for (k = 1; k <= n; k++) x2[k] = (ax[k] - mx)^2
    printf "%-14s %5.1f/%5.1f %5.1f/%5.1f %5.2f/%5.2f %6.2f %5.2f/%5.2f %7.2f\n", d, mx, sy/n, pct(ax,n,.9)-pct(ax,n,.1), pct(ay,n,.9)-pct(ay,n,.1),
      per(ax,n,1/60), per(ay,n,1/60), corr(ay, x2, n), sc/n, pct(ac,n,.9)-pct(ac,n,.1), corr(ac, ax, n) }
  printf "\n%-14s %14s %14s %8s %8s %6s\n", "frenado", "inicio dx/dy", "final dx/dy", "t 1px", "sobrep", "vaiv"
  for (o = 1; o <= no; o++) { d = order[o]; if (d !~ /^(frena|cambio)/) continue; n = N[d]; if (n < 20) continue
    fx = fy = 0; m = 0; for (k = 1; k <= n; k++) if (T[d, k] > T[d, n] - 0.25) { fx += PX[d, k]; fy += PY[d, k]; m++ } fx /= m; fy /= m
    ix = PX[d, 1]; iy = PY[d, 1]; dx0 = ix - fx; dy0 = iy - fy; L = sqrt(dx0^2 + dy0^2); ts = 0; ov = 0; sw = 0; lastsg = 0
    for (k = 1; k <= n; k++) { ex = PX[d, k] - fx; ey = PY[d, k] - fy; if (sqrt(ex^2 + ey^2) > 1) ts = T[d, k]
      if (L > 0.5) { pr = (ex * dx0 + ey * dy0) / L; if (-pr > ov) ov = -pr; sg = pr > 0.7 ? 1 : (pr < -0.7 ? -1 : lastsg); if (lastsg != 0 && sg != lastsg) sw++; lastsg = sg } }
    printf "%-14s %6.1f/%6.1f %6.1f/%6.1f %7.2fs %7.1f %6d\n", d, ix - rx, iy - ry, fx - rx, fy - ry, ts, ov, sw }
}

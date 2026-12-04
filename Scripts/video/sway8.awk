# Métricas de sway por dirección (ver sway8_keeper.ps1). Entrada: log de keeper con [AUTOTEST] Paso: name=... y [POSELOG].
# Por paso: poste dx/dy medio respecto del reposo, osc p10-p90, desfase (alza - poste) medio y osc, período dominante x/y
# (primer pico de la autocorrelación). Se descarta el primer 0,6 s de cada paso (arranque del paso).
BEGIN { if (RI == "") RI = 12 }  # RI = 12: rear2 (eje del arma, M4); 6: rear (tag_reflex-poste, Kastov)
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
function per(arr, n, dt,   m, i, L, c, c0, prev, rising) { m = 0; for (i = 1; i <= n; i++) m += arr[i]; m /= n
  c0 = 0; for (i = 1; i <= n; i++) c0 += (arr[i]-m)^2; if (c0 <= 0) return 0; prev = 1; rising = 0
  for (L = 2; L <= 90 && L < n/2; L++) { c = 0; for (i = 1; i + L <= n; i++) c += (arr[i]-m)*(arr[i+L]-m); c = c / c0 * n / (n - L)
    if (c > prev) rising = 1; if (rising && c < prev && prev > 0.15) return (L-1)*dt; prev = c }
  return 0 }
/AUTOTEST\] Paso:/ { i = index($0, "name="); if (i) { s = substr($0, i + 5); split(s, a, /[+,]/); cur = a[1]; if (!(cur in seen)) { seen[cur] = 1; order[++no] = cur } } else cur = ""; t0 = -1; next }
/\[POSELOG\]/ && cur != "" { i = index($0, "[POSELOG]"); split(substr($0, i + 10), a, " "); t = a[1] + 0; if (t0 < 0) t0 = t; if (t - t0 < 0.6) next
  k = ++N[cur]; PX[cur, k] = a[3]; PY[cur, k] = a[4]; GX[cur, k] = a[RI] - a[3]; GY[cur, k] = a[RI + 1] - a[4]; if (lt != "") DTS += t - lt; DTN++; lt = t }
END { dt = DTS / (DTN - 1); r = "reposo"
  for (k = 1; k <= N[r]; k++) { rx += PX[r, k]; ry += PY[r, k]; gx += GX[r, k]; gy += GY[r, k] } rx /= N[r]; ry /= N[r]; gx /= N[r]; gy /= N[r]
  printf "%-10s %13s %13s %13s %13s %11s\n", "direccion", "poste dx/dy", "osc x/y", "desf dx/dy", "desf osc", "periodo x/y"
  for (o = 1; o <= no; o++) { d = order[o]; if (d == r) continue; n = N[d]; sx = sy = sgx = sgy = 0
    for (k = 1; k <= n; k++) { ax[k] = PX[d, k]; ay[k] = PY[d, k]; bx[k] = GX[d, k]; by[k] = GY[d, k]; sx += ax[k]; sy += ay[k]; sgx += bx[k]; sgy += by[k] }
    printf "%-10s %6.1f/%6.1f %6.1f/%6.1f %6.1f/%6.1f %6.1f/%6.1f %5.2f/%5.2f\n", d, sx/n - rx, sy/n - ry, pct(ax,n,.9) - pct(ax,n,.1), pct(ay,n,.9) - pct(ay,n,.1),
      sgx/n - gx, sgy/n - gy, pct(bx,n,.9) - pct(bx,n,.1), pct(by,n,.9) - pct(by,n,.1), per(ax,n,1/60), per(ay,n,1/60) } }

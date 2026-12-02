# De un log con [CAMLOG] y pasos de cg_autoTest: muestra cada cambio de ADS y cada salto del poste delantero en pantalla
# de más de JUMP px (1080p) entre cuadros, con el paso en curso. Uso: gawk -v JUMP=25 -f camlog_jumps.awk log
/AUTOTEST\] Paso:/ { i = index($0, "Paso:"); paso = substr($0, i + 6, 40); next }
/\[CAMLOG\]/ { i = index($0, "[CAMLOG]"); n = split(substr($0, i + 9), a, " ")
  for (k = 1; k <= n; k++) { if (a[k] == "post") { px = a[k+1]; py = a[k+2] } if (a[k] == "ads") ads = a[k+1] }
  d = sqrt((px - lx) ^ 2 + (py - ly) ^ 2)
  if ((d > JUMP && has) || ads != la) printf "%-34s t %6s  poste %7s %7s  ads %s  salto %4.0f px\n", paso, a[1], px, py, ads, d
  lx = px; ly = py; la = ads; has = 1 }

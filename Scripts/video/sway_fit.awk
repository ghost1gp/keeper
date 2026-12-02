# Ajuste senoidal del sway quieto en ADS. Entrada: salida de [Ana]::Track con parches gun ac crate door (idx t gun dx dy err ac ...).
# Uso: gawk -v T0=4 -v T1=26.4 -v SCALE=3 -f sway_fit.awk track.txt
# Para cada serie (mira en pantalla x/y = gun; vista x/y = -promedio de crate y door) busca el período (1,5-8 s) que mejor
# ajusta un seno y da período, amplitud pico (px a 1080p) y fase, más el rango p5-p95 y el r2 del ajuste.
function fit(v, n, P,   i, w, s, c, ss, sc, cc, sv, cv, m, det, a, b, r, tot) {
  m = 0; for (i = 1; i <= n; i++) m += v[i]; m /= n
  ss = sc = cc = sv = cv = 0; w = 2 * 3.14159265 / P
  for (i = 1; i <= n; i++) { s = sin(w * tt[i]); c = cos(w * tt[i]); ss += s*s; sc += s*c; cc += c*c; sv += s*(v[i]-m); cv += c*(v[i]-m) }
  det = ss*cc - sc*sc; a = (sv*cc - cv*sc) / det; b = (cv*ss - sv*sc) / det
  r = tot = 0; for (i = 1; i <= n; i++) { e = v[i] - m - a*sin(w*tt[i]) - b*cos(w*tt[i]); r += e*e; tot += (v[i]-m)^2 }
  FA = sqrt(a*a + b*b); FPH = atan2(b, a); return 1 - r / tot }
function best(v, n, name,   P, r2, bp, br, ba, bph, k, srt, j, t) {
  br = -1; for (P = 1.5; P <= 8; P += 0.01) { r2 = fit(v, n, P); if (r2 > br) { br = r2; bp = P; ba = FA; bph = FPH } }
  for (k = 1; k <= n; k++) srt[k] = v[k]; asort(srt)
  printf "%-8s periodo %.2f s  amp %.1f px  fase %.2f  r2 %.2f  rango p5-p95 %.1f px\n", name, bp, ba*SCALE, bph, br, (srt[int(0.95*n)] - srt[int(0.05*n)+1])*SCALE
  PER[name] = bp; PH[name] = bph }
$2 >= T0 && $2 <= T1 && $6 < 20 { n++; tt[n] = $2; gx[n] = $4; gy[n] = $5; vx[n] = -($12+$16)/2; vy[n] = -($13+$17)/2 }
END { best(vx, n, "vista_x"); best(vy, n, "vista_y"); best(gx, n, "mira_x"); best(gy, n, "mira_y")
  printf "relacion periodos x/y vista %.2f; fase mira_x - vista_x %.2f rad\n", PER["vista_x"]/PER["vista_y"], PH["mira_x"]-PH["vista_x"] }

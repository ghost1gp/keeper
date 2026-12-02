# Cuánto sigue la mira a la vista: para cada retardo (0-1 s) regresión mira = k * vista(t - retardo) por eje.
# Entrada como sway_fit.awk. Uso: gawk -v T0= -v T1= -v DT=0.0333 -f sway_reg.awk track.txt
$2 >= T0 && $2 <= T1 && $6 < 20 { n++; gx[n] = $4; gy[n] = $5; vx[n] = -($12+$16)/2; vy[n] = -($13+$17)/2 }
END {
  for (ax = 0; ax < 2; ax++) { best = -1
    for (L = 0; L * DT <= 1.0; L++) { sxy = sxx = syy = 0; mx = my = 0; c = 0
      for (i = L + 1; i <= n; i++) { x = ax ? vy[i-L] : vx[i-L]; y = ax ? gy[i] : gx[i]; mx += x; my += y; c++ }
      mx /= c; my /= c
      for (i = L + 1; i <= n; i++) { x = (ax ? vy[i-L] : vx[i-L]) - mx; y = (ax ? gy[i] : gx[i]) - my; sxy += x*y; sxx += x*x; syy += y*y }
      r = sxy / sqrt(sxx * syy); if (r*r > best) { best = r*r; bk = sxy / sxx; bl = L * DT; br = r } }
    printf "%s: mira = %.2f x vista, retardo %.2f s, r %.2f\n", ax ? "y" : "x", bk, bl, br }
}

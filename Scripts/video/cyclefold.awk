# Ciclo promedio del vaivén (Lissajous). Entrada "t x y" (px a 1080p), -v SEG="t0-t1[,..]" -v P=<período s> -v NB=<bins>.
# Quita la deriva (media móvil de un período), pliega por el período con fase 0 en cada máximo de x y promedia por bin.
# Salida: bin, fase, x, y (y + = abajo), desvío de y. Sirve para comparar la forma del arco entre el video y keeper.
function hp(arr, n, out, W,   i, j, s, c) { for (i = 1; i <= n; i++) { s = 0; c = 0; for (j = i - W; j <= i + W; j++) if (j >= 1 && j <= n) { s += arr[j]; c++ } out[i] = arr[i] - s / c } }
BEGIN { ns = split(SEG, segs, ","); if (NB == "") NB = 12 }
{ for (s = 1; s <= ns; s++) { split(segs[s], ab, "-"); if ($1 >= ab[1] && $1 <= ab[2]) { k = ++N[s]; T[s, k] = $1; X[s, k] = $2; Y[s, k] = $3 } } }
END { W = int(P * 60 / 2)
  for (s = 1; s <= ns; s++) { n = N[s]; for (k = 1; k <= n; k++) { x[k] = X[s, k]; y[k] = Y[s, k] } hp(x, n, xh, W); hp(y, n, yh, W)
    # máximos de x separados al menos 0,6 P
    last = -1e9; np = 0
    for (k = W + 1; k <= n - W; k++) { m = 1; for (j = k - int(P * 25); j <= k + int(P * 25); j++) if (j >= 1 && j <= n && xh[j] > xh[k]) { m = 0; break } if (m && T[s, k] - last > 0.6 * P) { pk[++np] = T[s, k]; last = T[s, k] } }
    for (k = 1; k <= n; k++) { t = T[s, k]; best = -1; for (q = 1; q < np; q++) if (t >= pk[q] && t < pk[q+1]) { best = q; break } if (best < 0) continue
      ph = (t - pk[best]) / (pk[best+1] - pk[best]); b = int(ph * NB); SX[b] += xh[k]; SY[b] += yh[k]; SYY[b] += yh[k]^2; C[b]++ } }
  for (b = 0; b < NB; b++) if (C[b]) { mx = SX[b] / C[b]; my = SY[b] / C[b]; printf "%2d %4.0f° x %6.1f y %6.1f (±%4.1f)\n", b, (b + 0.5) * 360 / NB, mx, my, sqrt(SYY[b] / C[b] - my^2) }
}

# Forma del vaivén por paso (arco). Entrada: líneas "t x y" (px a 1080p, y + = abajo) y -v SEG="t0-t1,t0-t1".
# Se quita la deriva (media móvil de un período), se normaliza x = A sen(th), v = A w cos(th) y se ajusta
#   y = a cos(2 th) + b sen(2 th)
# a < 0 y b ~ 0: arco "∩" (el arma sube en el centro del vaivén y baja en los extremos: el arco que pidió el usuario).
# a > 0: "U" (baja en el centro). |b| grande: ocho tumbado (la subida llega antes o después del centro).
# fase = atan2(b, -a) en grados (0 = ∩ puro). También: período de x, amplitud de x y de y (p10-p90).
function hp(arr, n, out, W,   i, j, s, c) { for (i = 1; i <= n; i++) { s = 0; c = 0; for (j = i - W; j <= i + W; j++) if (j >= 1 && j <= n) { s += arr[j]; c++ } out[i] = arr[i] - s / c } }
function per(arr, n, dt,   i, L, c, c0, prev, rising) { c0 = 0; for (i = 1; i <= n; i++) c0 += arr[i]^2; if (c0 <= 0) return 0; prev = 1; rising = 0
  for (L = 2; L <= 90 && L < n/2; L++) { c = 0; for (i = 1; i + L <= n; i++) c += arr[i]*arr[i+L]; c = c / c0 * n / (n - L)
    if (c > prev) rising = 1; if (rising && c < prev && prev > 0.1) return (L-1)*dt; prev = c } return 0 }
function pct(arr, n, p,   k, tmp, i, j, t) { for (i = 1; i <= n; i++) tmp[i] = arr[i]; for (i = 2; i <= n; i++) { t = tmp[i]; j = i - 1; while (j >= 1 && tmp[j] > t) { tmp[j+1] = tmp[j]; j-- } tmp[j+1] = t } k = int(p * (n - 1)) + 1; return tmp[k] }
BEGIN { ns = split(SEG, segs, ",") }
{ for (s = 1; s <= ns; s++) { split(segs[s], ab, "-"); if ($1 >= ab[1] && $1 <= ab[2]) { k = ++N[s]; T[s, k] = $1; X[s, k] = $2; Y[s, k] = $3 } } }
END { dt = 1 / 60
  for (s = 1; s <= ns; s++) { n = N[s]; if (n < 30) continue; for (k = 1; k <= n; k++) { x[k] = X[s, k]; y[k] = Y[s, k] }
    hp(x, n, xh, 22); hp(y, n, yh, 22); P = per(xh, n, dt); if (P <= 0) P = 0.75; w = 2 * 3.14159265 / P
    A = (pct(xh, n, .95) - pct(xh, n, .05)) / 2; if (A < 0.5) A = 0.5
    saa = sab = sbb = sya = syb = 0
    for (k = 2; k < n; k++) { xn = xh[k] / A; if (xn > 1) xn = 1; if (xn < -1) xn = -1; vn = (xh[k+1] - xh[k-1]) / (2 * dt) / (A * w)
      ca = 1 - 2 * xn^2; sb = 2 * xn * vn; saa += ca^2; sbb += sb^2; sab += ca * sb; sya += yh[k] * ca; syb += yh[k] * sb }
    det = saa * sbb - sab^2; a = (sya * sbb - syb * sab) / det; b = (syb * saa - sya * sab) / det
    printf "%-12s periodo x %.2f s (y %.2f) | amp x %.1f px, y %.1f px | a %.2f b %.2f -> fase %.0f° (%s)\n", segs[s], P, per(yh, n, dt),
      2 * A, pct(yh, n, .95) - pct(yh, n, .05), a, b, atan2(b, -a) * 57.3, (a < 0 && (b < -a && -b < -a)) ? "arco ∩" : (a > 0 ? "U" : "ocho") }
}

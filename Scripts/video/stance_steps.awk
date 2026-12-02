# Tiempos de cada cambio de altura (agacharse / pararse) a partir de una serie "t altura". Detecta tramos donde la altura
# se mueve más de MINV por cuadro, toma la altura estable antes y después (media de 0,1 s) y mide del 10 al 90 %.
# Uso: gawk -v MINV=0.15 -f stance_steps.awk serie.txt
{ n++; T[n] = $1; H[n] = $2 }
END {
  i = 2
  while (i < n) {
    if ((H[i] - H[i-1] > MINV || H[i-1] - H[i] > MINV)) {
      s = i - 1; e = i; while (e < n && (H[e+1] - H[e] > MINV * 0.3 || H[e] - H[e+1] > MINV * 0.3)) e++
      a = 0; c = 0; for (k = s; k >= 1 && T[s] - T[k] <= 0.1; k--) { a += H[k]; c++ }; a /= c
      b = 0; c = 0; for (k = e; k <= n && T[k] - T[e] <= 0.1; k++) { b += H[k]; c++ }; b /= c
      d = b - a; if (d < 0) dd = -d; else dd = d
      if (dd >= 3 * MINV * 10) {
        t10 = t90 = -1; for (k = s; k <= e + 6 && k <= n; k++) { f = (H[k] - a) / d; if (t10 < 0 && f >= 0.1) t10 = T[k]; if (t90 < 0 && f >= 0.9) t90 = T[k] }
        printf "%6.2f s  %-8s %6.1f -> %6.1f (%5.1f)  10-90 %% en %.3f s\n", T[s], d < 0 ? "baja" : "sube", a, b, d, t90 - t10
      }
      i = e + 1
    } else i++
  }
}

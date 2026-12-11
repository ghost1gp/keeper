# Transición del desfase (media móvil de un período, quita el vaivén) entre dos tramos de hipmv_keeper.ps1: -v A=<tramo> -v B=<tramo>.
# Imprime cada 0,1 s desde 0,5 s antes del cambio. Columna rear2 (alza). px a 1080p.
/AUTOTEST\] Paso:/ { cur = ""; if (index($0, "name=" A "+")) cur = "A"; if (index($0, "name=" B "+")) cur = "B"; if (cur == "B" && tb == "") tbflag = 1; next }
/\[POSELOG\]/ && cur != "" { i = index($0, "[POSELOG]"); split(substr($0, i + 10), a, " "); n++; T[n] = a[1]; X[n] = a[12]; Y[n] = a[13]; if (cur == "B" && tbflag) { tb = a[1]; tbflag = 0 } }
END { W = 22; for (i = W + 1; i <= n - W; i++) { sx = sy = 0; for (j = i - W; j <= i + W; j++) { sx += X[j]; sy += Y[j] } if (T[i] >= tb - 0.5 && (T[i] - tb) * 60 % 6 < 1) printf "%5.2f s  x %6.1f  y %6.1f\n", T[i] - tb, sx / (2*W+1), sy / (2*W+1) } }

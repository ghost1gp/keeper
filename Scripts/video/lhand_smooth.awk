# Suavidad del disparo en espacio de camara: rango, aceleracion max/media (cm/cuadro^2) de la muneca izq y del arma,
# solo en el paso cuyo nombre contiene STEP (gawk -v STEP=name=b -f lhand_smooth.awk log)
function num(s, k,   r) { r = s; sub(".*" k "=\\(", "", r); sub("\\).*", "", r); return r }
/Paso: / { on = ($0 ~ STEP); n = 0; next }
/\[LHAND\]/ { if (!on) next
  split(num($0, "muneca_cam"), c, ","); split(num($0, "arma_cam"), g, ","); n++
  for (k = 1; k <= 3; k++) { C[n, k] = c[k]; G[n, k] = g[k]; if (n == 1 || c[k] < cmin[k]) cmin[k] = c[k]; if (n == 1 || c[k] > cmax[k]) cmax[k] = c[k]; if (n == 1 || g[k] < gmin[k]) gmin[k] = g[k]; if (n == 1 || g[k] > gmax[k]) gmax[k] = g[k] }
  N = n }
END { for (i = 3; i <= N; i++) { dc = 0; dg = 0; for (k = 1; k <= 3; k++) { a = C[i,k] - 2*C[i-1,k] + C[i-2,k]; dc += a*a; a = G[i,k] - 2*G[i-1,k] + G[i-2,k]; dg += a*a }
    dc = sqrt(dc); dg = sqrt(dg); sc += dc; sg += dg; if (dc > mc) mc = dc; if (dg > mg) mg = dg }
  printf "cuadros %d | muneca rango %.1f/%.1f/%.1f acel max %.2f media %.3f | arma rango %.1f/%.1f/%.1f acel max %.2f media %.3f\n", N, cmax[1]-cmin[1], cmax[2]-cmin[2], cmax[3]-cmin[3], mc, sc/(N-2), gmax[1]-gmin[1], gmax[2]-gmin[2], gmax[3]-gmin[3], mg, sg/(N-2) }

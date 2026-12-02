function num(s, k,   r) { r = s; sub(".*" k "=\\(", "", r); sub("\\).*", "", r); return r }
/Paso: / { s = $0; sub(/.*Paso: /, "", s); split(s, a, ","); step = a[1]; next }
/\[LHAND\]/ {
  split(num($0, "muneca_cam"), c, ","); split(num($0, "arma_cam"), g, ",");
  match($0, /t=([0-9.]+) .*accion=([0-9]+) corriendo=([01])/, m); match($0, /mov=([0-9]+) aire=([01]) ads=([01])/, q)
  if (h) {
    jw = sqrt((c[1]-p1)^2 + (c[2]-p2)^2 + (c[3]-p3)^2); jg = sqrt((g[1]-q1)^2 + (g[2]-q2)^2 + (g[3]-q3)^2)
    if (jw > TH || jg > TH) printf "%-40s t=%s salto muneca %5.1f arma %5.1f | accion %s->%s corr %s->%s mov %s aire %s ads %s\n", step, m[1], jw, jg, pa, m[2], pr, m[3], q[1], q[2], q[3]
  }
  p1 = c[1]; p2 = c[2]; p3 = c[3]; q1 = g[1]; q2 = g[2]; q3 = g[3]; pa = m[2]; pr = m[3]; h = 1
}

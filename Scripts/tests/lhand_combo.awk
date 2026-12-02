# Por paso: separación de la muñeca respecto del agarre (referencia = primer cuadro del primer paso idle+lhand),
# salto máximo por cuadro de la muñeca y del arma en espacio de cámara, y si la mano estaba "suelta" (accion de manos fuera).
function num(s, k,   r) { r = s; sub(".*" k "=\\(", "", r); sub("\\).*", "", r); return r }
/Paso: /{ s = $0; sub(/.*Paso: /, "", s); split(s, a, ","); step = a[1]; idx++; key = sprintf("%02d %s", idx, step); order[key] = idx; havePrev = 0; next }
/\[AUTOTEST\] (crouch|jump|sprintpress) t=/ { e = $0; sub(/.*\[AUTOTEST\] /, "", e); ev[key] = ev[key] " " substr(e, 1, index(e, " pos=") - 1) " est" substr(e, index(e, "estado=") + 7, 1) }
/\[LHAND\]/ {
  split(num($0, "muneca_en_jgun"), w, ","); split(num($0, "muneca_cam"), c, ","); split(num($0, "arma_cam"), g, ",");
  match($0, /accion=([0-9]+) corriendo=([01]) ik=([0-9.]+)/, m);
  if (!refSet) { rx = w[1]; ry = w[2]; rz = w[3]; refSet = 1 }
  d = sqrt((w[1]-rx)^2 + (w[2]-ry)^2 + (w[3]-rz)^2)
  off = (m[2] == 1 && (m[1] == 5 || m[1] == 6 || m[1] == 7 || m[1] == 8 || m[1] == 9 || m[1] == 10 || m[1] == 11 || m[1] == 12 || m[1] == 16))
  if (!off) { n[key]++; sum[key] += d; if (d > mx[key]) { mx[key] = d; mxa[key] = m[1] } } else offn[key]++
  if (havePrev) {
    jw = sqrt((c[1]-pc1)^2 + (c[2]-pc2)^2 + (c[3]-pc3)^2); jg = sqrt((g[1]-pg1)^2 + (g[2]-pg2)^2 + (g[3]-pg3)^2)
    rel = jw - jg; if (rel < 0) rel = -rel
    if (jw > jwm[key]) jwm[key] = jw; if (jg > jgm[key]) jgm[key] = jg
  }
  pc1 = c[1]; pc2 = c[2]; pc3 = c[3]; pg1 = g[1]; pg2 = g[2]; pg3 = g[3]; havePrev = 1; acts[key] = acts[key] (index(acts[key], "," m[1] ",") ? "" : "," m[1] ",")
}
END {
  printf "agarre de referencia (%.2f, %.2f, %.2f)\n", rx, ry, rz
  printf "%-46s %8s %8s %9s %9s %6s  %s\n", "paso", "medio", "max", "salto_mu", "salto_ar", "suelta", "acciones / eventos"
  for (k in order) line[order[k]] = k
  for (i = 1; i <= idx; i++) { k = line[i]; if (!(k in n) && !(k in offn)) continue;
    gsub(/,,/, ",", acts[k]);
    printf "%-46s %8.2f %8.2f %9.2f %9.2f %6d  %s%s\n", k, (n[k] ? sum[k]/n[k] : 0), mx[k], jwm[k], jgm[k], offn[k], acts[k], ev[k] }
}

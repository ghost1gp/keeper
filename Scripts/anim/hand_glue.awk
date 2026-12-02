# De un log de hand_glue_check.ps1: por paso, cuánto se corre la muñeca izquierda en espacio de j_gun respecto de su lugar
# de reposo (mediana del primer paso), máximo y cuadros con más de 2 cm. Acciones con la mano fuera del arma no cuentan
# (recarga 3/4, inspect, cambio de arma...: se marcan aparte con la acción).
/AUTOTEST\] Paso:/ { i = index($0, "Paso:"); paso = substr($0, i + 6); sub(/,.*/, "", paso); if (!(paso in seen)) { seen[paso] = 1; order[++no] = paso } next }
/\[LHAND\]/ {
  if (!match($0, /muneca_en_jgun=\(([-0-9.]+),([-0-9.]+),([-0-9.]+)\)/, m)) next
  match($0, /accion=(-?[0-9]+)/, ac); match($0, /ik=([0-9.]+)/, ik)
  x = m[1]; y = m[2]; z = m[3]
  if (!has) { bx = x; by = y; bz = z; has = 1 }
  d = sqrt((x - bx) ^ 2 + (y - by) ^ 2 + (z - bz) ^ 2)
  n[paso]++; if (d > mx[paso]) { mx[paso] = d; mxa[paso] = ac[1]; mxi[paso] = ik[1] } if (d > 2) bad[paso]++
}
END {
  printf "%-34s %6s %8s %6s %6s\n", "paso", "cuadros", "max cm", ">2cm", "accion/ik en el max"
  for (o = 1; o <= no; o++) { p = order[o]; if (!n[p]) continue; printf "%-34s %6d %8.2f %6d   %s / %s\n", p, n[p], mx[p], bad[p], mxa[p], mxi[p] }
}

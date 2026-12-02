# Cuadros lentos de un log del juego (tiempo real, no sirve con paso fijo): gawk -v FROM="<texto>" -f hitches.awk <log>
# Cuenta desde la primera línea que contiene FROM (por defecto, el primer paso de cg_autoTest después del idle de carga),
# y lista los cuadros de más de 40 ms con lo que se registró en ellos (carga de zonas, cargas bloqueantes...).
function ms(line,   b, c, h, hms) { split(line, b, "]"); split(substr(b[1], 2), c, ":"); hms = c[1]; sub(/.*-/, "", hms); split(hms, h, "."); return (h[1]*3600 + h[2]*60 + h[3]) * 1000 + c[2] }
BEGIN { if (FROM == "") FROM = "Fin del paso: idle" }
!on && index($0, FROM) { on = 1 }
on && match($0, /^\[[^]]+\]\[ *([0-9]+)\]/, a) {
  f = a[1] + 0; t = ms($0)
  if (f != pf && pf != "") {
    d = t - pt; n++
    if (d > 40) { slow++; if (d > maxd) maxd = d; total += d; printf "cuadro de %4d ms:%s\n", d, why }
    why = ""
  }
  if (f != pf) { pf = f; pt = t }
  if ($0 ~ /AddToWorld/) why = why " carga de zona del mapa;"
  if ($0 ~ /FlushAsyncLoading/) why = why " carga bloqueante;"
  if ($0 ~ /PRELOAD/) why = why " precarga;"
}
END { printf "%d cuadros, %d de más de 40 ms (peor %d ms, %d ms en total)\n", n, slow, maxd, total }

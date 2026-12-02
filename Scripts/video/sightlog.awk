# Pasa las líneas [SIGHTLOG] de keeper (t, mira x/y px, yaw/pitch de cámara, FOV horizontal del mundo) a las columnas
# de [Ana]::Track (idx t gun x y err ac x y err crate x y err door x y err), con el fondo = -vista en px a 1080p.
/\[SIGHTLOG\]/ {
  i = index($0, "[SIGHTLOG]"); split(substr($0, i + 11), a, " "); t = a[1]; if (t < 3) next
  if (!n++) { y0 = a[4]; p0 = a[5] }
  r = 3.14159265 / 180; k = 960 * cos(a[6] * r / 2) / sin(a[6] * r / 2)
  dy = a[4] - y0; dp = a[5] - p0
  vx = sin(dy * r) / cos(dy * r) * k; vy = -sin(dp * r) / cos(dp * r) * k
  printf "%d %.4f gun %.3f %.3f 0 ac 0 0 0 crate %.3f %.3f 0 door %.3f %.3f 0\n", n, t, a[2], a[3], -vx, -vy, -vx, -vy
}

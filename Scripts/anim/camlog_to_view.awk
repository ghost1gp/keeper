# [CAMLOG] -> "t vx vy": movimiento de la vista por cuadro en px a 1080p (yaw a la derecha = +x, pitch arriba = -y), con
# tiempo continuo entre pasos. El FOV del mundo sale de "fov" en CAMLOG o, si no está, del último [SIGHTLOG] (6º campo).
/\[SIGHTLOG\]/ { i = index($0, "[SIGHTLOG]"); split(substr($0, i + 11), s, " "); sfov = s[6] + 0; next }
/\[CAMLOG\]/ { i = index($0, "[CAMLOG]"); n = split(substr($0, i + 9), a, " "); t = a[1] + 0; fov = 0
  for (k = 1; k <= n; k++) { if (a[k] == "cam") { cp = a[k+1]; cy = a[k+2] } if (a[k] == "fov") fov = a[k+1] + 0 }
  if (fov <= 0) fov = sfov; if (fov <= 0) fov = 90
  if (t < pt) off += pt; pt = t; T = off + t
  if (has) { r = 3.14159265 / 180; K = 960 * cos(fov * r / 2) / sin(fov * r / 2); dy = cy - py; if (dy > 180) dy -= 360; if (dy < -180) dy += 360
    printf "%.4f %.3f %.3f\n", T, sin(dy * r) / cos(dy * r) * K, -sin((cp - pp) * r) / cos((cp - pp) * r) * K }
  py = cy; pp = cp; has = 1 }

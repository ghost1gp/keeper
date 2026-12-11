# Entrada: salida de cyclefold.awk (sin "°"). Armónicos 1x/2x de x e y relativos a la fase de la 1x de x.
{ ph = ($2 + 0) * 3.14159265 / 180; x = $4; y = $6; for (h = 1; h <= 2; h++) { XC[h] += x*cos(h*ph); XS[h] += x*sin(h*ph); YC[h] += y*cos(h*ph); YS[h] += y*sin(h*ph) } n++ }
function amp(c, s) { return 2 * sqrt(c^2 + s^2) / n }
function wrap(a) { while (a > 180) a -= 360; while (a <= -180) a += 360; return a }
END { p1 = atan2(XS[1], XC[1]) * 57.3
  printf "x1 %5.1f | x2 %4.1f @%5.0f | y2 %5.1f @%5.0f | y1 %4.1f @%5.0f\n", amp(XC[1],XS[1]), amp(XC[2],XS[2]), wrap(atan2(XS[2],XC[2])*57.3 - 2*p1),
    amp(YC[2],YS[2]), wrap(atan2(YS[2],YC[2])*57.3 - 2*p1), amp(YC[1],YS[1]), wrap(atan2(YS[1],YC[1])*57.3 - p1) }

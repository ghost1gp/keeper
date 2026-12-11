#!/bin/sh
# Armónicos 1x/2x del ciclo promedio (cyclefold.awk) de un log de hipmv_keeper.ps1, sobre rear2, tramos adelante/atrás/cambio.
# Fases relativas a la 1x de x (y2 - 2·x1, y1 - x1, x2 - 2·x1). Salida en una línea.
L="$1"; D=$(dirname "$0")
awk '/AUTOTEST\] Paso:/{on = (index($0,"name=adelante+")||index($0,"name=atras+")||index($0,"name=cambio_izq+")); t0=-1} on && /\[POSELOG\]/{i=index($0,"[POSELOG]"); split(substr($0,i+10),a," "); if(t0<0)t0=a[1]; if(a[1]-t0>0.8) print a[1], a[12], a[13]}' "$L" > /tmp/harm.txt
gawk -v SEG="0-99999" -v P=0.75 -v NB=24 -f "$D/cyclefold.awk" /tmp/harm.txt | sed 's/°//' | awk -f "$D/harm.awk"

#!/bin/sh
# Canteo en pantalla (ángulo poste -> rear2, x10) plegado por ciclo y sus armónicos (harm.awk: la columna "y" es el canteo).
L="$1"; D=$(dirname "$0")
awk '/AUTOTEST\] Paso:/{on = (index($0,"name=adelante+")||index($0,"name=atras+")||index($0,"name=cambio_izq+")); t0=-1} on && /\[POSELOG\]/{i=index($0,"[POSELOG]"); split(substr($0,i+10),a," "); if(t0<0)t0=a[1]; if(a[1]-t0>0.8) print a[1], a[12], atan2(a[13]-a[4], a[12]-a[3])*57.3*10}' "$L" > /tmp/cant.txt
gawk -v SEG="0-99999" -v P=0.75 -v NB=24 -f "$D/cyclefold.awk" /tmp/cant.txt | sed 's/°//' | awk -f "$D/harm.awk"

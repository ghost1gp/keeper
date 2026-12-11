#!/bin/sh
# Roll del arma en cámara ([RELADS] gun pitch yaw roll, x10) plegado por ciclo con x de rear2 ([POSELOG]); armónicos con harm.awk.
L="$1"; D=$(dirname "$0")
awk '/AUTOTEST\] Paso:/{on = (index($0,"name=adelante+")||index($0,"name=atras+")||index($0,"name=cambio_izq+")); t0=-1}
 on && /\[POSELOG\]/{i=index($0,"[POSELOG]"); split(substr($0,i+10),a," "); t=a[1]; x=a[12]; if(t0<0)t0=t}
 on && /\[RELADS\]/{i=index($0," gun "); split(substr($0,i+5),g," "); if(t-t0>0.8) print t, x, g[3]*10}' "$L" > /tmp/roll.txt
gawk -v SEG="0-99999" -v P=0.75 -v NB=24 -f "$D/cyclefold.awk" /tmp/roll.txt | sed 's/°//' | awk -f "$D/harm.awk"
awk '{s+=$3/10; ss+=($3/10)^2; n++} END{m=s/n; printf "   roll medio %.2f°, desvío %.2f°\n", m, sqrt(ss/n-m*m)}' /tmp/roll.txt

#!/bin/sh
# Ajuste del arco (arcfit.awk) por tramo de un log de hipmv_keeper.ps1, sobre rear2 (alza por el eje del arma).
L="$1"; D=$(dirname "$0")
for seg in adelante derecha cambio_izq atras adel_der; do
  awk -v S=$seg '/AUTOTEST\] Paso:/{on = index($0,"name=" S "+")>0} on && /\[POSELOG\]/{i=index($0,"[POSELOG]"); split(substr($0,i+10),a," "); print a[1], a[12], a[13]}' "$L" > /tmp/arc_$seg.txt
  t0=$(head -1 /tmp/arc_$seg.txt | cut -d' ' -f1); t1=$(tail -1 /tmp/arc_$seg.txt | cut -d' ' -f1)
  printf "%-10s " $seg; gawk -v SEG="$(awk -v a=$t0 -v b=$t1 'BEGIN{print a+0.8 "-" b}')" -f "$D/arcfit.awk" /tmp/arc_$seg.txt
done

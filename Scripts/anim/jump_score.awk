# Compara la curva del poste (y, px a 480) de keeper (log CAMLOG, paso STEP) con la de MW19 (REF: t y).
FNR==NR { rt[++rn]=$1; ry[rn]=$2; next }
/AUTOTEST\] Paso:/ {i=index($0,"Paso:"); paso=substr($0,i+6,40); n0=0; next}
/\[CAMLOG\]/ && index(paso, "name=" STEP "+") {i=index($0,"[CAMLOG]"); split(substr($0,i+9),a," "); if(!n0){y0=a[6];n0=1;k=0;land=0}
  t=k/60; k++; if (!land && k>5 && a[3]+0==zg) land=t; zg=a[4]; ky[k]=(a[6]-y0)/4; kt[k]=t; kz[k]=a[3] }
END { # aterrizaje keeper: primer cuadro con z igual al inicial tras despegar
  for(i=2;i<=k;i++) if (kz[i]==kz[1] && i>5) { tl=kt[i]; break }
  TLM=0.60; se=0; n=0
  for(i=1;i<=k;i++){ t=kt[i]; if(t>1.2) break; tm = t<tl ? t*TLM/tl : TLM+(t-tl)
    for(j=2;j<=rn;j++) if(rt[j]>=tm){ f=(tm-rt[j-1])/(rt[j]-rt[j-1]); r=ry[j-1]+f*(ry[j]-ry[j-1]); break }
    d=ky[i]-r; se+=d*d; n++; if (i%4==1) line=line sprintf(" %.2f:%+.0f/%+.0f", t, ky[i], r) }
  printf "%s rms %.1f  aterriza %.3f\n%s\n", FILENAME, sqrt(se/n), tl, line }

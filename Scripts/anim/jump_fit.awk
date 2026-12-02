# Ajuste offline del modo inercial: resorte (f, zeta) con objetivo AirUp en el aire, impulsos al despegar/aterrizar.
# px(480) = -K * pos_cm (K=12 medido). Compara contra MW19 con el mismo mapeo de tiempos que jscore.awk.
{ rt[++rn]=$1; ry[rn]=$2 }
function ref(tm,  j,f){ for(j=2;j<=rn;j++) if(rt[j]>=tm){ f=(tm-rt[j-1])/(rt[j]-rt[j-1]); return ry[j-1]+f*(ry[j]-ry[j-1]) } return ry[rn] }
function sim(F,Z,JI,LI,AU,  w,p,v,t,h,se,n,tm,acc,i,tgt,bestline){ w=2*3.14159*F; p=0; v=-6.47*JI; se=0;n=0; h=1/600
  for(i=0;i<=720;i++){ t=i*h; if (i==400) v-= -(-6.47)*LI*0+6.47*LI*-1*-1*0; tgt = (t<0.6667)?AU:0
    if (i==400) v -= 6.47*LI
    acc=w*w*(tgt-p)-2*Z*w*v; v+=acc*h; p+=v*h
    if (i%10==0){ tm = t<0.6667 ? t*0.60/0.6667 : 0.60+(t-0.6667); d=-12*p-ref(tm); se+=d*d; n++ } }
  return sqrt(se/n) }
END { best=1e9
  for(F=1.0;F<=2.51;F+=0.1) for(Z=0.15;Z<=0.71;Z+=0.05) for(JI=3;JI<=15;JI+=1) for(LI=0;LI<=12;LI+=1) for(AU=0.2;AU<=1.61;AU+=0.2){ r=sim(F,Z,JI,LI,AU); if(r<best){best=r; b=sprintf("F %.2f Z %.1f JI %.1f LI %.1f AU %.1f rms %.2f",F,Z,JI,LI,AU,r)} }
  print b }

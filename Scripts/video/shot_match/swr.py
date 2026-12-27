import sys,glob
from gap import *
def T_ar():
    F=g(cv2.imread('kf/fin4/00004.png')); return ann(F,(180,183),50,70,183+28),box(F,180-32,180-26,180+32,180+22)
tag=sys.argv[1]; names=sys.argv[2].split('|'); nd=int(sys.argv[3]) if len(sys.argv)>3 else 2
fs=sorted(glob.glob('kf/%s/*.png'%tag)); n=(len(fs)-6)/(len(names)*nd); print(len(fs),'por bloque %.2f'%n); RT,PT=T_ar()
for i,nm in enumerate(names):
    for d in range(nd):
        a=6+int(round((i*nd+d)*n)); o=run([cv2.imread(p) for p in fs[a+2:a+int(n)-1]],RT,PT); rep('%s d%d'%(nm,d),o)


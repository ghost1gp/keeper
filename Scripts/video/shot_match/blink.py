import cv2,numpy as np,glob,sys
# cuadros sueltos distintos de los dos vecinos (parpadeos de 1 cuadro)
for g in sys.argv[1:]:
    f=sorted(glob.glob('kf/%s/*.png'%g)); I=[cv2.resize(cv2.imread(p,0),(480,270),interpolation=cv2.INTER_AREA).astype(int) for p in f]
    o=[]
    for i in range(1,len(I)-1):
        d=np.minimum(np.abs(I[i]-I[i-1]),np.abs(I[i]-I[i+1])); d[np.abs(I[i-1]-I[i+1])>12]=0; n=(d>25).sum(); o.append((n,i+1))
    o.sort(reverse=True); print(g,o[:6])

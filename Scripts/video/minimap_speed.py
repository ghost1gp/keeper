# igual, pero encadena pasos de 0,1 s y refina el registro directo a 0,5 s (menos ruido)
import cv2,sys,numpy as np
S,v,tag=sys.argv[1:4]; X,Y,N=26,22,217; STEP=6; G=5
c=cv2.VideoCapture(v); fps=c.get(5)
def crop(f):
    g=cv2.cvtColor(f[Y:Y+N,X:X+N],cv2.COLOR_BGR2GRAY).astype(np.float32); return cv2.GaussianBlur(g,(0,0),1.0)
mask=np.full((N,N),255,np.uint8); mask[:6]=0;mask[-6:]=0;mask[:,:6]=0;mask[:,-6:]=0
C=np.array([N/2,N/2]); cv2.circle(mask,(N//2,N//2),13,0,-1); crit=(3,80,1e-6)
def ecc(a,b,inits):
    best=(-1,None)
    for i in inits:
        try:
            cc,w=cv2.findTransformECC(a,b,i.copy().astype(np.float32),cv2.MOTION_EUCLIDEAN,crit,mask,3)
            if cc>best[0]: best=(cc,w)
        except cv2.error: pass
        if best[0]>.97: break
    return best
I=np.eye(2,3,dtype=np.float32); H=lambda w:np.vstack([w,[0,0,1]])
F=[];W=[];k=0;w=I;out=[]
while c.grab():
    if k%STEP==0:
        g=crop(c.retrieve()[1])
        if F:
            cc,ww=ecc(F[-1],g,(w,I)); w=ww if ww is not None else I; W.append(w)
        F.append(g)
        if len(F)>G:
            M=np.eye(3)
            for q in W[-G:]: M=H(q)@M
            cc,ww=ecc(F[-G-1],g,(M[:2],))
            if ww is not None:
                d=ww[:,:2]@C+ww[:,2]-C; r=np.arctan2(ww[1,0],ww[0,0]); T=G*STEP/fps
                L=np.hypot(*d)*(abs(r)/2/np.sin(abs(r)/2) if abs(r)>1e-3 else 1)
                out.append((k/fps-T/2,L/T,np.degrees(r)/T,cc,np.degrees(np.arctan2(d[0],d[1]))-np.degrees(r)/2))
            F=F[-G:]; W=W[-G:]
    k+=1
np.savetxt(S+'/m2_'+tag+'.csv',np.array(out),fmt='%.3f',delimiter=','); print(tag)

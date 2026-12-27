# Rastreo del arma en pantalla: ECC afin contra el cuadro de reposo, con mascara del arma. frames(x) -> gris 1080p
import cv2,numpy as np,glob,os,sys,json
S=os.path.dirname(os.path.abspath(__file__)); V='C:/Users/gusty/Videos/2026-12-26 22-41-39.mp4'
def vid(t0,t1,path=V):
    c=cv2.VideoCapture(path); fps=60.0; a=int(round(t0*fps)); c.set(cv2.CAP_PROP_POS_FRAMES,a); o=[]
    for i in range(int(round((t1-t0)*fps))):
        ok,f=c.read()
        if not ok: break
        o.append(f)
    return o
def kf(tag,a,b): return [cv2.imread(S+f'/kf/{tag}/{i:05d}.png') for i in range(a,b)]
def track(F,ref,poly,pts,sc=.5,direction=-1):
    """F: lista BGR; ref: indice de reposo; poly: mascara (px 1080p); pts: puntos del arma a seguir. -> por cuadro [dx,dy de cada punto, escala, giro, cc]"""
    g=[cv2.GaussianBlur(cv2.resize(cv2.cvtColor(f,cv2.COLOR_BGR2GRAY),None,fx=sc,fy=sc),(0,0),1.0).astype(np.float32) for f in F]
    m=np.zeros(g[0].shape,np.uint8); cv2.fillPoly(m,[(np.array(poly)*sc).astype(np.int32)],255)
    out=[None]*len(F); W=np.eye(2,3,dtype=np.float32)
    def run(idx,W):
        for i in idx:
            best=None
            for init in (W,np.eye(2,3,dtype=np.float32)):
                try:
                    cc,w=cv2.findTransformECC(g[ref],g[i],init.copy(),cv2.MOTION_AFFINE,(cv2.TERM_CRITERIA_EPS|cv2.TERM_CRITERIA_COUNT,120,1e-6),m,5)
                    if best is None or cc>best[0]: best=(cc,w)
                except cv2.error: pass
            if best is None: out[i]=[np.nan]*(2*len(pts)+3); continue
            cc,W=best; A=W[:,:2]; r=[]
            for p in pts: q=(A@(np.array(p)*sc)+W[:,2])/sc-np.array(p); r+=list(q)
            out[i]=r+[np.sqrt(abs(np.linalg.det(A))),np.degrees(np.arctan2(A[1,0]-A[0,1],A[0,0]+A[1,1])),cc]
    run(range(ref,-1,-1),W); run(range(ref+1,len(F)),W); return np.array(out)

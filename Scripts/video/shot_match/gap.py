import cv2,numpy as np,sys,glob
from trk import *
P='C:/Users/gusty/Videos/M4-Kastov-ADS-Sway-8dir.mp4'
U=3
def g(f): return cv2.resize(cv2.cvtColor(f[360:720,780:1140],cv2.COLOR_BGR2GRAY),None,fx=U,fy=U,interpolation=cv2.INTER_CUBIC)
def ann(F,c,r0,r1,ylim=None):
    """plantilla: mascara anular en c (px recorte), devuelve (tmpl,mask,origen)"""
    h=np.zeros(F.shape,np.uint8); cv2.circle(h,(int(c[0]*U),int(c[1]*U)),int(r1*U),255,-1)
    if r0: cv2.circle(h,(int(c[0]*U),int(c[1]*U)),int(r0*U),0,-1)
    if ylim: h[int(ylim*U):]=0
    ys,xs=np.where(h); a,b,c0,d=xs.min(),xs.max()+1,ys.min(),ys.max()+1
    return F[c0:d,a:b],h[c0:d,a:b],(a,c0)
def box(F,x0,y0,x1,y1): h=np.full(F[int(y0*U):int(y1*U),int(x0*U):int(x1*U)].shape,255,np.uint8); return F[int(y0*U):int(y1*U),int(x0*U):int(x1*U)],h,(int(x0*U),int(y0*U))
def find(F,T,R=26,last=(0,0)):
    t,m,(ox,oy)=T; x0=max(ox+int(last[0]*U)-R*U//2,0); y0=max(oy+int(last[1]*U)-R*U//2,0); S=F[y0:y0+t.shape[0]+R*U,x0:x0+t.shape[1]+R*U]
    q=cv2.matchTemplate(S,t,cv2.TM_CCOEFF_NORMED,mask=m); q[~np.isfinite(q)]=-1; _,v,_,p=cv2.minMaxLoc(q); return (x0+p[0]-ox)/U,(y0+p[1]-oy)/U,v
def run(Fs,ringT,postT):
    o=[]; a=b=(0,0)
    for f in Fs:
        F=g(f); r=find(F,ringT,26,a); p=find(F,postT,26,b); a,b=r[:2],p[:2]; o.append((*r,*p))
    return np.array(o)
def rep(n,o,base=None):
    G=o[:,:2]-o[:,3:5]; G=G if base is None else G-base
    q=lambda v:np.percentile(v,90)-np.percentile(v,10)
    print('%-16s n%3d cc %.2f/%.2f | poste osc %.1f/%.1f | aro osc %.1f/%.1f | aro-poste medio %+.1f/%+.1f osc %.1f/%.1f rango %.1f/%.1f'%(n,len(o),o[:,2].mean(),o[:,5].mean(),q(o[:,3]),q(o[:,4]),q(o[:,0]),q(o[:,1]),G[:,0].mean(),G[:,1].mean(),q(G[:,0]),q(G[:,1]),np.ptp(G[:,0]),np.ptp(G[:,1]))); sys.stdout.flush()
if __name__=='__main__':
    # centros en el recorte (origen 780,360). video t=16.2: aro ~(964-780, ...)
    f=vid(1.9,1.95,P)[0]; cv2.imwrite('c_v.png',cv2.resize(f[360:720,780:1140],None,fx=3,fy=3)); f=cv2.imread('kf/wk_AR15/00005.png'); cv2.imwrite('c_k.png',cv2.resize(f[360:720,780:1140],None,fx=3,fy=3))

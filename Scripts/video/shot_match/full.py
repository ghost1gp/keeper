# Descomposicion completa: por tiro {capa:(wav,tono,offset_seg,ganancia)}.  uso: full.py wav escena arma ads/hip atmo_pat t0 t1 salida [p1]
import json, sys, numpy as np, os
from dec import *
from scipy.signal import resample_poly
from scipy.optimize import minimize
name,scene,W,ads,atm,t0,t1=sys.argv[1:8]; t0=float(t0);t1=float(t1); fixed=len(sys.argv)>8
X,r=sf.read(name if os.path.exists(name) else D+'/'+name+'.wav',always_2d=True)
if X.shape[1]==8: X=X[:,:2]     # FL/FR (la capa del arma sale solo ahi)
assert r==sr
sp=json.load(open(D+'/sp_'+os.path.basename(name).replace('.wav','')+'.json'))
S=[q for q in sp if t0<=q[0]<=t1 and q[1].startswith(W)]
a0=int((t0-.1)*sr); Y=X[a0:int((t1+2.2)*sr)].astype(float); n=len(Y); T0=a0/sr
SH=[dict(t=q[0],fire=['weap_'+q[1],q[2],(q[0]-T0)*sr]) for q in S]
for i,h in enumerate(SH):
    h['dt']=9 if i==0 else h['t']-SH[i-1]['t']; h['nx']=9 if i==len(SH)-1 else SH[i+1]['t']-h['t']
def place(l,L):  # segmento [i0,i0+m) de la capa
    p,pi,o=l; i0=int(np.floor(o)); m=min(int(len(wav(p))/pi)+2,int(L*sr)); m=min(m,n-i0); return i0,rend(p,pi,o-i0,m)
FULL={'fire':1.9,'mech':.9,'lfe':.5,'first':.55,'atmo':2.1}
def keys(): return [(i,k) for i,h in enumerate(SH) for k in('fire','lfe','mech','first','atmo') if k in h]
from scipy.sparse import csc_matrix
from scipy.sparse.linalg import lsqr
def solve(lo=25,hi=16000):
    K=keys(); segs=[place(SH[i][k],FULL[k]) for i,k in K]
    B=[(i0,bp(np.pad(u,((0,200),(0,0))),lo,hi)) for i0,u in segs]; Yb=bp(Y,lo,hi)
    G=np.zeros((len(K),len(K))); b=np.zeros(len(K))
    for a,(i,u) in enumerate(B):
        e=min(i+len(u),n); b[a]=(Yb[i:e]*u[:e-i]).sum()
        for c in range(a,len(K)):
            j,v=B[c]; s0=max(i,j); s1=min(i+len(u),j+len(v),n)
            if s1>s0: G[a,c]=G[c,a]=(u[s0-i:s1-i]*v[s0-j:s1-j]).sum()
    g=np.linalg.solve(G+np.eye(len(K))*1e-3*np.median(np.diag(G)),b)
    R=Y.copy(); Rb=Yb.copy()
    for gg,(i,u),(i2,ub) in zip(g,segs,B): R[i:i+len(u)]-=gg*u; e=min(i2+len(ub),n); Rb[i2:e]-=gg*ub[:e-i2]
    return dict(zip(K,g)),R,1-(Rb**2).sum()/(Yb**2).sum()
def refine(R,l,g,lo,hi,w0,w1,dp=.004,ds=30):
    """pule (tono, offset) de una capa sobre residuo+capa"""
    p,pi,o=l; a=max(int(o+w0*sr),0); b=min(int(o+w1*sr),n); m=b-a; y=R[a:b]+g*rend(p,pi,o-a,m); y=bp(y,lo,hi)
    def f(v):
        u=bp(rend(p,pi+v[0]*dp,o+v[1]*ds-a,m),lo,hi); return -abs((u*y).sum())/np.sqrt((u**2).sum()*(y**2).sum()+1e-9)
    s=minimize(f,[0,0],method='Nelder-Mead',options=dict(maxiter=60,initial_simplex=[[0,0],[.4,0],[0,.4]],xatol=.01,fatol=1e-5))
    return [p,pi+s.x[0]*dp,o+s.x[1]*ds],-s.fun
BAND={'fire':(300,9000,.02,.075),'mech':(700,9000,.02,.15),'first':(900,9000,.015,.09),'lfe':(28,150,.0,.25)}
P0=[1.0] if fixed else None
suf='_ads' if ads=='ads' else ''
for i,h in enumerate(SH):
    o=h['fire'][2]; at=o+.030*sr/h['fire'][1]       # ataque
    a=max(int(o-.02*sr),0); m=min(int(.33*sr),n-a)
    # residuo local quitando lo ya ajustado
    def local():
        R=Y[a:a+m].copy(); L=[]
        for j in range(max(0,i-12),i+1):
            for k in('fire','lfe','mech','first'):
                if k in SH[j]: 
                    u=rend(SH[j][k][0],SH[j][k][1],SH[j][k][2]-a,m)
                    if (u**2).sum()>1e-3: L.append(u)
        A=np.stack([bp(u,25,16000).ravel() for u in L],1); y=bp(R,25,16000).ravel(); g=np.linalg.lstsq(np.vstack([A,np.eye(A.shape[1])*.5]),np.concatenate([y,np.zeros(A.shape[1])]),rcond=None)[0]
        return R-sum(x*u for x,u in zip(g,L))
    end=min(.33,.02+h['nx']+.02)
    lay=[('lfe',fam(f'weap_{W}_fire_plr_lfe*'),28,150,(.02,max(end,.1)),P0 or np.arange(.86,1.15,.01)),
         ('mech',fam(f'weap_{W}_fire_plr_mech{suf}_0?')or fam(f'weap_{W}_fire_plr_mech_0?'),900,9000,(.04,min(end,.2)),P0 or np.arange(.93,1.071,.005))]
    if h['dt']>.12: lay.append(('first',(fam(f'weap_{W}_{"fire_first" if W!="mike4" else "fire_dryfire"}_plr{suf}_0?') or fam(f'weap_{W}_{"fire_first" if W!="mike4" else "fire_dryfire"}_plr_0?')),1200,9000,(.03,min(end,.12)),P0 or np.arange(.93,1.071,.005)))
    for nm,c,lo,hi,win,P in lay:
        b=search(local(),c,o-a,6 if nm!='lfe' else 9,lo,hi,win,P)
        if len(b)<4: continue
        h[nm]=[b[1],float(b[2]),float(b[3]+a)]; h[nm+'_q']=float(b[0])
G,R,ev=solve()
for it in range(1 if not fixed else 1):
    for i,h in enumerate(SH):
        for k in('fire','lfe','mech','first'):
            if k in h: h[k],h[k+'_q']=refine(R,h[k],G[(i,k)],*BAND[k])
    G,R,ev=solve()
# ambiente en el residuo (12 kHz, rejilla fina)
ds=4;f=sr/ds; A=fam(atm); AP=np.arange(.82,1.22,.0015) if not fixed else [1.0]
def flat(z,ms=30):
    k=int(ms*f/1000); return z/np.sqrt(np.convolve(z**2,np.ones(k)/k,'same')+1e-9)
sb=butter(2,[150,2800],'band',fs=f,output='sos'); N=2**15; C=[]
for p in A:
    w=resample_poly(wav(p).mean(1),1,ds)[:int(2*f)]
    for pi in AP: 
        u=flat(sosfiltfilt(sb,np.interp(np.arange(0,len(w)-1,pi),np.arange(len(w)),w)))[:int(1.7*f)]; C.append((p,float(pi),rfft(u,N)))
for i,h in enumerate(SH):
    if h['nx']<.3 and not (h['nx']>.14): continue
    o=h['fire'][2]; w0=.09 if h['nx']>.3 else .06; w1=min(h['nx']+.02,.75); s0=int((o+w0*sr)/ds); y=flat(sosfiltfilt(sb,resample_poly(R[max(int(o)-4000,0):int(o+w1*sr)+4000].mean(1),1,ds))); off=(int(o)-max(int(o)-4000,0))/ds; y=y[int(off+w0*f):int(off+w1*f)]; F=rfft(y,N)
    best=[]
    for p,pi,U in C:
        c=irfft(U*np.conj(F),N); i0=max(int((w0-.075)*f),0); q=c[i0:int((w0+.01)*f)]; j=int(np.argmax(q)); best.append((q[j]/len(y),p,pi,(w0-(i0+j)/f)))
    best.sort(reverse=True); alt=next(b for b in best if b[1]!=best[0][1] or abs(b[2]-best[0][2])>.01)
    h['atmo_q']=float(best[0][0]); h['atmo_alt']=float(alt[0])
    if best[0][0]>.14: h['atmo']=[best[0][1],best[0][2],o+best[0][3]*sr]
G,R,ev=solve()
for i,h in enumerate(SH):
    if 'atmo' in h: h['atmo'],_=refine(R,h['atmo'],G[(i,'atmo')],150,5000,.05,min(h['nx'],.7),dp=.001,ds=10)
G,R,ev=solve()
for i,h in enumerate(SH):
    at=h['fire'][2]+.030*sr/h['fire'][1]; print('%8.3f dt%5.0f'%(h['t'],min(h['dt']*1000,9999)),end=' ')
    for k,a in (('fire',.0305),('lfe',.0305),('mech',.0305),('first',.0215),('atmo',.021)):
        if k in h: h[k+'_g']=float(G[(i,k)]); d=(h[k][2]+a*sr/h[k][1]-h['fire'][2]-.0305*sr/h['fire'][1])/sr*1000; h[k+'_d']=d; print('| %s%s g%.3f p%.3f d%+5.1f q%.2f'%(k,h[k][0][-2:],G[(i,k)],h[k][1],d,h[k+'_q']),end=' ')
    print()
print('varianza explicada %.3f'%ev, 'tiros',len(SH))
json.dump(SH,open(D+f'/fit_{scene}.json','w')); np.save(D+f'/res_{scene}.npy',R.astype(np.float32)); np.save(D+f'/y_{scene}.npy',Y.astype(np.float32))


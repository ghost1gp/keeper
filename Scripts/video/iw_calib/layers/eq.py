import json,sys
from dec import *
# EQ: ganancia por tercio de octava del conjunto modelo (capas con sus ganancias relativas) y por capa
from scipy.signal import butter
cent=[40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,15000]
for sc in sys.argv[1:]:
    H=json.load(open(D+f'/fit_{sc}.json')); Y=np.load(D+f'/y_{sc}.npy').astype(float); n=len(Y)
    M={}
    for k in('fire','lfe','mech','atmo','first'):
        z=np.zeros((n,2))
        for h in H:
            if k in h:
                p,pi,o=h[k]; i0=int(o); m=min(int(len(wav(p))/pi)+2,n-i0)
                if i0<0: continue
                z[i0:i0+m]+=max(h[k+'_g'],0)*rend(p,pi,o-i0,m)
        M[k]=z
    mask=np.zeros(n,bool)
    for h in H: a=int(h['fire'][2]+.02*sr); mask[a:a+int(min(.35,h['nx']+.0)*sr)]=1
    print('==',sc); print('f     ',' '.join('%5d'%c for c in cent)); rows={k:[] for k in('todo','coh','fire','atmo')}
    for c in cent:
        lo,hi=c*2**(-1/6),min(c*2**(1/6),23000); y=bp(Y,lo,hi)[mask]; B={k:bp(M[k],lo,hi)[mask] for k in M}; t=sum(B.values()); 
        g=(t*y).sum()/(t*t).sum(); rows['todo'].append(20*np.log10(abs(g)+1e-3)); rows['coh'].append((t*y).sum()/np.sqrt((t*t).sum()*(y*y).sum()))
        A=np.stack([B['fire'].ravel(),(B['lfe']+B['mech']+B['first']).ravel(),B['atmo'].ravel()],1); q=np.linalg.lstsq(A,y.ravel(),rcond=None)[0]; rows['fire'].append(20*np.log10(max(q[0],1e-2))); rows['atmo'].append(20*np.log10(max(q[2],1e-2)))
        rows.setdefault('energia',[]).append(10*np.log10((y*y).sum()/(t*t).sum()))
    for k,v in rows.items(): print('%-7s'%k,' '.join('%5.1f'%q if k!='coh' else '%5.2f'%q for q in v))

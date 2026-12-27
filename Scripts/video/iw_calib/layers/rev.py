# El residuo (audio - capas) es reverb? FIR capas->residuo ajustado en unos tramos y validado en otros.
from clip import *
from scipy.signal import resample_poly
from scipy.linalg import solve_toeplitz
from numpy.fft import rfft,irfft
import json
ds=6; f=sr//ds
def ser(sc,tr=None):
    H=json.load(open(D+f'/fit_{sc}.json'));Y=np.load(D+f'/y_{sc}.npy').astype(float)
    if tr: Y=tr(Y)
    G=gains(H,Y);n=len(Y);X=np.zeros((n,2));L=dict(fire=1.9,mech=.9,lfe=.5,first=.55,atmo=2.1)
    for (i,k),g in G.items():
        p,pi,o=H[i][k];i0=int(o);m=min(int(len(wav(p))/pi)+2,n-i0)
        if i0>=0: X[i0:i0+m]+=g*rend(p,pi,o-i0,m)
    x=bp(X,120,3600).mean(1);r=bp(Y-X,120,3600).mean(1);y=bp(Y,120,3600).mean(1)
    x,r,y=[resample_poly(v,1,ds) for v in(x,r,y)]
    t=np.array([h['fire'][2]/ds+.03*f for h in H]); # bloques = pulsaciones
    cut=[0]+[int(t[i]-.02*f) for i in range(1,len(H)) if H[i]['dt']>.3]+[len(x)]
    return x,r,y,cut
def test(nm,scs,tr=None,T=.35,ridge=.03):
    X=[]; 
    for sc in scs:
        x,r,y,cut=ser(sc,tr)
        for a,b in zip(cut,cut[1:]):
            if b-a>.1*f: X.append((x[a:b],r[a:b],y[a:b]))
    n=int(T*f); o=[]; hs=[]
    for fold in range(min(4,len(X))):
        rxx=np.zeros(n);rxr=np.zeros(n)
        for i,(x,r,y) in enumerate(X):
            if i%4==fold: continue
            N=2**int(np.ceil(np.log2(len(x)+n))); F=rfft(x,N);rxx+=irfft(abs(F)**2,N)[:n];rxr+=irfft(rfft(r,N)*np.conj(F),N)[:n]
        rxx[0]*=1+ridge; h=solve_toeplitz(rxx,rxr); hs.append(h)
        for i,(x,r,y) in enumerate(X):
            if i%4==fold: p=np.convolve(x,h)[:len(x)]; o.append(((r**2).sum(),((r-p)**2).sum(),(y**2).sum(),(p**2).sum()))
    o=np.array(o).sum(0); h=np.mean(hs,0); e=[10*np.log10((h[int(a*f):int(b*f)]**2).sum()+1e-12) for a,b in((0,.01),(.01,.03),(.03,.06),(.06,.1),(.1,.16),(.16,.25),(.25,.35))]
    print('%-26s bloques %2d | residuo/total %.2f | reverb explica (validado) %.1f%% del residuo | energia FIR 0-10,30,60,100,160,250,350 ms:'%(nm,len(X),o[0]/o[2],100*(1-o[1]/o[0])),' '.join('%.0f'%q for q in e)); sys.stdout.flush()
clipf=lambda Y:aac(np.clip(Y*1.05,-1,1))
test('MW19 MP5 exterior',['oldhip','exthip','exthip2','exthip3']); test('MW19 MP5 cafe',['cafeP']); test('MW19 MP5 ruina',['ruinP']); test('MW19 M4 cafe',['cafeM']); test('MW19 M4 ruina',['ruinM']); test('MW19 M4 hotel ads',['hotelMads'])
test('keeper MP5 ext clip+aac',['n2hip','n3hip'],clipf); test('keeper MP5 int clip+aac',['pih'],clipf); test('keeper M4 int clip+aac',['aih'],clipf)

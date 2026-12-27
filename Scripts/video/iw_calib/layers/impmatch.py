# impactos de IW en el residuo (audio - capas): correlacion normalizada contra plantillas y contra las mismas plantillas invertidas en el tiempo (control)
from clip import *
import glob,os
from scipy.fft import rfft,irfft,next_fast_len
from scipy.signal import resample_poly
ds=2;f=sr//ds;T={}
for p in sorted(glob.glob(D+'/imp/*.wav')):
    x,r=sf.read(p,always_2d=True); x=x.mean(1); x=resample_poly(x,f,r) if r!=f else x; T[os.path.basename(p)[:-4]]=x
def res(sc):
    H=json.load(open(D+f'/fit_{sc}.json'));Y=np.load(D+f'/y_{sc}.npy').astype(float);G=gains(H,Y);R=Y.copy();n=len(Y);L=dict(fire=1.9,mech=.9,lfe=.5,first=.55,atmo=2.1)
    for (i,k),g in G.items():
        p,pi,o=H[i][k];i0=int(o);m=min(int(len(wav(p))/pi)+2,n-i0)
        if i0>=0: R[i0:i0+m]-=g*rend(p,pi,o-i0,m)
    return H,resample_poly(bp(R,500,9000).mean(1),1,ds)
W0=int(.06*f)
def run(sc,rev,P):
    H,r=res(sc);N=next_fast_len(len(r)+W0+10);F=rfft(r,N);c2=np.concatenate([[0],np.cumsum(r**2)]);den=np.sqrt(np.maximum(c2[W0:]-c2[:-W0],0)+1e-4);out=[]
    B=np.zeros(len(den));who=np.zeros(len(den),int);nm=[]
    for k,x in T.items():
        a=int(np.argmax(np.abs(x)));x=x[max(a-int(.004*f),0):]
        for pi in P:
            u=np.interp(np.arange(0,min(len(x)-1,W0*pi+2),pi),np.arange(len(x)),x); u=np.pad(u,(0,max(0,W0-len(u))))[:W0]; u=u[::-1] if rev else u
            u=bp(np.repeat(np.pad(u,(200,200))[:,None],2,1).repeat(1,1),500,9000)[200:-200,0] if False else u-u.mean()
            c=np.abs(irfft(F*np.conj(rfft(u,N)),N)[:len(den)])/den/np.sqrt((u**2).sum()+1e-9); q=c>B;B[q]=c[q];who[q]=len(nm);nm.append((k,pi))
    for h in H:
        a=int((h['fire'][2]+.03*sr)/ds); j0=a; j1=min(a+int(min(.074,h['nx'])*f),len(B)); 
        if j1-j0<50: continue
        j=j0+int(np.argmax(B[j0:j1])); out.append((B[j],nm[who[j]],(j-a)/f*1000))
    return out
P=np.arange(.9,1.101,.01)
from collections import Counter
for sc in('cafeP','ruinP','hotelP','cafeM','ruinM','hotelMads','exthip','oldhip','pih'):
    a=run(sc,0,P);b=run(sc,1,P);A=np.array([q[0] for q in a]);Bq=np.array([q[0] for q in b]);th=np.percentile(Bq,95)
    good=[q for q in a if q[0]>th]; c=Counter(q[1][0].rsplit('_',1)[0] for q in good)
    print('%-9s n%2d corr med %.2f max %.2f | control med %.2f p95 %.2f | sobre control %d%% | %s | t %s'%(sc,len(a),np.median(A),A.max(),np.median(Bq),th,100*len(good)/len(a),dict(c.most_common(4)),np.round([q[2] for q in good][:8],0))); sys.stdout.flush()

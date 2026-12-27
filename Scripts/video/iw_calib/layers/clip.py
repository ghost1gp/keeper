import json,subprocess,sys,numpy as np
from dec import *
from scipy.signal import butter,sosfiltfilt
C=[50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500]
W={'ataque':(-.002,.025),'cuerpo':(.025,.070),'cola':(.09,.25)}
K5=('fire','lfe','mech','first','atmo')
def gains(H,Y):
    n=len(Y); K=[(i,k) for i,h in enumerate(H) for k in K5 if k in h]; FL=dict(fire=1.9,mech=.9,lfe=.5,first=.55,atmo=2.1); B=[]
    for i,k in K:
        p,pi,o=H[i][k]; i0=int(np.floor(o)); m=min(int(len(wav(p))/pi)+2,int(FL[k]*sr),n-i0); B.append((i0,bp(np.pad(rend(p,pi,o-i0,m),((0,200),(0,0))),25,16000)))
    Yb=bp(Y,25,16000); G=np.zeros((len(K),)*2); b=np.zeros(len(K))
    for a,(i,u) in enumerate(B):
        e=min(i+len(u),n); b[a]=(Yb[i:e]*u[:e-i]).sum()
        for c in range(a,len(K)):
            j,v=B[c]; s0=max(i,j); s1=min(i+len(u),j+len(v),n)
            if s1>s0: G[a,c]=G[c,a]=(u[s0-i:s1-i]*v[s0-j:s1-j]).sum()
    g=np.linalg.solve(G+np.eye(len(K))*1e-3*np.median(np.diag(G)),b)
    return {q:float(x) for q,x in zip(K,g)}
def aac(Y):
    a=D+'/_t.wav'; sf.write(a,Y,sr,subtype='FLOAT'); subprocess.run(['ffmpeg','-v','error','-y','-i',a,'-c:a','aac','-b:a','192k',D+'/_t.m4a'],check=True); subprocess.run(['ffmpeg','-v','error','-y','-i',D+'/_t.m4a','-c:a','pcm_f32le',D+'/_u.wav'],check=True)
    z,_=sf.read(D+'/_u.wav',always_2d=True); z=z[:len(Y)]; return np.pad(z,((0,len(Y)-len(z)),(0,0)))
def feats(scs,tr=None):
    F={g:dict(pk=[],cr=[],E={w:[] for w in W},**{k:[] for k in K5}) for g in('uno','raf')}
    for sc in scs:
        H=json.load(open(D+f'/fit_{sc}.json'));Y=np.load(D+f'/y_{sc}.npy').astype(float)
        if tr: Y=tr(Y)
        G=gains(H,Y); BB=np.stack([(sosfiltfilt(butter(3,[c*2**(-1/6),c*2**(1/6)],'band',fs=sr,output='sos'),Y,axis=0)**2).mean(1) for c in C]); cs=np.concatenate([np.zeros((len(C),1)),np.cumsum(BB,1)],1); idx=0
        for i,h in enumerate(H):
            idx=0 if h['dt']>.3 else idx+1; g='uno' if idx==0 else 'raf' if idx>=3 else None
            if not g: continue
            a=h['fire'][2]+.0305*sr/h['fire'][1]; y=Y[int(a-100):int(a+2400)].mean(1); f=F[g]; f['pk'].append(np.abs(y).max()); f['cr'].append(20*np.log10(np.abs(y).max()/np.sqrt((y**2).mean())))
            for k in K5:
                if k in h and h.get(k+'_q',0)>=dict(fire=.4,lfe=.55,mech=.2,first=.2,atmo=.25)[k]: f[k].append(G[(i,k)])
            for w,(p,q) in W.items():
                if w=='cola' and h['nx']<q+.03: continue
                i0,i1=int(a+p*sr),int(a+q*sr); f['E'][w].append(10*np.log10((cs[:,i1]-cs[:,i0])/(i1-i0)+1e-12))
    return F
def show(nm,F,R=None):
    for g in('uno','raf'):
        f=F[g]; t=' '.join('%s %.3f'%(k,np.median(f[k])) for k in K5 if len(f[k])>1); s='%-14s %s pico %.2f cresta %.1f | %s'%(nm,g,np.median(f['pk']),np.median(f['cr']),t)
        if R:
            for w in W:
                if len(f['E'][w])>1 and len(R[g]['E'][w])>1: d=np.median(f['E'][w],0)-np.median(R[g]['E'][w],0); s+=' | %s |%.1f| ses %+.1f'%(w,np.abs(d).mean(),d.mean())
        print(s)
    sys.stdout.flush()
if __name__=='__main__':
    for t,ref,k in(('MP5 cadera',['oldhip','exthip','exthip2','exthip3'],['n2hip','n3hip']),('MP5 ADS',['oldads','extads2'],['n2ads','n3ads']),('M4 ADS',['hotelMads'],['a2ads'])):
        R=feats(ref); print('\n##',t); show('MW19',R); show('keeper lineal',feats(k),R)
        for g in(.6,.75,.9,1.05,1.25): show('recorte x%.2f'%g,feats(k,lambda Y:aac(np.clip(Y*g,-1,1))),R)

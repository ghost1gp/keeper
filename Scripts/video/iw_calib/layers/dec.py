import numpy as np, soundfile as sf, glob, os, sys
from scipy.signal import butter, sosfiltfilt
from scipy.fft import rfft,irfft,next_fast_len
D=os.path.dirname(os.path.abspath(__file__)); I='D:/Unreal Projects/keeper/Saved/IWAudioImport/'; sr=48000
_c={}
def wav(p):
    if p not in _c:
        a,r=sf.read(I+p+'.wav',always_2d=True); assert r==sr; _c[p]=np.repeat(a,2,1) if a.shape[1]==1 else a
    return _c[p]
def rend(p,pitch,off,n):
    """capa p, tono pitch, empieza en off muestras (fraccional) -> n x 2"""
    a=wav(p); k=(np.arange(n)-off)*pitch; i=np.arange(len(a)); out=np.zeros((n,2))
    ok=(k>=0)&(k<len(a)-1); 
    for c in(0,1): out[ok,c]=np.interp(k[ok],i,a[:,c])
    return out
def fam(pat): return [os.path.basename(p)[:-4] for p in sorted(glob.glob(I+pat+'.wav'))]
def bp(x,lo,hi): return sosfiltfilt(butter(2,[lo,hi],'band',fs=sr,output='sos'),x,axis=0)
def search(res,cands,o0,span_ms,lo,hi,win,P):
    """mejor (corr,nombre,tono,offset) de cands en el residuo, offset en o0±span"""
    n=len(res); R=bp(res,lo,hi); w0,w1=int(win[0]*sr),int(win[1]*sr); best=(0,)
    R=R.copy(); R[:max(0,w0)]=0; R[w1:]=0; N=next_fast_len(2*n); F=rfft(R,N,axis=0); er=np.sqrt((R**2).sum()); S=int(span_ms*sr/1000)
    for p in cands:
        for pi in P:
            u=bp(rend(p,pi,o0,n),lo,hi); u[:max(0,w0)]=0; u[w1:]=0
            c=irfft((F*np.conj(rfft(u,N,axis=0))).sum(1),N); c=np.concatenate([c[-S:],c[:S+1]]); i=int(np.argmax(c)); q=c[i]/(er*np.sqrt((u**2).sum())+1e-12)
            if q>best[0]: best=(q,p,pi,o0+i-S)
    return best

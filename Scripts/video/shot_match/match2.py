import numpy as np, soundfile as sf, glob, os, sys, json
from scipy.signal import fftconvolve, butter, sosfiltfilt, resample
D=os.path.dirname(__file__)
I='D:/Unreal Projects/keeper/Saved/IWAudioImport/'
x,sr=sf.read(D+'/'+sys.argv[1]+'.wav',always_2d=True); 
hp=butter(4,[400,9000],'band',fs=sr,output='sos')
m=sosfiltfilt(hp,x.mean(1)).astype(np.float32); W=int(.04*sr)
c2=np.concatenate([[0],np.cumsum(m.astype(float)**2)])
P=np.round(np.arange(.90,1.1001,.005),4)
best=np.zeros(len(m)-W+1); who=np.zeros(len(best),int); names=[]
from scipy.fft import rfft,irfft,next_fast_len
N=next_fast_len(len(m)+W); M=rfft(m,N)
for w in(sys.argv[3].split(',') if len(sys.argv)>3 else('mpapa5','mike4')):
  for p in sorted(glob.glob(I+f'weap_{w}_fire_plr_0?.wav')+glob.glob(I+f'weap_{w}_fire_last_fire_plr_0?.wav')):
    t,_=sf.read(p,always_2d=True); t=t.mean(1)
    for pi in P:
        u=np.interp(np.arange(0,len(t)-1,pi),np.arange(len(t)),t); u=sosfiltfilt(hp,u)
        o=int(.024*sr/pi); u=u[o:o+W]
        r=irfft(M*np.conj(rfft(u,N)),N)[:len(best)]
        q=np.abs(r)/np.sqrt((c2[W:]-c2[:-W]+1e-4)*(u**2).sum())
        k=q>best; best[k]=q[k]; who[k]=len(names); names.append((os.path.basename(p)[5:-4],float(pi)))
from scipy.signal import find_peaks
pk,_=find_peaks(best,height=float(sys.argv[2]),distance=int(.06*sr))
last=-9; out=[]
for i in pk:
    n,pi=names[who[i]]; t=i/sr-.024/pi; out.append((t,n,pi,float(best[i])))
    print(('\n%.4f'%t if t-last>.2 else ' +%.1f'%(1000*(t-last))),n.replace('mpapa5','P').replace('mike4','M').replace('akilo47','K').replace('_fire_plr',''),pi,'%.2f'%best[i],end=';'); last=t
json.dump(out,open(D+'/sp_'+sys.argv[1]+'.json','w'))

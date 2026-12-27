import json,subprocess,sys,numpy as np
from clip import *
# energia por bandas de cada disparo; keeper se recorta a 0 dBFS y pasa por AAC como el video
WW=(('clic',(-.012,-.001)),('ataque',(-.001,.025)),('cuerpo',(.025,.07)),('cola',(.09,.15)),('cola2',(.15,.25)))
def E(scs,tr=None,t0=0,t1=1e9):
    o={}
    for sc in scs:
        H=json.load(open('fit_%s.json'%sc)); Y=np.load('y_%s.npy'%sc).astype(float); Y=tr(Y) if tr else Y
        B=np.stack([(sosfiltfilt(butter(3,[c*2**(-1/6),c*2**(1/6)],'band',fs=sr,output='sos'),Y,axis=0)**2).mean(1) for c in C]); cs=np.concatenate([np.zeros((len(C),1)),np.cumsum(B,1)],1)
        for h in H:
            if h.get('fire_q',0)<.4 or not t0<=h['t']<=t1: continue
            g='uno' if h['dt']>.14 else 'raf'
            for w,(p,q) in WW:
                if h['nx']<q+.015: continue
                a=h['fire'][2]+.0290*sr/h['fire'][1]; i0,i1=int(a+p*sr),int(a+q*sr); o.setdefault((g,w),[]).append((cs[:,i1]-cs[:,i0])/(i1-i0)+1e-12)
    return {k:(10*np.log10(np.median(v,0)),len(v)) for k,v in o.items()}
G=((50,80),(100,160),(200,315),(400,630),(800,1250),(1600,2500),(3150,5000),(6300,12500))
def dif(R,K,full=False):
    for k in sorted(R):
        if k in K:
            d=K[k][0]-R[k][0]; r=10**(R[k][0]/10); e=10**(K[k][0]/10)
            print('%-4s %-6s n%d/%d total %+.1f |'%(*k,R[k][1],K[k][1],10*np.log10(e.sum()/r.sum())),' '.join('%s:%+.1f'%(a,10*np.log10(e[(np.array(C)>=a)&(np.array(C)<=b)].sum()/r[(np.array(C)>=a)&(np.array(C)<=b)].sum())) for a,b in G),'|med %.1f'%np.abs(d).mean())
    sys.stdout.flush()
if __name__=='__main__':
    R=E(sys.argv[1].split(','))
    for g in [float(v) for v in sys.argv[3].split(',')]: print('recorte x%.2f'%g); dif(R,E(sys.argv[2].split(','),lambda Y:aac(np.clip(Y*g,-1,1))))

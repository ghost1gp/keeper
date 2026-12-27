# Ajuste de volumenes/caidas/EQ: sintetiza los mismos tiros del video y compara energia por tercio de octava, ventana y grupo
import json,sys,numpy as np
from dec import *
from scipy.optimize import least_squares
from scipy.signal import sosfilt
C=np.array([40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500])
KS=('fire','lfe','mech','first','atmo'); NF=4096
fr=np.fft.rfftfreq(NF,1/sr); BM=np.stack([(fr>=c*2**(-1/6))&(fr<c*2**(1/6)) for c in C]).astype(float); 
WIN=[(-.002,.03),(.03,.072),(.09,.17),(.17,.40)]
def peq(f,g,o):   # respuesta de una campana RBJ (la de UE), |H| y fase -> complejo
    A=10**(g/40);w=2*np.pi*f/sr;al=np.sin(w)*np.sinh(np.log(2)/2*o*w/np.sin(w)); b=np.array([1+al*A,-2*np.cos(w),1-al*A]);a=np.array([1+al/A,-2*np.cos(w),1-al/A]); z=np.exp(-2j*np.pi*fr/sr)
    return (b[0]+b[1]*z+b[2]*z*z)/(a[0]+a[1]*z+a[2]*z*z)
rng=np.random.default_rng(1)
def build(sc,adsflag,atm,delay):
    H=json.load(open(D+f'/fit_{sc}.json')); Y=np.load(D+f'/y_{sc}.npy').astype(float); n=len(Y); idx=0; fa=fam(atm); out=[]
    M={(k,g):np.zeros((n,2)) for k in KS for g in range(4)}
    for h in H:
        idx=0 if h['dt']>.12 else idx+1; h['idx']=idx; at=h['fire'][2]+.0305*sr/h['fire'][1]; h['at']=at
        if 'atmo' not in h: pi=rng.uniform(.9,1.1); h['atmo']=[fa[rng.integers(len(fa))],pi,at+delay*sr-.021*sr/pi]
        for k in KS:
            if k=='first' and idx>0: continue
            if k not in h: continue
            if k in('mech','first') and h.get(k+'_q',1)<.2: # capa mal localizada: colocar alineada al ataque
                h[k]=[h[k][0],1.0,at+(-.009 if k=='first' else 0)*sr-(.0215 if k=='first' else .0305)*sr]
            p,pi,o=h[k]; i0=int(o); m=min(int(len(wav(p))/pi)+2,n-i0)
            if i0>=0: M[(k,min(idx,3))][i0:i0+m]+=rend(p,pi,o-i0,m)
    # espectros por ventana: S[capa,rampa] complejos
    rows=[]
    for i,h in enumerate(H):
        for wi,(a,b) in enumerate(WIN):
            if b>.08 and h['nx']<b: continue
            i0=int(h['at']+a*sr);L=int((b-a)*sr); L2=min(L,NF); segs=[(i0+q,min(L2,L-q)) for q in range(0,L,L2)]
            for s0,l in segs:
                if s0+l>n or l<400: continue
                w=np.hanning(l)[:,None]; f=lambda z:np.fft.rfft((z[s0:s0+l]*w).mean(1),NF)
                rows.append((min(h['idx'],3),wi,f(Y),{k:f(M[k]) for k in M}))
    return rows,adsflag
def pack(scs): return [(build(*s)) for s in scs]
def energies(data,vol,volA,drop,dropA,eq):
    """-> dict (escena,grupo,ventana)->(video,modelo) en dB por banda"""
    H=np.ones(len(fr),complex)
    for f,g,o in eq: H=H*peq(f,g,o)
    acc={}
    for si,(rows,ad) in enumerate(data):
        v=volA if ad else vol; d=dropA if ad else drop
        for gi,wi,y,m in rows:
            z=0
            for (k,r),x in m.items(): z=z+v[k]*10**(-d[k]*min(r,3)/3/20)*x
            e=acc.setdefault((si,gi,wi),[0,0,0]); e[0]=e[0]+BM@np.abs(y)**2; e[1]=e[1]+BM@np.abs(z*H)**2; e[2]+=1
    return {k:(10*np.log10(e[0]/e[2]+1e-9),10*np.log10(e[1]/e[2]+1e-9),e[2]) for k,e in acc.items()}
def score(E): return np.mean([np.abs(b-a).mean() for a,b,n in E.values()]),{k:np.round((b-a),1) for k,(a,b,n) in E.items()}
EX='weap_smg_fire_plr_atmo_ext1_0?';IN='weap_smg_fire_plr_atmo_int1_0?';AR='weap_ar_fire_plr_atmo_int1_0?'
if __name__=='__main__':
    which=sys.argv[1]
    if which=='mp5':
        data=pack([('oldhip',0,EX,.018),('exthip',0,EX,.018),('exthip2',0,EX,.018),('exthip3',0,EX,.018),('oldads',1,EX,.02),('extads2',1,EX,.02)])
        v0=dict(fire=1.,lfe=.39,mech=.55,first=.45,atmo=.36);a0=dict(fire=1.12,lfe=.49,mech=.67,first=.79,atmo=.58);d0=dict(fire=2.5,lfe=5.,mech=2.5,first=0.,atmo=8.);da0=dict(fire=3.,lfe=3.,mech=3.,first=0.,atmo=8.)
        eq0=[(550,-3,1.5),(80,4,1.5),(6000,2.5,2)]; both=True
    else:
        data=pack([('cafeM',0,AR,.034),('ruinM',0,AR,.034),('hotelMhip',0,AR,.04),('hotelMads',1,AR,.04)])
        v0=dict(fire=1.,lfe=.39,mech=.55,first=.45,atmo=.36);a0=dict(fire=1.12,lfe=.49,mech=.67,first=.79,atmo=.58);d0=dict(fire=2.5,lfe=5.,mech=2.5,first=0.,atmo=8.);da0=dict(fire=3.,lfe=3.,mech=3.,first=0.,atmo=8.)
        eq0=[(550,-3,1.5),(80,4,1.5),(6000,2.5,2)]
    s0,_=score(energies(data,v0,a0,d0,da0,eq0)); print(which,'parametros actuales de keeper, mismos tiros: error medio %.2f dB'%s0)
    DK=('fire','lfe','mech','atmo')
    def un(x):
        x=list(x); v={k:np.exp(x.pop(0)) for k in KS}; a={k:np.exp(x.pop(0)) for k in KS}; d={k:x.pop(0) for k in DK}; da={k:x.pop(0) for k in DK}; d['first']=da['first']=0
        eq=[(float(np.exp(x.pop(0))),x.pop(0),x.pop(0)) for _ in range((len(x))//3)]; return v,a,d,da,eq
    x0=[np.log(v0[k]) for k in KS]+[np.log(a0[k]) for k in KS]+[d0[k] for k in DK]+[da0[k] for k in DK]
    lo=[np.log(.03)]*10+[0]*8; hi=[np.log(2.5)]*10+[12]*8
    for f,g,o in [(480,-2,1.2),(90,1,1.2),(6500,1.5,1.8),(220,0,1.0)]: x0+=[np.log(f),g,o]; lo+=[np.log(f/1.6),-9,.4]; hi+=[np.log(f*1.6),7,2.0]
    prior=np.array(x0[:18])
    def res(x):
        E=energies(data,*un(x)); r=np.concatenate([(b-a)*np.sqrt(min(n,8)/8) for a,b,n in E.values()]); 
        return np.concatenate([r,(np.asarray(x[18:])[1::3])*.8,(np.asarray(x[10:18])-prior[10:])*.3])
    s=least_squares(res,x0,bounds=(lo,hi),loss='soft_l1',f_scale=2,max_nfev=60)
    v,a,d,da,eq=un(s.x); E=energies(data,v,a,d,da,eq); sc,det=score(E)
    print('ajustado: error medio %.2f dB'%sc)
    f=lambda q:' '.join('%s %.3f'%(k,x) for k,x in q.items()); print(' cadera',f(v));print(' ADS   ',f(a));print(' caida ',f(d));print(' caidaA',f(da));print(' EQ',[tuple(round(float(q),2) for q in b) for b in eq])
    bias=np.mean(np.stack([b-a for a,b,n in E.values()]),0); print(' sesgo por banda',dict(zip(C.tolist(),np.round(bias,1).tolist())))
    for k,z in det.items(): print('  ',k,E[k][2],'%.1f'%np.abs(z).mean(),z.tolist())
    json.dump(dict(v=v,a=a,d=d,da=da,eq=eq),open(D+f'/par_{which}.json','w'))

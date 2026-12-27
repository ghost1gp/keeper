import sys,json,numpy as np
from opt import *
which=sys.argv[1]
DK=('fire','lfe','mech','atmo')
if which=='mp5':
    data=pack([('oldhip',0,EX,.018),('exthip',0,EX,.018),('exthip2',0,EX,.018),('exthip3',0,EX,.018),('oldads',1,EX,.018),('extads2',1,EX,.018)])
    v0=dict(fire=.80,lfe=.44,mech=.40,first=.42,atmo=.24);a0=dict(fire=.78,lfe=.445,mech=.48,first=.47,atmo=.21);d0=dict(fire=2.8,lfe=3.8,mech=1.,atmo=5.3);da0=dict(fire=1.9,lfe=2.1,mech=2.6,atmo=5.3)
    e0=[(500,-3,1.2),(90,1.3,1.2),(6500,1.3,1.8),(210,-3,1.0)]
else:
    data=pack([('cafeM',0,AR,.034),('ruinM',0,AR,.034),('hotelMhip',0,AR,.04),('hotelMads',1,AR,.04)])
    v0=dict(fire=.78,lfe=.44,mech=.25,first=.53,atmo=.58);a0=dict(fire=.48,lfe=.82,mech=.35,first=.58,atmo=.40);d0=dict(fire=5.,lfe=3.,mech=3.,atmo=5.4);da0=dict(fire=2.7,lfe=3.4,mech=2.3,atmo=5.4)
    e0=[(500,0,1.2),(90,0,1.2),(6500,0,1.8),(1500,0,1.2)]
v,a=dict(v0),dict(a0)
def un(x):
    x=list(x); vv={k:v0[k]*10**(x.pop(0)/20) for k in DK}; aa={k:a0[k]*10**(x.pop(0)/20) for k in DK}; vv['first']=v0['first'];aa['first']=a0['first']
    d={k:x.pop(0) for k in DK}; da={k:x.pop(0) for k in DK}; d['first']=da['first']=0; eq=[(float(np.exp(x.pop(0))),x.pop(0),x.pop(0)) for _ in range(len(x)//3)]; return vv,aa,d,da,eq
x0=[0.]*8+[d0[k] for k in DK]+[da0[k] for k in DK]; lo=[-1.5,-1.5,-1.5,-.4]*2+[0]*8; hi=[1.5,1.5,1.5,.4]*2+[8]*8
for f,g,o in e0: x0+=[np.log(f),g,o]; lo+=[np.log(f/1.5),-2,.5]; hi+=[np.log(f*1.5),2,2.]
x0=np.array(x0,float); W=float(sys.argv[2])
def res(x):
    E=energies(data,*un(x)); r=[]
    for (si,gi,wi),(p,q,n) in E.items():
        w=np.sqrt(min(n,10)/10)*(1 if wi<2 else .6); d=(q-p)*w; d[24:]*=.3; r.append(d)
    return np.concatenate(r+[(np.asarray(x[:8]))*W,(np.asarray(x[8:16])-x0[8:16])*W*.6,np.asarray(x[16:])[1::3]*W*.4])
s=least_squares(res,x0,bounds=(lo,hi),loss='soft_l1',f_scale=2.5,max_nfev=50)
p=un(s.x); E=energies(data,*p); sc,_=score(E); s0,_=score(energies(data,*un(x0)))
def grp(E,ws): return np.mean([np.abs(q-r).mean() for (si,gi,wi),(q,r,n) in E.items() if wi in ws and n>=3])
print(which,'inicio %.2f  ajustado %.2f | con>=3 tiros: ataque %.2f cuerpo %.2f cola %.2f'%(s0,sc,grp(E,[0]),grp(E,[1]),grp(E,[2,3])))
f=lambda q:' '.join('%s %.3f'%(k,x) for k,x in q.items()); print(' cadera',f(p[0]));print(' ADS   ',f(p[1]));print(' caida ',f(p[2]));print(' caidaA',f(p[3]));print(' EQ',[tuple(round(float(q),2) for q in b) for b in p[4]])
w=np.array([n for a,b,n in E.values()]); print(' sesgo',dict(zip(C.tolist(),np.round(np.average(np.stack([b-a for a,b,n in E.values()]),0,weights=w),1).tolist())))
json.dump(p,open(D+f'/par3_{which}.json','w'))


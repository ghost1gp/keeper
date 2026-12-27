import json,os,sys,numpy as np
D=os.path.dirname(os.path.abspath(__file__))
def L(scs):
    o=[]
    for s in scs:
        H=json.load(open(D+f'/fit_{s}.json')); idx=0
        for i,h in enumerate(H):
            idx=0 if h['dt']>.3 else idx+1; h['idx']=idx; h['sc']=s; h['last']=h['nx']>.3; o.append(h)
    return o
QM=dict(fire=.4,lfe=.55,mech=.2,first=.2,atmo=.25)
def st(H,k,f,w='_g'):
    v=[h[k+w] if w!='p' else h[k][1] for h in H if k in h and f(h) and h.get(k+'_q',0)>=QM[k] and h[k+'_g']>0]; return np.array(v)
G={'MP5 cad ext MW19':['oldhip','exthip','exthip2','exthip3'],'MP5 cad keeper ANTES':['khip'],'MP5 cad keeper AHORA':['n2hip','n3hip'],'MP5 ADS ext MW19':['oldads','extads2'],'MP5 ADS keeper ANTES':['kads'],'MP5 ADS keeper AHORA':['n2ads','n3ads'],'M4 cad ruina':['ruinM'],'M4 cad cafe':['cafeM'],'AR15 cad keeper AHORA (ext)':['a2hip'],'M4 ADS hotel':['hotelMads'],'AR15 ADS keeper AHORA (ext)':['a2ads']}
for n,s in G.items():
    H=L(s); print('##',n,len(H),'tiros')
    for k in('fire','lfe','mech','first','atmo'):
        a=st(H,k,lambda h:h['idx']==0); b=st(H,k,lambda h:h['idx']>=3); p=st(H,k,lambda h:True,'p'); d=st(H,k,lambda h:True,'_d')
        if len(p)==0: continue
        m=lambda v:'%.3f±%.2f(%d)'%(np.median(v),v.std(),len(v)) if len(v) else '-'
        print('  %-5s 1o/suelto %-16s rafaga>=4 %-16s caida %s  tono p5-p95 %.3f-%.3f med %.3f  ret %.1f±%.1f'%(k,m(a),m(b),'%.1f dB'%(20*np.log10(np.median(b)/np.median(a))) if len(a) and len(b) else '-',*np.percentile(p,[5,95]),np.median(p),np.median(d),d.std()))
    dt=[h['dt']*1000 for h in H if h['dt']<.1]; 
    if dt: print('  cadencia media %.2f ms (%.0f rpm) desv %.2f'%(np.mean(dt),60000/np.mean(dt),np.std(dt)))

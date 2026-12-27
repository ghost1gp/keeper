import json,sys
pose=sys.argv[2]; out=[]
for sc in sys.argv[1].split(','):
    t=[h['t'] for h in json.load(open('fit_%s.json'%sc)) if h.get('fire_g',1)>.05]
    g=[[t[0]]]
    for a,b in zip(t,t[1:]):
        if b-a<.13: g[-1].append(b)
        else: g.append([b])
    f='ads+fire' if pose=='ads' else 'fire'; w='ads' if pose=='ads' else 'idle'
    for i,q in enumerate(g):
        d=q[-1]-q[0]+.03; out.append('%s %.3f'%(f,d))
        gap=(g[i+1][0]-q[0]-d) if i+1<len(g) else 1.6
        out.append('%s %.3f'%(w,min(gap,1.6)))
print('\n'.join(out))

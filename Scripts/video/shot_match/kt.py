from trk import *
import sys,pickle
CFG=dict(ka=([(860,530),(1060,530),(1130,900),(790,900)],[(960,560),(960,800)]),arads=([(890,440),(1040,440),(1040,900),(890,900)],[(960,560),(960,880)]),
 hip=([(1050,500),(1480,500),(1560,900),(1130,900)],[(1107,575),(1363,610)]))
def run(tag,cfg,ref,a=0,b=None,step=1):
    n=len(glob.glob(S+f'/kf/{tag}/*.png')); K=kf(tag,1,n+1); T=track(K,ref,*CFG[cfg]); pickle.dump(T,open(S+f'/k_{tag}.pkl','wb')); print(tag,n)
    for i in range(a,min(b or n,len(T)),step): print('  %3d %.3f p1 %5.1f %5.1f | p2 %5.1f %6.1f | esc %.3f giro %5.2f cc %.2f'%((i,i/60)+tuple(T[i])))
if __name__=='__main__': run(sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4]),int(sys.argv[5]) if len(sys.argv)>5 else None,int(sys.argv[6]) if len(sys.argv)>6 else 1)

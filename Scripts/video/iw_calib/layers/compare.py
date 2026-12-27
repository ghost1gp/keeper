from clip import *
tr=lambda Y:aac(np.clip(Y*1.05,-1,1))
for t,ref,a,o,k in(('MP5 cadera',['oldhip','exthip','exthip2','exthip3'],['khip'],['n2hip','n3hip'],['n4hip','n5hip']),('MP5 ADS',['oldads','extads2'],['kads'],['n2ads','n3ads'],['n4ads','n5ads'])):
    R=feats(ref); print('\n##',t); show('MW19',R); show('ayer',feats(a),R); show('hoy 1a pasada',feats(o,tr),R); show('hoy final',feats(k,tr),R)
R=feats(['exthip','exthip2','exthip3']); print('## CONTROL MW19 vs MW19'); show('video 12-11',feats(['oldhip']),R)

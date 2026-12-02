"""Busca piezas con forma de cartucho, vaina o bala en un XMODEL_EXPORT: eje principal por covarianza y perfil de
diámetro a lo largo del eje (base ancha y punta fina = bala; cilindro con reborde = vaina).

Uso: python -I find_rounds.py <archivo.XMODEL_EXPORT>
"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xmodel_export
from collections import defaultdict

bones, V, T, objs, mats = xmodel_export.read(sys.argv[1])
par = list(range(len(V)))
def f(a):
    while par[a] != a:
        par[a] = par[par[a]]; a = par[a]
    return a
# soldar vértices en la misma posición (costuras de UV)
seen = {}
for i, (p, _) in enumerate(V):
    q = tuple(round(c * 500) for c in p)
    if q in seen:
        a, b = f(seen[q]), f(i)
        if a != b: par[b] = a
    else: seen[q] = i
for t in T:
    a = f(t[2][0][0])
    for c in t[2][1:]:
        b = f(c[0])
        if a != b: par[b] = a
comps = defaultdict(list)
for t in T: comps[f(t[2][0][0])].append(t)

def axis_of(P):
    n = len(P); c = [sum(p[k] for p in P) / n for k in range(3)]
    C = [[sum((p[i] - c[i]) * (p[j] - c[j]) for p in P) / n for j in range(3)] for i in range(3)]
    v = [1.0, 0.3, 0.2]
    for _ in range(50):
        w = [sum(C[i][j] * v[j] for j in range(3)) for i in range(3)]
        l = math.sqrt(sum(x * x for x in w)) or 1; v = [x / l for x in w]
    return c, v

res = []
for ts in comps.values():
    P = list({tuple(V[c[0]][0]) for t in ts for c in t[2]})
    if len(P) < 12: continue
    c, ax = axis_of(P)
    ts_ = [sum((p[k] - c[k]) * ax[k] for k in range(3)) for p in P]
    L = (max(ts_) - min(ts_)) * 25.4
    if not (12 < L < 75): continue
    lo = min(ts_)
    prof = []
    for k in range(8):
        a0 = lo + (max(ts_) - lo) * k / 8; a1 = lo + (max(ts_) - lo) * (k + 1) / 8
        r = [math.sqrt(sum((p[j] - c[j] - ax[j] * t) ** 2 for j in range(3))) for p, t in zip(P, ts_) if a0 <= t <= a1]
        prof.append(round(2 * max(r) * 25.4, 1) if r else 0)
    d = max(prof)
    if not (4 < d < 15): continue
    # ¿redondo? (el radio no varía mucho alrededor del eje en el tramo central)
    res.append((L, d, prof, len(ts), [round(x, 2) for x in c]))
for L, d, prof, nt, c in sorted(res, key=lambda r: -r[3]):
    print('largo %5.1f mm  diam max %4.1f  perfil %s  tris %d  centro %s' % (L, d, prof, nt, c))

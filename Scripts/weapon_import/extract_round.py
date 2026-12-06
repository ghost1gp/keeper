"""Aísla un cartucho/bala/vaina modelado dentro de un modelo de IW (XMODEL_EXPORT) y lo guarda como OBJ en cm.
Sirve para los cartuchos del cargador (huesos j_ammo_NN) y para el casquillo eyectado.

Uso:
  python -I extract_round.py <modelo.XMODEL_EXPORT> --list
      lista piezas con forma de cartucho (para elegir semillas)
  python -I extract_round.py <modelo.XMODEL_EXPORT> <salida.obj> x,y,z [x,y,z ...] [opciones]
      junta las piezas cuyo centro está más cerca de cada x,y,z (p. ej. vaina + bala, que IW modela separadas)
Opciones:
  --origin x,y,z   punto que queda en el origen (p. ej. el hueso j_bullet del cargador); por defecto, el medio del eje
  --keep f         deja sólo la parte de la base hasta la fracción f del largo (cortar la bala y quedarse con la vaina)
  --all            usa el modelo entero (modelos de munición sueltos de IW: ammo_spent_* / ammo_unspent_*); no hacen
                   falta semillas
  --casing         eje a +Z con la base en Z=0 (formato del casquillo eyectado); sin esto, eje a +X con la punta
                   hacia +X (formato de los huesos j_ammo, cuyo X apunta hacia adelante)
Las unidades del archivo son pulgadas (se pasan a cm). Las UV se conservan: se usa la textura del modelo de origen.
Pasos completos en Docs/POLISH_PLAYBOOK.md §8.
"""
import sys, math, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xmodel_export
from collections import defaultdict

args = sys.argv[1:]
bones, V, T, objs, mats = xmodel_export.read(args[0])
par = list(range(len(V)))
def f(a):
    while par[a] != a:
        par[a] = par[par[a]]; a = par[a]
    return a
# soldar vértices en la misma posición (costuras de UV / normales)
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

def center(ts):
    P = [V[c[0]][0] for t in ts for c in t[2]]
    return [sum(p[j] for p in P) / len(P) for j in range(3)]

if args[1] == '--list':
    for ts in comps.values():
        P = [V[c[0]][0] for t in ts for c in t[2]]
        d = sorted(max(p[j] for p in P) - min(p[j] for p in P) for j in range(3))
        if d[0] > 0.1 and d[2] / max(d[1], 1e-3) > 1.8 and 0.4 < d[2] < 3.0:
            print('tris %4d  largo %.1f mm  diam %.1f mm  centro %s' % (len(ts), d[2] * 25.4, d[1] * 25.4, ','.join('%.2f' % c for c in center(ts))))
    sys.exit(0)

dst = args[1]
seeds, origin, keep, casing, whole = [], None, 1.0, False, False
i = 2
while i < len(args):
    a = args[i]
    if a == '--origin': origin = [float(x) for x in args[i + 1].split(',')]; i += 2
    elif a == '--keep': keep = float(args[i + 1]); i += 2
    elif a == '--casing': casing = True; i += 1
    elif a == '--all': whole = True; i += 1
    else: seeds.append([float(x) for x in a.split(',')]); i += 1

tris = []
for s in seeds:
    best = min(comps.values(), key=lambda ts: sum((a - b) ** 2 for a, b in zip(center(ts), s)))
    if best not in [x for x in tris]: tris.append(best)
tris = [t for ts in tris for t in ts]
if whole:
    tris = list(T)
vids = sorted({c[0] for t in tris for c in t[2]})
pts = [V[v][0] for v in vids]

# eje = componente principal; la punta es el extremo más fino
n = len(pts); ctr = [sum(p[k] for p in pts) / n for k in range(3)]
C = [[sum((p[a] - ctr[a]) * (p[b] - ctr[b]) for p in pts) / n for b in range(3)] for a in range(3)]
ax = [1.0, 0.3, 0.2]
for _ in range(60):
    w = [sum(C[a][b] * ax[b] for b in range(3)) for a in range(3)]
    l = math.sqrt(sum(x * x for x in w)); ax = [x / l for x in w]
def t_of(p): return sum((p[k] - ctr[k]) * ax[k] for k in range(3))
def rad(p):
    t = t_of(p); return math.sqrt(sum((p[k] - ctr[k] - ax[k] * t) ** 2 for k in range(3)))
ts_ = [t_of(p) for p in pts]; t0, t1 = min(ts_), max(ts_); L = t1 - t0
ra = max(rad(p) for p, t in zip(pts, ts_) if t < t0 + L * 0.1); rb = max(rad(p) for p, t in zip(pts, ts_) if t > t1 - L * 0.1)
if rb > ra:
    ax = [-c for c in ax]; ts_ = [-t for t in ts_]; t0, t1 = -t1, -t0
prof = []
for k in range(10):
    lo, hi = t0 + L * k / 10, t0 + L * (k + 1) / 10
    r = [rad(p) for p, t in zip(pts, ts_) if lo <= t <= hi]
    prof.append(round(max(r) * 2 * 25.4, 1) if r else 0)
print('pieza: %d tris, largo %.1f mm, diametro por tramo (base->punta, mm): %s' % (len(tris), L * 25.4, prof))

# recorte (vaina sola): fuera los triángulos que pasan de keep * L desde la base
if keep < 1.0:
    lim = t0 + L * keep
    tris = [t for t in tris if all(t_of(V[c[0]][0]) <= lim + 1e-4 for c in t[2])]
    vids = sorted({c[0] for t in tris for c in t[2]})
    print('recortado a %.1f mm: %d tris' % (L * keep * 25.4, len(tris)))

# base ortonormal: e1 = eje (base->punta); e2/e3 perpendiculares, e3 lo más cerca posible de +Z del modelo
e1 = ax
up = [0, 0, 1] if abs(ax[2]) < 0.9 else [1, 0, 0]
d = sum(up[k] * e1[k] for k in range(3)); e3 = [up[k] - d * e1[k] for k in range(3)]
l = math.sqrt(sum(x * x for x in e3)); e3 = [x / l for x in e3]
e2 = [e3[1] * e1[2] - e3[2] * e1[1], e3[2] * e1[0] - e3[0] * e1[2], e3[0] * e1[1] - e3[1] * e1[0]]
if origin is None:
    origin = [ctr[k] + ax[k] * (t0 + t1) / 2 for k in range(3)]
if casing:
    origin = [ctr[k] + ax[k] * t0 for k in range(3)]
def xf(p, vec=False):
    q = p if vec else [p[k] - origin[k] for k in range(3)]
    a, b, c = (sum(q[k] * e[k] for k in range(3)) for e in (e1, e2, e3))
    return [b, c, a] if casing else [a, b, c]   # casquillo: eje -> Z ; cartucho: eje -> X
IN = 2.54
with open(dst, 'w') as o:
    o.write('# pieza aislada de %s\n' % os.path.basename(args[0]))
    idx = {}
    for nn, v_ in enumerate(vids, 1):
        idx[v_] = nn; p = xf(V[v_][0])
        o.write('v %.5f %.5f %.5f\n' % (p[0] * IN, p[1] * IN, p[2] * IN))
    for t in tris:
        for c in t[2]:
            o.write('vt %.6f %.6f\n' % (c[2][0], 1.0 - c[2][1]))
            o.write('vn %.5f %.5f %.5f\n' % tuple(xf(c[1], True)))
    k = 0
    for t in tris:
        # XMODEL_EXPORT guarda los triángulos en sentido horario y OBJ los quiere antihorarios: sin dar vuelta el
        # orden UE dibuja las caras de atrás y el cartucho sale negro.
        o.write('f ' + ' '.join('%d/%d/%d' % (idx[c[0]], k + j + 1, k + j + 1) for j, c in reversed(list(enumerate(t[2])))) + '\n'); k += 3
print('guardado', dst)

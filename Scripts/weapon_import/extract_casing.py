"""Recorta UN casquillo de una pila de casquillos de IW (OBJ exportado del mapa con c2m_convert) y lo deja
alineado al eje Z y a escala real (largo de la vaina, por defecto 7,62x39 = 3,87 cm).

Uso: python -I extract_casing.py <pila.obj> <salida.obj>   (cambiar el 3.87 de abajo para otro calibre)
Despues importar el OBJ (Interchange.FeatureFlags.Import.OBJ 0) y asignarle MI_vfx_shell_ar_no_thermal.
"""
import sys
src, dst = sys.argv[1], sys.argv[2]
V, VT, VN, F = [], [], [], []
for line in open(src):
    p = line.split()
    if not p:
        continue
    if p[0] == 'v': V.append(tuple(map(float, p[1:4])))
    elif p[0] == 'vt': VT.append(line.strip())
    elif p[0] == 'vn': VN.append(line.strip())
    elif p[0] == 'f': F.append([tuple(int(x) if x else 0 for x in c.split('/')) for c in p[1:]])
# componentes conexas por vértice compartido (union-find)
parent = list(range(len(V) + 1))
def find(a):
    while parent[a] != a:
        parent[a] = parent[parent[a]]; a = parent[a]
    return a
# vertices en la misma posicion (costuras de UV/normales) cuentan como el mismo
seen = {}
for i, p in enumerate(V, 1):
    q = tuple(round(c * 20) for c in p)
    if q in seen:
        a, b = find(seen[q]), find(i)
        if a != b: parent[b] = a
    else:
        seen[q] = i
for f in F:
    a = find(f[0][0])
    for c in f[1:]:
        b = find(c[0])
        if a != b: parent[b] = a
comps = {}
for i, f in enumerate(F):
    comps.setdefault(find(f[0][0]), []).append(i)
sizes = sorted(((len(v), k) for k, v in comps.items()), reverse=True)
print('componentes', len(comps), 'tamaños', [s for s, _ in sizes[:12]])
# el casquillo completo: componente más común en tamaño (las pilas repiten el mismo casquillo)
from collections import Counter
cnt = Counter(len(v) for v in comps.values())
print("conteo", cnt)
target = max(s for s, n in cnt.items() if n >= 3)
key = next(k for k, v in comps.items() if len(v) == target)
faces = [F[i] for i in comps[key]]
vids = sorted({c[0] for f in faces for c in f})
pts = [V[i - 1] for i in vids]
mn = [min(p[k] for p in pts) for k in range(3)]; mx = [max(p[k] for p in pts) for k in range(3)]
ctr = [(mn[k] + mx[k]) / 2 for k in range(3)]
print('caras', len(faces), 'tamaño', [round(mx[k] - mn[k], 3) for k in range(3)])
vmap = {v: i + 1 for i, v in enumerate(vids)}
tids = sorted({c[1] for f in faces for c in f if c[1]}); tmap = {v: i + 1 for i, v in enumerate(tids)}
nids = sorted({c[2] for f in faces for c in f if len(c) > 2 and c[2]}); nmap = {v: i + 1 for i, v in enumerate(nids)}
with open(dst, 'w') as o:
    o.write('# casquillo suelto recortado de shell_casings_ar\n')
    for v in vids:
        x, y, z = V[v - 1]; o.write('v %.5f %.5f %.5f\n' % (x - ctr[0], y - ctr[1], z - ctr[2]))
    for t in tids: o.write(VT[t - 1] + '\n')
    for n in nids: o.write(VN[n - 1] + '\n')
    for f in faces:
        o.write('f ' + ' '.join('%d/%d/%d' % (vmap[c[0]], tmap.get(c[1], 0), nmap.get(c[2], 0)) for c in f) + '\n')

# --- alinear el eje largo a +Z y escalar a una vaina 7,62x39 (38,7 mm) ---
import math
L = [list(map(float, l.split()[1:])) for l in open(dst) if l.startswith('v ')]
best = (0, 0, 1)
for i in range(len(L)):
    for j in range(i + 1, len(L)):
        d = sum((L[i][k] - L[j][k]) ** 2 for k in range(3))
        if d > best[0]: best = (d, i, j)
a, b = L[best[1]], L[best[2]]
ax = [b[k] - a[k] for k in range(3)]; ln = math.sqrt(sum(c * c for c in ax)); ax = [c / ln for c in ax]
# rotación de Rodrigues de ax a z
z = [0, 0, 1]
v = [ax[1] * z[2] - ax[2] * z[1], ax[2] * z[0] - ax[0] * z[2], ax[0] * z[1] - ax[1] * z[0]]
s = math.sqrt(sum(c * c for c in v)); c = ax[2]
def rot(p):
    if s < 1e-6: return p
    k = [x / s for x in v]; th = math.atan2(s, c)
    kp = [k[1] * p[2] - k[2] * p[1], k[2] * p[0] - k[0] * p[2], k[0] * p[1] - k[1] * p[0]]
    kd = sum(k[i] * p[i] for i in range(3))
    return [p[i] * math.cos(th) + kp[i] * math.sin(th) + k[i] * kd * (1 - math.cos(th)) for i in range(3)]
R = [rot(p) for p in L]
zs = [p[2] for p in R]; length = max(zs) - min(zs)
sc = 3.87 / length
lines = open(dst).read().splitlines(); out = []; vi = 0
for l in lines:
    if l.startswith('v '):
        p = R[vi]; vi += 1; out.append('v %.5f %.5f %.5f' % (p[0] * sc, p[1] * sc, p[2] * sc))
    elif l.startswith('vn '):
        n = rot(list(map(float, l.split()[1:]))); out.append('vn %.5f %.5f %.5f' % tuple(n))
    else: out.append(l)
open(dst, 'w').write('\n'.join(out) + '\n')
xs = [p[0] * sc for p in R]; ys = [p[1] * sc for p in R]
print('largo original %.2f, escala %.3f, diametro %.2f x %.2f cm' % (length, sc, max(xs) - min(xs), max(ys) - min(ys)))

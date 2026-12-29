"""Campo de tiro de MWII: piezas de IW recortadas + lo que falta, modelado aca con las medidas sacadas de las 3 capturas de Ghost.
  python Scripts/frontend/campo_convert.py      (Python del sistema: numpy + Pillow)  ->  Saved/MapImport/range/{meshes,textures,manifest.json}
Despues: Scripts/frontend/campo_import.py en un commandlet, y build_level.py.

Coordenadas "naturales" de este archivo: X hacia la derecha del tirador (0..812), Y pista abajo (0 = marco de la cabina), Z arriba, en cm.
Al escribir el OBJ se gira 180 grados en Z: asi, en Unreal, una malla puesta en (bx + 406, by, 0) sin rotar cae en su lugar mirando a +Y.
Medidas (camara de las capturas despejada con los puntos de fuga, ojo a 152 cm): tunel de 812 de ancho, goma hasta 325, franja roja de 18 cm
a 278 de alto, pantallas de 655 con el labio a 286, marco con 4 vidrios de 203, mamparas de 95 x 231, portones a 83 y 107 cm del piso.
"""
import os, json, math, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SRC = 'D:/Unreal Assets/Shooting Range/'; OUT = 'Saved/MapImport/range'
W, EYE, LIP = 812.0, 152.0, 286.0
os.makedirs(OUT + '/meshes', exist_ok=True); os.makedirs(OUT + '/textures', exist_ok=True)
man = {'meshes': [], 'textures': {}}
rng = np.random.default_rng(1911)

# ---------------------------------------------------------------- lector .cast (mallas con color por vertice)
TY = {'b': 'u1', 'h': '<u2', 'i': '<u4', 'l': '<u8', 'f': '<f4', 'd': '<f8'}
def cast_meshes(path):
    b = open(path, 'rb').read(); out = []; mt = {}
    def node(o):
        i, sz, h, pc, cc = struct.unpack_from('<4sIQII', b, o); q = o + 24; p = {}
        for _ in range(pc):
            t = b[q:q + 2].rstrip(b'\x00').decode(); nl, n = struct.unpack_from('<HI', b, q + 2); nm = b[q + 8:q + 8 + nl].decode(); q += 8 + nl
            if t == 's': e = b.index(b'\x00', q); p[nm] = b[q:e].decode('utf8', 'ignore'); q = e + 1
            else:
                v = t.endswith('v'); k = int(t[0]) if v else 1; a = np.frombuffer(b, '<f4' if v else TY[t], n * k, q); q += a.nbytes; p[nm] = a.reshape(-1, k) if v else a
        if i == b'mesh': out.append(p)
        if i == b'matl': mt[h] = p.get('n')
        for _ in range(cc): q = node(q)
        return q
    node(16)
    r = []
    for m in out:
        f = m['f'].reshape(-1, 3).astype(int); c = m['vc'].astype('<u4').view('u1').reshape(-1, 4)
        # el .cast trae las UV con V hacia abajo; el OBJ la quiere hacia arriba
        u = m['u0'].astype(float).copy(); u[:, 1] = 1 - u[:, 1]
        r.append(dict(mat=mt[int(m['m'][0])], P=m['vp'].astype(float)[f], N=m['vn'].astype(float)[f], U=u[f], C=c[f]))
    return r

# ---------------------------------------------------------------- armador de mallas
class Geo:
    def __init__(s, name): s.name = name; s.f = {}          # material -> lista de (P[k,3], N[k,3], U[k,2])
    def face(s, mat, P, N=None, U=None):
        P = np.asarray(P, float)
        if N is None:
            n = np.cross(P[1] - P[0], P[2] - P[0]); l = np.linalg.norm(n)
            if l < 1e-9: n = np.cross(P[2] - P[0], P[-1] - P[0]); l = np.linalg.norm(n)
            if l < 1e-9: return
            N = np.tile(n / l, (len(P), 1))
        if U is None:                                         # proyeccion por caja: 1 unidad de UV = 1 m
            a = int(np.argmax(np.abs(N[0]))); i, j = ((1, 2), (0, 2), (0, 1))[a]; U = P[:, (i, j)] / 100.0
        s.f.setdefault(mat, []).append((P, np.asarray(N, float), np.asarray(U, float)))
    def box(s, lo, hi, mat, b=0.6, skip='', faces=None):
        """Caja con cantos biselados (b cm). skip: caras que no se ven ('-x +z ...'). faces: material distinto por cara."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float); b = min(b, *(0.45 * (hi - lo))); sk = skip.split(); faces = faces or {}
        c = lambda sx, sy, sz, ax: np.array([(hi if q > 0 else lo)[i] - (0 if i == ax else q * b) for i, q in enumerate((sx, sy, sz))])
        for ax in range(3):
            i, j = [(1, 2), (2, 0), (0, 1)][ax]
            for sg in (1, -1):
                nm = '+-'[sg < 0] + 'xyz'[ax]
                if nm in sk: continue
                Q = []
                for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    v = [0, 0, 0]; v[ax] = sg; v[i] = p; v[j] = q; Q.append(c(*v, ax))
                s.face(faces.get(nm, mat), Q if sg > 0 else Q[::-1])
        if b < 0.05: return
        for ax in range(3):                                   # 12 cantos
            i, j = [(1, 2), (2, 0), (0, 1)][ax]
            for si in (1, -1):
                for sj in (1, -1):
                    v = [0, 0, 0]; v[i] = si; v[j] = sj; a, d = [], []
                    for e in (-1, 1): v[ax] = e; a.append(c(*v, i)); d.append(c(*v, j))
                    Q = np.array([a[0], a[1], d[1], d[0]]); n = np.zeros(3); n[i] = si; n[j] = sj
                    if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), n) < 0: Q = Q[::-1]
                    s.face(mat, Q)
        for sx in (1, -1):
            for sy in (1, -1):
                for sz in (1, -1):
                    Q = np.array([c(sx, sy, sz, k) for k in range(3)])
                    if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), (sx, sy, sz)) < 0: Q = Q[::-1]
                    s.face(mat, Q)
    def tube(s, pts, r, mat, seg=14, caps=True, vlen=100.0, u0=0.0):
        """Tubo a lo largo de una linea quebrada. UV: u = largo / vlen, v = vuelta."""
        pts = np.asarray(pts, float); n = len(pts); T = np.gradient(pts, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True)
        up = np.array([0, 0, 1.0]) if abs(T[0][2]) < 0.9 else np.array([1.0, 0, 0]); A = np.cross(T[0], up); A /= np.linalg.norm(A); R, NN = [], []
        for k in range(n):
            A = A - T[k] * np.dot(A, T[k]); A /= np.linalg.norm(A); B = np.cross(T[k], A)
            q = np.array([math.cos(t) * A + math.sin(t) * B for t in np.linspace(0, 2 * math.pi, seg + 1)]); NN.append(q); R.append(pts[k] + r * q)
        L = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]) / vlen + u0
        for k in range(n - 1):
            for t in range(seg):
                P = [R[k][t], R[k][t + 1], R[k + 1][t + 1], R[k + 1][t]]; N = [NN[k][t], NN[k][t + 1], NN[k + 1][t + 1], NN[k + 1][t]]
                U = [(L[k], t / seg), (L[k], (t + 1) / seg), (L[k + 1], (t + 1) / seg), (L[k + 1], t / seg)]
                if np.dot(np.cross(P[1] - P[0], P[2] - P[0]), N[0]) < 0: P, N, U = P[::-1], N[::-1], U[::-1]
                s.face(mat, P, N, U)
        if caps:
            for k, sg in ((0, -1), (-1, 1)):
                Q = R[k][:-1]; Q = Q if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), T[k] * sg) > 0 else Q[::-1]; s.face(mat, Q)
    def prism(s, poly, axis, a, b, mat, caps=True, uv=None):
        """Perfil 2D (en los otros dos ejes, orden ciclico) extruido de a a b en el eje dado."""
        i, j = [(1, 2), (0, 2), (0, 1)][axis]; n = len(poly)
        def V(p, e): v = np.zeros(3); v[i], v[j], v[axis] = p[0], p[1], e; return v
        cen = np.mean(poly, 0)
        for k in range(n):
            p, q = poly[k], poly[(k + 1) % n]; Q = np.array([V(p, a), V(q, a), V(q, b), V(p, b)]); m = V(((p[0] + q[0]) / 2 - cen[0], (p[1] + q[1]) / 2 - cen[1]), 0)
            # normal hacia afuera segun el sentido del contorno
            ar = sum(poly[t][0] * poly[(t + 1) % n][1] - poly[(t + 1) % n][0] * poly[t][1] for t in range(n)); d = np.array([q[1] - p[1], -(q[0] - p[0])]) * (1 if ar > 0 else -1); o = V(d, 0)
            if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), o) < 0: Q = Q[::-1]
            s.face(mat, Q)
        if caps:
            for e, sg in ((a, -1), (b, 1)):
                Q = np.array([V(p, e) for p in poly]); o = np.zeros(3); o[axis] = sg * (1 if b > a else -1)
                if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), o) < 0: Q = Q[::-1]
                s.face(mat, Q)
    def disc(s, c, n_axis, sg, r, h, mat, seg=8):
        """Cabeza de bulon: cilindro bajo con tapa, sobre el eje n_axis."""
        i, j = [(1, 2), (0, 2), (0, 1)][n_axis]; P = []
        for t in range(seg): v = np.array(c, float); v[i] += r * math.cos(2 * math.pi * t / seg); v[j] += r * math.sin(2 * math.pi * t / seg); P.append(v)
        P = np.array(P); o = np.zeros(3); o[n_axis] = sg; Q = P * 1.0; m = np.array(c, float); Q = m + (P - m) * 0.8 + o * h
        for t in range(seg):
            a, b = t, (t + 1) % seg; F = np.array([P[a], P[b], Q[b], Q[a]]); d = (P[a] + P[b]) / 2 - m
            s.face(mat, F if np.dot(np.cross(F[1] - F[0], F[2] - F[0]), d) > 0 else F[::-1])
        s.face(mat, Q if np.dot(np.cross(Q[1] - Q[0], Q[2] - Q[0]), o) > 0 else Q[::-1])
    def add_tris(s, mat, P, N, U):
        # las mallas de IW traen los triangulos en sentido horario: se dan vuelta hasta que la cara mire a donde dicen sus normales
        for p, n, u in zip(P, N, U): i = [0, 1, 2] if np.dot(np.cross(p[1] - p[0], p[2] - p[0]), n.sum(0)) >= 0 else [0, 2, 1]; s.f.setdefault(mat, []).append((p[i], n[i], u[i]))
    def save(s, flip=True, origin=(0, 0, 0)):
        v = [0]; F = -1.0 if flip else 1.0; o = np.array(origin, float); lo = np.full(3, 9e9); hi = -lo; tris = 0
        with open(f'{OUT}/meshes/{s.name}.obj', 'w') as f:
            for mat, L in s.f.items():
                body, idx = [], []
                for P, N, U in L:
                    P = P - o; lo = np.minimum(lo, P.min(0)); hi = np.maximum(hi, P.max(0))
                    for p in P: body.append('v %.4f %.4f %.4f' % (F * p[0], F * p[1], p[2]))
                    for u in U: body.append('vt %.5f %.5f' % (u[0], u[1]))
                    for n in N: body.append('vn %.4f %.4f %.4f' % (F * n[0], F * n[1], n[2]))
                    k = len(P); q = range(v[0] + 1, v[0] + k + 1); v[0] += k; tris += k - 2
                    for t in range(1, k - 1): idx.append('f ' + ' '.join('%d/%d/%d' % (i, i, i) for i in (q[0], q[t], q[t + 1])))
                f.write('\n'.join(body) + '\ng ' + mat + '\nusemtl ' + mat + '\n' + '\n'.join(idx) + '\n')
        man['meshes'].append({'name': s.name, 'mats': list(s.f), 'tris': tris}); print('%-16s %7d tris  %s .. %s  %s' % (s.name, tris, lo.round(1).tolist(), hi.round(1).tolist(), ' '.join(s.f)))

# ---------------------------------------------------------------- 1. muro de goma: panel de IW al doble (bloques de 40 x 82, como en la captura), solo la cara vista
# Cada bloque lleva uno de tres tonos (en la captura hay bloques claros y oscuros salteados) y la solera con bulones y el listel van en la misma malla.
def blocks(P):
    """Componentes conexas (un bloque de goma = una componente), soldando vertices por posicion."""
    k = np.round(P.reshape(-1, 3) * 20).astype(np.int64); _, inv = np.unique(k, axis=0, return_inverse=True); inv = inv.reshape(-1, 3); par = np.arange(inv.max() + 1)
    def root(a):
        while par[a] != a: par[a] = par[par[a]]; a = par[a]
        return a
    for a, b, c in inv:
        ra, rb, rc = root(a), root(b), root(c); par[rb] = ra; par[rc] = ra
    return np.array([root(a) for a in inv[:, 0]])
R = cast_meshes(SRC + 'Shooting Range Ballistic Rubber/wall_ballistic_rubber_128x128/wall_ballistic_rubber_128x128_LOD0.cast')
P = np.concatenate([m['P'] for m in R]); N = np.concatenate([m['N'] for m in R]); U = np.concatenate([m['U'] for m in R]); g = blocks(P); ids = np.unique(g)
tone = {k: rng.choice(['rg_goma_a', 'rg_goma_b', 'rg_goma_c'], p=[0.58, 0.22, 0.20]) for k in ids}
P = P * 2.0; keep = (P[:, :, 1].max(1) > 4.0) & (P[:, :, 2].min(1) < 338.0); T = np.array([tone[k] for k in g]); face = np.percentile(P[keep][:, :, 1], 97); print('bloques', len(ids), 'cara a', round(face, 1))
muro = Geo('rg_muro')                                         # largo 650.5 en +Y, la cara vista mira a +X desde X = 0 (pared izquierda)
# panel de IW: x -651..0, y = espesor, z. A natural: Y = x + 651, X = y - cara, Z = z  (rotacion propia: conserva el sentido)
def lay(P): return np.stack([P[..., 1], -P[..., 0], P[..., 2]], -1)
Pn, Nn = lay(P), lay(N); Pn[..., 0] -= face; Pn[..., 2] = np.minimum(Pn[..., 2], 330.0)          # nada asoma por encima del listel
for t in ('rg_goma_a', 'rg_goma_b', 'rg_goma_c'): k = keep & (T == t); muro.add_tris(t, Pn[k], Nn[k], U[k])
ML = 650.5
muro.prism([(-14, 0), (3.2, 0), (3.2, 1.2), (1.6, 2.2), (1.6, 8.6), (0.9, 9.4), (-14, 9.4)], 1, 0, ML, 'rg_acero_claro', caps=False)
for y in np.arange(8, ML, 16.26): muro.disc((1.6, y, 5.6), 0, 1, 0.95, 0.55, 'rg_acero_claro')
muro.prism([(-16, 325), (6.0, 325), (7.0, 326), (7.0, 331), (-6, 341), (-16, 341)], 1, 0, ML, 'rg_listel', caps=False)
muro.save()

# ---------------------------------------------------------------- 2. pantalla de techo: dos hileras de paneles de IW, tendidas (21 y 12 grados), labio en Y = 0
C = cast_meshes(SRC + 'Shooting Range Targets/military_shooting_ceiling_01/military_shooting_ceiling_01_LOD0.cast')
pan = Geo('rg_pantalla'); D = np.array([42.0, 93.0]); D /= np.linalg.norm(D)
Y0, Z0 = 0.0, LIP
for deg, sh in ((21.0, 0.0), (12.0, 21.0)):
    a = math.radians(deg); d = np.array([-math.cos(a), math.sin(a)]); n = np.array([-math.sin(a), -math.cos(a)])
    for m in C:
        q = m['P']; s = (q[..., 0] + 12) * D[0] + (q[..., 2] - 261) * D[1]; t = (q[..., 0] + 12) * D[1] - (q[..., 2] - 261) * D[0]
        X = np.stack([W / 2 - q[..., 1], Y0 + s * d[0] + t * n[0], Z0 + s * d[1] + t * n[1]], -1); w = m['N']; ns = w[..., 0] * D[0] + w[..., 2] * D[1]; nt = w[..., 0] * D[1] - w[..., 2] * D[0]
        NN = np.stack([-w[..., 1], ns * d[0] + nt * n[0], ns * d[1] + nt * n[1]], -1); fl = np.einsum('ij,ij->i', np.cross(X[:, 1] - X[:, 0], X[:, 2] - X[:, 0]), NN.sum(1)) < 0
        uu = m['U'] + np.array([sh / 100.0, 0.37 * (deg < 20)]); X[fl], NN[fl], uu[fl] = X[fl][:, ::-1], NN[fl][:, ::-1], uu[fl][:, ::-1]
        blue = m['C'][:, :, 2].mean(1) > 127
        pan.add_tris('rg_pantalla' if deg > 20 else 'rg_pantalla_alta', X[~blue], NN[~blue], uu[~blue]); pan.add_tris('rg_acero', X[blue], NN[blue], uu[blue])
    Y0 += 102 * d[0]; Z0 += 102 * d[1]
pan.save()

# ---------------------------------------------------------------- 3. blanco: carro (queda) y figura (se vuelca). La figura se guarda con el origen en la bisagra
A = cast_meshes(SRC + 'Shooting Range Dummy/military_shooting_target_armor_01_assembly/military_shooting_target_armor_01_assembly_LOD0.cast')
car, fig = Geo('rg_blanco_carro'), Geo('rg_blanco_figura')
for i, m in enumerate(A):
    z = m['P'][:, :, 2].mean(1); up = np.full(len(z), i in (1, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16)) if i != 3 else z > 82
    for G, k in ((car, ~up), (fig, up)):
        if k.any(): G.add_tris({'xmaterial_399c42f9092d4df8': 'rg_carro_a', 'xmaterial_4400d752510dd069': 'rg_carro_b'}.get(m['mat'], m['mat']) if G is car else m['mat'], m['P'][k], m['N'][k], m['U'][k])
car.save(flip=False); fig.save(flip=False, origin=(12, 0, 72))

# ---------------------------------------------------------------- 4. cabina: marco, vidrios, mamparas, repisas, gabinete, alfombras
def cabina():
    g = Geo('rg_cabina'); v = Geo('rg_vidrios'); S = 'rg_acero'
    g.box((0, -7, 290), (W, 7, 309), S); g.box((0, -6, 214), (W, 6, 229), S)
    posts = [(0, 10), (198, 208), (401, 411), (604, 614), (W - 10, W)]
    for a, b in posts: g.box((a, -6, 228), (b, 6, 291), S)
    def pane(x0, x1, z0, z1):
        v.box((x0, -0.6, z0), (x1, 0.6, z1), 'rg_vidrio', 0.0)
        for lo, hi in (((x0, -0.9, z1 - 1.1), (x1, 0.9, z1)), ((x0, -0.9, z0), (x0 + 1.0, 0.9, z1)), ((x1 - 1.0, -0.9, z0), (x1, 0.9, z1))): g.box(lo, hi, 'rg_canto', 0.2)
        for y in (-3.2, 3.2):                                  # junquillo
            for lo, hi in (((x0 - 0.2, y - 1, z0), (x1 + 0.2, y + 1, z0 + 2)), ((x0 - 0.2, y - 1, z1 - 2), (x1 + 0.2, y + 1, z1)), ((x0, y - 1, z0), (x0 + 2, y + 1, z1)), ((x1 - 2, y - 1, z0), (x1, y + 1, z1))): g.box(lo, hi, S, 0.3)
    for i in range(4): pane(posts[i][1], posts[i + 1][0], 229, 290)
    # puesto 1: pano fijo, vano con portones y hoja de vidrio derecha
    for a, b in ((0, 7), (47, 58), (298, 306), (393, 401)): g.box((a, -5, 0), (b, 5, 215), S)
    for a, b in ((7, 47), (306, 393)): g.box((a, -5, 0), (b, 5, 7), S); g.box((a, -5, 208), (b, 5, 215), S); pane(a, b, 7, 208)
    for x, s in ((44.5, 1), (308.5, 1)):                       # cinta roja y blanca en el canto de los vidrios
        g.face('rg_franja', [(x - 2.6, -4.4, 60), (x + 2.6, -4.4, 60), (x + 2.6, -4.4, 200), (x - 2.6, -4.4, 200)], U=[(0, 0), (1, 0), (1, 3.5), (0, 3.5)])
    for x in (59.0,): g.box((x - 1, -5.6, 108), (x + 3, -5.0, 205), 'rg_acero_claro', 0.1); [g.disc((x + 1, -5.6, z), 1, -1, 0.6, 0.25, S, 6) for z in range(114, 204, 11)]
    for x, sg in ((60.5, 1), (295.5, -1)): g.tube([(x, 3, 0), (x, 3, 109)], 2.4, S); g.disc((x, 3, 0.0), 2, 1, 6.0, 1.0, S, 12)
    # mamparas entre puestos y gabinete de la pared derecha
    def side(xc, sg, y0, y1, half, p=-46):
        """Un lado de la mampara (sg = hacia donde mira): panel gris claro con su banda, caja de mando arriba y pantalla abajo; hueco de espuma negra atras."""
        f = xc + sg * half
        def slab(a, b, z0, z1, d, mat, bv=0.5): g.box((f, a, z0), (f + sg * d, b, z1), mat, bv)
        slab(p, -5, 108, 226, 2.2, 'rg_panel'); slab(p, -5, 46, 97, 2.2, 'rg_panel'); slab(p, -5, 97, 108, 1.2, S, 0.2); slab(p, -5, 10, 46, 1.4, 'rg_panel')
        for y in np.arange(p + 3, -8, 2.6): slab(y, y + 1.3, 14, 42, 2.3, S, 0.15)                                      # rejilla
        slab(-20, -11, 182, 192, 5.5, S, 0.8); g.box((f + sg * 5.5, -18, 184), (f + sg * 6.0, -13, 190), 'rg_pantalla_neg', 0.1)
        slab(-24, -10, 122, 135, 6.0, 'rg_acero_claro', 1.0); g.box((f + sg * 6.0, -22, 124), (f + sg * 6.5, -12, 133), 'rg_pantalla_neg', 0.2)
        if p != -46: return
        slab(-54, -46, 0, 231, 3.0, S)
        slab(-88, -54, 6, 226, 0.6, 'rg_espuma', 0.1)
        for a in (-84, -72, -60): slab(a, a + 9, 10, 222, 1.8, 'rg_espuma', 0.8)
    for xc in (406.0, 609.0):
        g.box((xc - 4, -90, 0), (xc + 4, 0, 226), S, 0.3); g.box((xc - 7, -98, 0), (xc + 7, -87, 231), S, 0.8); g.box((xc - 7, -98, 225), (xc + 7, 2, 231), S, 0.8); g.box((xc - 7, -98, 0), (xc + 7, 0, 5), S, 0.6); g.box((xc - 6.5, -5, 0), (xc + 6.5, 5, 215), S, 0.5)
        for sg in (-1, 1): side(xc, sg, -98, 0, 4)
    side(W - 22, -1, -98, 0, 0, -79); g.box((W - 22, -80, 0), (W + 4, 4, 232), S, 0.8)
    g.box((W - 26, -216, 0), (W + 4, -82, 236), 'rg_gabinete', 1.0)                                                # gabinete metalico: tres puertas
    for a in (-214, -170, -126): g.box((W - 27.6, a, 9), (W - 25.5, a + 42, 230), 'rg_gabinete', 0.8); g.box((W - 30.2, a + 36, 112), (W - 27.4, a + 38.4, 128), 'rg_acero_claro', 0.5)
    # repisas: la del puesto 2 baja y la del 3 alta (son regulables)
    for x0, x1, z in ((412, 602, 69), (616, 788, 119)):
        g.box((x0, -46, z), (x1, -3, z + 4.6), S, 0.7, faces={'+z': 'rg_repisa'}); g.box((x0, -46.6, z + 3.4), (x1, -45.4, z + 4.9), 'rg_filo', 0.25)
        for x in (x0 + 3, x1 - 9): g.prism([(-42, z), (-8, z), (-8, z - 20)], 0, x, x + 6, S)
    # alfombras de goma: 4 de 203 (una por vano), con reborde y botones (textura rg_malla: 8 x 8 celdas de 6.1 x 5.15)
    for i in range(4):
        a, b = 203 * i + 1, 203 * (i + 1) - 1; y0, y1 = -116.0, -13.0; h = 2.2
        g.prism([(a, 0), (b, 0), (b - 2.4, h), (a + 2.4, h)], 1, y0, y0 + 2.4, 'rg_goma_borde'); g.prism([(a, 0), (b, 0), (b - 2.4, h), (a + 2.4, h)], 1, y1 - 2.4, y1, 'rg_goma_borde')
        g.prism([(y0, 0), (y1, 0), (y1 - 2.4, h), (y0 + 2.4, h)], 0, a, a + 3.0, 'rg_goma_borde'); g.prism([(y0, 0), (y1, 0), (y1 - 2.4, h), (y0 + 2.4, h)], 0, b - 3.0, b, 'rg_goma_borde')
        q = [(a + 3, y0 + 2.4, h), (b - 3, y0 + 2.4, h), (b - 3, y1 - 2.4, h), (a + 3, y1 - 2.4, h)]; g.face('rg_malla', q, U=[(p[0] / 48.8, p[1] / 41.2) for p in q])
    g.save(); v.save()
cabina()

# ---------------------------------------------------------------- 5. porton: origen en el pivote (a la altura del piso), la hoja va hacia +X (izquierdo) o -X (derecho)
def porton(name, sg, L):
    g = Geo(name); zt, zb = 107.0, 83.0; r = (zt - zb) / 2; zc = (zt + zb) / 2; e = L - r
    arc = [(sg * (e + r * math.sin(t)), 0, zc + r * math.cos(t)) for t in np.linspace(0, math.pi, 13)]
    g.tube([(0, 0, zt)] + [(sg * x, 0, zt) for x in np.linspace(12, e - 1, 5)] + arc + [(sg * x, 0, zb) for x in np.linspace(e - 1, 12, 5)] + [(0, 0, zb)], 1.7, 'rg_tubo')
    g.tube([(sg * 34, 0, zb), (sg * 34, 0, zt)], 1.5, 'rg_tubo', caps=False); g.tube([(0, 0, 80), (0, 0, 110)], 2.0, 'rg_tubo')
    for z in (zt, zb): p = [(sg * x, 0, z) for x in np.linspace(37, e - 2, 6)]; g.tube(p if sg > 0 else p[::-1], 1.86, 'rg_cinta', caps=False, vlen=abs(e - 39))
    g.save()
porton('rg_porton_izq', 1, 116.0); porton('rg_porton_der', -1, 106.0)

# ---------------------------------------------------------------- 6. techo de la sala: placas acusticas de 50.75 x 101.5 con junta, y difusores de aros cuadrados
def techo():
    g = Geo('rg_techo'); z = 306.0; tx, ty = W / 16, 101.5; ys = [0.0] + list(np.arange(-95.0, -640, -ty)) + [-711.0]; dif = [(i, k) for k in (1, 3, 5) for i in (3, 7, 11)]          # la primera fila de difusores, a 1.2 m del marco
    g.box((-2, -712, z + 3), (W + 2, 0, z + 12), 'rg_junta', 0)
    for i in range(16):
        for k, y in enumerate(ys[:-1]):
            a, b = i * tx + 0.45, (i + 1) * tx - 0.45; c, d = ys[k + 1] + 0.45, y - 0.45
            if (i, k) in dif:
                h = (b - a) / 2; m = d - h - 0.4; cx = (a + b) / 2
                for lo, hi in (((a, c, z), (b, m - h, z + 3)), ((a, m + h, z), (b, d, z + 3))): g.box(lo, hi, 'rg_placa', 0.5, '+z')
                for r in range(7):                              # aros: cada uno mas chico y mas hundido, con la pestana inclinada
                    o = h - 0.4 - r * 3.45; q = o - 2.9; zo, zi = z - 0.7 + 0.18 * r, z + 2.0 + 0.18 * r
                    for u, w in (((1, 0), (0, 1)), ((0, 1), (-1, 0)), ((-1, 0), (0, -1)), ((0, -1), (1, 0))):
                        u, w = np.array(u), np.array(w); f = lambda s, t, zz: (cx + (u * s + w * t)[0], m + (u * s + w * t)[1], zz)
                        g.face('rg_difusor', [f(o, -o, zo), f(q, -q, zi), f(q, q, zi), f(o, o, zo)]); g.face('rg_difusor', [f(o, o, zo), f(q, q, zi), f(q, -q, zi), f(o, -o, zo)])
            else: g.box((a, c, z), (b, d, z + 3), 'rg_placa', 0.5, '+z')
    g.save()
techo()

# ---------------------------------------------------------------- 7. espaldon: marco claro y cinco hileras de chapas inclinadas (4 columnas), como el fondo iluminado de la captura
def fondo():
    g = Geo('rg_fondo'); S = 'rg_chapa'
    for lo, hi in (((0, -14, 0), (W, 0, 9)), ((0, -14, 300), (W, 0, 326)), ((0, -14, 0), (12, 0, 326)), ((W - 12, -14, 0), (W, 0, 326))): g.box(lo, hi, 'rg_listel', 1.0)
    for c in range(4):
        for r in range(5):
            a, b = 12 + 197 * c + 0.8, 12 + 197 * (c + 1) - 0.8; z0, z1 = 9 + 58.2 * r, 9 + 58.2 * (r + 1); g.prism([(-3, z0), (-10, z1 - 1.5), (-8.8, z1), (0, z1), (0, z0)], 0, a, b, S)
            for x in (a + 5, (a + b) / 2, b - 5): g.disc((x, -9.3, z1 - 8), 1, -1, 1.1, 0.7, S, 6)
    g.save()
fondo()

# ---------------------------------------------------------------- 8. pisos (UV en metros) y pared de atras de la sala: no sale en las capturas, sigue el lenguaje de las mamparas
def pisos():
    g = Geo('rg_piso')
    for y0, y1, m in ((-720, 0, 'rg_piso_sala'), (0, 6120, 'rg_piso_tunel')):
        for y in range(y0, y1, 360 if y0 < 0 else 1020):
            b = y + (360 if y0 < 0 else 1020); g.face(m, [(-60, y, 0), (W + 60, y, 0), (W + 60, b, 0), (-60, b, 0)])
    g.save()
pisos()
def atras():
    g = Geo('rg_atras'); S, P = 'rg_acero', 'rg_panel'
    g.box((-30, -40, 0), (W + 30, -6, 310), S, 0)
    for x in (0, 203, 406, 609, 812): g.box((x - 5, -8, 0), (x + 5, 3, 306), S, 0.8)
    for z0, z1 in ((0, 12), (100, 108), (250, 258), (298, 306)): g.box((0, -8, z0), (W, 1, z1), S, 0.6)
    for i in range(4):
        a, b = 203 * i + 6, 203 * (i + 1) - 6
        for z0, z1 in ((13, 99), (109, 249), (259, 297)):
            if i == 3 and z0 < 200: continue
            if i in (1, 2) and z0 == 109:                       # tablero perforado de herramientas
                g.box((a, -8, z0), (b, -2.5, z1), 'rg_espuma', 0.5); [g.disc((x, -2.5, z), 1, 1, 0.55, 0.12, 'rg_junta', 6) for x in np.arange(a + 8, b - 4, 12.7) for z in np.arange(z0 + 8, z1 - 4, 12.7)]
            else: g.box((a, -8, z0), (b, -2, z1), P, 0.8)
    a, b = 633, 791                                            # puerta doble de chapa con barra antipanico
    g.box((a - 9, -8, 0), (b + 9, 4, 224), S, 0.8); [g.box((x, -8, 2), (y, 5.2, 214), 'rg_gabinete', 0.8) for x, y in ((a, 711.4), (712.6, b))]
    for x, y in ((a + 12, 703), (721, b - 12)): g.box((x, 5, 100), (y, 6.5, 109), 'rg_acero_claro', 0.4); g.tube([(x + 3, 10.5, 104.5), (y - 3, 10.5, 104.5)], 1.7, 'rg_acero_claro'); [g.box((q - 1.5, 6, 102.5), (q + 1.5, 10.5, 106.5), S, 0.3) for q in (x + 6, y - 6)]
    for x in (a + 1.5, b - 1.5):
        for z in (28, 107, 188): g.tube([(x, 5.6, z), (x, 5.6, z + 13)], 1.5, 'rg_acero_claro', seg=10)
    g.save()
atras()

# ---------------------------------------------------------------- 9. bolsa de apoyo: almohadon chato con costura y pliegues (la de IW lleva correas; las de la captura son lisas)
def bolsa():
    g = Geo('rg_bolsa'); nu, nv = 44, 30; a, b, h = 31.0, 19.0, 8.6; u = np.linspace(-1, 1, nu + 1); v = np.linspace(-1, 1, nv + 1); U, V_ = np.meshgrid(u, v, indexing='ij'); r = np.random.default_rng(5)
    prof = np.clip(1 - np.abs(U) ** 3.2, 0, 1) ** 0.55 * np.clip(1 - np.abs(V_) ** 2.8, 0, 1) ** 0.55; f = np.zeros_like(U)
    for _ in range(16): t = r.uniform(0, math.pi); k = r.uniform(3, 11); f += r.uniform(.2, 1) / k * np.sin((U * math.cos(t) * 1.6 + V_ * math.sin(t)) * k + r.uniform(0, 6.3))
    edge = np.clip(np.maximum(np.abs(U) ** 6, np.abs(V_) ** 6), 0, 1); pinch = 1 - 0.055 * (1 - U ** 2) * np.abs(V_) ** 4 - 0.0; pin2 = 1 - 0.045 * (1 - V_ ** 2) * np.abs(U) ** 4
    X = U * a * pin2 + 0.35 * f * edge; Y = V_ * b * pinch + 0.35 * f * edge; rad = np.sin(np.arctan2(V_ * b, U * a) * 13.0) * 0.30 * edge
    top = 1.0 + (h - 1.0) * prof * (1 + 0.10 * f) + rad * prof ** 0.3; bot = 0.9 - 0.9 * np.clip(prof * 2.2, 0, 1)
    for Z, sg in ((top, 1), (bot, -1)):
        P = np.stack([X, Y, Z], -1); du = np.gradient(P, axis=0); dv = np.gradient(P, axis=1); N = np.cross(du, dv) * sg; N /= np.linalg.norm(N, axis=2, keepdims=True)
        for i in range(nu):
            for j in range(nv): q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)][::sg]; g.face('rg_lona', [P[c] for c in q], [N[c] for c in q], [(P[c][0] / 60 + .5, P[c][1] / 60 + .5) for c in q])
    g.save()
bolsa()

# ---------------------------------------------------------------- texturas propias
def put(name, im, role): im.save(f'{OUT}/textures/{name}.tga'); man['textures'][name] = role
def digit(d, D, x, y, w, h, t, gap):
    """Cifra de plantilla: trazos rectos con cortes, como los numeros pintados del piso."""
    m = y + (h - t) / 2; seg = {'a': (x, y, x + w, y + t), 'g': (x, m, x + w, m + t), 'd': (x, y + h - t, x + w, y + h), 'f': (x, y, x + t, m + t), 'e': (x, m, x + t, y + h), 'b': (x + w - t, y, x + w, m + t), 'c': (x + w - t, m, x + w, y + h)}
    on = {'0': 'abcdef', '1': '', '2': 'abged', '3': 'abgcd', '5': 'afgcd'}[d]
    if d == '1': D.rectangle((x + w * .42, y, x + w * .42 + t, y + h), 255); D.polygon([(x + w * .42, y), (x + w * .1, y + t * 1.1), (x + w * .1, y + t * 1.9), (x + w * .42, y + t * 1.3)], 255); return
    for s in on: D.rectangle(seg[s], 255)
    if d == '0': D.rectangle((x + w / 2 - gap / 2, y - 1, x + w / 2 + gap / 2, y + t + 1), 0); D.rectangle((x + w / 2 - gap / 2, y + h - t - 1, x + w / 2 + gap / 2, y + h + 1), 0)
def wear(im, k, seed):
    r = np.random.default_rng(seed); n = sum(np.asarray(Image.fromarray((r.random((s, s)) * 255).astype(np.uint8)).resize(im.size, 3), float) / 255 * w for s, w in ((8, .35), (32, .3), (128, .35)))
    a = np.asarray(im, float) / 255; e = np.asarray(im.filter(ImageFilter.GaussianBlur(5)), float) / 255; th = 0.5 + (n - 0.5) * k; return Image.fromarray((np.clip((np.minimum(a, e * 1.15) - (th - 0.28)) * 6, 0, 1) * 255 * (0.82 + 0.18 * n)).clip(0, 255).astype(np.uint8))
for k, s in enumerate(('1', '2', '3', '10', '25', '50')):
    im = Image.new('L', (512, 512), 0); D_ = ImageDraw.Draw(im); n = len(s); w = 300 if n == 1 else 205; t = 74 if n == 1 else 60
    for q, c in enumerate(s): digit(c, D_, (512 - w) / 2 if n == 1 else 34 + q * 239, 40, w, 432, t, 26)
    put('RG_num_' + s, wear(im, 0.55, 40 + k), 'mask')
n = 1024; r = np.random.default_rng(7); base = sum(np.asarray(Image.fromarray((r.random((s, s)) * 255).astype(np.uint8)).resize((n, n), 3), float) / 255 * w for s, w in ((6, .3), (24, .3), (96, .2), (512, .2)))
put('RG_pintura', Image.fromarray((np.clip((base - 0.27) * 5.0, 0, 1) * 255).astype(np.uint8)), 'mask')            # desgaste de la pintura de pisos y muros
# malla: 8 x 8 botones con surco fino; color, relieve y brillo
cx, cy = np.meshgrid((np.arange(n) + .5) / n * 8 % 1, (np.arange(n) + .5) / n * 8 % 1); d = np.minimum(np.minimum(cx, 1 - cx) * 6.1, np.minimum(cy, 1 - cy) * 5.15); hgt = np.clip((d - 0.22) / 0.42, 0, 1); hgt = hgt * hgt * (3 - 2 * hgt)
gx, gy = (np.roll(hgt, -1, 1) - np.roll(hgt, 1, 1)) * 2.6, (np.roll(hgt, -1, 0) - np.roll(hgt, 1, 0)) * 2.6; nz = np.ones_like(gx); l = np.sqrt(gx ** 2 + gy ** 2 + 1); nrm = np.stack([-gx / l, -gy / l, nz / l], -1)
grime = 0.72 + 0.5 * (base - 0.5); col = (18 + (122 - 18) * hgt * grime)[..., None] * np.array([0.955, 1.0, 1.015])
put('RG_malla_c', Image.fromarray(col.clip(0, 255).astype(np.uint8)), 'color'); put('RG_malla_n', Image.fromarray(((nrm * .5 + .5) * 255).astype(np.uint8)), 'normal'); put('RG_malla_g', Image.fromarray((70 + 60 * hgt * grime).clip(0, 255).astype(np.uint8)), 'mask')
# cinta de los portones: rojo en las puntas y blanco con el texto en el medio; la de los vidrios, bloques en diagonal
ft = ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf', 27); im = Image.new('RGB', (1024, 128), (50, 48, 47)); D_ = ImageDraw.Draw(im)
for a, b in ((0, 190), (834, 1024)):
    D_.rectangle((a, 0, b, 128), fill=(138, 40, 28))
    for x in range(int(a) - 60, int(b), 48): D_.line((x, 128, x + 60, 0), fill=(112, 22, 18), width=9)
for y in (16, 48, 80, 112): D_.text((512, y), 'RESTRICTED  AREA', font=ft, fill=(150, 146, 140), anchor='mm')
put('RG_cinta', im.transpose(Image.FLIP_TOP_BOTTOM), 'color')
im = Image.new('RGB', (128, 512), (150, 150, 152)); D_ = ImageDraw.Draw(im); [D_.polygon([(0, y + 40), (128, y), (128, y + 128), (0, y + 168)], fill=(122, 32, 28)) for y in range(-256, 512, 256)]; put('RG_franja', im, 'color')
im = Image.new('RGB', (1024, 64), (196, 194, 188)); D_ = ImageDraw.Draw(im); [D_.rectangle((x, 0, x + 128, 64), fill=(150, 36, 28)) for x in range(0, 1024, 256)]; put('RG_cinta_piso', im, 'color')

# ---------------------------------------------------------------- texturas de IW que venian leidas como metal: las DXT1 no tienen alfa, y el alfa del color es la mascara de metal
fm = json.load(open('Saved/MapImport/frontend/manifest.json')); fix = []
import glob
for m, q in fm['materials'].items():
    i = q['tex'].get('0x0'); f = glob.glob(SRC + '*/*/_images/%s/%s.dds' % (m, i)) if i and i.startswith('ximage') else []
    if f and open(f[0], 'rb').read(88)[84:88] == b'DXT1':
        a = Image.open(f[0]).convert('RGB'); a.putalpha(0); a.save(f'{OUT}/textures/{i}.tga'); fix.append(i)
    for s in ('0x1', '0x5', '0xD', '0x1E', '0x1F'):              # capas extra de la pantalla (yeso picado) y del carro
        pass
man['nometal'] = sorted(set(fix)); print('sin metal', len(man['nometal']), {m: q['first'] for m, q in fm['materials'].items() if q['tex'].get('0x0') in man['nometal']})
for i, role in (('ximage_701ad7c53a8387bf', 'color'), ('ximage_63453d7a10a84ef3', 'nog'), ('ximage_2fc1c75d735fec43', 'mask')):      # picaduras de bala de la pantalla
    f = glob.glob(SRC + '*/military_shooting_ceiling_01/_images/*/%s.dds' % i)
    if not f: print('falta', i); continue
    Image.open(f[0]).convert('L' if role == 'mask' else 'RGBA').save(f'{OUT}/textures/{i}.tga'); man['textures'][i] = role
json.dump(man, open(OUT + '/manifest.json', 'w'), indent=1); print(len(man['meshes']), 'mallas', len(man['textures']), 'texturas')

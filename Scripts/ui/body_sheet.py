"""Lamina del cuerpo para la ficha de armas (T_Ficha_Cuerpo): radiografia de un operador vista de frente, partida en las ocho zonas de dano del juego.
4 x 2 celdas de 512 x 1024: cabeza, cuello, torso, abdomen / brazos, antebrazos, muslos, piernas. Blanco con la forma en el alfa; el juego le da el color.
  python body_sheet.py <carpeta de salida> <cuerpo.cast> [cabeza.cast]
"""
import sys, struct, math, numpy as np, cv2
S = {'b': 1, 'h': 2, 'i': 4, 'l': 8, 'f': 4, 'd': 8}; TY = {'b': 'u1', 'h': '<u2', 'i': '<u4'}
def read(path):
    b = open(path, 'rb').read(); bones, out, glob = [], [], {}
    def node(o):
        i, _, _, pc, cc = struct.unpack_from('<4sIQII', b, o); p = {}; q = o + 24
        for _ in range(pc):
            t = b[q:q + 2].rstrip(b'\0').decode(); nl, n = struct.unpack_from('<HI', b, q + 2); nm = b[q + 8:q + 8 + nl].decode(); q += 8 + nl
            if t == 's': e = b.index(b'\0', q); p[nm] = b[q:e].decode('utf8', 'ignore'); q = e + 1
            else: p[nm] = (t, n, q); q += n * (4 * int(t[0]) if t.endswith('v') else S[t])
        if i == b'bone': bones.append(p['n']); glob[p['n']] = (struct.unpack_from('<3f', b, p['wp'][2]), struct.unpack_from('<4f', b, p['wr'][2]))
        if i == b'mesh':
            t, n, a = p['f']; F = np.frombuffer(b, TY[t], n, a).reshape(-1, 3).astype(int); _, nv, a = p['vp']; P = np.frombuffer(b, '<f4', nv * 3, a).reshape(-1, 3)
            t, n, a = p['wb']; WB = np.frombuffer(b, TY[t], n, a).reshape(nv, -1); _, n, a = p['wv']; WV = np.frombuffer(b, '<f4', n, a).reshape(nv, -1)
            out.append((P, F, WB, WV))
        for _ in range(cc): q = node(q)
        return q
    node(16); return glob, bones, out
def quat(v, q):          # v rotado por q = (x, y, z, w)
    u = np.array(q[:3]); t = 2 * np.cross(u, v); return v + q[3] * t + np.cross(u, t)
ARM = lambda n: any(k in n for k in ('shoulder', 'elbow', 'wrist', 'thumb', 'index', 'mid_', 'ring_', 'pinky', 'bicep')); SIDE = lambda n: 1 if '_le' in n else -1 if '_ri' in n else 0
GEAR = ('bone_b64caf08', 'bone_b94cb3c1', 'bone_e5f7426e')          # pistolera, granadas y antena
W, H = 512, 1024; out = sys.argv[1]; T = np.zeros((2, H, W), np.float32); E = np.zeros((2, H, W), np.float32)
body, head = read(sys.argv[2]), read(sys.argv[3]); SP = body[0]['j_spine4']; k = 5.42; TOP = 186.0; DOWN = math.radians(27)          # brazos pegados al cuerpo, como en la tarjeta
for who, (glob, bones, ms) in enumerate((body, head)):
    side = np.array([SIDE(n) if ARM(n) else 0 for n in bones]); gear = np.array([n in GEAR for n in bones])
    for P, F, WB, WV in ms:
        dom = WB[np.arange(len(P)), WV.argmax(1)]; P = P.astype(np.float64)
        if who: P = quat(P, SP[1]) + np.array(SP[0])
        else:
            for s, n in ((1, 'j_shoulder_le'), (-1, 'j_shoulder_ri')):
                w = (WV * (side[WB] == s)).sum(1)[:, None]; c = np.array(glob[n][0]); d = P - c; a = -s * DOWN; r = d.copy(); r[:, 1] = d[:, 1] * math.cos(a) - d[:, 2] * math.sin(a) * 1.0; r[:, 2] = d[:, 1] * math.sin(a) + d[:, 2] * math.cos(a); P = P + w * (r - d)
        q = np.stack([W / 2 - P[:, 1] * k, (TOP - P[:, 2]) * k + 8], 1); arm = (side[dom] != 0) & (who == 0); drop = gear[dom]          # IW: +X adelante, +Y izquierda
        A, B, C = q[F[:, 0]], q[F[:, 1]], q[F[:, 2]]; ar = (B[:, 0] - A[:, 0]) * (C[:, 1] - A[:, 1]) - (B[:, 1] - A[:, 1]) * (C[:, 0] - A[:, 0])
        n3 = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]); nx = np.abs(n3[:, 0]) / np.maximum(np.linalg.norm(n3, axis=1), 1e-9)
        for t in np.nonzero((np.abs(ar) > 1e-6) & ~drop[F].any(1))[0]:
            a, b_, c = A[t], B[t], C[t]; x0, y0 = np.floor(np.minimum(np.minimum(a, b_), c)).astype(int); x1, y1 = np.ceil(np.maximum(np.maximum(a, b_), c)).astype(int); x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
            if x1 <= x0 or y1 <= y0: continue
            yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5; w1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / ar[t]; w2 = ((b_[0] - a[0]) * (yy - a[1]) - (b_[1] - a[1]) * (xx - a[0])) / ar[t]
            m = (w1 >= 0) & (w2 >= 0) & (w1 + w2 < 1)
            if not m.any(): continue
            d = P[F[t, 0], 0] + w1 * (P[F[t, 1], 0] - P[F[t, 0], 0]) + w2 * (P[F[t, 2], 0] - P[F[t, 0], 0]); z = int(arm[F[t]].sum() > 1); s = 1.0 if ar[t] < 0 else -1.0
            T[z, y0:y1, x0:x1][m] += s * d[m]; E[z, y0:y1, x0:x1][m] += (1 - nx[t]) ** 2
np.savez_compressed(out + '/cuerpo.npz', T=T, E=E)

# --- zonas: cortes rectos con una ranura oscura, como la tarjeta de referencia
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32); ax = np.abs(xx + 0.5 - W / 2); T = np.abs(T); T[0][(yy > 380) & (yy < 700) & (xx > 357)] = 0; E[0][(yy > 380) & (yy < 700) & (xx > 357)] = 0
NECK, CHEST, WAIST, HIP, KNEE, ELBOW, SIDE_X, PIT, G = 151, 178, 292, 404, 722, 372, 104, 300, 3.0
def pic(t, e): a = 1 - np.exp(-t / 14); return np.clip(a * 0.42 + (1 - np.exp(-e / 2.5)) * 0.72, 0, 1)
high = yy < PIT; tot = pic(T.sum(0), E.sum(0)); arms = np.where(high, tot * (ax > SIDE_X + G) * (yy > CHEST - 14), pic(T[1], E[1])); core = np.where(high, tot * ((ax < SIDE_X - G) | (yy < CHEST - 14)), pic(T[0], E[0]))
band = lambda a, b: ((yy > a + G) & (yy < b - G)).astype(np.float32)
Z = [core * band(-9, NECK), core * band(NECK, CHEST), core * band(CHEST, WAIST), core * band(WAIST, HIP), arms * band(0, ELBOW), arms * band(ELBOW, H), core * band(HIP, KNEE), core * band(KNEE, H + 9)]
rgba = np.full((2 * H, 4 * W, 4), 255, np.uint8)
for i, z in enumerate(Z): r, c = divmod(i, 4); rgba[r * H:r * H + H, c * W:c * W + W, 3] = np.round(cv2.GaussianBlur(z.astype(np.float32), (0, 0), 0.6) * 255)
cv2.imwrite(out + '/T_Ficha_Cuerpo.png', rgba)

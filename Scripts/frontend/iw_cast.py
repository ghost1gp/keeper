"""Arreglos comunes de los .cast de IW antes de importarlos (lo usan parts_stage.py y operators_stage.py)."""
import struct, numpy as np

def fix_cast(path):
    """Los .cast de la MP5 (MW19) traen las caras al reves de sus normales y quedaban negras: las da vuelta. Los cargadores traen dos copias encimadas (j_mag1 y j_mag2, el de la recarga). El importador suelda los vertices que coinciden y mezcla
    los pesos: al esconder j_mag2 la malla queda estirada. Corre la copia 0,004 cm para que no coincidan."""
    b = bytearray(open(path, 'rb').read()); S = {'b': 1, 'h': 2, 'i': 4, 'l': 8, 'f': 4, 'd': 8}; bones, meshes = [], []
    def node(o):
        i, _, _, pc, cc = struct.unpack_from('<4sIQII', b, o); p = {}; q = o + 24
        for _ in range(pc):
            t = bytes(b[q:q + 2]).rstrip(b'\0').decode(); nl, n = struct.unpack_from('<HI', b, q + 2); nm = bytes(b[q + 8:q + 8 + nl]).decode(); q += 8 + nl
            if t == 's': e = b.index(b'\0', q); p[nm] = bytes(b[q:e]).decode('utf8', 'ignore'); q = e + 1
            else: p[nm] = (t, n, q); q += n * (4 * int(t[0]) if t.endswith('v') else S[t])
        if i == b'bone': bones.append(p['n'])
        if i == b'mesh': meshes.append(p)
        for _ in range(cc): q = node(q)
        return q
    node(16); moved = flipped = 0; TY = {'b': 'u1', 'h': '<u2', 'i': '<u4'}
    for m in meshes:
        (t, n, q), (_, nv, v), (_, _, vn) = m['f'], m['vp'], m['vn']; F = np.frombuffer(bytes(b[q:q + n * S[t]]), TY[t]).reshape(-1, 3).copy()
        P, N = (np.frombuffer(bytes(b[o:o + 12 * nv]), '<f4').reshape(-1, 3) for o in (v, vn))
        if (np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]) * N[F].mean(1)).sum() < 0: b[q:q + n * S[t]] = F[:, ::-1].tobytes(); flipped += 1
        if 'j_mag2' not in bones: continue
        (t, n, q), (_, _, v) = m['wb'], m['vp']; w = np.frombuffer(bytes(b[q:q + n * S[t]]), TY[t])
        for k in np.nonzero(w == bones.index('j_mag2'))[0]:
            x = struct.unpack_from('<3f', b, v + 12 * k); struct.pack_into('<3f', b, v + 12 * k, *[c + 0.004 for c in x]); moved += 1
    open(path, 'wb').write(b); return '%d mallas dadas vuelta, %d vertices del cargador de repuesto separados' % (flipped, moved)

def reparent_cast(path, moves):
    """Cuelga huesos de otro padre sin moverlos: {hueso: padre nuevo}. Los brazos de MWII cuelgan las claviculas de j_spineupper y los de MWIII de j_spine4, y todos comparten esqueleto y clips."""
    b = bytearray(open(path, 'rb').read()); S = {'b': 1, 'h': 2, 'i': 4, 'l': 8, 'f': 4, 'd': 8}; TY = {'b': 'u1', 'h': '<u2', 'i': '<u4'}; bones, span, skin = [], [], []
    def node(o):
        i, _, _, pc, cc = struct.unpack_from('<4sIQII', b, o); p = {}; q = o + 24
        for _ in range(pc):
            t = bytes(b[q:q + 2]).rstrip(b'\0').decode(); nl, n = struct.unpack_from('<HI', b, q + 2); nm = bytes(b[q + 8:q + 8 + nl]).decode(); q += 8 + nl
            if t == 's': e = b.index(b'\0', q); p[nm] = bytes(b[q:e]).decode('utf8', 'ignore'); q = e + 1
            else: p[nm] = (t, n, q); q += n * (4 * int(t[0]) if t.endswith('v') else S[t])
        if i == b'mesh' and 'wb' in p: skin.append(p['wb'])
        for _ in range(cc): q = node(q)
        if i == b'bone': bones.append(p); span.append((o, q))
        return q
    node(16); names = [x['n'] for x in bones]; done = []
    def turn(q, v): u = np.cross(q[:3], v) * 2; return v + q[3] * u + np.cross(q[:3], u)
    for n, to in moves.items():
        if n not in names or to not in names: continue
        x, y = bones[names.index(n)], bones[names.index(to)]; G = lambda p, k, c: np.array(struct.unpack_from('<%df' % c, b, p[k][2]))
        inv = G(y, 'wr', 4) * (-1, -1, -1, 1); a, c = inv, G(x, 'wr', 4); lp = turn(inv, G(x, 'wp', 3) - G(y, 'wp', 3)); lr = np.append(a[3] * c[:3] + c[3] * a[:3] + np.cross(a[:3], c[:3]), a[3] * c[3] - a[:3] @ c[:3])
        old = struct.unpack_from('<i', b, x['p'][2])[0]; struct.pack_into('<i', b, x['p'][2], names.index(to))
        if 'lp' in x: struct.pack_into('<3f', b, x['lp'][2], *lp); struct.pack_into('<4f', b, x['lr'][2], *lr)
        if names[old] != to: done.append('%s: %s -> %s %s' % (n, names[old], to, np.round(lp, 2)))
    # el padre tiene que ir antes que el hijo: se reordenan los huesos y los indices de los pesos
    up = [struct.unpack_from('<i', b, x['p'][2])[0] for x in bones]; order, seen = [], set()
    def put(k):
        if k < 0 or k in seen: return
        put(up[k]); seen.add(k); order.append(k)
    for k in range(len(bones)): put(k)
    new = {k: i for i, k in enumerate(order)}
    if order != sorted(order):
        assert all(span[k][1] == span[k + 1][0] for k in range(len(span) - 1)), 'los huesos no van seguidos'
        for k, x in enumerate(bones): struct.pack_into('<i', b, x['p'][2], new[up[k]] if up[k] >= 0 else -1)
        for t, n, q in skin: w = np.frombuffer(bytes(b[q:q + n * S[t]]), TY[t]); b[q:q + n * S[t]] = np.array([new[k] for k in range(len(bones))], TY[t])[w].tobytes()
        b[span[0][0]:span[-1][1]] = b''.join(bytes(b[span[k][0]:span[k][1]]) for k in order); done.append('%d huesos reordenados' % sum(new[k] != k for k in new))
    open(path, 'wb').write(b); return done

def semodel_to_cast(src, dst):
    """Pasa un .semodel de Greyhound a .cast (huesos, mallas, pesos y nombres de material): la cabeza del Ghost clasico solo existe en ese formato."""
    b = open(src, 'rb').read(); assert b[:7] == b'SEModel'
    _, bp, mp = struct.unpack_from('<BBB', b, 11); nb, nm, nt = struct.unpack_from('<3I', b, 14); o = 29
    def text(o): e = b.index(b'\0', o); return b[o:e].decode(), e + 1
    IX = lambda n: ('<u1', 'b') if n <= 0xff else ('<u2', 'h') if n <= 0xffff else ('<u4', 'i')
    names, bones, meshes, mats = [], [], [], []
    for _ in range(nb): s, o = text(o); names.append(s)
    for s in names:
        p = struct.unpack_from('<i', b, o + 1)[0]; o += 5; v = {}
        for bit, keys in ((1, ('wp', 'wr')), (2, ('lp', 'lr')), (4, ('s',))):
            if not bp & bit: continue
            for k in keys: n = 4 if k[-1] == 'r' else 3; v[k] = struct.unpack_from('<%df' % n, b, o); o += 4 * n
        bones.append((s, p, v))
    def take(t, n): nonlocal o; a = np.frombuffer(b, t, n, o); o += a.nbytes; return a
    for _ in range(nm):
        _, layers, inf, nv, nf = struct.unpack_from('<BBBII', b, o); o += 11; m = {'inf': inf, 'nv': nv}
        m['vp'] = take('<f4', 3 * nv)
        if mp & 1: m['uv'] = take('<f4', 2 * nv * layers).reshape(nv, layers, 2)
        if mp & 2: m['vn'] = take('<f4', 3 * nv)
        if mp & 4: m['vc'] = take('<u4', nv)
        if mp & 8:
            w = take(np.dtype([('i', IX(nb)[0]), ('w', '<f4')]), nv * inf); m['wb'], m['wv'] = w['i'], w['w']
        m['f'] = take(IX(nv)[0], 3 * nf); m['mat'] = take('<i4', layers)[0]; meshes.append(m)
    for _ in range(nt):
        s, o = text(o); simple = b[o]; o += 1; mats.append(s)
        if simple:
            for _ in range(3): _, o = text(o)
    assert o == len(b), (o, len(b))
    def prop(k, t, n, raw): return struct.pack('<2sHI', t.encode(), len(k), n) + k.encode() + raw
    def fl(k, t, a): a = np.asarray(a, '<f4'); return prop(k, t, a.size // {'f': 1, '2v': 2, '3v': 3, '4v': 4}[t], a.tobytes())
    def node(i, props, kids=(), h=0): body = b''.join(props) + b''.join(kids); return struct.pack('<4sIQII', i, 24 + len(body), h, len(props), len(kids)) + body
    st = lambda k, s: prop(k, 's', 1, s.encode() + b'\0'); H = [0x1000 + i for i in range(nt)]
    skel = node(b'skel', [], [node(b'bone', [st('n', s), prop('p', 'i', 1, struct.pack('<i', p))] + [fl(k, '4v' if k[-1] == 'r' else '3v', x) for k, x in v.items()]) for s, p, v in bones])
    kids = [skel] + [node(b'matl', [st('n', s), st('t', 'pbr')], (), H[i]) for i, s in enumerate(mats)]
    for m in meshes:
        ib, iv = IX(nb)[1], IX(m['nv'])[1]
        kids.append(node(b'mesh', [prop('m', 'l', 1, struct.pack('<Q', H[m['mat']])), prop('mi', 'b', 1, bytes([m['inf']])), prop('ul', 'b', 1, b'\1'), fl('vp', '3v', m['vp']), fl('vn', '3v', m['vn']),
            fl('u0', '2v', m['uv'][:, 0]), prop('vc', 'i', m['nv'], m['vc'].tobytes()), prop('f', iv, m['f'].size, m['f'].tobytes()), prop('wb', ib, m['wb'].size, m['wb'].tobytes()), fl('wv', 'f', m['wv'])]))
    open(dst, 'wb').write(b'cast' + struct.pack('<3I', 1, 1, 0) + node(b'root', [], [node(b'modl', [], kids)]))
    return '%d huesos, %d mallas, %d materiales' % (nb, nm, nt)

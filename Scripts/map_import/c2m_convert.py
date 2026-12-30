"""Convierte un export de Husky (.c2m + .map + _mats.json) a OBJ por malla + manifiesto JSON
listo para importar en UE (Scripts/map_import/ue_import_map.py).

Formato .c2m (descifrado del binario, v1):
  "C2M" u8 ver CR LF cstr(nombre) u8 u8 u32 nMallas
  malla: str8(nombre) u8 flag u32 nV pos[nV]*3f u32 nN nrm*3f u32 nUV {u32 k, k*2f}
         u32 nC col*4B u32 nSurf { str8(nombre) u32 nMat {str8(mat)} u32 nF caras*3u32 }
  luego materiales (los leemos del _mats.json, misma info).
  La malla "mapGeometry" es la geometria del mundo (ya en coordenadas de mundo); el resto son xmodels
  que el .map coloca con misc_model (origin / angles / modelscale).
Unidades CoD = pulgadas, Z arriba, mano derecha (Y izquierda). UE = cm, Y derecha:
  p_ue = (x, -y, z) * 2.54. El OBJ se escribe en espacio CoD (cm) porque el importador de OBJ de UE ya espeja Y
  (verificado con sandbag_02); las colocaciones del manifiesto ya van en espacio UE.
UV: se escribe tal cual (verificado con los carteles del mapa: con 1-v el texto salia invertido en vertical).

Uso: python -I c2m_convert.py <carpeta exported_maps/...> <mapname> <salida>
"""
import sys, os, struct, json, math, re

INCH = 2.54


class R:
    def __init__(s, d, o=0):
        s.d = d; s.o = o

    def u8(s):
        v = s.d[s.o]; s.o += 1; return v

    def u32(s):
        v, = struct.unpack_from('<I', s.d, s.o); s.o += 4; return v

    def s8(s):
        n = s.u8(); v = s.d[s.o:s.o + n]; s.o += n
        return v.rstrip(b'\0').decode('latin1')

    def cstr(s):
        e = s.d.index(b'\0', s.o); v = s.d[s.o:e]; s.o = e + 1
        return v.decode('latin1')


def read_mesh(r):
    m = {'name': r.s8(), 'flag': r.u8()}
    vc = r.u32(); m['pos'] = (r.o, vc); r.o += vc * 12
    nc = r.u32(); m['nrm'] = (r.o, nc); r.o += nc * 12
    uc = r.u32(); uv = []
    for _ in range(uc):
        k = r.u32(); uv.append(r.o if k else 0); r.o += 8 * k   # offset del primer set de UV
    m['uv'] = uv
    cc = r.u32(); r.o += cc * 4
    surfs = []
    for _ in range(r.u32()):
        sn = r.s8(); mats = [r.s8() for _ in range(r.u32())]
        fc = r.u32()
        surfs.append({'name': sn, 'mat': mats[0] if mats else 'default', 'faces': (r.o, fc)})
        r.o += fc * 12
    m['surfs'] = surfs
    return m


def safe(n):
    return re.sub(r'[^A-Za-z0-9_]', '_', n)


def write_obj(path, d, m, surfs, offset=0.0):
    po, vc = m['pos']; no, nc = m['nrm']
    P = struct.unpack_from('<%df' % (vc * 3), d, po)
    N = struct.unpack_from('<%df' % (nc * 3), d, no) if nc == vc else None
    used = {}
    tris = []
    for s in surfs:
        fo, fc = s['faces']
        F = struct.unpack_from('<%dI' % (fc * 3), d, fo)
        st = []
        for i in range(0, len(F), 3):
            a, b, c = F[i], F[i + 1], F[i + 2]
            for v in (a, b, c):
                if v not in used:
                    used[v] = len(used) + 1
            st.append((a, b, c))  # el importador de OBJ de UE ya espeja Y y corrige el orden
        tris.append((s['mat'], st))
    order = sorted(used, key=used.get)
    out = []
    w = out.append
    bmin = [1e30] * 3; bmax = [-1e30] * 3
    for v in order:
        x, y, z = P[v * 3] * INCH, P[v * 3 + 1] * INCH, P[v * 3 + 2] * INCH
        if offset and N:   # capas de mezcla: separarlas un poco de la superficie de abajo (sin z-fighting)
            x += N[v * 3] * offset; y += N[v * 3 + 1] * offset; z += N[v * 3 + 2] * offset
        w('v %.4f %.4f %.4f\n' % (x, y, z))   # espacio CoD en cm; UE espeja Y al importar
        for k, c in enumerate((x, -y, z)):    # bounds del manifiesto en espacio UE
            if c < bmin[k]: bmin[k] = c
            if c > bmax[k]: bmax[k] = c
    if N:
        for v in order:
            w('vn %.5f %.5f %.5f\n' % (N[v * 3], N[v * 3 + 1], N[v * 3 + 2]))
    uvo = m['uv']
    for v in order:
        uo = uvo[v] if v < len(uvo) else 0
        u, vv = struct.unpack_from('<2f', d, uo) if uo else (0.0, 0.0)
        w('vt %.6f %.6f\n' % (u, vv))
    for mat, st in tris:
        w('g %s\nusemtl %s\n' % (safe(mat), safe(mat)))
        for a, b, c in st:
            ia, ib, ic = used[a], used[b], used[c]
            if N:
                w('f %d/%d/%d %d/%d/%d %d/%d/%d\n' % (ia, ia, ia, ib, ib, ib, ic, ic, ic))
            else:
                w('f %d/%d %d/%d %d/%d\n' % (ia, ia, ib, ib, ic, ic))
    with open(path, 'w', newline='\n') as f:
        f.write(''.join(out))
    return bmin, bmax


def cod_matrix(p, y, r):
    """Columnas = ejes locales X(forward) Y(left) Z(up) en mundo CoD (Quake AngleVectors)."""
    p, y, r = math.radians(p), math.radians(y), math.radians(r)
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    fwd = (cp * cy, cp * sy, -sp)
    right = (-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp)
    up = (cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp)
    left = tuple(-c for c in right)
    return [fwd, left, up]


def mirror_cols(cols):
    # R_ue = S R S, S = diag(1,-1,1)
    S = (1, -1, 1)
    return [[S[i] * cols[j][i] * S[j] for i in range(3)] for j in range(3)]


def mat_to_quat(cols):
    m = [[cols[j][i] for j in range(3)] for i in range(3)]  # m[fila][col]
    tr = m[0][0] + m[1][1] + m[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2
        w = 0.25 * s; x = (m[2][1] - m[1][2]) / s; y = (m[0][2] - m[2][0]) / s; z = (m[1][0] - m[0][1]) / s
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2
        w = (m[2][1] - m[1][2]) / s; x = 0.25 * s; y = (m[0][1] + m[1][0]) / s; z = (m[0][2] + m[2][0]) / s
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2
        w = (m[0][2] - m[2][0]) / s; x = (m[0][1] + m[1][0]) / s; y = 0.25 * s; z = (m[1][2] + m[2][1]) / s
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2
        w = (m[1][0] - m[0][1]) / s; x = (m[0][2] + m[2][0]) / s; y = (m[1][2] + m[2][1]) / s; z = 0.25 * s
    return [x, y, z, w]


def parse_map(path):
    ents = []; cur = None
    for line in open(path, encoding='latin1'):
        line = line.strip()
        if line == '{':
            cur = {}
        elif line == '}':
            if cur is not None:
                ents.append(cur)
            cur = None
        elif cur is not None and line.startswith('"'):
            mm = re.match(r'"([^"]*)"\s+"([^"]*)"', line)
            if mm:
                cur[mm.group(1)] = mm.group(2)
    return ents


def main():
    src, mapname, out = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(os.path.join(out, 'meshes'), exist_ok=True)
    d = open(os.path.join(src, mapname + '.c2m'), 'rb').read()
    mj = json.load(open(os.path.join(src, mapname + '_mats.json')))

    def is_layer(mat):
        t = (mj.get(mat) or {}).get('TechSet', '').split('_')
        return len(t) > 3 and t[3] in ('bad', 'bar')
    r = R(d, 6); r.cstr(); r.u8(); r.u8(); n = r.u32()
    meshes = [read_mesh(r) for _ in range(n)]
    man = {'map': mapname, 'meshes': [], 'instances': []}
    for m in meshes:
        m['surfs'] = [x for x in m['surfs'] if x['mat'] != 'nodraw'] or m['surfs']     # caras que el juego no dibuja
        if m['name'] == 'mapGeometry':
            for i, s in enumerate(m['surfs']):
                nm = 'geo_%02d_%s' % (i, safe(s['mat']))
                bmin, bmax = write_obj(os.path.join(out, 'meshes', nm + '.obj'), d, m, [s],
                                       offset=0.4 if is_layer(s['mat']) else 0.0)
                man['meshes'].append({'name': nm, 'world': True, 'mats': [safe(s['mat'])],
                                      'mats_raw': [s['mat']], 'bmin': bmin, 'bmax': bmax})
        else:
            nm = safe(m['name'])
            bmin, bmax = write_obj(os.path.join(out, 'meshes', nm + '.obj'), d, m, m['surfs'])
            raw = list(dict.fromkeys(s['mat'] for s in m['surfs']))
            man['meshes'].append({'name': nm, 'world': False, 'mats': [safe(x) for x in raw],
                                  'mats_raw': raw, 'bmin': bmin, 'bmax': bmax})
        print('mesh', m['name'], m['pos'][1], len(m['surfs']), flush=True)
    names = {mm['name'] for mm in man['meshes']}
    miss = set()
    for e in parse_map(os.path.join(src, mapname + '.map')):
        if e.get('classname') != 'misc_model':
            continue
        nm = safe(e['model'])
        if nm not in names:
            miss.add(nm); continue
        o = [float(v) for v in e.get('origin', '0 0 0').split()]
        a = [float(v) for v in e.get('angles', '0 0 0').split()]
        sc = float(e.get('modelscale', '1'))
        q = mat_to_quat(mirror_cols(cod_matrix(*a)))
        man['instances'].append({'mesh': nm, 'loc': [o[0] * INCH, -o[1] * INCH, o[2] * INCH],
                                 'quat': q, 'scale': sc, 'angles': a})
    man['missing_models'] = sorted(miss)
    json.dump(man, open(os.path.join(out, 'manifest.json'), 'w'), indent=0)
    print('meshes', len(man['meshes']), 'instances', len(man['instances']), 'missing', len(miss))


if __name__ == '__main__':
    main()

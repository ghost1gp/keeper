"""Lector mínimo de XMODEL_EXPORT (Wraith/Greyhound, versión 6): vértices, pesos y triángulos con UV/normales."""


def read(path):
    L = open(path, encoding='utf-8', errors='replace').read().splitlines()
    bones, verts, tris, objects, materials = [], [], [], [], []
    i, n = 0, len(L)
    while i < n:
        s = L[i].strip()
        if s.startswith('BONE ') and s.count('"') == 2:
            bones.append(s.split('"')[1])
        elif s.startswith('NUMVERTS'):
            nv = int(s.split()[1]); i += 1
            for _ in range(nv):
                # VERT n / OFFSET x y z / BONES k / BONE b w (k veces)
                while not L[i].strip().startswith('VERT '): i += 1
                off = [float(x.rstrip(',')) for x in L[i + 1].split()[1:4]]
                k = int(L[i + 2].split()[1])
                ws = []
                for j in range(k):
                    p = L[i + 3 + j].split(); ws.append((int(p[1]), float(p[2])))
                verts.append((off, ws)); i += 3 + k
            continue
        elif s.startswith('NUMFACES'):
            nf = int(s.split()[1]); i += 1
            for _ in range(nf):
                while not L[i].strip().startswith('TRI '): i += 1
                p = L[i].split(); obj, mat = int(p[1]), int(p[2])
                corner = []; i += 1
                for _c in range(3):
                    # VERT v / NORMAL / COLOR / UV 1 u v
                    v = int(L[i].split()[1])
                    nrm = [float(x.rstrip(',')) for x in L[i + 1].split()[1:4]]
                    uvl = L[i + 3].split(); uv = (float(uvl[2].rstrip(',')), float(uvl[3].rstrip(',')))
                    corner.append((v, nrm, uv)); i += 4
                tris.append((obj, mat, corner))
            continue
        elif s.startswith('OBJECT ') and '"' in s:
            objects.append(s.split('"')[1])
        elif s.startswith('MATERIAL ') and '"' in s:
            materials.append(s.split('"')[1])
        i += 1
    return bones, verts, tris, objects, materials

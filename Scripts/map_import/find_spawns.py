"""Busca puntos de aparicion en el suelo del mapa convertido (espacio UE, cm).
Rayo vertical contra la geometria del mundo (geo_*.obj): suelo con normal hacia arriba, 3 m libres encima y
ningun prop a menos de 1.2 m. Escribe spawns.json = [[x, y, z, yaw], ...] cerca del centro pedido.

Uso: python -I find_spawns.py <carpeta conv> <cx> <cy> [n]
"""
import sys, os, json, math, glob


def load_tris(folder):
    tris = []
    for fn in glob.glob(os.path.join(folder, 'meshes', 'geo_*.obj')):
        if 'periph' in fn or 'tree_card' in fn:
            continue
        V = []
        for line in open(fn):
            if line.startswith('v '):
                _, x, y, z = line.split()
                V.append((float(x), -float(y), float(z)))   # OBJ en espacio CoD -> UE
            elif line.startswith('f '):
                idx = [int(p.split('/')[0]) - 1 for p in line.split()[1:4]]
                tris.append(tuple(V[i] for i in idx))
    return tris


def ray_hits(tris_grid, x, y):
    hits = []
    for a, b, c in tris_grid:
        # baricentricas en XY
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(d) < 1e-6:
            continue
        l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d
        l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d
        l3 = 1 - l1 - l2
        if l1 < 0 or l2 < 0 or l3 < 0:
            continue
        z = l1 * a[2] + l2 * b[2] + l3 * c[2]
        ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        nz = ux * vy - uy * vx
        nl = math.sqrt((uy * vz - uz * vy) ** 2 + (uz * vx - ux * vz) ** 2 + nz ** 2) or 1
        hits.append((z, abs(nz) / nl))
    return sorted(hits)


def main():
    folder, cx, cy = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    n = int(sys.argv[4]) if len(sys.argv) > 4 else 4
    tris = load_tris(folder)
    R = 3000
    near = [t for t in tris if min(p[0] for p in t) < cx + R and max(p[0] for p in t) > cx - R
            and min(p[1] for p in t) < cy + R and max(p[1] for p in t) > cy - R]
    man = json.load(open(os.path.join(folder, 'manifest.json')))
    props = [i['loc'] for i in man['instances']
             if abs(i['loc'][0] - cx) < R + 500 and abs(i['loc'][1] - cy) < R + 500]
    cands = []
    for gx in range(-R + 200, R - 200, 150):
        for gy in range(-R + 200, R - 200, 150):
            x, y = cx + gx, cy + gy
            hits = ray_hits(near, x, y)
            if not hits:
                continue
            for k, (z, up) in enumerate(hits):
                if up < 0.95:
                    continue
                above = [h for h in hits[k + 1:] if h[0] - z > 1]
                if above and above[0][0] - z < 300:
                    continue
                # el suelo debe ser el mas bajo valido (no techos)
                if any(abs(px - x) < 120 and abs(py - y) < 120 and pz > z - 50 and pz < z + 250 for px, py, pz in props):
                    break
                cands.append((math.hypot(gx, gy), x, y, z))
                break
    cands.sort()
    out = []
    for dist, x, y, z in cands:
        if all(math.hypot(x - o[0], y - o[1]) > 400 for o in out):
            out.append([x, y, z, math.degrees(math.atan2(cy - y, cx - x))])
        if len(out) >= n:
            break
    json.dump(out, open(os.path.join(folder, 'spawns.json'), 'w'))
    print(len(cands), 'candidatos;', out)


if __name__ == '__main__':
    main()

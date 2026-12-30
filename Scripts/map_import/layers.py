"""Saca del export de Husky lo que decide dónde va cada capa de mugre, para la fase `layers` de ue_import_map.py.

1. Color de vértice (el .c2m lo trae y c2m_convert.py lo saltea). En IW:
   - capa suelta (TechSet bad / bar: charcos, manchas, logos): el alfa es cuánto se ve;
   - superficie de 2 o 3 capas (TechSet ..._0_2_2_... / ..._0_3_3_...: casi todos los pisos): verde, azul y alfa son los pesos pintados de las
     capas de arriba. Husky exporta solo las texturas de la primera; dónde van las otras sí está.
   Salida: Saved/MapImport/<mapa>/colors/<malla>.bin = u32 n, n * (3f posición en UE, 4B color).
2. Máscaras (revealMap) con la información en el canal verde y el rojo lleno: se importaban por el rojo y la capa salía entera, sin recorte (los
   logos de los contenedores eran un rectángulo liso). Salida: <mapa>/reveal/<textura>.tga en gris, y layers.json con las que son de altura.
    python -I Scripts/map_import/layers.py <carpeta del export> <mapa>
"""
import json, os, struct, sys
import numpy as np
from PIL import Image

INCH = 2.54
MASCARA = ('shipping_container_logo', 'bullet_holes', 'signage')       # verde = recorte; el resto = altura para mezclar

src, mapa = sys.argv[1], sys.argv[2]
exp = os.path.join(src, 'exported_maps', 'modern_warfare_4')
img = os.path.join(src, 'exported_images', 'modern_warfare_4')
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Saved', 'MapImport', mapa)
mats = json.load(open(os.path.join(exp, mapa + '_mats.json')))
have = {f[:-4].lower(): f for f in os.listdir(img) if f.lower().endswith('.tga')}
safe = lambda n: ''.join(c if c.isalnum() and c.isascii() or c == '_' else '_' for c in n)
tech = lambda n: (mats.get(n) or {}).get('TechSet', '')
is_layer = lambda n: tech(n).count('_') > 3 and tech(n).split('_')[3] in ('bad', 'bar')
multi = lambda n: 3 if '_0_3_3_' in tech(n) else 2 if '_0_2_2_' in tech(n) else 1


def colores():
    d = open(os.path.join(exp, mapa + '.c2m'), 'rb').read()
    o = 6
    def u32():
        nonlocal o
        v, = struct.unpack_from('<I', d, o); o += 4; return v
    def s8():
        nonlocal o
        n = d[o]; v = d[o + 1:o + 1 + n]; o += 1 + n; return v.rstrip(b'\0').decode('latin1')
    o = d.index(b'\0', o) + 1 + 2
    os.makedirs(os.path.join(out, 'colors'), exist_ok=True)
    tot = arch = 0
    for _ in range(u32()):
        name = s8(); o += 1
        arr = {}
        for k in ('pos', 'nrm'):
            n = u32(); arr[k] = np.frombuffer(d, np.float32, n * 3, o).reshape(-1, 3); o += n * 12
        for _ in range(u32()):
            k = u32(); o += 8 * k
        n = u32(); col = np.frombuffer(d, np.uint8, n * 4, o).reshape(-1, 4); o += n * 4
        surfs = []
        for _ in range(u32()):
            s8(); mt = [s8() for _ in range(u32())]; fc = u32()
            surfs.append((mt[0] if mt else 'default', np.frombuffer(d, np.uint32, fc * 3, o))); o += fc * 12
        surfs = [s for s in surfs if s[0] != 'nodraw'] or surfs
        world = name == 'mapGeometry'
        groups = [('geo_%02d_%s' % (i, safe(s[0])), [s]) for i, s in enumerate(surfs)] if world else [(safe(name), surfs)]
        if len(col) != len(arr['pos']):
            continue
        for nm, ss in groups:
            if not any(is_layer(s[0]) or multi(s[0]) > 1 for s in ss):
                continue
            v = np.unique(np.concatenate([s[1] for s in ss]))
            p = arr['pos'][v] * INCH
            if world and is_layer(ss[0][0]):
                p = p + arr['nrm'][v] * 0.4         # la misma separación que les da c2m_convert.py
            p = (p * [1, -1, 1]).astype('<f4')
            c = col[v]
            if (c == 255).all():
                continue
            rec = np.zeros(len(v), [('p', '<f4', 3), ('c', 'u1', 4)]); rec['p'] = p; rec['c'] = c
            with open(os.path.join(out, 'colors', nm + '.bin'), 'wb') as f:
                f.write(struct.pack('<I', len(v))); f.write(rec.tobytes())
            tot += len(v); arch += 1
    print(mapa, arch, 'mallas con color,', tot, 'vértices')


def mascaras():
    os.makedirs(os.path.join(out, 'reveal'), exist_ok=True)
    res = {}
    for r in sorted({v['Textures']['revealMap']['Name'] for v in mats.values() if 'revealMap' in v['Textures']}):
        f = have.get(r.lower())
        if not f:
            continue
        a = np.asarray(Image.open(os.path.join(img, f)).convert('RGB')).astype(np.float32)
        s = a[::4, ::4]
        if abs(s[..., 0] - s[..., 1]).mean() < 3:
            continue                                # gris: ya se importaba bien
        g = a[..., 1]
        mask = any(r.startswith(k) for k in MASCARA)
        if not mask:                                # altura: se estira a 0..1
            lo, hi = np.percentile(g, (1, 99)); g = np.clip((g - lo) / max(hi - lo, 1) * 255, 0, 255)
        if s[..., 0].min() < 128 and not mask:      # el rojo no está lleno: ahí la capa no existe (bordes de una línea pintada)
            g = np.where(a[..., 0] < 64, 0, g)
        Image.fromarray(g.astype(np.uint8), 'L').convert('RGB').save(os.path.join(out, 'reveal', safe(r) + '.tga'))
        res[r] = 'mascara' if mask else 'altura'
    json.dump(res, open(os.path.join(out, 'layers.json'), 'w'), indent=0)
    print('  máscaras corregidas', res)


mascaras()
colores()

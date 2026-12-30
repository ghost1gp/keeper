"""Cuánto achicar el brillo de cada material de un mapa importado (GlossScale de M_IW_Opaque / M_IW_Masked).

En IW el mapa de gloss viene estirado de 0 a 1 y cada material lo lleva a su rango real con una constante. Husky no exporta esas constantes
("Settings" viene vacío), así que un ladrillo sucio quedaba con gloss 0,87 y las paredes, las bolsas de arena y las lonas parecían mojadas.
Acá se estima por tipo de superficie: tope de gloss medio y del 5 % más brillante. Lo que ya está por debajo no se toca; lo mojado, los vidrios y
los vehículos quedan como vienen.
    python -I Scripts/map_import/gloss_range.py <carpeta del export> <mapa>  ->  Scripts/map_import/<mapa>_gloss.json
Después: ue_import_map.py con MAPIMPORT_PHASES=gloss.
"""
import json, os, re, sys
import numpy as np
from PIL import Image

# (palabras, gloss medio máximo). Gana la primera que aparece en el nombre del material o de su textura de color.
CLASES = [
    (('wet', 'puddle', 'water', 'glass', 'veh_', 'vehicle', 'mirror', 'screen', 'monitor', 'emissive', 'light'), None),
    (('dirt', 'sand_', 'soil', 'gravel', 'mud', 'ground', 'grass', 'rock', 'asphalt', 'stones', 'macadam'), 0.10),
    (('sandbag', 'burlap', 'fabric', 'cloth', 'camo_net', 'rope', 'canvas', 'flag', 'carpet', 'cardboard', 'paper'), 0.12),
    (('foliage', 'ivy', 'tree', 'bush', 'palm', 'plant', 'leaves', 'weed', 'moss'), 0.22),
    (('tarp',), 0.30),
    (('brick', 'masonry', 'cinder', 'plaster', 'stucco', 'stone', 'rubble'), 0.14),
    (('concrete', 'cement', 'barrier', 'curb', 'pillar'), 0.20),
    (('plywood', 'wood', 'osb', 'lumber', 'pallet', 'mout_', 'crate', 'slats'), 0.22),
    (('tire', 'rubber'), 0.25),
    (('metal', 'steel', 'pipe', 'container', 'siding', 'fence', 'railing', 'beam', 'galvanized', 'iron', 'wire', 'door', 'catwalk'), 0.45),
]
OTROS = 0.35


def tope(name):
    for words, t in CLASES:
        if any(re.search('(^|_)' + w, name) for w in words):
            return t
    return OTROS


src, mapa = sys.argv[1], sys.argv[2]
img = os.path.join(src, 'exported_images', 'modern_warfare_4')
mats = json.load(open(os.path.join(src, 'exported_maps', 'modern_warfare_4', mapa + '_mats.json')))
out, stats, antes, despues = {}, {}, [], []
for name, m in sorted(mats.items()):
    tx = m['Textures']
    g = (tx.get('glossMap') or {}).get('Name')
    f = os.path.join(img, (g or '') + '.tga')
    if not g or not os.path.exists(f):
        continue
    if g not in stats:
        a = np.asarray(Image.open(f).convert('L').resize((256, 256))).astype(np.float32) / 255.
        stats[g] = float(a.mean()), float(np.percentile(a, 95))
    mean, p95 = stats[g]
    t = tope((name + '|' + (tx.get('colorMap') or {}).get('Name', '')).lower().replace('|', '_'))
    s = 1. if t is None else min(1., t / max(mean, 1e-3), (t + 0.15) / max(p95, 1e-3))
    antes.append(mean); despues.append(mean * s)
    if s < 0.97:
        out[name] = round(s, 3)
json.dump(out, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), mapa + '_gloss.json'), 'w'), indent=0, sort_keys=True)
print(mapa, len(antes), 'materiales,', len(out), 'achicados; gloss medio %.2f -> %.2f' % (np.mean(antes), np.mean(despues)))

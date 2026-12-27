"""Prepara para UE los modelos del campo de tiro de MWII/MWIII ("D:/Unreal Assets/Shooting Range", exportados con Wraith):
primer LOD con caras -> OBJ, texturas DDS -> TGA y un manifest.json. Correr con el Python del sistema (Pillow lee BC7).
  python Scripts/frontend/fe_convert.py
"""
import os, glob, json, csv
from PIL import Image

SRC = os.environ.get('FE_SRC', 'D:/Unreal Assets/Shooting Range')
OUT = os.environ.get('FE_OUT', 'Saved/MapImport/frontend')
FLAT = {'ximage_3c29eeff15212c37': 'white', 'ximage_4a882744bc523875': 'black', 'ximage_5c2d1c3e952cb190': 'flat'}   # rellenos 1x1
KEEP = {'0x0': 'color', '0x4': 'nog', '0x8': 'emissive', '0xC': 'opacity'}

os.makedirs(OUT + '/meshes', exist_ok=True); os.makedirs(OUT + '/textures', exist_ok=True)
man = {'meshes': [], 'materials': {}, 'textures': {}}
for d in sorted(glob.glob(SRC + '/*/*/')):
    name = os.path.basename(os.path.normpath(d))
    for p in sorted(glob.glob(d + '*_LOD*.obj')):
        txt = open(p, errors='ignore').read()
        if '\nf ' in txt: break
    else:
        print('sin caras', name); continue
    mats = []
    for l in txt.splitlines():
        if l.startswith('usemtl') and l.split()[1] not in mats: mats.append(l.split()[1])
    if name.endswith('vise_base'): continue      # solo queda un triangulo
    v = [[float(x) for x in l.split()[1:4]] for l in txt.splitlines() if l.startswith('v ')]
    # 'g' con el nombre del material delante de cada usemtl: el importador de OBJ de UE arma los slots con eso (sin .mtl)
    keep = [l for l in txt.splitlines() if not l.startswith(('mtllib', 'g ', 'o ', 'usemap'))]
    with open(f'{OUT}/meshes/{name}.obj', 'w') as f:
        for l in keep:
            if l.startswith('usemtl'): print('g ' + l.split()[1], file=f)
            print(l, file=f)
    man['meshes'].append({'name': name, 'mats': mats, 'min': [min(a[0] for a in v), -max(a[1] for a in v), min(a[2] for a in v)], 'max': [max(a[0] for a in v), -min(a[1] for a in v), max(a[2] for a in v)]})
    for m in mats:
        if m in man['materials']: continue
        sem = {r['semantic'][13:]: r['image_name'] for r in csv.DictReader(open(f'{d}{m}_images.txt'))}
        man['materials'][m] = {'first': name, 'tex': {}, 'all': sem}
        for s, role in KEEP.items():
            i = sem.get(s)
            if not i: continue
            if i in FLAT: man['materials'][m]['tex'][s] = FLAT[i]; continue
            f = f'{d}_images/{m}/{i}.dds'
            if not os.path.exists(f): print('falta', name, m, s, i); continue
            if i not in man['textures']:
                Image.open(f).convert('RGBA').save(f'{OUT}/textures/{i}.tga'); man['textures'][i] = role
            man['materials'][m]['tex'][s] = i
json.dump(man, open(OUT + '/manifest.json', 'w'), indent=1)
print(len(man['meshes']), 'mallas', len(man['materials']), 'materiales', len(man['textures']), 'texturas')
for k, v in man['materials'].items(): print(k, v['first'], v['tex'])

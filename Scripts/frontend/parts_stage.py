"""Prepara los accesorios de IW para import_parts.py: copia cada .cast con sus *_images.txt y pasa a PNG solo las texturas que
usa IW9_Base (color+metal, normal+gloss y opacidad); el importador del plugin las busca en .png. Correr con el Python del sistema:
  python Scripts/frontend/parts_stage.py
"""
import os, sys, glob, csv, shutil, subprocess
from PIL import Image
from parts_list import SETS, ASSETS, STAGE, EXTRA
from iw_cast import fix_cast
SEM = ('unk_semantic_0x0', 'unk_semantic_0x4', 'unk_semantic_0x9', 'unk_semantic_0xC', 'unk_semantic_0x1B')
def model_dir(src, name):
    """Carpeta del modelo; si viene en un .7z lo abre una sola vez, en su propia carpeta de Saved/MapImport/equip_src."""
    if src.endswith('.7z'):
        to = STAGE.replace('/parts', '/equip_src/') + os.path.basename(src)[:-3]
        if not os.path.isdir(to): os.makedirs(to); subprocess.run(['C:/Windows/System32/tar.exe', '-xf', src, '-C', to], check=True)
        src = to
    return next(iter(glob.glob(f'{src}/{name}') + glob.glob(f'{src}/*/{name}')), '').replace(os.sep, '/')
n = 0
MODELS = [(gun, pat % k, f'{ASSETS}/{src}') for gun, (src, pat, names) in SETS.items() for k in names] + [(gun, k, src) for gun, src, names in EXTRA for k in names]
for gun, name, src in MODELS:
    o = f'{STAGE}/{gun}/{name}'
    if os.path.exists(f'{o}/{name}_LOD0.cast'): continue
    d = model_dir(src, name)
    if not d: print('FALTA', gun, name); continue
    os.makedirs(o, exist_ok=True)
    for m in glob.glob(d + '/*_images.txt'):
        shutil.copy(m, o); mat = os.path.basename(m)[:-len('_images.txt')]; os.makedirs(f'{o}/_images/{mat}', exist_ok=True)
        for r in csv.DictReader(open(m)):
            f = f'{d}/_images/{mat}/{r["image_name"]}.dds'; q = f'{o}/_images/{mat}/{r["image_name"]}.png'
            if r['semantic'] not in SEM or r['image_name'].startswith('$') or not os.path.exists(f) or os.path.exists(q): continue
            im = Image.open(f).convert('RGBA'); im.resize([max(1, s * 2048 // max(im.size)) for s in im.size], Image.LANCZOS).save(q, compress_level=1) if max(im.size) > 2048 else im.save(q, compress_level=1); n += 1
    shutil.copy(f'{d}/{name}_LOD0.cast', o)
    print('  ', fix_cast(f'{o}/{name}_LOD0.cast'))
    print(gun, name, sorted(os.listdir(o + '/_images')))
print(n, 'texturas')
# Iconos oficiales (256 x 256, blancos con alfa) y sonidos del menu: los usa setup_parts.py.
I = 0; os.makedirs(STAGE + '/icons', exist_ok=True)
for pre in ('p01_ar_mike4', 'p04_ar_akilo', 'p02_sm_mpapa5'):
    for f in glob.glob(f'{ASSETS}/UI Other/Other/Icon Attachments/icon_attachment_{pre}_*.dds'):
        q = f'{STAGE}/icons/{os.path.basename(f)[:-4]}.png'
        if not os.path.exists(q): Image.open(f).convert('RGBA').save(q); I += 1
print(I, 'iconos')

"""Prepara los operadores de operators_list.py para operators_import.py: copia cada .cast con nombre corto (<clave>_<parte>), pasa a PNG de hasta
2048 las texturas que usan los materiales de IW9 y les acorta el nombre (los de MW19 pasan de 100 letras). Correr con el Python del sistema:
  python -I Scripts/frontend/operators_stage.py   (agregar la carpeta del guion a sys.path lo hace el propio guion)
"""
import os, sys, glob, csv, shutil, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from iw_cast import fix_cast, reparent_cast, semodel_to_cast
import numpy as np
from operators_list import OPERATORS, PARTS, ARMS_PARENT, ASSETS, STAGE
SEM = ('0x0', '0x4', '0xC', '0x1B', '0x22'); BIG = 2048
def short(n): return n if len(n) <= 28 or n.startswith('$') else '%s_%08x' % (n.split('&')[0][:18].rstrip('_'), zlib.crc32(n.encode()))
def compose(d, to):
    """El Ghost clasico tiene las texturas sueltas (_c, _s, _n, _g, _o): las vuelve a juntar como las empaca IW.
    0x0 = color + metal en el alfa; 0x4 = gloss, normal, oclusion, normal (el _n de Greyhound guarda G y A del original tal cual, comprobado con el Bale: 0,98 y 0,9995)."""
    fs = [f.replace(os.sep, '/') for x in (d, d + '/_dds', d + '/_ddsw') for e in ('dds', 'png', 'tga') for f in sorted(glob.glob(glob.escape(x) + '/*.' + e))]
    def load(test, size=None):
        f = next((f for f in fs if test(os.path.basename(f).rsplit('.', 1)[0])), None)
        if not f: return None
        im = Image.open(f).convert('RGBA'); s = size or [max(1, x * BIG // max(max(im.size), BIG)) for x in im.size]
        return np.asarray(im.resize(s, Image.LANCZOS) if tuple(s) != im.size else im).astype(np.float32) / 255
    col = load(lambda b: '_c&' in b or '_c_hlf&' in b); mixed = col is not None
    if not mixed: col = load(lambda b: b.endswith('_c'))
    if col is None: return []
    s = (col.shape[1], col.shape[0]); spec = load(lambda b: b.endswith('_s') and '&' not in b, s); out = col.copy(); m = np.zeros(col.shape[:2], np.float32)
    if spec is not None:
        m = np.clip((spec[..., :3].max(-1) ** 2.2 - 0.06) / 0.3, 0, 1)
        if not mixed: out[..., :3] = col[..., :3] * (1 - m[..., None]) + spec[..., :3] * m[..., None]
    out[..., 3] = m; res = {'0x0': out}; nrm = load(lambda b: b.endswith('_n') or b.endswith('_n_hlf'))
    if nrm is not None:
        q = (nrm.shape[1], nrm.shape[0]); g, o = load(lambda b: b.endswith('_g'), q), load(lambda b: b.endswith('_o'), q)
        res['0x4'] = np.dstack([g[..., 0] if g is not None else nrm[..., 0] * 0 + .3, nrm[..., 0], o[..., 0] if o is not None else nrm[..., 0] * 0 + 1, nrm[..., 1]])
    a = load(lambda b: b.endswith('_a') or (b.startswith('dark_eyelashes_strip_c') and '&' not in b), s)
    if a is not None: res['0xC'] = a
    os.makedirs(to, exist_ok=True); rows = []
    for k, v in res.items():
        nm = '%s_%08x_%s' % (os.path.basename(d)[:14].rstrip('_'), zlib.crc32(os.path.basename(d).encode()), {'0x0': 'cm', '0x4': 'nog', '0xC': 'a'}[k]); Image.fromarray((np.clip(v, 0, 1) * 255 + .5).astype(np.uint8)).save(f'{to}/{nm}.png', compress_level=1); rows.append(('unk_semantic_' + k, nm))
    return rows
def pack(d, src, o):
    """Texturas tal como las exporta Greyhound (empacadas): PNG de hasta 2048 y nombre corto."""
    global n; mats = []
    for m in sorted(glob.glob(d + '/*_images.txt')):
        mat = os.path.basename(m)[:-len('_images.txt')]; rows = []; to = f'{o}/_images/{mat}'
        for r in csv.DictReader(open(m)):
            im_name, sem = r['image_name'], r['semantic'].replace('unk_semantic_', '')
            if sem not in SEM or im_name.startswith('$'): continue
            f = next((f for f in (f'{d}/_images/{mat}/{im_name}.dds', f'{ASSETS}/{src}/_images/{mat}/{im_name}.dds') if os.path.exists(f)), None)
            if not f: print('   sin textura', name, mat, sem, im_name); continue
            im = Image.open(f)
            if max(im.size) < 4 and sem not in ('0x0', '0x4'): continue      # relleno de 1x1: el material ya trae ese valor
            os.makedirs(to, exist_ok=True); im = im.convert('RGBA'); s = short(im_name)
            if max(im.size) > BIG: im = im.resize([max(1, x * BIG // max(im.size)) for x in im.size], Image.LANCZOS)
            if not os.path.exists(f'{to}/{s}.png'): im.save(f'{to}/{s}.png', compress_level=1); n += 1
            rows.append((r['semantic'], s))
        if rows:
            mats.append(mat)
            with open(f'{o}/{mat}_images.txt', 'w', newline='\n') as w: w.write('semantic,image_name\n' + ''.join('%s,%s\n' % x for x in rows))
    return mats
SPLIT = ('ghostc',); n = 0
for key, (src, *models) in OPERATORS.items():
    for part, model in zip(PARTS, models):
        name = f'{key}_{part}'; o = f'{STAGE}/{key}/{name}'; d = f'{ASSETS}/{src}/{model}'
        if not model or os.path.exists(f'{o}/{name}_LOD0.cast'): continue
        os.makedirs(o, exist_ok=True); mats = []
        if key in SPLIT:
            for x in sorted(os.listdir(d + '/_images')):
                rows = compose(f'{d}/_images/{x}', f'{o}/_images/{x}'); mats.append((x, len(rows))); n += len(rows)
                with open(f'{o}/{x}_images.txt', 'w', newline='\n') as w: w.write('semantic,image_name\n' + ''.join('%s,%s\n' % r for r in rows))
        else: mats = pack(d, src, o)
        c = f'{o}/{name}_LOD0.cast'
        if os.path.exists(f'{d}/{model}_LOD0.cast'): shutil.copy(f'{d}/{model}_LOD0.cast', c)
        else: print('  ', semodel_to_cast(f'{d}/{model}_lod0.semodel', c))
        if part == 'vm': print('  ', reparent_cast(c, ARMS_PARENT))
        print(name, len(mats), 'materiales;', fix_cast(c), mats if key in SPLIT else '')
print(n, 'texturas')

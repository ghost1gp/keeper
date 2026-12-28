"""Junta en Saved/EquipStage los clips y arma los PNG de las hojas de efectos y marcas de impacto de IW.
python Scripts/equipment/equip_stage.py [anims] [tex]   (Python del sistema, con numpy y Pillow)
Deja notes.json (marcas de cada clip: anilla, soltar, manos de vuelta) y tex.json (cómo se importa cada textura)."""
import glob, json, os, shutil, sys
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'melee')]
import numpy as np
from PIL import Image
from equip_list import ITEMS, M9, SHEETS, STAGE, TPC, VFX

what = sys.argv[1:] or ['anims', 'tex']


def parse_notes(p):
    import struct
    d = open(p, 'rb').read(); hs, = struct.unpack_from('<H', d, 8)
    _, _, pf, dpf, _, _, fps, fc, bc, bmc, nc = struct.unpack_from('<BBBBBBfIIB3xI', d, 10); o = 8 + hs
    ft = 'B' if fc <= 0xFF else 'H' if fc <= 0xFFFF else 'I'; fs = struct.calcsize(ft); bs = 1 if bc <= 0xFF else 2; vs = 8 if dpf & 1 else 4
    for _ in range(bc): o = d.index(b'\0', o) + 1
    o += bmc * (bs + 1)
    for _ in range(bc):
        o += 1
        for bit, comps in ((1, 3), (2, 4), (4, 3)):
            if pf & bit: c, = struct.unpack_from('<' + ft, d, o); o += fs + c * (fs + comps * vs)
    notes = []
    for _ in range(nc):
        f, = struct.unpack_from('<' + ft, d, o); o += fs; e = d.index(b'\0', o); notes.append((f, d[o:e].decode('latin1'))); o = e + 1
    return dict(frames=fc, fps=fps, notes=notes)


if 'anims' in what:
    shutil.rmtree(STAGE + '/anims', ignore_errors=True); notes, missing = {}, 0
    jobs = [('arms', M9, it['pre'] + c) for it in ITEMS.values() for c in it['clips']]
    jobs += [('arms', M9, it['pre'] + c + '_r') for it in ITEMS.values() if not it['two'] for c in it['clips']]
    jobs += [('item_' + k, M9, it['pre'] + c) for k, it in ITEMS.items() for c in it['clips'] if c != 'idle_active']
    jobs += [('tp', src, n) for src, names in TPC.items() for n in names]
    for g, src, n in jobs:
        os.makedirs('%s/anims/%s' % (STAGE, g), exist_ok=True); p = '%s/%s.seanim' % (src, n)
        if not os.path.exists(p): print('FALTA', n); missing += 1; continue
        shutil.copy(p, '%s/anims/%s' % (STAGE, g)); notes[n] = parse_notes(p)
    json.dump(notes, open(STAGE + '/notes.json', 'w'), indent=0)
    print({g: len(os.listdir('%s/anims/%s' % (STAGE, g))) for g in os.listdir(STAGE + '/anims')}, 'faltan', missing)

if 'tex' in what:
    lin = lambda s: np.where(s <= 0.04045, s / 12.92, ((s + 0.055) / 1.055) ** 2.4)
    srgb = lambda l: np.where(l <= 0.0031308, l * 12.92, 1.055 * np.clip(l, 0, None) ** (1 / 2.4) - 0.055)

    def load(names, side):
        """Primer archivo que exista de la lista; achicado a `side` como mucho. RGBA 0..1."""
        for n in (names,) if isinstance(names, str) else names:
            g = sorted(glob.glob(glob.escape('%s/%s' % (VFX, n)) + '~*.dds')) + (sorted(glob.glob(glob.escape('%s/%s&' % (VFX, n)) + '*.dds')) if n.endswith('_n') or '_n_' in n else [])
            if g:
                im = Image.open(g[0]).convert('RGBA'); k = side / max(im.size)
                return np.asarray(im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS) if k < 1 else im).astype(np.float32) / 255
        print('FALTA', names); return None

    fit = lambda a, like: a if a.shape[:2] == like.shape[:2] else np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((like.shape[1], like.shape[0]), Image.BICUBIC)).astype(np.float32) / 255

    def spread(c, a, solid=0.03):
        """Rellena el color donde no hay nada (alfa 0) con el de al lado: sin esto los bordes salen negros al achicar."""
        w = (a > solid).astype(np.float32)[..., None]; acc = c * w; out = c * w; done = w.copy()
        for r in (2, 4, 8, 16, 32):
            f = lambda x: np.stack([np.asarray(Image.fromarray(x[..., i]).resize((max(x.shape[1] // r, 1), max(x.shape[0] // r, 1)), Image.BOX).resize((x.shape[1], x.shape[0]), Image.BILINEAR)) for i in range(x.shape[2])], -1)
            s, k = f(acc), f(w); m = (done < 0.5) & (k > 1e-3); out = np.where(m, s / np.maximum(k, 1e-3), out); done = np.where(m, 1, done)
        return out

    os.makedirs(STAGE + '/tex', exist_ok=True); info = {}
    for name, (kind, files, side) in SHEETS.items():
        src = [load(f, side) for f in files]
        if any(s is None for s in src): continue
        a = src[0]
        if kind == 'ct':
            # color premultiplicado (comprobado: en lineal crece con la opacidad) -> color propio + opacidad
            al = 1 - fit(src[1], a)[..., 0]; shade = np.clip(lin(a[..., :3]) / np.maximum(al, 0.02)[..., None], 0, 1)
            peak = np.percentile(shade[al > 0.5], 99); shade = np.clip(shade / peak, 0, 1); out = np.dstack([srgb(spread(shade.astype(np.float32), al)), al]); print(name, 'pico %.2f' % peak, end=' ')
        elif kind == 't': out = np.dstack([np.ones_like(a[..., :3]), 1 - a[..., 0]])
        elif kind == 'm': out = np.dstack([np.ones_like(a[..., :3]), a[..., 0]])
        elif kind == 'cm': al = fit(src[1], a)[..., 0]; out = np.dstack([spread(a[..., :3], al, 0.7), al])  # el borde trae el fondo de la foto (verde, azul)
        elif kind == 'e': out = a[..., :3]
        elif kind == 'n':
            x, y = a[..., 1] * 2 - 1, a[..., 3] * 2 - 1; c, d = (x + y) / 2, (x - y) / 2; z = 1 - np.abs(c) - np.abs(d); n = np.dstack([c, d, z]); n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-4)
            out = n * 0.5 + 0.5
        Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)).save('%s/tex/%s.png' % (STAGE, name))
        info[name] = dict(kind=kind, size=[out.shape[1], out.shape[0]])
    json.dump(info, open(STAGE + '/tex.json', 'w'), indent=0); print('\ntexturas', len(info), 'de', len(SHEETS))

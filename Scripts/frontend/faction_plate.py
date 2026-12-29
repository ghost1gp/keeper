"""Fondo de la pagina de operadores (SPECGRU / KORTAC), armado con los escudos y las bandas originales de MWIII y los colores medidos en la captura de Ghost.
Sale en Saved/MapImport/fe_ops/T_FE_Faccion.png (2560 x 1440); build_level.py lo pone en una tarjeta detras de los dos operadores.
  python Scripts/frontend/faction_plate.py
"""
import os, numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.interpolate import RBFInterpolator
SRC = 'D:/Unreal Assets/UI Other/Other/UI Operator Icons/operator_select_side_'; OUT = 'D:/Unreal Projects/keeper/Saved/MapImport/fe_ops/'; W, H = 2560, 1440
# Colores del fondo de la captura (x, y en 2000 x 1125 -> RGB), lejos de los personajes y del texto.
P = '''15,120:58,78,94 60,120:56,77,91 280,120:41,55,67 280,180:47,60,74 280,240:48,60,73 15,300:63,74,88 15,400:63,69,82 60,400:62,71,83 60,500:62,67,79 15,600:62,52,62 60,600:55,52,64 15,680:62,46,53 15,780:49,29,33 60,780:58,39,43 15,900:48,19,20 60,900:39,19,20 15,1000:49,17,16 60,1000:42,15,15 15,1110:57,21,18 60,1110:47,17,15 280,1110:19,11,10
700,120:48,24,29 860,120:53,18,22 1000,120:54,18,21 1150,120:56,21,24 1260,120:58,24,27 700,180:52,28,35 860,180:57,23,28 1000,180:57,22,27 1150,180:59,25,30 1260,180:63,29,34 700,240:51,30,38 1000,240:55,26,32 1260,240:59,33,38 700,300:49,32,41 1000,300:52,29,35 1260,300:57,36,43 700,400:50,38,48 860,400:49,33,42 1000,400:49,33,41 1150,400:54,38,46 1260,400:56,41,48 860,500:45,34,42 1000,500:46,34,43 1260,500:54,43,51 860,600:41,32,41 1000,600:39,30,38 1150,600:46,37,46 1260,600:49,41,49 940,680:36,29,36 1150,680:43,37,43 940,780:25,20,26 1060,780:26,21,27 1000,900:13,10,13 1000,1000:8,7,9 1000,1060:3,3,4 1000,1110:1,1,1 700,1110:1,1,1 1260,1110:1,1,1 700,1000:9,9,9 1260,1000:14,13,15
1700,120:48,50,56 1760,120:50,55,62 1985,120:65,75,81 1700,180:57,60,66 1760,240:60,64,72 1985,240:68,78,85 1700,300:62,63,70 1985,300:72,80,88 1985,400:75,83,90 1985,500:65,73,81 1985,600:52,66,75 1985,680:42,53,61 1985,780:28,38,44 1985,900:21,36,41 1985,1000:24,40,46 1985,1060:17,31,35 1985,1110:30,42,46 1700,1110:22,26,28 1700,1060:8,13,15 1450,120:55,38,42 1450,1110:6,7,8'''
xy, rgb = zip(*[([float(v) for v in a.split(',')], [float(v) for v in b.split(',')]) for a, b in (t.split(':') for t in P.split())])
gx, gy = np.meshgrid(np.linspace(0, 2000, 160), np.linspace(0, 1125, 90))
f = RBFInterpolator(np.array(xy) / 1000, np.array(rgb), kernel='thin_plate_spline', smoothing=0.02)
base = np.clip(f(np.stack([gx.ravel(), gy.ravel()], 1) / 1000).reshape(90, 160, 3), 0, 255)
img = np.dstack([np.asarray(Image.fromarray(base[..., c].astype(np.float32)).resize((W, H), Image.BICUBIC)) for c in range(3)]) / 255
K = W / 2000
def add(mask, col, k):
    global img; img = img + mask[..., None] * np.array(col) / 255 * k
def canvas(): m = Image.new('L', (W, H), 0); return m, ImageDraw.Draw(m)
# Bandas en V del centro y diagonales tenues (en la captura: unos 4 a 10 niveles sobre el fondo).
for pts, a in (([(560, 90), (640, 90), (1000, 640), (1360, 90), (1440, 90), (1000, 745)], 9), ([(300, 90), (330, 90), (1000, 1010), (1670, 90), (1700, 90), (1000, 1040)], 3), ([(990, 90), (1010, 90), (1130, 560), (1120, 560)], 4), ([(870, 90), (880, 90), (800, 560), (790, 560)], 4)):
    m, d = canvas(); d.polygon([(x * K, y * K) for x, y in pts], fill=255); g = np.asarray(m.filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32) / 255; y = np.linspace(0, 1125, H)[:, None]
    add(g * np.clip((y - 90) / 200, 0, 1) * np.clip((760 - y) / 160, .25, 1), (255, 235, 240), a / 255)
# Lineas horizontales finisimas, como de pantalla.
rng = np.random.default_rng(7); y = np.zeros(H, np.float32)
for r in rng.integers(100, 820, 34): y[r] += rng.uniform(.3, 1)
add(np.repeat(y[:, None], W, 1), (255, 240, 245), 3.5 / 255)
def art(n): return np.asarray(Image.open(SRC + n + '.dds').convert('RGBA')).astype(np.float32) / 255
def put(a, x, y, w, col, k):
    """Suma la textura (alfa x claridad) con su borde izquierdo en x, arriba en y y ancho w (medidas de la captura)."""
    h = w * a.shape[0] / a.shape[1]; m = a[..., 3] * a[..., :3].mean(-1); w2, h2 = int(w * K), int(h * K); m = np.asarray(Image.fromarray(m).resize((w2, h2), Image.LANCZOS)); x0, y0 = int(x * K), int(y * K); F = np.zeros((H, W), np.float32)
    ax, ay = max(-x0, 0), max(-y0, 0); bx, by = min(w2, W - x0), min(h2, H - y0); F[y0 + ay:y0 + by, x0 + ax:x0 + bx] = m[ay:by, ax:bx]; add(np.clip(F, 0, 1), col, k)
put(art('dual_watermark_west'), 0, 455, 548, (255, 120, 126), .55); put(art('dual_watermark_east'), 1452, 455, 548, (120, 200, 225), .55)
def whole(n): a = art(n); return np.concatenate([a[:, ::-1], a], 1)
glow, d = canvas()
for n, cx in (('single_west_watermark_base', 125), ('single_east_watermark_base', 1875)): a = whole(n); put(a, cx - 82, 148, 164, (190, 205, 220), .95); put(whole(n.replace('base', 'border')), cx - 82, 148, 164, (220, 235, 250), .8)
# Separador del medio.
m, d = canvas(); d.rectangle([1000 * K - 1, 227 * K, 1000 * K, 940 * K], fill=255); add(np.asarray(m).astype(np.float32) / 255 * np.clip((940 - np.linspace(0, 1125, H)) / 300, 0, 1)[:, None], (200, 200, 205), .33)
os.makedirs(OUT, exist_ok=True); from plate_tone import guardar; guardar(img, OUT + 'T_FE_Faccion.png')

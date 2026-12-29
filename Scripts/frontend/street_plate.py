"""Fondo de la pagina de armamentos: una calle de Armistice fuera de foco, gris y con bruma (captura LOADOUTS). Uso: street_plate.py <captura.png> <salida.png>
La captura sale del juego: mapa Armistice, "showhud" y "cg_photoCam 18500 7500 250 0 2 55"."""
import sys, numpy as np, cv2
src, out = sys.argv[1:3]
im = cv2.imdecode(np.fromfile(src, np.uint8), cv2.IMREAD_COLOR)[..., ::-1].astype(np.float32) / 255.0
im = cv2.resize(im, (2560, 1440), interpolation=cv2.INTER_CUBIC)[:, ::-1]; H, W = im.shape[:2]          # espejada: el auto queda a la izquierda del operador, como en la captura
lin = np.clip(im, 0, 1) ** 2.2
Y = lin @ np.array([0.2126, 0.7152, 0.0722], np.float32)
# casi sin color, tirando a azul
g = Y[..., None] * np.array([0.90, 1.0, 1.12], np.float32); lin = g + (lin - Y[..., None]) * 0.12
# el cielo se vuelve bruma pareja y la bruma se come el fondo de la calle
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32); u, v = xx / W, yy / H
sky = np.clip((im[..., 2] - im[..., 0]) * 5.0, 0, 1) * np.clip((0.62 - v) * 6, 0, 1); sky = cv2.GaussianBlur(sky, (0, 0), 14)
haze = np.array([0.33, 0.375, 0.43], np.float32)          # (155, 165, 175): lo medido en el claro de la captura
far = np.exp(-((u - 0.60) / 0.30) ** 2) * np.exp(-((v - 0.46) / 0.26) ** 2)
k = np.clip(np.maximum(sky * 0.96, 0.74 * far), 0, 1)[..., None]
lin = lin * 0.62 * (1 - k) + haze * k
# desenfoque de lente: disco, no campana
def disc(a, r): y, x = np.mgrid[-r:r + 1, -r:r + 1]; m = (x * x + y * y <= r * r).astype(np.float32); return cv2.filter2D(a, -1, m / m.sum(), borderType=cv2.BORDER_REPLICATE)
lin = disc(lin, 13); lin = cv2.GaussianBlur(lin, (0, 0), 2.5)
# izquierda y bordes en penumbra: ahi va la lista
lin *= (0.02 + 0.98 * np.clip((u - 0.13) / 0.45, 0, 1) ** 1.5)[..., None]
lin *= (1 - 0.55 * np.clip((v - 0.60) / 0.34, 0, 1) ** 1.3)[..., None]
o = np.clip(lin, 0, 1) ** (1 / 2.2)
from plate_tone import guardar; guardar(o, out)
if len(sys.argv) > 3: cv2.imwrite(sys.argv[3], cv2.resize((o[..., ::-1] * 255).astype(np.uint8), (1280, 720)))          # como se tiene que ver

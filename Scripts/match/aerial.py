"""Foto aérea de un mapa para el plano de la pausa: toma una captura cenital del juego y la deja en Saved/UIStage/match/aerial_<mapa>.png oscura y casi
sin color, como el plano de la pausa de MW19 (medido: luminancia p5 44, p50 56, p95 100; saturación 0,16). Después: Scripts/import_ui_stage.py.
    python Scripts/match/aerial.py <captura.png> <mapa>
La captura (1080 x 1080, norte arriba), con el centro y el lado de FMW19MapInfo::ViewCenter/ViewSize (MW19MatchSetup.cpp):
    showhud; showflag.fog 0; showflag.volumetricfog 0; cg_look 0; cg_photoCam <x> <y> <z> -90 -90 17.68       con z = lado * 5,715
    Armistice  500 250 107700     proto  -2329 376 59540     Shipment  -855 -5000 32004
    King  0 0 51435     Killhouse  -70 -100 53721
En un galpón el techo se corta con el plano cercano de la cámara, sin sombras y con menos exposición:
    r.SetNearClipPlane <z - 580>; showflag.DynamicShadows 0; r.ExposureOffset -2.6 (King) o -0.8 (Killhouse)
"""
import os, sys
import numpy as np
from PIL import Image

src, name = sys.argv[1], sys.argv[2]
im = np.asarray(Image.open(src).convert('RGB').resize((1024, 1024), Image.LANCZOS)).astype(np.float32)
lum = (im * [0.2126, 0.7152, 0.0722]).sum(2)
p1, p5, p50, p95, p99 = np.percentile(lum, (1, 5, 50, 95, 99))
# Curva suave por los puntos medidos; en el medio queda contraste para que se lean los techos y los caminos.
xs, ys = np.array([0., p1, p5, p50, p95, p99, 256.]), np.array([24., 34., 42., 57., 104., 128., 134.])
out = np.interp(lum, xs, ys)
sat = 0.36
col = lum[..., None] + (im - lum[..., None]) * sat
col = col / np.maximum(lum[..., None], 1.) * out[..., None]
col = col * np.array([1.02, 1.0, 0.97])
o = 'Saved/UIStage/match/aerial_%s.png' % name
os.makedirs(os.path.dirname(o), exist_ok=True)
Image.fromarray((np.clip(col, 0., 255.) + 0.5).astype(np.uint8)).convert('RGBA').save(o)
print('ok', o, 'mediana', np.median(col.reshape(-1, 3), 0).round(), 'luz', np.percentile((col * [0.2126, 0.7152, 0.0722]).sum(2), (5, 50, 95)).round())

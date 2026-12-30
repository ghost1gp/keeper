"""Foto de la pantalla de carga de un mapa: toma una captura del juego sin HUD y la deja en Saved/UIStage/match/load_<mapa>.png con un tratamiento suave
(curva, menos saturacion, sombras frias y luces calidas, bordes oscuros). Despues: Scripts/import_ui_stage.py.
    python Scripts/match/loading_pictures.py <captura.png> <mapa>
Como se sacaron las que estan:
    Armistice  showhud; cg_goTo 350 -500 150 -70 0; cg_photoCam yo 200 202 118 132 50 -52; apuntar y disparar
    Shipment   igual, desde cg_goTo 250 -3900 60 50 0     King  2300 -300 60 0 0     Killhouse  300 2600 60 80 0
    proto      showhud; cg_goTo -2900 -300 173 230 0; cg_photoCam yo 200 202 105 145 50 -52; apuntar y disparar
"""
import os, sys
import numpy as np
from PIL import Image

src, name = sys.argv[1], sys.argv[2]
im = np.asarray(Image.open(src).convert('RGB').resize((1920, 1080), Image.LANCZOS)).astype(np.float32) / 255.
lum = (im * [0.2126, 0.7152, 0.0722]).sum(2, keepdims=True)
im = lum + (im - lum) * 0.80
im = im + 0.55 * (im - 0.42) * im * (1. - im) * 2.          # curva en S suave
lum = np.clip((im * [0.2126, 0.7152, 0.0722]).sum(2, keepdims=True), 0., 1.)
im = im * (np.array([0.93, 0.99, 1.07]) * (1. - lum) + np.array([1.05, 1.0, 0.93]) * lum)
y, x = np.mgrid[0:1080, 0:1920]
r = np.hypot((x - 1080.) / 1250., (y - 520.) / 760.)
im = im * (1. - 0.55 * np.clip(r - 0.55, 0., 1.) ** 1.4)[..., None]
out = 'Saved/UIStage/match/load_%s.png' % name
os.makedirs(os.path.dirname(out), exist_ok=True)
Image.fromarray((np.clip(im, 0., 1.) * 255. + 0.5).astype(np.uint8)).convert('RGBA').save(out)
print('ok', out)

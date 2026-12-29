"""Imagen que Windows muestra mientras el juego arranca (Content/Splash/Splash.bmp): la foto de carga de Armistice con el nombre del juego.
    python Scripts/match/splash.py
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
W, H = 960, 480
im = Image.open('Saved/UIStage/match/load_mp_br_tut.png').convert('RGB').resize((W, W * 9 // 16), Image.LANCZOS).crop((0, 30, W, 30 + H))
a = np.asarray(im).astype(np.float32)
x = np.linspace(0., 1., W)[None, :, None]; y = np.linspace(0., 1., H)[:, None, None]
a *= 0.30 + 0.70 * np.clip((x - 0.12) / 0.5, 0., 1.); a *= 1. - 0.55 * np.clip((y - 0.70) / 0.3, 0., 1.)
im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
f = ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf', 74); f.set_variation_by_axes([700, 80])
s = ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf', 17); s.set_variation_by_axes([400, 90])
d.rectangle((52, 196, 56, 286), fill=(222, 176, 70)); d.text((74, 186), 'KEEPER', font=f, fill=(238, 240, 240)); d.text((77, 266), 'CARGANDO', font=s, fill=(170, 178, 180))
im.save('Content/Splash/Splash.bmp'); im.save('Saved/UIStage/match/splash.png'); print('ok')

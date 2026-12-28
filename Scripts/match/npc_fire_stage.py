"""Prepara en Saved/MatchStage/npcfire los disparos ajenos de IW (los que oyen los demas), por distancia.
python Scripts/match/npc_fire_stage.py   (Python del sistema, con numpy y soundfile)
Disparo y mecanica en mono (se ubican en un punto), el aire en estereo cerca y mono lejos. Todos iguales a -20 dB en los primeros 150 ms."""
import glob, os, re, shutil
import numpy as np, soundfile as sf
SND = 'D:/Unreal Assets/Sounds'
OUT = 'D:/Unreal Projects/keeper/Saved/MatchStage/npcfire'
GUNS = {'akilo47': SND + '/weapons/iw8_ak/weap_akilo47_fire_npc', 'mike4': SND + '/weapons/iw8_mike4/weap_mike4_fire_npc', 'mpapa5': SND + '/wpn/sm_mpapa5/weap_mpapa5_fire_npc'}
KIND = {'cls': '', 'mech': '_mech', 'med': '_med', 'far': '_far', 'dist': '_dist'}
# El aire: el subfusil de afuera solo esta en el arbol wpn; de sus variantes, las que tienen nivel de verdad (npcsnd.py).
ATMO = {('ar', 'ext'): (SND + '/weapons/atmo_npc/exterior/ar/weap_ar_fire_npc_atmo_ext_', dict(cls='cls1', med='med1', far='far1', dist='dist1')),
        ('ar', 'int'): (SND + '/weapons/atmo_npc/interior/ar/weap_ar_fire_npc_atmo_int_', dict(cls='cls1', med='med1', far='far1', dist='dist1')),
        ('smg', 'ext'): (SND + '/wpn/atmo_npc/exterior/smg/weap_smg_fire_npc_atmo_ext_', dict(cls='cls1', med='med1', far='far1', dist='dist1')),
        ('smg', 'int'): (SND + '/wpn/atmo_npc/interior/smg/weap_smg_fire_npc_atmo_int_', dict(cls='cls1', med='med1', far='far1', dist='dist1'))}
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)


def put(src, name, mono, top, longest):
    files = sorted(glob.glob(glob.escape(src) + '_[0-9][0-9].wav'))[:top]
    if not files: print('FALTA', src); return 0
    for i, f in enumerate(files, 1):
        x, sr = sf.read(f, always_2d=True)
        if mono: x = x.mean(1, keepdims=True)
        m = x.mean(1); e = np.sqrt((m[:int(.15 * sr)] ** 2).mean()); x = x * (0.1 / max(e, 1e-5))
        # Recorta donde ya no se oye (-46 dB del maximo) y cierra con un fundido.
        env = np.sqrt(np.convolve(m * m, np.ones(960) / 960, 'same')); last = np.where(env > env.max() * 0.005)[0][-1]
        n = min(len(x), last + int(.08 * sr), int(longest * sr)); x = x[:n].copy(); k = min(int(.12 * sr), n // 3)
        x[-k:] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, k)))[:, None]
        p = np.abs(x).max()
        if p > 0.98:  # el golpe se pasa de la escala: curva suave en vez de cortarlo
            t = 0.8; a = np.abs(x); x = np.where(a > t, np.sign(x) * (t + (0.98 - t) * np.tanh((a - t) / (0.98 - t))), x)
        sf.write('%s/%s_%02d.wav' % (OUT, name, i), x, sr, subtype='PCM_16')
    return len(files)


n = sum(put(base + suf, '%s_%s' % (g, k), True, 6, 1.2) for g, base in GUNS.items() for k, suf in KIND.items())
n += sum(put(base + v, 'atmo_%s_%s_%s' % (c, e, k), k != 'cls', 4, 2.2) for (c, e), (base, d) in ATMO.items() for k, v in d.items())
print(n, 'archivos', round(sum(os.path.getsize(f) for f in glob.glob(OUT + '/*.wav')) / 1e6, 1), 'MB')

"""Retratos de los operadores para la pagina de facciones. Dos pasos:
  1) python portraits.py <Saved/Retratos> <Saved/MapImport/fe_ops>   recorta y revela lo que saco el juego con "cg_portrait tomar <clave>" (sin fondo)
  2) este mismo archivo como commandlet: importa T_Oper_*.png a /Game/_main/ui/operators; despues correr operators_setup.py
Los iconos de MWIII son bustos de 160 x 160 sin fondo, con luz suave de frente: se levantan las sombras para acercarse a eso.
"""
import sys, os, glob
KEYS = ('Ghost', 'GhostClasico', 'MilSim', 'Barrage', 'Jabber', 'Thirst', 'Scorch', 'Bale', 'BBQ')
try: import unreal
except ImportError: unreal = None
if unreal is None:
    import numpy as np, cv2
    src, out = sys.argv[1], sys.argv[2]
    for k in KEYS:
        f = os.path.join(src, k.lower() + '.png')
        if not os.path.exists(f): print('falta', k); continue
        a = cv2.imread(f, -1).astype(np.float32) / 255.0; m = a[..., 3:]; c = a[..., :3]          # el color ya viene multiplicado por el alfa (fondo negro)
        c = cv2.resize(c, (320, 320), interpolation=cv2.INTER_AREA); m = cv2.resize(m, (320, 320), interpolation=cv2.INTER_AREA)[..., None]
        c = np.clip(c / np.maximum(m, 1e-3), 0, 1); l = (c * (0.114, 0.587, 0.299)).sum(-1, keepdims=True)
        c = np.clip(c * (np.power(np.maximum(l, 1e-4), 0.66) * 1.02 + 0.018) / np.maximum(l, 1e-4) + 0.014, 0, 1); g = (c * (0.114, 0.587, 0.299)).sum(-1, keepdims=True); c = g + (c - g) * 0.82
        cv2.imwrite(os.path.join(out, 'T_Oper_%s.png' % k), np.round(np.concatenate([c, m], -1) * 255).astype(np.uint8)); print(k, round(float(g[m > 0.5].mean()), 3))
else:
    SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/fe_ops/'; DST = '/Game/_main/ui/operators'
    for k in KEYS:
        n = 'T_Oper_' + k; f = SRC + n + '.png'; disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + DST[6:] + '/' + n + '.uasset'
        if not os.path.exists(f): unreal.log_warning('[RET] falta ' + n); continue
        if os.path.exists(disk): os.chmod(disk, 0o666)
        t = unreal.AssetImportTask(); t.filename = f; t.destination_path = DST; t.destination_name = n; t.automated = True; t.replace_existing = True; t.save = False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); a = unreal.load_asset(DST + '/' + n)
        a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7); a.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI); a.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        a.set_editor_property('never_stream', True); a.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP); a.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        unreal.log_warning('[RET] %s guardado %s' % (n, unreal.EditorAssetLibrary.save_loaded_asset(a, False)))

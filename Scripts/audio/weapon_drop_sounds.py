"""Arma que cae al piso (por superficie), recoger un arma y juntar balas -> /Game/_main/audio/drop. Commandlet con -AllowCommandletAudio.
Un fusil suena con los _ar_ y un subfusil con los _smg_."""
import unreal, os, re
SRC = 'D:/Unreal Assets/Sounds/core/fly'; DST = '/Game/_main/audio/drop'
at = unreal.AssetToolsHelpers.get_asset_tools(); eal = unreal.EditorAssetLibrary
files = [SRC + '/drop/' + f for f in sorted(os.listdir(SRC + '/drop')) if re.match(r'weap_drop_metal_(ar|smg)_\w+\.wav$', f)]
files += [SRC + '/pickup/' + f for f in ['iw8_ammo_pickup.wav', 'iw8_weap_pickup_medium.wav', 'iw8_weap_pickup_large.wav'] + ['iw8_weap_pickup_rattle_0%d.wav' % i for i in range(1, 6)]]
new = [f for f in files if not eal.does_asset_exist(DST + '/' + os.path.basename(f)[:-4])]
T = []
for f in new:
    t = unreal.AssetImportTask(); t.filename = f; t.destination_path = DST; t.automated = True; t.save = True; T.append(t)
if T: at.import_asset_tasks(T)
for f in files:
    n = os.path.basename(f)[:-4]; s = unreal.load_asset(DST + '/' + n)
    unreal.log_warning('[DROP] %s %s' % (n, '%.2f s canales %d' % (s.get_editor_property('duration'), s.get_editor_property('num_channels')) if s else 'NO SE PUDO'))
unreal.log_warning('[DROP] FIN %d archivos, %d nuevos' % (len(files), len(new)))

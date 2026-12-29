"""Sonidos del campo de tiro: blancos de las pruebas de MW19 (trial_target_*) y golpes de metal para el vuelco y los portones -> /Game/_main/audio/campo.
Commandlet con -AllowCommandletAudio. Salen por la submezcla por defecto (SMX_World)."""
import unreal, os
G = 'D:/greyhound/exported_files/modern_warfare_4/sounds/'; DST = '/Game/_main/audio/campo'
at = unreal.AssetToolsHelpers.get_asset_tools(); eal = unreal.EditorAssetLibrary
N = ['level/trials/trial_target_' + n for n in ('flipup_01', 'flipup_02', 'move_loop', 'move_start', 'move_stop')] + ['doors/mp/bash/scrpt_door_metal_bash_01', 'doors/mp/bash/scrpt_door_metal_bash_02', 'doors/mp/heavy_metal/scrpt_door_metal_start_peek_01', 'doors/mp/heavy_metal/scrpt_door_metal_start_peek_02']
for n in N:
    p = DST + '/' + n.split('/')[-1]
    if not os.path.exists(G + n + '.wav'): unreal.log_warning('[FE] FALTA ' + n); continue
    if not eal.does_asset_exist(p):
        t = unreal.AssetImportTask(); t.filename = G + n + '.wav'; t.destination_path = DST; t.automated = True; t.save = True; at.import_asset_tasks([t])
    s = unreal.load_asset(p); s.set_editor_property('looping', n.endswith('loop')); eal.save_loaded_asset(s, False)
    unreal.log_warning('[FE] %s %.2f s canales %d' % (p, s.get_editor_property('duration'), s.get_editor_property('num_channels')))
unreal.log_warning('[FE] FIN')

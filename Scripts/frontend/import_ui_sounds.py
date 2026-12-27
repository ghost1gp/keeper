"""Sonidos del menu de MW19 (iw8_*) a /Game/_main/audio/ui. Commandlet con -AllowCommandletAudio (sin eso el import de .wav se cae)."""
import unreal, os
SRC, DST = 'D:/greyhound/exported_files/modern_warfare_4/sounds/user_interface/main_iw8/', '/Game/_main/audio/ui'
at = unreal.AssetToolsHelpers.get_asset_tools(); eal = unreal.EditorAssetLibrary
N = ['iw8_general_select_v1', 'iw8_general_purchase_confirm_v1', 'iw8_mainmenu_backoutsound_v1', 'iw8_mainmenu_deny_v1'] + ['iw8_general_updownmovement%d_v1' % i for i in range(1, 7)] + ['iw8_mpmenu_tabsmove%d_v1' % i for i in range(1, 7)]
for n in N:
    if eal.does_asset_exist(DST + '/' + n): continue
    t = unreal.AssetImportTask(); t.filename = SRC + n + '.wav'; t.destination_path = DST; t.automated = True; t.save = True; at.import_asset_tasks([t])
    s = unreal.load_asset(DST + '/' + n); unreal.log_warning('[UI] %s %s' % (n, s and '%.2f s' % s.get_editor_property('duration')))
unreal.log_warning('[UI] FIN')

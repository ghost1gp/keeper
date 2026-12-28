"""Sonidos del menu de MW19 (iw8_*) a /Game/_main/audio/ui, todos por SMX_Direct (volumen de la interfaz, sin sordera ni ecualizador del mundo).
Commandlet con -AllowCommandletAudio (sin eso el import de .wav se cae). Saltea lo que ya esta. Quien los usa: MW19MenuInput.cpp."""
import unreal, os
SRC, DST = 'D:/greyhound/exported_files/modern_warfare_4/sounds/user_interface/main_iw8/', '/Game/_main/audio/ui'
at = unreal.AssetToolsHelpers.get_asset_tools(); eal = unreal.EditorAssetLibrary; bus = unreal.load_asset('/Game/_main/audio/mix/SMX_Direct')
N = ['iw8_general_select_v1', 'iw8_general_purchase_confirm_v1', 'iw8_mainmenu_backoutsound_v1', 'iw8_mainmenu_deny_v1', 'iw8_general_updownmovement6_v1_subtle', 'iw8_general_select_alt_v1', 'iw8_mainmenu_adjust_screen_deny_v1',
     'iw8_mainmenu_adjust_screen_b_v1', 'iw8_mainmenu_adjust_a_v1', 'iw8_mainmenu_adjust_other_a_v1'] + ['iw8_general_updownmovement%d_v1' % i for i in range(1, 7)] + ['iw8_mpmenu_tabsmove%d_v1' % i for i in range(1, 7)]
for n in N:
    p = DST + '/' + n
    if not eal.does_asset_exist(p):
        if not os.path.exists(SRC + n + '.wav'): unreal.log_warning('[UI] FALTA ' + n); continue
        t = unreal.AssetImportTask(); t.filename = SRC + n + '.wav'; t.destination_path = DST; t.automated = True; t.save = True; at.import_asset_tasks([t])
    s = unreal.load_asset(p)
    if s and s.get_editor_property('sound_submix_object') != bus:
        s.set_editor_property('enable_base_submix', True); s.set_editor_property('sound_submix_object', bus); eal.save_loaded_asset(s, False)
        unreal.log_warning('[UI] %s %.2f s' % (n, s.get_editor_property('duration')))
for p in eal.list_assets(DST, True, False):
    s = unreal.load_asset(p)
    if isinstance(s, unreal.SoundWave) and s.get_editor_property('sound_submix_object') != bus: unreal.log_warning('[UI] SIN BUS ' + p)
unreal.log_warning('[UI] FIN')

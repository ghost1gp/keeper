"""Importa los sonidos de interfaz de una partida de MW19 (cuenta regresiva, fuera de zona, carteles, final) en /Game/_main/audio/ui/match.
Van por SMX_Direct: ni la sordera de una explosion ni el ecualizador del mundo los tocan. Commandlet, con -AllowCommandletAudio. Saltea lo que ya esta."""
import unreal, os
EAL = unreal.EditorAssetLibrary; AT = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[MATCHUI] ' + ' '.join(str(x) for x in a))
G, U, DST = 'D:/greyhound/exported_files/modern_warfare_4/sounds/user_interface/mp/', 'D:/Unreal Assets/ui/gameplay/mp/', '/Game/_main/audio/ui/match'
SOUNDS = [G + n for n in ('iw8_mp_countdown_matchstart_ingame', 'iw8_mp_countdown_matchstart_ingame_3_1', 'iw8_mp_countdown_matchend_11', 'iw8_mp_countdown_matchend_10_6', 'iw8_mp_countdown_matchend_5_1',
                          'iw8_mp_countdown_outofbounds_v1', 'iw8_outofbounds_popup', 'iw8_matchend_v2', 'iw8_matchfound_v1', 'iw8_scoreboard_popup_extra', 'iw8_killcam_transition_popup_v2', 'mp_ui_splash_notify_01')]
SOUNDS += [U + n for n in ('ui_mp_splash_victory', 'ui_mp_splash_victory_core', 'ui_mp_splash_defeat', 'ui_mp_splash_defeat_core', 'ui_mp_splash_draw', 'ui_mp_splash_draw_core')]
jobs = []
for f in SOUNDS:
    n = os.path.basename(f)
    if not os.path.exists(f + '.wav'): L('FALTA', f); continue
    if EAL.does_asset_exist('%s/%s' % (DST, n)): continue
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f + '.wav', destination_path=DST, destination_name=n, automated=True, save=True, replace_existing=False).items(): t.set_editor_property(k, v)
    jobs.append(t)
if jobs: AT.import_asset_tasks(jobs)
bus = unreal.load_asset('/Game/_main/audio/mix/SMX_Direct'); n = 0
for f in SOUNDS:
    a = unreal.load_asset('%s/%s' % (DST, os.path.basename(f)))
    if not a: L('no entro', f); continue
    if a.get_editor_property('sound_submix_object') != bus:
        a.set_editor_property('enable_base_submix', True); a.set_editor_property('sound_submix_object', bus); EAL.save_loaded_asset(a, False)
    n += 1
L('nuevos', len(jobs), 'en total', n, 'por', bus)

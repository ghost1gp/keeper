"""Pasa a PNG los iconos y texturas de interfaz de IW que usa el juego (partida, equipo, cuerpo a cuerpo) y los deja en Saved/UIStage/<carpeta>.
Con el Python del sistema (Pillow lee los DDS BC7): python Scripts/ui_stage.py     Después: import_ui_stage.py (commandlet).
"""
import os
from PIL import Image

UI, WPN, OUT = 'D:/Unreal Assets/UI Other', 'D:/Unreal Assets/HUD Icon Weapons', 'Saved/UIStage'
STUFF, CARDS = UI + '/Other/Stuff', UI + '/Other/Playercard'
EQUIP = ('frag', 'flash', 'semtex', 'smoke', 'stun', 'throwing_knife', 'stim', 'molotov', 'c4', 'claymore', 'thermite', 'snapshot', 'decoy')
SETS = {
    'match': [UI + '/' + n for n in ('icon_skull_large', 'icon_skull_small', 'icon_obit_headshot', 'icon_faction_west_large', 'icon_faction_east_large', 'icon_faction_west_friendly_large',
                                     'icon_faction_west_enemy_large', 'icon_faction_east_friendly_large', 'icon_faction_east_enemy_large', 'hud_icon_grenade_direction_indicator',
                                     'hud_icon_grenade_throwback', 'hud_grenade_cook_full', 'hud_grenade_cook_qtr', 'hud_grenade_cook_glow', 'hud_icon_weapon_melee', 'hud_icon_death',
                                     'icon_splash_lastalive_skull',
                                     # Partida: mapa, nombres, tabla, carteles.
                                     'icon_minimap_ally', 'icon_minimap_ally_shooting', 'hud_icon_nameplate_chevron', 'hud_icon_nameplate_chevron_enemy', 'hud_icon_death_spawn',
                                     'icon_scoreboard_score', 'icon_scoreboard_kills', 'icon_scoreboard_deaths', 'icon_scoreboard_ping_1', 'icon_scoreboard_ping_2', 'icon_scoreboard_ping_3',
                                     'icon_scoreboard_ping_4', 'icon_scoreboard_ping_5', 'hud_scoreboard_framenodes', 'hud_scoreboard_player_indicator', 'hud_countdown_outer_circle',
                                     'icon_mode_mp_gungame_tdm', 'icon_mode_mp_mosh_bare_bones', 'hud_bkgd_warning', 'hud_icon_warning')]
             + [STUFF + '/' + n for n in ('hud_splash_gamemode_backing', 'victory_middle_square')],
    # Tarjetas de jugador (512 x 128, quietas). La 160 es la de fabrica del jugador; los bots eligen por su nombre.
    'cards': [f'{CARDS}/ui_playercard_{n:03d}' for n in (34, 35, 37, 44, 48, 54, 63, 116, 155, 156, 159, 160, 161, 162, 163, 166, 209, 214, 252, 253, 256, 453, 454, 455, 456, 458)],
    'equipment': [f'{UI}/hud_icon_equipment_{e}' for e in EQUIP] + [f'{UI}/icon_equipment_{e}' for e in EQUIP],
    'hud/weapons': [WPN + '/' + n for n in ('hud_icon_weapon_me_fist', 'hud_icon_weapon_me_knife')],
}
n = 0
for d, files in SETS.items():
    os.makedirs(f'{OUT}/{d}', exist_ok=True)
    for f in files:
        src = next((f + e for e in ('.dds', '.png') if os.path.exists(f + e)), None)
        q = f'{OUT}/{d}/{os.path.basename(f)}.png'
        if not src: print('falta', f); continue
        if not os.path.exists(q): Image.open(src).convert('RGBA').save(q); n += 1
print(n, 'imagenes nuevas en', OUT)

"""Pasa a PNG los iconos y texturas de interfaz de IW que usa el juego (partida, equipo, cuerpo a cuerpo) y los deja en Saved/UIStage/<carpeta>.
Con el Python del sistema (Pillow lee los DDS BC7): python Scripts/ui_stage.py     Después: import_ui_stage.py (commandlet).
"""
import os
from PIL import Image

UI, WPN, OUT = 'D:/Unreal Assets/UI Other', 'D:/Unreal Assets/HUD Icon Weapons', 'Saved/UIStage'
EQUIP = ('frag', 'flash', 'semtex', 'smoke', 'stun', 'throwing_knife', 'stim', 'molotov', 'c4', 'claymore', 'thermite', 'snapshot', 'decoy')
SETS = {
    'match': [UI + '/' + n for n in ('icon_skull_large', 'icon_skull_small', 'icon_obit_headshot', 'icon_faction_west_large', 'icon_faction_east_large', 'icon_faction_west_friendly_large',
                                     'icon_faction_west_enemy_large', 'icon_faction_east_friendly_large', 'icon_faction_east_enemy_large', 'hud_icon_grenade_direction_indicator',
                                     'hud_icon_grenade_throwback', 'hud_grenade_cook_full', 'hud_grenade_cook_qtr', 'hud_grenade_cook_glow', 'hud_icon_weapon_melee', 'hud_icon_death',
                                     'icon_splash_lastalive_skull')],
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

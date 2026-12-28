"""Que se importa para el equipo arrojadizo (letal y táctico) y para los efectos de explosión, humo y marcas de impacto.
Lo usan equip_stage.py (Python del sistema) y equip_import.py / setup_equipment.py / fx_materials.py (editor)."""
M9 = 'D:/Unreal Assets/xanims - 24.08.24 - MWIII SP MP S5R (LATEST)/xanims'
M8 = 'D:/Unreal Assets/xanims_mw19/xanims'
SND = 'D:/Unreal Assets/Sounds'
GH = 'D:/greyhound/exported_files/modern_warfare_4/sounds'
VFX = 'D:/Unreal Assets/VFX'
STAGE = 'D:/Unreal Projects/keeper/Saved/EquipStage'
ARMS = '/Game/_main/placeholder/anim/wp/equip'            # clips de los brazos (crudos)
ITEM = '/Game/_main/placeholder/anim/wp/equip/item'       # los mismos clips en el esqueleto de cada objeto: anilla, espoleta, cuchara
TP = '/Game/_main/placeholder/anim/tp'
AUDIO = '/Game/_main/audio/equipment'
TEX = '/Game/_main/fx/tex'
MESH = '/Game/_main/placeholder/weapon/equip'

# objeto -> modelo de manos, modelo del mundo, prefijo de sus clips, clips (con dos manos el arma se guarda; con una es un gesto de la izquierda)
H2, H1 = 'vm_offhand_2h_', 'vm_offhand_1h_grenade_'
ITEMS = {
    'frag':       dict(two=1, vm='offhand_2h_vm_grenade_frag_v0', proj='projectile_grenade_frag_v0', pre=H2 + 'grenade_frag_', clips=['hold_fire', 'idle', 'idle_active', 'fire', 'pickup']),
    'semtex':     dict(two=1, vm='offhand_2h_vm_grenade_semtex_v0', proj='projectile_grenade_semtex_v0_mp', pre=H2 + 'grenade_semtex_', clips=['hold_fire', 'idle', 'idle_active', 'cancel', 'fire']),
    'knife':      dict(two=1, vm='offhand_2h_vm_throwing_knife_v0', proj='projectile_throwing_knife_v0_mp', pre=H2 + 'throw_knife_', clips=['hold_fire', 'idle', 'idle_active', 'cancel', 'fire']),
    'flash':      dict(two=0, vm='offhand_1h_vm_grenade_flash_v0', proj='projectile_grenade_flash_v0_mp', pre=H1 + 'flash_', clips=['in', 'loop', 'out_toss', 'out_cancel']),
    'concussion': dict(two=0, vm='offhand_1h_vm_grenade_concussion_v0', proj='projectile_grenade_concussion_v0_mp', pre=H1 + 'concussion_', clips=['in', 'loop', 'out_toss', 'out_cancel']),
    'smoke':      dict(two=0, vm='offhand_1h_vm_grenade_smoke_v0', proj='projectile_grenade_smoke_v0_mp', pre=H1 + 'smoke_', clips=['in', 'loop', 'out_toss', 'out_cancel']),
}
# Cuerpo de tercera persona: (origen, clips). De MW19 lo que MWIII no trae (cuerpo a tierra).
ST = ('stand', 'crouch')
TPC = {M9: ['iw9_mp_%s_%s_eq_offhand' % (s, a) for s in ST for a in ('prepare', 'throw')] + ['iw9_mp_%s_%s_eq_mike67' % (s, a) for s in ST for a in ('prepare', 'throw')]
           + ['iw9_mp_prone_prepare_eq_mike67'] + ['iw9_mp_%s_%s_throwstar' % (s, a) for s in ST + ('prone',) for a in ('prepare', 'throw')],
       M8: ['sdr_mp_prone_prepare_eq_offhand', 'sdr_mp_prone_throw_eq_offhand', 'sdr_mp_prone_throw_eq_mike67']}
# Muertes por explosion: el numero es hacia donde sale el cuerpo (8 = adelante); en las de corriendo, de donde vino el estallido.
TPC[M8] += ['sdr_com_exposed_%s_death_explode_%d_%02d' % (s, d, v) for s, dirs in (('stand', (2, 4, 6, 8)), ('crouch', (8,)), ('prone', (2, 4, 6, 8))) for d in dirs for v in (1, 2)]
TPC[M8] += ['sdr_mp_death_inair_explosion_%d' % d for d in (2, 4, 6, 8)] + ['sdr_mp_strafe_jog_8_death%02d_explode_%d' % (v, d) for v, dirs in ((1, (2, 4, 6, 8)), (2, (2, 4, 6)), (3, (4,))) for d in dirs]

# Sonidos: (carpeta, expresión con el número en el grupo 1 si es una serie, nombre del grupo). Las series se renumeran 01, 02... y se cortan en `tope`.
G, P = SND + '/weapons/grenade', GH + '/physics'
SOUNDS = [(GH + '/explosions/frag', r'frag_expl_%s_(\d+)' % k, 'frag_expl_' + k, 8) for k in ('body', 'body_mtl', 'body_sand', 'crack', 'lfe', 'env_ext', 'env_int', 'dist', 'med_dist', 'far_dist', 'swt', 'trans')]
SOUNDS += [(GH + '/explosions/frag', r'expl_debris_%s_(\d+)' % k, 'expl_debris_' + k, 6) for k in ('concrete', 'dirt', 'mtl', 'wood', 'glass', 'sand', 'water')]
SOUNDS += [(GH + '/explosions/flash', r'flash_expl_(\d+)', 'flash_expl_body', 4), (GH + '/explosions/flash', r'flash_expl_trans_(\d+)', 'flash_expl_trans', 4), (GH + '/explosions/flash', r'flash_expl_lfe', 'flash_expl_lfe', 1),
           (G + '/flash', r'flash_expl_dist_(\d+)', 'flash_expl_dist', 5), (G + '/flash', r'flash_expl_env_int_(\d+)', 'flash_expl_env_int', 4), (G, r'weap_flashbang_tone', 'weap_flashbang_tone', 1)]
SOUNDS += [(GH + '/explosions/concussion', r'concussion_expl_%s_(\d+)' % k, 'concussion_expl_' + k, 5) for k in ('body', 'trans', 'dist', 'lfe')]
SOUNDS += [(G + '/smoke', r'smoke_expl_%s_(\d+)' % k, 'smoke_expl_' + k, 6) for k in ('body', 'smoke_pop', 'tone', 'trans', 'dist', 'env_ext', 'env_int')]
SOUNDS += [(G + '/smoke', n, n, 1) for n in ('smoke_expl_lfe', 'smoke_grenade_smoke_lp', 'smoke_grenade_smoke_tail', 'grenade_pin_smoke', 'grenade_pin_smoke_cloth')] + [(G + '/smoke', r'grenade_smoke_fire_(\d+)', 'grenade_smoke_fire', 2)]
SOUNDS += [(G + '/frag', r'grenade_pin_frag_(\d+)', 'grenade_pin_frag', 2)] + [(G + '/frag', n, n, 1) for n in ('grenade_pin_frag_cloth', 'grenade_frag_throw')]
SOUNDS += [(G + '/semtex', n, n, 1) for n in ('grenade_pin_semtex', 'grenade_pin_semtex_cloth', 'grenade_pin_semtex_fire')] + [(SND + '/weapons/semtex', 'weap_semtex_beep_2sec', 'weap_semtex_beep_2sec', 1)]
SOUNDS += [(G + '/flash', n, n, 1) for n in ('grenade_pin_flash', 'grenade_pin_flash_cloth')] + [(G + '/flash', r'grenade_pin_flash_fire_(\d+)', 'grenade_pin_flash_fire', 2)]
SOUNDS += [(G + '/concussion', n, n, 1) for n in ('grenade_pin_concussion', 'grenade_pin_concussion_cloth')] + [(G + '/concussion', r'grenade_pin_concussion_throw_(\d+)', 'grenade_pin_concussion_throw', 2)]
K9 = SND + '/wpn/melee/throwing_knife'
SOUNDS += [(K9, r'iw9_weap_throwing_knife_%s_(\d+)' % k, 'iw9_weap_throwing_knife_' + k, 3) for k in ('pullout_blade', 'pullout_cloth', 'throw_blade', 'throw_cloth')] + [(K9, r'weap_throwing_knife_travel_lp_(\d+)', 'weap_throwing_knife_travel_lp', 1)]
SOUNDS += [(P, r'phys_knife_%s_(\d+)' % k, 'phys_knife_' + k, 5) for k in ('rock', 'dirt', 'wood', 'metal', 'metal_thin', 'glass', 'carpet')] + [(P, r'phys_knife_bounce_%s_(\d+)' % k, 'phys_knife_bounce_' + k, 4) for k in ('concrete', 'dirt', 'wood', 'metal_thin', 'glass', 'carpet')]
SOUNDS += [(P, 'phy_knife_flesh1', 'phy_knife_flesh', 1), (GH + '/misc', 'pu_throwing_knife1', 'pu_throwing_knife', 1), (GH + '/foley/pickup', 'iw8_gren_pickup_frag', 'iw8_gren_pickup_frag', 1)]
# Rebotes: superficie del juego -> cómo la llama IW en cada juego de sonidos (la de fragmentación y la de aturdir, que usan todas las tácticas)
LEVELS = (('hard', ('hard',)), ('med', ('med',)), ('soft', ('soft', 'small')))
FRAG = dict(concrete='concrete', dirt='dirt', grass='grass', gravel='gravel', metal='metal', wood='wood', mud='mud', metal_car='metal_car', carpet='carpet')
FLASH = dict(concrete='concrete', dirt='dirt', grass='grass', metal='metal_thick', metal_car='metal_car', wood='wood', glass='glass', carpet='carpet')
for kind, surfs in (('frag', FRAG), ('flash', FLASH)):
    for s, iw in surfs.items():
        for lv, alts in LEVELS:
            SOUNDS.append((P + '/grenade/%s/ext' % kind, r'phy_%s_bounce_%s_(?:%s)_(\d+)_ext' % (kind, iw, '|'.join(alts)), 'bounce_%s_%s_%s' % (kind, s, lv), 4))
SOUNDS += [(P + '/grenade/frag/ext', r'phy_frag_bounce_glass_(\d+)_ext', 'bounce_frag_glass_med', 3)] + [(P + '/grenade/frag/int', r'phy_frag_bounce_carpet_%s_(\d+)_int' % lv, 'bounce_frag_carpet_' + lv, 4) for lv in ('hard', 'soft')]
SOUNDS += [(P + '/grenade/frag/ext', r'phy_frag_rattle_%s_(\d+)_ext' % iw, 'rattle_' + s, 4) for s, iw in dict(concrete='concrete', dirt='dirt', grass='grass', gravel='gravel', metal='metalthick', metal_car='metalcar', wood='wood', mud='mud').items()]
SOUNDS += [(P + '/grenade/frag/int', r'phy_frag_rattle_carpet_(\d+)_int', 'rattle_carpet', 4)]
LOOPS = ('smoke_grenade_smoke_lp', 'weap_throwing_knife_travel_lp_01', 'weap_flashbang_tone')

# Hojas de efectos: nombre -> (tipo, archivos de IW, lado máximo). Tipos: ct = color + transmitancia por separado (alfa directa en el PNG),
# t = solo transmitancia (blanco = nada), e = luz sumada, cm = color + máscara, n = normal NOG, m = solo máscara.
SHEETS = {
    'T_fx_fireball': ('ct', ('vfx_pyro_fireball_expl_anim_7_c', 'vfx_pyro_fireball_expl_anim_7_a'), 2048),
    'T_fx_fireball_e': ('e', ('vfx_pyro_fireball_expl_anim_7_e',), 2048),
    'T_fx_flack': ('ct', ('vfx_vol_smoke_expl_flack_anim_1_c', 'vfx_vol_smoke_expl_flack_anim_1_t'), 2048),
    'T_fx_dust_ball': ('ct', ('vfx_vol_dust_ball_anim_1_c', 'vfx_vol_dust_ball_anim_1_t'), 2048),
    'T_fx_soft_billow': ('ct', ('vfx_vol_smoke_soft_billow_loop_1_c', 'vfx_vol_smoke_soft_billow_loop_1_t'), 2048),
    'T_fx_billow': ('ct', ('vfx_iw8_billow_smk_c', 'vfx_iw8_billow_smk_t'), 2048),
    'T_fx_radial': ('t', ('vfx_vol_dust_radial_blast_1_c',), 2048),
    'T_fx_tendril': ('t', ('vfx_vol_tendril_thin_explosion_med_anim_2_c',), 2048),
    'T_fx_wispy': ('t', ('vfx_vol_smoke_wispy_explosion_lrg_anim_1_c',), 2048),
    'T_fx_bright': ('e', ('vfx_pyro_fireball_expl_bright_anim_1_c',), 1024),
    'T_fx_flash': ('e', ('vfx_flash_expl_sheet_1_e',), 512),
    'T_fx_spark_burst': ('e', ('vfx_pyro_spark_burst_sheet_1_e',), 1024),
    'T_fx_spark_long': ('e', ('vfx_pyro_spark_shapes_long_sheet_1_c',), 256),
}
for k, f in dict(rocks='vfx_debris_rocks_sheet_4', dirt='vfx_debris_dirt_chunks_1', concrete='vfx_debris_concrete_1', plaster='vfx_debris_plaster_chunks_sml_sheet_1', wood='vfx_debris_wood_splinters_sheet_1', metal='vfx_debris_metal_shrapnel_sheet_1').items():
    SHEETS['T_fx_debris_' + k] = ('cm', ((f + '_c&defaultspec', f + '_c&vfx_gray_c'), f + '_c'), 512)
# Marcas en paredes y pisos (calcomanías)
DECALS = dict(scorch=['vfx_decal_surface_scorch_%d' % i for i in (2, 3, 4)], concrete=['vfx_decal_imp_concrete_%d' % i for i in (1, 2, 3, 4)], metal_pen=['vfx_decal_imp_metal_pen_%d' % i for i in (1, 2, 3)],
              metal=['vfx_decal_imp_metal_nonpen_%d' % i for i in (1, 2, 3)], wood=['vfx_decal_imp_woodhrd_m%02d' % i for i in (1, 2, 3)], plaster=['vfx_decal_imp_drywall_m%02d' % i for i in (1, 2, 3)],
              glass=['vfx_decal_imp_glass_nopen_c_%02d' % i for i in (1, 2, 3)], dirt=['vfx_decal_imp_dirt_%d' % i for i in (1, 2, 3)])
for k, names in DECALS.items():
    for i, f in enumerate(names, 1):
        if k == 'scorch': SHEETS['T_decal_scorch_%d' % i] = ('m', (f + '_c',), 1024)
        else:
            c = f if k == 'glass' else f + '_c'
            SHEETS['T_decal_%s_%d' % (k, i)] = ('cm', ((c + '&defaultspec', c + '&gray', c + '&black'), c), 512)
            SHEETS['T_decal_%s_%d_n' % (k, i)] = ('n', ((f.replace('_c_', '_n_') if k == 'glass' else f + '_n', 'vfx_decal_imp_metal_pen_1_n'),), 512)  # el 2 y el 3 no traen normal propia

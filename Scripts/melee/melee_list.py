"""Que se importa para el cuerpo a cuerpo (culatazo, puños y cuchillo). Lo usan melee_stage.py (Python del sistema) y melee_import.py (editor)."""
M9 = 'D:/Unreal Assets/xanims - 24.08.24 - MWIII SP MP S5R (LATEST)/xanims'
M8 = 'D:/Unreal Assets/xanims_mw19/xanims'
SND = 'D:/Unreal Assets/Sounds'
STAGE = 'D:/Unreal Projects/keeper/Saved/MeleeStage'
WP = '/Game/_main/placeholder/anim/wp/'
TP = '/Game/_main/placeholder/anim/tp'
AUDIO = '/Game/_main/audio/melee'

hits = lambda p, n, k: ['%s_%s_%02d' % (p, k, i) for i in range(1, n + 1)]
def moves(p):
    """Todo el juego de locomocion de un arma sin mira ni recarga."""
    g = ['walk', 'jog', 'sprint', 'super_sprint']
    return ['%s_%s' % (p, s) for s in ['idle', 'idle_active', 'raise', 'raise_first', 'drop', 'inspect', 'prone_crawl_in', 'prone_crawl_f', 'prone_crawl_l', 'prone_crawl_r']
            + [x + '_loop' for x in g] + [x + '_offset_additive' for x in g] + ['%s_to_%s' % (a, b) for a in g for b in g if a != b]]

F, K = 'vm_fists', 'vm_p33_me_tac_knife'
# carpeta en wp/ -> (origen, clips). El culatazo sale del juego con la MISMA pose de reposo que ya usa cada arma: M4 = MWIII, MP5 = MW19,
# Kastov = AK-47 de MW19 (la de MWIII solo lo trae con lanzagranadas; melee_stage.py le acomoda la mano izquierda).
ARMS = {
    'mike4': (M9, hits('vm_p01_ar_mike4_melee', 3, 'hit') + hits('vm_p01_ar_mike4_melee', 2, 'miss') + hits('vm_p01_ar_mike4_melee', 1, 'fatal')),
    'mpapa5': (M8, hits('vm_sm_mpapa5_gun_butt', 3, 'hit') + hits('vm_sm_mpapa5_gun_butt', 3, 'miss') + hits('vm_sm_mpapa5_gun_butt', 2, 'fatal')),
    'kastov762': (M8, hits('vm_ar_akilo47_gun_butt', 3, 'hit') + hits('vm_ar_akilo47_gun_butt', 3, 'miss') + hits('vm_ar_akilo47_gun_butt', 2, 'fatal')),
    'fists': (M9, moves(F) + [F + '_raise_quick', F + '_drop_quick'] + hits(F + '_melee', 8, 'hit') + hits(F + '_melee', 8, 'miss') + hits(F + '_melee', 2, 'fatal')),
    'knife': (M9, moves(K) + hits(K, 3, 'swipe') + hits(K, 2, 'stab')),
}
# Cuerpo de tercera persona.
TPC = {M8: ['mp_stand_gun_butt_hit_%02d_%s' % (i, w) for w in ('ar_akilo47', 'ar_mike4', 'sm_mpapa5') for i in (1, 2, 3)]
           + ['mp_crouch_gun_butt_hit_%02d_%s' % (i, w) for w in ('ar_mike4', 'sm_mpapa5') for i in (1, 2, 3)]
           + ['mp_prone_gun_butt_hit_%02d_%s' % (i, w) for w in ('ar_akilo47', 'ar_mike4', 'sm_mpapa5') for i in (1, 2, 3)],
       M9: ['iw9_mp_melee_me_fists_%02d' % i for i in range(8)] + ['iw9_mp_melee_crouch_me_fists_%02d' % i for i in range(8)]
           + ['iw9_mp_melee_%sme_knife_%02d' % (s, i) for s in ('', 'crouch_', 'prone_') for i in range(4)]
           + ['iw9_mp_raise_me_knife', 'iw9_mp_lower_me_knife', 'iw9_mp_me_fists_raise_stand', 'iw9_mp_me_fists_drop_stand']}

# Sonidos (carpeta, expresion). MW19 (weapons/melee); de MWII/III (wpn/melee) lo que MW19 no tiene.
W8, W9 = SND + '/weapons/melee', SND + '/wpn/melee'
SOUNDS = [
    (W8 + '/attack/plr', r'melee_attack_gun_(med|lrg)_plr_\d+'), (W8 + '/attack/npc', r'melee_attack_gun_(med|lrg)_npc_\d+'),
    (W8 + '/character/plr', r'melee_character_gun_((med|lrg)_(polymer|steel)|fatal_blunt)_plr_\d+'), (W8 + '/character/npc', r'melee_character_gun_(med|lrg)_(polymer|steel)_npc_\d+'),
    (W8 + '/world/plr', r'melee_world_gun_(med|lrg)_(polymer|steel)_(cement|metal|soft|wood)_plr_\d+'), (W8 + '/world/npc', r'melee_world_gun_(med|lrg)_(polymer|steel)_(cement|metal|soft|wood)_npc_\d+'),
    (W8 + '/fist/attack/plr', r'melee_attack_fist_plr_\d+'), (W8 + '/fist/attack/npc', r'melee_attack_fist_npc_\d+'), (W8 + '/fist/character/plr', r'melee_character_fist_plr_\d+'),
    (W8 + '/fist/character/npc', r'melee_character_fist_npc_\d+'), (W8 + '/fist/world/plr', r'melee_world_fist_\w+_plr_\d+'), (W8 + '/fist/world/npc', r'melee_world_fist_\w+_npc_\d+'),
    (W8 + '/knife/attack/plr', r'melee_attack_knife_plr_\d+'), (W8 + '/knife/attack/npc', r'melee_attack_knife_npc_\d+'), (W8 + '/knife/character/plr', r'melee_character_(knife_|knife_fatal_|piercing_fatal_)plr_\d+'),
    (W8 + '/knife/character/npc', r'melee_character_knife_npc_\d+'), (W8 + '/knife/world/plr', r'melee_world_knife_\w+_plr_\d+'), (W8 + '/knife/world/npc', r'melee_world_knife_\w+_npc_\d+'),
    (W9 + '/fist/attack/plr', r'iw9_melee_fists_raise'), (W9 + '/fist/character/plr', r'iw9_me_fists_inspect_\d+'),
    (W9 + '/knife', r'iw9_knife_(pullout|raise)_01|iw9_weap_knife_inspect_\w+'),
]

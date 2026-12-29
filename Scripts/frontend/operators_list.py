"""Operadores que se importan de los modelos de IW: clave corta, carpeta de origen, cuerpo, cabeza y brazos de primera persona."""
ASSETS = 'D:/Unreal Assets'; STAGE = 'D:/Unreal Projects/keeper/Saved/MapImport/agents'
OPERATORS = {
 'scorch':  ('Scorch 23_1 TBA', 'body_c_jup_mp_hotel_23', 'head_c_jup_mp_hotel_23', 'vm_c_jup_mp_hotel_23'),
 'thirst':  ('Thirst 2_1 Rasp', 'body_c_jup_mp_foxtrot', 'head_c_jup_mp_foxtrot', 'vm_c_jup_mp_foxtrot'),
 'specgru': ('SPECGURU 1_1 Standard', 'body_mp_milsim_west_iw9_1_1', 'head_mp_milsim_west_iw9_1_1', 'mp_vm_arms_milsim_west_iw9_1_1'),
 'barrage': ('SPECGURU 6_1 Barrage', 'body_mp_milsim_shadow_company_iw9_1', 'head_mp_milsim_shadow_company_iw9_1', 'mp_vm_arms_shadow_company_iw9_1'),
 'bale':    ('Bale 2_3 Agent Orange 4K LOD', 'body_mp_eastern_bale_2_3_lod1', 'head_mp_eastern_bale_2_3', 'mp_eastern_vm_arms_bale_2_3'),
 'ghostc':  ('Ghost Classic 1_1 Classic Ghost 4K LOD/Ghost Classic 1_1 Classic Ghost 4K LOD', 'body_mp_western_ghost_classic_1_1_lod1', 'head_mp_western_ghost_classic_1_2', 'western_vm_arms_ghost_classic_1_1'),
 'bbq':     ('BBQ 1_15 TBA', None, None, 'vm_c_jup_mp_alpha_15'),          # el cuerpo y la cabeza ya estaban (red_dummy, los del campo de tiro)
}
PARTS = ('body', 'head', 'vm')
# los brazos comparten el esqueleto de los del maniqui (MWIII): estos huesos cuelgan de j_spine4
ARMS_PARENT = {n: 'j_spine4' for n in ('j_clavicle_le', 'j_clavicle_ri', 'j_neck', 'tag_carry_attach')}

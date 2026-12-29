"""Arma /Game/Maps/frontend/L_Frontend: inicio (escuadra), operadores (estudio negro), armeria y campo de tiro.
Commandlet; se puede volver a correr (rehace el nivel entero). Antes: fe_materials.py y la fase meshes de ue_import_map.py.
Las etiquetas FE.* las usa AMW19Frontend (Source/keeper/Private/MW19Frontend.cpp).
"""
import unreal, json, os, math
V, R, LC = unreal.Vector, unreal.Rotator, unreal.LinearColor
eal = unreal.EditorAssetLibrary; M = unreal.MaterialEditingLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
LEVEL = '/Game/Maps/frontend/L_Frontend'; F10 = '/Game/Maps/mp_frontend10'; FE = '/Game/Maps/frontend'
L = lambda *a: unreal.log_warning('[FE] ' + ' '.join(str(x) for x in a))
def rot(yaw=0.0, pitch=0.0, roll=0.0): return R(roll=roll, pitch=pitch, yaw=yaw)
def look(a, b): return unreal.MathLibrary.find_look_at_rotation(V(*a), V(*b))
def fullpath(p): return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p[len('/Game/'):]
for ext in ('.umap', '.uasset'):
    if os.path.exists(fullpath(LEVEL) + ext): os.chmod(fullpath(LEVEL) + ext, 0o666)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if eal.does_asset_exist(LEVEL): eal.delete_asset(LEVEL)
les.new_level(LEVEL, False); W = unreal.EditorLevelLibrary.get_editor_world()
AG = '/Game/_main/placeholder/agents/'; AN = '/Game/_main/placeholder/anim/frontend/'; CUBE = unreal.load_asset('/Engine/BasicShapes/Cube'); PLANE = unreal.load_asset('/Engine/BasicShapes/Plane')

# ---------------------------------------------------------------- ayudas
def inst(name, parent, sc={}, ve={}, tx={}, sw={}):
    p = FE + '/Materials/' + name
    if os.path.exists(fullpath(p) + '.uasset'): os.chmod(fullpath(p) + '.uasset', 0o666)
    mi = unreal.load_asset(p) if eal.does_asset_exist(p) else at.create_asset(name, FE + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, unreal.load_asset(FE + '/Materials/' + parent))
    for k, v in sc.items(): M.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in ve.items(): M.set_material_instance_vector_parameter_value(mi, k, LC(v[0], v[1], v[2], 1))
    for k, v in tx.items(): M.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(F10 + '/Textures/' + v))
    for k, v in sw.items(): M.set_material_instance_static_switch_parameter_value(mi, k, v)
    M.update_material_instance(mi); eal.save_loaded_asset(mi, False); return mi
def tri(n): return dict(Color=n + '_c', Normal=n + '_n', Gloss=n + '_g')
def smesh(path, loc, r=None, scale=(1, 1, 1), folder='', mat=None, col=True, label=None, shadow=True):
    m = unreal.load_asset(path) if isinstance(path, str) else path
    if not m: L('falta', path); return None
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, V(*loc), r or rot()); c = a.static_mesh_component; c.set_mobility(unreal.ComponentMobility.STATIC); c.set_static_mesh(m); a.set_actor_scale3d(V(*scale))
    if mat:          # la ranura de la tela, no la de las correas
        ns = [str(x.material_slot_name) for x in m.get_editor_property('static_materials')]; c.set_material(next((q for q, x in enumerate(ns) if 'netting' in x or 'construction_green' in x), 0), mat)
        for q, x in enumerate(ns):
            if 'strap' in x: c.set_material(q, CORREA)
    if not col: c.set_collision_profile_name('NoCollision')
    if not shadow: c.set_cast_shadow(False)
    a.set_actor_label(label or m.get_name()); a.set_folder_path(folder); return a
def box(lo, hi, mat, folder, label, col=True):
    s = [(b - a) / 100.0 for a, b in zip(lo, hi)]; return smesh(CUBE, [(a + b) / 2.0 for a, b in zip(lo, hi)], None, s, folder, mat, col, label)
def rect(loc, to, inten, w, h, col=(1, 1, 1), folder='', label='Luz', radius=2500.0, barn=0.0, ind=1.0, vol=0.0, shadow=True):
    a = eas.spawn_actor_from_class(unreal.RectLight, V(*loc), look(loc, to)); c = a.get_component_by_class(unreal.RectLightComponent)
    for k, v in dict(mobility=unreal.ComponentMobility.MOVABLE, intensity_units=unreal.LightUnits.CANDELAS, intensity=inten, source_width=w, source_height=h, attenuation_radius=radius, barn_door_length=barn, barn_door_angle=60.0,
                     indirect_lighting_intensity=ind, volumetric_scattering_intensity=vol, cast_shadows=shadow).items(): c.set_editor_property(k, v)
    c.set_light_color(LC(*col, 1)); a.set_actor_label(label); a.set_folder_path(folder); return a
def spot(loc, to, inten, inner, outer, col=(1, 1, 1), folder='', label='Foco', radius=2500.0, vol=1.0, src=4.0):
    a = eas.spawn_actor_from_class(unreal.SpotLight, V(*loc), look(loc, to)); c = a.get_component_by_class(unreal.SpotLightComponent)
    for k, v in dict(mobility=unreal.ComponentMobility.MOVABLE, intensity_units=unreal.LightUnits.CANDELAS, intensity=inten, inner_cone_angle=inner, outer_cone_angle=outer, attenuation_radius=radius, volumetric_scattering_intensity=vol, source_radius=src).items(): c.set_editor_property(k, v)
    c.set_light_color(LC(*col, 1)); a.set_actor_label(label); a.set_folder_path(folder); return a
def camera(tag, loc, to, fov, folder):
    a = eas.spawn_actor_from_class(unreal.CameraActor, V(*loc), look(loc, to)); c = a.camera_component; c.set_editor_property('field_of_view', fov); c.set_editor_property('constrain_aspect_ratio', False)
    a.set_editor_property('tags', [tag]); a.set_actor_label(tag); a.set_folder_path(folder); return a
def ppv(center, ext, ev, folder, label, **kw):
    """Exposicion manual y gradacion por zona. El tono sale de los mismos numeros que cg_look 1 (Docs/LOOK.md)."""
    a = eas.spawn_actor_from_class(unreal.PostProcessVolume, V(*center)); a.set_actor_scale3d(V(*[e / 100.0 for e in ext])); a.set_editor_property('blend_radius', 0.0); a.set_editor_property('priority', 2.0); s = a.settings
    d = dict(auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL, auto_exposure_bias=ev, auto_exposure_apply_physical_camera_exposure=False, film_slope=0.98, film_toe=0.55, film_shoulder=0.2, vignette_intensity=0.55, bloom_intensity=0.45,
             motion_blur_amount=0.0, film_grain_intensity=0.12, color_saturation=unreal.Vector4(1, 1, 1, 0.9), color_contrast=unreal.Vector4(1, 1, 1, 1.02), local_exposure_highlight_contrast_scale=1.0, local_exposure_shadow_contrast_scale=1.0,
             reflection_method=unreal.ReflectionMethod.LUMEN, dynamic_global_illumination_method=unreal.DynamicGlobalIlluminationMethod.LUMEN)
    d.update(kw)
    for k, v in d.items():
        s.set_editor_property('override_' + k, True); s.set_editor_property(k, v)
    a.set_editor_property('settings', s); a.set_actor_label(label); a.set_folder_path(folder); return a
def dof(dist, fstop): return dict(depth_of_field_focal_distance=float(dist), depth_of_field_fstop=float(fstop), depth_of_field_sensor_width=36.0)
def operator(who, clip, loc, yaw, weapon, folder, start=0.0, name='', faction='', order=0, tags=(), socket='j_gun'):
    a = eas.spawn_actor_from_class(unreal.MW19DisplayOperator, V(*loc), rot(yaw)); d = unreal.load_asset('/Game/_main/operators/DA_Oper_' + who)          # operators_setup.py
    b, h = d.get_editor_property('body'), d.get_editor_property('head')
    for k, v in dict(body_mesh=b, head_mesh=h, clip=unreal.load_asset(AN + clip), start_time=start, weapon=unreal.load_asset('/Game/_main/DA_Weapon_' + weapon) if weapon else None, display_name=name, faction=faction, order=order, weapon_socket=socket, tags=list(tags)).items(): a.set_editor_property(k, v)
    a.set_actor_label('Op_' + who + '_' + clip[-12:]); a.set_folder_path(folder); return a

# ---------------------------------------------------------------- materiales propios del nivel
piso = inst('MI_FE_PisoPulido', 'M_FE', {'Tiling': 6.0, 'Gloss Scale': 1.45, 'Normal Strength': 0.6}, {'Tint': (0.085, 0.085, 0.09)}, tri('concrete_polished_01'))
negro = inst('MI_FE_Negro', 'M_FE', {'Specular': 0.0, 'Normal Strength': 0.0, 'Roughness Scale': 5.0}, {'Tint': (0.0, 0.0, 0.0)}, tri('concrete_polished_01'))
galeria = inst('MI_FE_PisoGaleria', 'M_FE', {'Tiling': 1.0, 'Gloss Scale': 1.15}, {'Tint': (0.34, 0.34, 0.35)}, tri('concrete_floor_polished_02'))
muro = inst('MI_FE_Muro', 'M_FE', {'Tiling': 1.0}, {'Tint': (0.42, 0.42, 0.43)}, tri('concrete_polished_01'))
techo = inst('MI_FE_Techo', 'M_FE', {'Tiling': 1.0, 'Gloss Scale': 0.6}, {'Tint': (0.10, 0.10, 0.105)}, tri('concrete_polished_01'))
metal = inst('MI_FE_MetalPintado', 'M_FE', {'Tiling': 1.0, 'Gloss Scale': 1.1}, {'Tint': (0.06, 0.062, 0.065)}, tri('concrete_polished_01'))
linea = inst('MI_FE_Linea', 'M_FE', {'Tiling': 0.5}, {'Tint': (0.75, 0.52, 0.09)}, tri('concrete_polished_01'))
def glow(name, col, k):
    return inst(name, 'M_FE_Card', {'Brillo': k}, {'Tint': col}, {'Color': 'drywall_wallpaper_02_c'}, {'UseReveal': False})
tubo = glow('MI_FE_Tubo', (1.0, 0.96, 0.88), 9.0)

# ---------------------------------------------------------------- 0. GALPON: la nave de King (mp_m_king de MW19), la mitad de X > 1850. Ahi viven Inicio y Operadores
Z = 'Galpon'; KX, KY, KZ = -20000.0, 0.0, -20.0          # el piso de King esta en z = 20
K = lambda x, y, z=0.0: (x + KX, y + KY, z)               # z desde el piso
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/'
KM = '/Game/Maps/mp_m_king/Meshes/'; HM = '/Game/Maps/mp_killhouse/Meshes/'; SM = '/Game/Maps/mp_shipment/Meshes/'; PM = FE + '/Meshes/'
kman = json.load(open(SAVED + 'mp_m_king/manifest.json')); nk = 0
def tinte(name, tex, tint, gloss=0.8):      # utileria con el color de MW19 aproximado: el tinte es constante del material y el exportador no lo trae
    mi = inst(name, 'M_FE', {'Normal Strength': 0.0, 'Gloss Scale': gloss}, {'Tint': tint}); M.set_material_instance_texture_parameter_value(mi, 'Color', unreal.load_asset(tex)); M.update_material_instance(mi); eal.save_loaded_asset(mi, False); return mi
OLIVA = tinte('MI_FE_ValijaOliva', FE + '/Textures/ximage_c0efe4bccb78d98', (1.9, 0.82, 0.9)); MOCHILA = tinte('MI_FE_Mochila', FE + '/Textures/ximage_485e2b6aa89c234', (1.15, 0.95, 0.55), 0.5); CORREA = inst('MI_FE_Correa', 'M_FE', {'Normal Strength': 0.0, 'Gloss Scale': 0.4}, {'Tint': (0.10, 0.09, 0.055)}, tri('concrete_polished_01'))
PISOG = inst('MI_FE_PisoGalpon', 'M_FE', {'Gloss Scale': 1.0}, {'Tint': (0.36, 0.365, 0.37)})
for k, s in (('Color', '_c'), ('Normal', '_n'), ('Gloss', '_g')): M.set_material_instance_texture_parameter_value(PISOG, k, unreal.load_asset('/Game/Maps/mp_m_king/Textures/' + 'plaster_painted_white_02' + s))
M.update_material_instance(PISOG); eal.save_loaded_asset(PISOG, False)
RED, LONA = unreal.load_asset(FE + '/Materials/MI_FE_RedCamuflaje'), unreal.load_asset(FE + '/Materials/MI_FE_LonaVerde')
KSKIP_W = ('geo_00', 'geo_43', 'geo_45', 'geo_48', 'geo_14')            # negro solido y calcos por vertice
KSKIP = ('foliage_grass', 'garden_lawn', 'military_action_target', 'military_shooting_targets')
STAGE = (2120, 3180, 960, 2420)                          # despejado para el escenario de Operadores (x0, x1, y0, y1)
for me in kman['meshes']:
    if me['world'] and not me['name'].startswith(KSKIP_W): nk += bool(smesh(KM + me['name'], (KX, KY, KZ), folder=Z, mat=PISOG if me['name'].startswith('geo_36') else None, col=False))
for i in kman['instances']:
    x, y, z = i['loc']
    if x < 1850 or i['mesh'].startswith(KSKIP): continue
    if STAGE[0] < x < STAGE[1] and STAGE[2] < y < STAGE[3] and z < 480 and not i['mesh'].startswith(('uk_metal_beam_buffer', 'ee_pipe', 'electrical', 'me_rubble')): continue
    mt = LONA if 'tarp_construction_128_03a_green' in i['mesh'] else None
    nk += bool(smesh(KM + i['mesh'], (x + KX, y + KY, z + KZ), unreal.Quat(*i['quat']).rotator(), (i['scale'],) * 3, Z, mt, False))
L('galpon', nk, 'mallas')
def prop(base, name, x, y, z=0.0, yaw=0.0, s=1.0, pitch=0.0, roll=0.0, folder='Operadores', mat=None):
    return smesh(base + name, K(x, y, z), rot(yaw, pitch, roll), s if isinstance(s, tuple) else (s,) * 3, folder, mat, False)
def krect(loc, to, inten, w, h, col, folder, label, **kw): return rect(K(*loc), K(*to), inten, w, h, col, folder, label, **kw)
def kspot(loc, to, inten, inner, outer, col, folder, label, **kw): return spot(K(*loc), K(*to), inten, inner, outer, col, folder, label, **kw)
def tube(x, y, z, yaw, k, folder, on=True, r=900.0):
    """Tubo fluorescente con jaula, colgado: la malla de MW19 mas una luz de area angosta."""
    prop(KM, 'me_light_ceiling_fluorescent_tube_cage' + ('_on_strong' if on else ''), x, y, z, yaw, folder=folder)
    for q in (-70, 70): a = math.radians(yaw); box((K(x + q * math.cos(a) - .4, 0)[0], y + q * math.sin(a) - .4, z), (K(x + q * math.cos(a) + .4, 0)[0], y + q * math.sin(a) + .4, 488), negro, folder, 'Tensor', False)
    if on: krect((x, y, z - 18), (x + .01, y, 0), k, 170, 10, (0.86, 0.95, 1.0), folder, 'Luz del tubo', radius=r, vol=0.4)

# ---------------------------------------------------------------- 1. INICIO: la escuadra en el pasillo este del galpon, mirando a la nave
Z = 'Inicio'; man = json.load(open(SAVED + 'mp_frontend10/manifest.json'))
IX, IY = 3440.0, 150.0                                   # la escuadra mira a +Y; la camara queda en +Y
def I(x, y, z=0.0): return (IX - y, IY + x, z)           # coordenadas de la escuadra (camara en +X) -> King
# el del medio (orden 1) es el operador elegido; el menu viste a los demas con los de su faccion
SQUAD = [('Ghost', 'chr_menu_mp_squad_male_01', (20, 14), 28.0, 'AR15', 0.0, 1), ('MilSim', 'chr_menu_mp_squad_male_02', (-85, 98), 6.0, 'MP5', 2.1, 0), ('Barrage', 'chr_menu_mp_squad_male_03', (-70, -100), 12.0, 'Kastov762', 4.3, 2), ('Jabber', 'chr_menu_mp_squad_male_05', (-290, 70), 10.0, 'AR15', 6.0, 3)]
for who, clip, loc, yaw, w, t, o in SQUAD: operator(who, clip, K(*I(*loc)), yaw + 90.0, w, Z, t, order=o, tags=['FE.Escuadra'])
camera('FE.Cam.Inicio', K(*I(440, 52, 116)), K(*I(0, 44, 100)), 40.0, Z)
krect(I(330, -250, 270), I(0, 0, 130), 118, 160, 90, (1.0, 0.93, 0.84), Z, 'Principal', radius=900.0)
krect(I(-420, 260, 330), I(-40, 20, 130), 80, 220, 60, (0.70, 0.84, 1.0), Z, 'Contra azul', vol=0.8, radius=1100.0)
krect(I(-430, -330, 280), I(-40, -20, 120), 60, 60, 220, (0.86, 0.92, 1.0), Z, 'Contra izquierda', vol=0.6, radius=1100.0)
krect(I(330, 260, 130), I(0, 20, 100), 27, 180, 160, (0.80, 0.88, 1.0), Z, 'Relleno', radius=800.0)
# la nave: luz fria que entra por las ventanas del fondo y por la chapa rota del techo
for wx, wy, k in ((2790, -2370, 900), (3240, -2370, 1300), (3700, -2370, 900)): kspot((wx, wy, 860), (3380, -700, 0), k, 8, 17, (0.80, 0.90, 1.0), Z, 'Ventanal', radius=3600.0, vol=7.0, src=30.0)
for ly, k in ((-620, 330), (-1360, 460), (-2060, 520)):       # lamparas de galpon colgadas a lo largo del pasillo: charcos de luz hasta el fondo
    prop(KM, 'uk_industrial_light_01', 3440, ly, 455, folder=Z); kspot((3440, ly, 440), (3440, ly + .1, 0), k, 26, 52, (1.0, 0.90, 0.76), Z, 'Lampara', radius=1100.0, vol=3.0, src=14.0)
krect((3430, -1900, 700), (3430, -2400, 150), 190, 700, 120, (0.74, 0.86, 1.0), Z, 'Bano del fondo', radius=1800.0)
krect((3650, -300, 300), (3827, -560, 130), 46, 260, 60, (1.0, 0.90, 0.76), Z, 'Pared derecha', radius=1000.0)          # la pared con la hiedra y los carteles
tube(3705, -640, 318, 90, 34, Z, r=1000.0)
krect(I(-120, 330, 330), I(-420, 430, 60), 26, 220, 60, (0.78, 0.88, 1.0), Z, 'Rincon izquierdo', radius=900.0)
box(K(1300, -2640, 560), K(3900, -2620, 1060), glow('MI_FE_Cielo', (0.62, 0.76, 1.0), 2.2), Z, 'Cielo de las ventanas', False)
ppv(K(IX, 300, 400), (1500, 1500, 1600), -1.0, Z, 'PPV Inicio', **dof(430, 2.8))

# ---------------------------------------------------------------- 2. OPERADORES: deposito bajo el entrepiso del galpon (captura CUSTOMIZE MIL-SIM de MW19)
Z = 'Operadores'; CX, CY, OX, OY = 2594.0, 1147.0, 2521.0, 1607.0      # camara y operador (King); la camara mira a +Y: izquierda de la pantalla = +X
operator('Ghost', 'iw9_fe_op_select_ghost_west_idle_01', K(OX, OY), -90.0, 'AR15', Z, tags=['FE.Op.Aspecto'])
camera('FE.Cam.Operadores', K(CX, CY, 100), K(CX, CY + 400, 100), 50.0, Z)
def U(u, d): return CX + (0.5 - u) * 0.9326 * d, CY + d         # fraccion del ancho de la imagen y distancia a la camara -> x, y
# contra la pared
for m, x, y, z, yw in (('p7_crate_wood_01', 2752, 2312, 0, 0), ('static_peleliu_crate01', 2908, 2330, 0, 4), ('t10_zm_large_ammo_crate_01_fxanim', 2585, 2318, 0, 90), ('military_dmz_loot_crate', 2434, 2300, 0, 180), ('military_dmz_loot_crate_02', 2424, 2306, 64, 174),
                       ('green_military_loot_crate_01_br', 2640, 2306, 87, 0), ('green_military_loot_crate_01_br', 2536, 2312, 87, 3), ('green_military_loot_crate_01_br', 2588, 2318, 131, -2), ('military_dmz_loot_crate', 2770, 2318, 79, 180), ('ee_storage_pelican_case_rifle_01', 2768, 2312, 143, 88), ('ee_storage_pelican_case_rifle_01', 2764, 2316, 169, 92),
                       ('military_cp_crafting_crate_wood', 2900, 2322, 81, 8), ('military_cp_crafting_crate_wood', 2836, 2215, 0, -20), ('military_cp_crafting_crate_metal', 2520, 2232, 0, 176), ('military_cp_crafting_crate_military', 2342, 2262, 0, 100), ('jup_military_chemical_weapon_canister_01', 2300, 2330, 0, 0), ('jup_military_chemical_weapon_canister_01', 2276, 2322, 0, 40)): prop(PM, m, x, y, z, yw, mat=OLIVA if m.startswith('green') else None)
prop(HM, 'ch_crate72x64', 3085, 2300, 0, 6); prop(HM, 'box_wooden_grenade_01', 2690, 2300, 79, 5); prop(HM, 'box_wooden_grenade_01', 2650, 2225, 0, 12)
prop(HM, 'furniture_table_folding_01_open', 2190, 2320, 0, 0); prop(SM, 'electronics_equipment_spy_1', 2200, 2320, 82, 90)
for k in range(4): prop(KM, 'com_pallet_2', 2130 + k * 2, 2190 + k * 3, 23 * k, 88 + k * 3)
# redes de camuflaje: una cuelga de la viga detras de las cajas y otra quedo tirada en el piso
prop(HM, 'me_fabric_camo_netting_euphrates_02', 2850, 2330, 205, 10, (0.55, 0.30, 0.55), mat=RED); prop(HM, 'me_fabric_camo_netting_euphrates_03', *U(0.30, 760), 14, 25, (0.26, 0.22, 0.13), mat=RED)
prop(HM, 'me_fabric_camo_netting_euphrates_03', 3010, 2230, 160, 80, (0.35, 0.28, 0.75), mat=RED)
# primer plano
jx, jy = U(0.205, 372); prop(PM, 'military_cp_crafting_crate_metal', jx - 14, jy + 26, 0, 78); prop(PM, 'p7_zm_nac_jerrycan_fuel_red', jx - 6, jy + 20, 34, 16); jx, jy = U(0.165, 300); prop(PM, 'p7_zm_nac_jerrycan_fuel_red', jx, jy, 0, -14)
bx_, by_ = U(0.955, 560); prop(KM, 'com_barrel_biohazard_rust', bx_, by_, 0, 30); prop(PM, 't10_zm_ammo_box_01', bx_ + 14, by_ - 14, 112, 25, 1.6); prop(PM, 'parts_jup_bags_backpack_drybag', bx_ + 62, by_ - 6, 25, 200, 1.25, 12, mat=MOCHILA)
bx_, by_ = U(1.0, 470); prop(PM, 'p7_crate_wood_01', bx_ - 30, by_, 0, 80); prop(PM, 'p7_zm_nac_spool_wire_electric', bx_ - 6, by_ - 6, 79, 20)
for u, d, yw in ((0.56, 790, 82), (0.60, 815, 74)): prop(SM, 'p7_zm_der_plank_wood_2x12x96', *U(u, d), 3, yw)
prop(KM, 'me_litter_pile_02', *U(0.40, 420), 0, 30); prop(KM, 'me_litter_pile_06', *U(0.72, 840), 0, 70); prop(KM, 'me_garbage_pile_03', *U(0.88, 900), 0, 10); prop(SM, 'container_cardboard_chinese_bunch_a', *U(0.18, 820), 6, 20)
prop(SM, 'equipment_hand_dolly_01', 2262, 2260, 0, -60); prop(SM, 'uk_gas_tank_thin_cylinder', 2985, 2180, 0, 0); prop(KM, 'com_barrel_biohazard_rust', 2990, 2105, 0, 10); prop(KM, 'com_barrel_biohazard_rust', 3065, 2150, 0, 70)
tube(2820, 2040, 292, 4, 14, Z); tube(2560, 2130, 276, -3, 10, Z, on=False); tube(2330, 2060, 300, 2, 9, Z)
# luz del operador: principal calida de frente a la izquierda, filo blanco desde atras a la derecha
krect((OX + 150, OY - 260, 235), (OX, OY, 128), 38, 110, 80, (1.0, 0.95, 0.88), Z, 'Principal', radius=560.0)
krect((OX - 190, OY - 170, 120), (OX, OY, 110), 5, 60, 130, (0.80, 0.88, 1.0), Z, 'Relleno', radius=520.0)
krect((OX - 150, OY + 190, 215), (OX, OY, 130), 46, 60, 130, (0.92, 0.96, 1.0), Z, 'Filo derecho', radius=520.0)
krect((OX + 170, OY + 200, 225), (OX, OY, 135), 20, 50, 120, (0.86, 0.93, 1.0), Z, 'Filo izquierdo', radius=520.0)
krect((2660, 1900, 330), (2640, 2320, 60), 46, 420, 40, (1.0, 0.90, 0.76), Z, 'Bano de las cajas', radius=900.0)
kspot((2720, 1240, 420), (2640, 1560, 0), 60, 18, 40, (0.92, 0.95, 1.0), Z, 'Charco del piso', radius=900.0, vol=1.0)
ppv(K(CX, 1700, 300), (1700, 1700, 1000), -1.2, Z, 'PPV Operadores', **dof(462, 5.6))

# ---------------------------------------------------------------- 2b. FACCIONES (captura OPERATORS de MWIII): dos operadores de la cintura para arriba delante de la lamina de SPECGRU / KORTAC
def card(name, tex, cam, d, w, z, k, folder):
    """Lamina a d cm de la camara (que mira a +Y), de w cm de ancho, sin luz: sale con los colores del archivo."""
    p = FE + '/Materials/' + name; mi = glow(name, (1.0, 1.0, 1.0), k); M.set_material_instance_texture_parameter_value(mi, 'Color', unreal.load_asset(FE + '/Textures/' + tex)); M.update_material_instance(mi); eal.save_loaded_asset(mi, False)
    return smesh(PLANE, (cam[0], cam[1] + d, z), R(roll=90.0, pitch=0.0, yaw=180.0), (w / 100.0, w * 0.005625, 1.0), folder, mi, False, name, False)
Z = 'Facciones'; FX, FY, FZ = 0.0, 8000.0, 141.0; FD, FT = 352.0, math.tan(math.radians(17.5)) * 2.0          # camara, distancia a los operadores y ancho de la imagen por cm de distancia
camera('FE.Cam.Facciones', (FX, FY, FZ), (FX, FY + 100, FZ), 35.0, Z)
card('MI_FE_LaminaFaccion', 'T_FE_Faccion', (FX, FY), FD + 190, FT * (FD + 190) * 1.012, FZ, 1.0, Z)
for o, (who, clip, u, yaw, w) in enumerate((('Ghost', 'iw9_fe_op_select_ghost_west_idle_01', 0.262, -90.0, 'AR15'), ('Thirst', 'iw9_fe_op_select_klaus_east_idle_01', 0.788, -90.0, 'Kastov762'))):
    x, y, s = FX + (0.5 - u) * FT * FD, FY + FD, 1 if o == 0 else -1
    operator(who, clip, (x, y, 0), yaw, w, Z, 3.0 * o, order=o, tags=['FE.Op.Faccion'])
    rect((x + s * 90, y - 190, 260), (x, y, 150), 21, 90, 90, (0.93, 0.96, 1.0), Z, 'Principal %d' % o, radius=420.0)          # de afuera y arriba, casi blanca
    rect((x - s * 120, y - 230, 130), (x, y, 140), 2.6, 120, 120, (0.62, 0.74, 1.0), Z, 'Relleno %d' % o, radius=420.0)
    rect((x - s * 66, y + 78, 205), (x, y, 150), 120, 26, 130, (1.0, 0.055, 0.045), Z, 'Filo rojo %d' % o, radius=260.0)       # desde el medio y atras
    rect((x + s * 78, y + 80, 200), (x, y, 150), 16, 30, 130, (0.55, 0.78, 1.0), Z, 'Filo frio %d' % o, radius=260.0)
ppv((FX, FY + 250, 150), (700, 700, 500), -1.2, Z, 'PPV Facciones', vignette_intensity=0.0, bloom_intensity=0.3)

# ---------------------------------------------------------------- 2c. ARMAMENTOS (captura LOADOUTS): el operador con su arma delante de una calle fuera de foco (street_plate.py)
Z = 'Clase'; HX, HY, HZ = 0.0, 14000.0, 134.0; HD = 333.0
camera('FE.Cam.Clase', (HX, HY, HZ), (HX, HY + 100, HZ), 35.0, Z)
card('MI_FE_LaminaCalle', 'T_FE_Calle', (HX, HY), HD + 320, FT * (HD + 320) * 1.03, HZ, 1.0, Z)
hx, hy = HX + (0.5 - 0.745) * FT * HD, HY + HD
operator('Ghost', 'iw9_fe_op_male_bundle_idle_01', (hx, hy, 0), -90.0, 'AR15', Z, tags=['FE.Op.Clase'])
rect((hx + 130, hy - 190, 250), (hx, hy, 140), 17, 120, 90, (0.95, 0.98, 1.0), Z, 'Principal', radius=520.0)
rect((hx - 150, hy - 160, 140), (hx, hy, 130), 4, 120, 140, (0.80, 0.90, 1.0), Z, 'Relleno', radius=520.0)
rect((hx - 110, hy + 110, 230), (hx, hy, 140), 44, 50, 150, (0.92, 0.97, 1.0), Z, 'Filo derecho', radius=420.0)
rect((hx + 120, hy + 120, 210), (hx, hy, 140), 26, 50, 150, (0.90, 0.96, 1.0), Z, 'Filo izquierdo', radius=420.0)
ppv((HX, HY + 300, 150), (800, 800, 500), -1.2, Z, 'PPV Clase', vignette_intensity=0.35, bloom_intensity=0.4)

# ---------------------------------------------------------------- 3. ARMERIA (eleccion de arma): el banco real de la armeria de MW19 (coordenadas del mapa)
Z = 'Armeria'; n = 0
for i in man['instances']:
    x, y, z = i['loc']
    if not (abs(x) < 400 and 19300 < y < 19700 and z > 0): continue
    q = i['quat']; mt = None
    if 'sandbag' in i['mesh']:      # lona mate: con el brillo de la textura parecian de cuero
        b = i['mesh'][:-3]; mt = inst('MI_FE_' + b, 'M_FE', {'Gloss Scale': 0.42, 'Specular': 0.25}, {'Tint': (1.7, 1.7, 1.75)}, tri(b))
    a = smesh(F10 + '/Meshes/' + i['mesh'], (x, y, z), unreal.Quat(*q).rotator(), (i['scale'],) * 3, Z, mat=mt, col=False); n += 1
L('banco de la armeria', n)
gx, gy, gz = 0.0, 19465.0, 122.0
def pivot(tag, loc, x_axis, z_axis, label):
    a = eas.spawn_actor_from_class(unreal.TargetPoint, V(*loc), unreal.MathLibrary.make_rot_from_xz(V(*x_axis), V(*z_axis))); a.set_editor_property('tags', [tag]); a.set_actor_label(label); a.set_folder_path(Z); return a
# acostada sobre las bolsas de arena como en MW19: boca a +Y (izquierda de la pantalla) y 9 grados hacia la camara, lomo hacia el fondo, costado izquierdo arriba
LIE, TURN = math.radians(66), math.radians(9.3)
pivot('FE.Arma', (gx - 15.4, gy + 5.3, gz + 12.5), (math.sin(TURN), math.cos(TURN), 0.0), (-math.sin(LIE) * math.cos(TURN), math.sin(LIE) * math.sin(TURN), math.cos(LIE)), 'Pivote del arma')
# camaras ajustadas por minimos cuadrados a las capturas de MW19 (error de 2 px en las dos puntas del arma)
def aim(loc, yaw, pitch): return (loc[0] + 100 * math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)), loc[1] + 100 * math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)), loc[2] + 100 * math.sin(math.radians(pitch)))
CA = (156.1, 19545.1, 294.8)
camera('FE.Cam.Arma', CA, aim(CA, -165.88, -39.37), 33.66, Z)
spot((gx + 45, gy + 60, gz + 185), (gx - 12, gy + 2, gz + 5), 104, 12, 44, (1.0, 0.96, 0.92), Z, 'Principal', radius=700.0, vol=0.6, src=12.0)
rect((gx + 150, gy + 40, gz + 130), (gx - 10, gy, gz), 1.4, 80, 110, (0.72, 0.86, 1.0), Z, 'Relleno')
rect((gx - 95, gy - 70, gz + 95), (gx - 15, gy, gz + 5), 3.5, 120, 40, (0.74, 0.90, 1.0), Z, 'Contra')
# gavetas de metal en penumbra detras del banco: solo se adivinan, como en MW19
fondo = inst('MI_FE_Gaveta', 'M_FE', {'Tiling': 0.8, 'Gloss Scale': 1.25}, {'Tint': (0.11, 0.115, 0.12)}, tri('concrete_polished_01'))
verde = inst('MI_FE_GavetaVerde', 'M_FE', {'Tiling': 0.8, 'Gloss Scale': 1.2}, {'Tint': (0.04, 0.10, 0.07)}, tri('concrete_polished_01'))
for a in range(9):
    y0 = gy - 330 + a * 74; m = verde if a == 2 else fondo; back = (a * 7) % 3 * 6.0
    if a == 2: box((-196, y0, 0), (-168, y0 + 70, 330), m, Z, 'Puerta', False); continue
    for b in range(8):
        z0 = b * 42.0; box((-200 - back, y0, z0), (-170 - back, y0 + 71, z0 + 39.5), m, Z, 'Gaveta', False)
        box((-170 - back, y0 + 22, z0 + 27), (-167.4 - back, y0 + 50, z0 + 29.5), metal, Z, 'Manija', False)
box((-230, gy - 400, 0), (-206, gy + 400, 340), negro, Z, 'Fondo', False)
for k in (-190, 20, 230): spot((-45, gy + k, 335), (-190, gy + k, 150), 34, 8, 36, (0.70, 0.90, 0.95), Z, 'Luz del fondo', radius=600.0, src=20.0)   # focos: que no caigan sobre la mesa
ppv((gx, gy, gz + 40), (1200, 1200, 900), -1.1, Z, 'PPV Armeria', color_offset_shadows=unreal.Vector4(0, 0, 0, 0.003))

# ---------------------------------------------------------------- 3b. ARMERO: el arma de perfil en el vacio negro (fotos de materiales)
Z = 'Armero'; vx, vy, vz = 0.0, 28000.0, 200.0   # detras de todo: la camara mira a +Y
pivot('FE.Armero', (vx, vy, vz), (1, 0, 0), (0, 0, 1), 'Pivote del armero')
camera('FE.Cam.Armero', (vx, vy - 200, vz), (vx, vy, vz), 27.0, Z)
rect((vx + 30, vy - 130, vz + 130), (vx, vy, vz), 34, 170, 60, (1.0, 0.97, 0.93), Z, 'Principal', radius=900.0)
rect((vx - 150, vy - 120, vz + 10), (vx, vy, vz), 13, 60, 130, (0.80, 0.88, 1.0), Z, 'Relleno', radius=900.0)
rect((vx + 40, vy + 110, vz + 120), (vx, vy, vz), 30, 190, 40, (0.84, 0.92, 1.0), Z, 'Contra', radius=900.0)
rect((vx - 20, vy + 60, vz - 110), (vx, vy, vz - 5), 9, 190, 40, (0.80, 0.88, 1.0), Z, 'Contra de abajo', radius=900.0)
ppv((vx, vy, vz), (1500, 1500, 1500), -1.2, Z, 'PPV Armero')

# ---------------------------------------------------------------- 4. CAMPO DE TIRO: el de MWII, con las medidas de las tres capturas (campo_convert.py / campo_import.py)
Z = 'Campo'; bx, by = 0.0, -12000.0; FM = FE + '/Meshes/'; WID, LEN, BACK = 812.0, 6000.0, -652.0
def N(x, y, z=0.0): return (bx + WID / 2 - x, by + y, z)          # x hacia la derecha del tirador, y pista abajo (0 = marco de la cabina) -> mundo (el tirador mira a +Y)
def rg(name, x, y, z=0.0, yaw=0.0, col=True, **k): return smesh(FM + name, N(x, y, z), rot(yaw), folder=Z, col=col, **k)
def nbox(lo, hi, mat, label, col=True): a, b = N(*lo), N(*hi); return box([min(p, q) for p, q in zip(a, b)], [max(p, q) for p, q in zip(a, b)], mat, Z, label, col)
def nrect(loc, to, inten, w, h, col, label, **k): return rect(N(*loc), N(*to), inten, w, h, col, Z, label, **k)
def nspot(loc, to, inten, inner, outer, col, label, **k): return spot(N(*loc), N(*to), inten, inner, outer, col, Z, label, **k)
def decal(mat, x, y, z, sy, sz, r, label, depth=14.0, order=0):
    """Pintura proyectada: sy y sz son el ancho y el alto en cm segun los ejes Y y Z del calco."""
    a = eas.spawn_actor_from_class(unreal.DecalActor, V(*N(x, y, z)), r); c = a.decal; c.set_editor_property('decal_size', V(depth, sy / 2.0, sz / 2.0)); c.set_decal_material(unreal.load_asset(FE + '/Materials/MI_rg_dec_' + mat)); c.set_editor_property('sort_order', order); c.set_editor_property('fade_screen_size', 0.0)
    a.set_actor_label(label); a.set_folder_path(Z); return a
def piso_dec(mat, x0, x1, y0, y1, label, order=0): return decal(mat, (x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0, y1 - y0, x1 - x0, PISO, label, 5.0, order)
def limpio(a): a.static_mesh_component.set_editor_property('receives_decals', False); return a          # la pintura del piso no trepa a lo que esta apoyado
PISO = rot(180, -90)                                              # calco sobre el piso, leido desde la cabina: el ancho de la textura va en el eje Z del calco
IZQ, DER, ATR = rot(0), rot(180), rot(-90)                        # hacia la pared izquierda, la derecha y la de atras
rg('rg_piso', 0, 0); limpio(rg('rg_cabina', 0, 0)); rg('rg_vidrios', 0, 0, shadow=False); rg('rg_techo', 0, 0); rg('rg_atras', 0, BACK); rg('rg_fondo', 0, LEN)
for i in range(-1, 10):                                          # paredes de goma, modulos de 650.5
    rg('rg_muro', 0, 650.5 * i, label='Goma izq %d' % i); rg('rg_muro', WID, 650.5 * (i + 1), yaw=180, label='Goma der %d' % i)
nbox((-90, BACK - 60, 0), (-30, LEN + 130, 430), negro, 'Cierre izq'); nbox((WID + 30, BACK - 60, 0), (WID + 90, LEN + 130, 430), negro, 'Cierre der'); nbox((-90, 0, 400), (WID + 90, LEN + 130, 430), techo, 'Losa'); nbox((-90, LEN, 0), (WID + 90, LEN + 60, 430), techo, 'Cierre fondo'); nbox((-90, 0, 309), (WID + 90, 8, 402), techo, 'Dintel')
nbox((-90, BACK - 60, 318), (WID + 90, 2, 330), negro, 'Losa sala'); nbox((-90, BACK - 60, 0), (WID + 90, BACK - 30, 330), negro, 'Cierre atras')
LIPS = [160.0 + 430.0 * k for k in range(14)]                    # labios a 5.7 y 10.0 m del marco, como en la captura del tunel
for k, y in enumerate(LIPS): rg('rg_pantalla', 0, y, label='Pantalla %d' % k).set_actor_scale3d(V(1, 0.7 if k == 0 else 1, 1)); nbox((79, y - (143 if k == 0 else 205), 339), (733, y - (139 if k == 0 else 201), 401), negro, 'Cenefa %d' % k, False)          # tapa el canto de arriba, que quedaba a la vista y encendido
# pintura: franja roja a 278 en las dos paredes y atras, una vertical en cada distancia, rojo y blanco del piso, numeros
for y0, y1 in ((BACK, 0), (0, LEN)):
    for x, r in ((0, IZQ), (WID, DER)): decal('franja', x, (y0 + y1) / 2, 278, y1 - y0, 18, r, 'Franja', 16)
decal('franja', WID / 2, BACK, 278, WID, 18, ATR, 'Franja atras', 8)
DIST = (1000, 2500, 5000)
for d in DIST:
    s = str(d // 100)
    for x, r, c in ((0, IZQ, 54), (WID, DER, WID - 54)): decal('franja', x, d - 45, 137, 14, 264, r, 'Vertical %s m' % s, 16); piso_dec(s, c - 46, c + 46, d - 118, d - 56, 'Numero %s' % s)
    for j in range(4): smesh(FM + 'military_shooting_target_rail_01', N(81 + 162.6 * j, d), rot(90), (0.75, 1, 0.6), Z, col=False, label='Riel %s m' % s)
piso_dec('piso_rojo', 0, WID, -13, 55, 'Rojo del frente'); piso_dec('piso_rojo', 0, WID, -129, -116, 'Rojo de atras'); piso_dec('blanco', 0, WID, -135.5, -129, 'Linea blanca'); piso_dec('cinta', 78, 288, -9, -3, 'Cinta del vano', 1)
for s, x in (('1', 203), ('2', 508), ('3', 711)): piso_dec(s, x - 19, x + 19, -218, -148, 'Puesto ' + s)
# portones de vaiven, bolsas y vainas
for m, x in (('rg_porton_izq', 60.5), ('rg_porton_der', 295.5)):
    a = eas.spawn_actor_from_class(unreal.MW19SwingGate, V(*N(x, 3))); a.get_editor_property('leaf').set_static_mesh(unreal.load_asset(FM + m)); a.set_actor_label(m); a.set_folder_path(Z)
for i, (x, w, z, r) in enumerate(((104, 20, 0.0, 0), (142, 24, 3.4, -8), (182, -4, 4.6, 3), (222, 22, 0.6, -5), (258, 26, 3.6, -9))): limpio(smesh(FM + 'rg_bolsa', N(x, 15 + (i % 2) * 3, z), rot(w, r), (0.98, 0.86, 1.0 + 0.06 * (i % 3)), Z, col=False, label='Bolsa %d' % i))
for m, x, y, w, s in [(F10 + '/Meshes/shell_casings_ar_08_frontend', x, y, w, 0.38) for x, y, w in ((170, 190, 0), (300, 330, 70), (180, 520, 140), (520, 210, 200), (470, 470, 260), (690, 230, 30), (660, 560, 310), (420, 760, 100))] + \
    [(KM + n, x, y, w, 0.34) for n, x, y, w in (('shell_casings_ar_01', 40, 45, 20), ('shell_casings_ar_01', 260, 95, 130), ('shell_casings_ar_07', 505, 75, 190), ('shell_casings_ar_01', 470, 120, 250), ('shell_casings_ar_07', 700, 80, 60), ('shell_casings_ar_07', 90, 120, 300))]: limpio(smesh(m, N(x, y, 0.1), rot(w), (s,) * 3, Z, col=False, shadow=False, label='Vainas'))
# mugre: manchones oscuros a lo largo de las lineas de tiro y contra las paredes
for x0, x1, y0, y1 in ((0, WID, 60, 2100), (0, WID, 2100, 4200), (0, WID, 4200, 5980)): piso_dec('mugre', x0, x1, y0, y1, 'Mugre')
piso_dec('mugre_sala', 0, WID, BACK, -136, 'Mugre de la sala')
# blancos: van y vienen por el riel; los maniquies con todas las posturas quedan apagados salvo que se activen en el menu
for i, (d, st) in enumerate(zip(DIST, (-0.95, 0.1, 0.6))):
    a = eas.spawn_actor_from_class(unreal.MW19RailTarget, V(*N(WID / 2, d, 2)), rot(-90))
    for k, v in dict(rail_half=255.0, rail_speed=(95.0, 110.0, 130.0)[i], rail_start=st).items(): a.set_editor_property(k, v)
    a.set_actor_label('Blanco %d m' % (d // 100)); a.set_folder_path(Z)
D = [(180, 1450, 1, 0, 0, False, 0), (406, 1450, 0, 0, 0, False, 0), (640, 1450, 2, 0, 0, False, 0), (200, 1950, 0, 480, 0, False, 0), (406, 1950, 0, 300, 0, True, 0), (630, 1950, 0, 250, 90, False, 0), (170, 3100, 1, 600, 0, False, 1), (406, 3100, 1, 150, 180, False, 0), (640, 3100, 0, 0, 0, False, 2), (250, 3900, 0, 420, -90, False, 0), (560, 3900, 0, 0, 0, False, 0)]
for x, d, st, sp, yw, air, ctx in D:
    a = eas.spawn_actor_from_class(unreal.MW19TargetDummy, V(*N(x, d, 110 if air else 0)), rot(-90))
    for k, v in dict(pose_stance=st, pose_speed=float(sp), pose_yaw=float(yw), pose_air=air, pose_context=ctx, tags=['FE.Maniqui']).items(): a.set_editor_property(k, v)
    a.set_actor_label('Maniqui %d m' % (d // 100)); a.set_folder_path(Z)
# fondo de la sala: mesa de equipo, valijas y bultos
rg('ui_loadouttable_01', 330, BACK + 75, yaw=180); rg('military_guntable_case_01_large', 390, BACK + 95, 99, yaw=-90); rg('ui_guntable_rolling_table2', 95, BACK + 120, yaw=0)
for m, x, y, w in (('military_pile_02_mp', 60, BACK + 260, 80), ('military_pile_03_mp', 575, BACK + 45, 180), ('military_pile_04_mp', 500, BACK + 45, 175)): rg(m, x, y, yaw=w)
for m, x, y in (('ui_guntable_spray_bottle', 235, BACK + 70), ('ui_guntable_black_case', 200, BACK + 95), ('ui_guntable_small_can', 260, BACK + 105), ('ui_guntable_electrical_tape', 248, BACK + 60)): rg(m, x, y, 106, yaw=25, col=False)
# luces. Tunel: una detras de cada labio, escondida, que barre la pantalla siguiente y el piso
FRIA = (0.90, 0.95, 1.0)
for k, y in enumerate(LIPS): nrect((WID / 2, y + 28, 352), (WID / 2, y + 430, 262), (10.0, 11.0)[k] if k < 2 else 6.5, 560, 14, FRIA, 'Luz de pantalla %d' % k, radius=760.0, shadow=k == 0, vol=0.3, ind=2.2)
nrect((WID / 2, LEN - 190, 318), (WID / 2, LEN, 150), 0.95, 700, 20, (1.0, 0.98, 0.94), 'Bano del espaldon', radius=900.0, shadow=False)
for x in (182, 442, 672): nspot((x, 117, 277), (x - 3, 44, 0), 40.0, 21, 34, FRIA, 'Luz de entrada', radius=760.0, vol=0.4, src=1.5)          # la que tira la sombra de los portones sobre las alfombras
nrect((WID / 2, 186, 306), (WID / 2, 620, 120), 11.0, 640, 14, FRIA, 'Relleno del frente', radius=1100.0, shadow=False, ind=1.6)          # las paredes de los primeros metros
nrect((WID / 2, 24, 238), (WID / 2, 150, 300), 3.2, 700, 10, FRIA, 'Primer tramo del techo', radius=420.0, shadow=False)          # lo que se ve por los vidrios de arriba
for x in (203, 609): nrect((x, -330, 302), (x, -300, 0), 15.0, 120, 16, (0.96, 0.98, 1.0), 'Luz de la sala', radius=900.0, vol=0.2); nbox((x - 60, -338, 305.4), (x + 60, -322, 306.2), tubo, 'Tubo de la sala', False)
nrect((WID / 2, -540, 302), (WID / 2, BACK, 110), 7.0, 500, 16, (1.0, 0.95, 0.88), 'Luz de la mesa', radius=700.0, shadow=False); nbox((WID / 2 - 60, -548, 305.4), (WID / 2 + 60, -532, 306.2), tubo, 'Tubo de la mesa', False)
camera('FE.Cam.Campo', N(300, -470, 172), N(560, 700, 112), 58.0, Z)
ps = eas.spawn_actor_from_class(unreal.PlayerStart, V(*N(508, -170, 100)), rot(90)); ps.set_folder_path(Z)
ppv((bx, by + 2700, 180), (3000, 7600, 1200), 1.36, Z, 'PPV Campo', color_saturation=unreal.Vector4(1, 1, 1, 0.84), color_offset_shadows=unreal.Vector4(-0.0012, 0.0004, 0.0022, 0.0012))          # sombras apenas azules, como en las capturas (marco 5,14,21)

# ---------------------------------------------------------------- general
fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, V(0, 0, 0)); fc = fog.component; fog.set_folder_path('General')
for k, v in dict(fog_density=0.004, fog_height_falloff=0.02, fog_max_opacity=0.35, enable_volumetric_fog=True, volumetric_fog_scattering_distribution=0.55, volumetric_fog_extinction_scale=1.6, volumetric_fog_distance=2200.0).items():
    try: fc.set_editor_property(k, v)
    except Exception as e: L('niebla', k, e)
for k in ('fog_inscattering_luminance', 'fog_inscattering_color'):
    try: fc.set_editor_property(k, LC(0, 0, 0, 1)); break
    except Exception: pass
fr = eas.spawn_actor_from_class(unreal.MW19Frontend, V(0, 0, 0)); fr.set_editor_property('weapons', [unreal.load_asset('/Game/_main/DA_Weapon_' + w) for w in ('AR15', 'MP5', 'Kastov762')]); fr.set_editor_property('tags', ['MW19Look.Off'])
fr.set_actor_label('Frontend'); fr.set_folder_path('General')
ws = W.get_world_settings(); ws.set_editor_property('default_game_mode', unreal.load_class(None, '/Game/_main/BP_GameMode.BP_GameMode_C')); ws.set_editor_property('kill_z', -3000.0)
L('guardado', unreal.EditorLoadingAndSavingUtils.save_map(W, LEVEL)); L('FIN')

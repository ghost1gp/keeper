"""Campo de tiro: texturas, materiales y mallas de campo_convert.py -> /Game/Maps/frontend/{Textures,Materials,Meshes} (commandlet).
Masters propios: M_RG (color + NOG de IW con tinte, mugre por posicion y picaduras), M_RG_Pintura (calcomania de pintura gastada) y M_RG_Vidrio.
El nombre de cada instancia lleva la superficie que lee MW19Effects::GetSurface (metal, glass, sand...).
"""
import unreal, json, os
M = unreal.MaterialEditingLibrary; eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools(); E = unreal; P = unreal.MaterialProperty; ST = unreal.MaterialSamplerType
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/', '/Game/Maps/frontend', '/Game/Maps/mp_frontend10', '/Game/Maps/mp_m_king', '/Game/Maps/mp_br_tut'], True)
SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/range/'
FE, F10, KI, BR = '/Game/Maps/frontend', '/Game/Maps/mp_frontend10/Textures/', '/Game/Maps/mp_m_king/Textures/', '/Game/Maps/mp_br_tut/Textures/'
L = lambda *a: unreal.log_warning('[FE] ' + ' '.join(str(x) for x in a))
def writable(p):
    f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p[len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
man = json.load(open(SRC + 'manifest.json'))
ONLY = os.environ.get('RG_ONLY', '')                       # 'mat' = solo materiales

# ---------------------------------------------------------------- texturas
TC, TG = unreal.TextureCompressionSettings, unreal.TextureGroup
tasks = []
if ONLY != 'mat':
    for i, role in list(man['textures'].items()) + [(i, 'color') for i in man['nometal']]:
        t = unreal.AssetImportTask(); t.filename = SRC + 'textures/' + i + '.tga'; t.destination_path = FE + '/Textures'; t.destination_name = i; t.automated = True; t.replace_existing = True; t.save = False; writable(FE + '/Textures/' + i); tasks.append((t, role))
    at.import_asset_tasks([t for t, _ in tasks])
for t, role in tasks:
    x = unreal.load_asset(FE + '/Textures/' + t.destination_name)
    if not x: L('sin textura', t.destination_name); continue
    x.set_editor_property('compression_settings', {'normal': TC.TC_NORMALMAP, 'mask': TC.TC_GRAYSCALE}.get(role, TC.TC_BC7)); x.set_editor_property('srgb', role == 'color')
    x.set_editor_property('lod_group', TG.TEXTUREGROUP_WORLD_NORMAL_MAP if role == 'normal' else TG.TEXTUREGROUP_WORLD); eal.save_loaded_asset(x, False)
T = lambda n: unreal.load_asset(n if n.startswith('/') else FE + '/Textures/' + n)

# ---------------------------------------------------------------- masters
class G:
    def __init__(s, name, **props):
        p = FE + '/Materials/' + name; writable(p)
        s.m = unreal.load_asset(p) if eal.does_asset_exist(p) else at.create_asset(name, FE + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
        for _ in range(8): M.delete_all_material_expressions(s.m)
        for k, v in props.items(): s.m.set_editor_property(k, v)
    def n(s, c, x, y, **k):
        e = M.create_material_expression(s.m, c, x, y)
        for a, v in k.items(): e.set_editor_property(a, v)
        return e
    def c(s, a, ao, b, bi):
        if not M.connect_material_expressions(a, ao, b, bi): unreal.log_error('[FE] no conecta %s.%s -> %s.%s' % (a.get_name(), ao, b.get_name(), bi))
    def out(s, a, prop, ao=''):
        if not M.connect_material_property(a, ao, prop): unreal.log_error('[FE] propiedad %s' % prop)
    def tex(s, n, t, st, y, uv=None):
        e = s.n(E.MaterialExpressionTextureSampleParameter2D, -1300, y, parameter_name=n, texture=t, sampler_type=st, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if uv: s.c(uv[0], uv[1], e, 'UVs')
        return e
    def sc(s, n, v, y): return s.n(E.MaterialExpressionScalarParameter, -1300, y, parameter_name=n, default_value=v)
    def vec(s, n, v, y): return s.n(E.MaterialExpressionVectorParameter, -1300, y, parameter_name=n, default_value=unreal.LinearColor(*v))
    def code(s, txt, kind, inputs, x, y):
        e = s.n(E.MaterialExpressionCustom, x, y, code=txt, output_type=getattr(unreal.CustomMaterialOutputType, 'CMOT_FLOAT%d' % kind)); L_ = []
        for k in inputs: i = unreal.CustomInput(); i.set_editor_property('input_name', k); L_.append(i)
        e.set_editor_property('inputs', L_)
        for k, (a, ao) in inputs.items(): s.c(a, ao, e, k)
        return e
    def done(s):
        try: s.m.set_editor_property('used_with_nanite', s.m.get_editor_property('blend_mode') == unreal.BlendMode.BLEND_OPAQUE)
        except Exception as e: L('nanite', e)
        M.recompile_material(s.m); eal.save_loaded_asset(s.m, False); return s.m
WPUV = 'return float2(W.x + W.z * 0.71, W.y + W.z) * S;'

def m_rg():
    g = G('M_RG'); uv = g.n(E.MaterialExpressionTextureCoordinate, -1900, 0); tl = g.sc('Tiling', 1.0, 100); u = g.n(E.MaterialExpressionMultiply, -1600, 0); g.c(uv, '', u, 'A'); g.c(tl, '', u, 'B')
    w = g.n(E.MaterialExpressionWorldPosition, -2100, 600); gu = g.code(WPUV, 2, {'W': (w, ''), 'S': (g.sc('Grime Scale', 0.0021, 720), '')}, -1700, 600)
    noise = T('RG_pintura'); white = T('ximage_21a687e42bf0b680'); nog = T('ximage_1d06c364d944b66a61') or T('ximage_63453d7a10a84ef3')
    col = g.tex('Color', white, ST.SAMPLERTYPE_COLOR, -700, (u, '')); no = g.tex('NOG', nog, ST.SAMPLERTYPE_LINEAR_COLOR, -400, (u, '')); gr = g.tex('Mugre', noise, ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 500, (gu, ''))
    pt = g.sc('Picado Tiling', 2.3, 850); pu = g.n(E.MaterialExpressionMultiply, -1600, 900); g.c(u, '', pu, 'A'); g.c(pt, '', pu, 'B'); u0 = u; u = pu
    c2 = g.tex('Color picado', T('ximage_701ad7c53a8387bf'), ST.SAMPLERTYPE_COLOR, 900, (u, '')); n2 = g.tex('NOG picado', T('ximage_63453d7a10a84ef3'), ST.SAMPLERTYPE_LINEAR_COLOR, 1200, (u, '')); mk = g.tex('Mascara picado', T('ximage_2fc1c75d735fec43'), ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 1500, (u, ''))
    kp = g.sc('Picado', 0.0, 1800); k = g.code('return K * saturate((N - 0.42) * 2.6);', 1, {'K': (kp, ''), 'N': (gr, 'R')}, -1000, 1800)
    bc = g.code('float k = saturate(Mk * K); float3 a = C * Tint * lerp(1.0 - Dirt, 1.0, N); return lerp(a, C2 * Tint2, k);', 3, {'C': (col, 'RGB'), 'Tint': (g.vec('Tint', (1, 1, 1, 1), -900), ''), 'Dirt': (g.sc('Mugre fuerza', 0.25, 420), ''), 'N': (gr, 'R'), 'C2': (c2, 'RGB'), 'Tint2': (g.vec('Tint picado', (0.16, 0.155, 0.145, 1), 800), ''), 'Mk': (mk, 'R'), 'K': (k, '')}, -600, -700)
    g.out(bc, P.MP_BASE_COLOR)
    nm = g.code('float4 q = lerp(A, B, saturate(Mk * K)); float a = q.y * 2 - 1, b = q.w * 2 - 1; float c = (a + b) * 0.5 * F, d = (a - b) * 0.5 * F; return normalize(float3(c, d, max(1 - abs(c) - abs(d), 0.05)));', 3, {'A': (no, 'RGBA'), 'B': (n2, 'RGBA'), 'Mk': (mk, 'R'), 'K': (k, ''), 'F': (g.sc('Normal Strength', 1.0, -200), '')}, -600, -300); g.out(nm, P.MP_NORMAL)
    ro = g.code('float q = saturate(lerp(A.x * Mul, 0.25, saturate(Mk * K))); return clamp(sqrt(sqrt(2 / (1 + exp2(12 * q)))), 0.05, 1);', 1, {'A': (no, 'RGBA'), 'Mk': (mk, 'R'), 'K': (k, ''), 'Mul': (g.sc('Gloss Scale', 1.0, -100), '')}, -600, 0); g.out(ro, P.MP_ROUGHNESS)
    ao = g.code('return lerp(1.0, A.z, 0.8);', 1, {'A': (no, 'RGBA')}, -600, 200); g.out(ao, P.MP_AMBIENT_OCCLUSION); g.out(g.sc('Metallic', 0.0, 1950), P.MP_METALLIC); g.out(g.sc('Specular', 0.35, 2050), P.MP_SPECULAR); return g.done()
def m_paint():
    g = G('M_RG_Pintura', material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    w = g.n(E.MaterialExpressionWorldPosition, -2100, 600); gu = g.code(WPUV, 2, {'W': (w, ''), 'S': (g.sc('Wear Scale', 0.0045, 720), '')}, -1700, 600); g2 = g.code(WPUV, 2, {'W': (w, ''), 'S': (g.sc('Wear Scale 2', 0.0011, 820), '')}, -1700, 850)
    a = g.tex('Mascara', T('RG_pintura'), ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 0); n1 = g.tex('Desgaste', T('RG_pintura'), ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 400, (gu, '')); n2 = g.tex('Desgaste 2', T('RG_pintura'), ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 700, (g2, '')); sw = g.n(E.MaterialExpressionStaticSwitchParameter, -900, 0, parameter_name='UsarMascara', default_value=False); g.c(a, 'R', sw, 'True'); g.c(g.n(E.MaterialExpressionConstant, -1100, 150, r=1.0), '', sw, 'False')
    ct = g.tex('Color', T('RG_cinta_piso'), ST.SAMPLERTYPE_COLOR, -500); cs = g.n(E.MaterialExpressionStaticSwitchParameter, -900, -400, parameter_name='UsarColor', default_value=False); g.c(ct, 'RGB', cs, 'True'); g.c(g.n(E.MaterialExpressionConstant3Vector, -1100, -300, constant=unreal.LinearColor(1, 1, 1, 1)), '', cs, 'False')
    bc = g.code('return C * Tint * lerp(0.72, 1.06, N);', 3, {'C': (cs, ''), 'Tint': (g.vec('Tint', (0.3, 0.02, 0.015, 1), -700), ''), 'N': (n2, 'R')}, -600, -500); g.out(bc, P.MP_BASE_COLOR)
    op = g.code('return saturate(Mk) * Op * lerp(1.0, saturate(N * 1.1) * saturate(N2 + 0.45), Wear);', 1, {'Mk': (sw, ''), 'Op': (g.sc('Opacity', 0.92, 1000), ''), 'N': (n1, 'R'), 'N2': (n2, 'R'), 'Wear': (g.sc('Wear', 0.6, 1100), '')}, -600, 300); g.out(op, P.MP_OPACITY)
    g.out(g.sc('Rough', 0.62, 1200), P.MP_ROUGHNESS); return g.done()
def m_glass():
    g = G('M_RG_Vidrio', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_THIN_TRANSLUCENT, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING, two_sided=False)
    o = g.n(E.MaterialExpressionThinTranslucentMaterialOutput, -600, 500); g.c(g.vec('Transmitancia', (0.20, 0.42, 0.36, 1), -600), '', o, 'TransmittanceColor')
    w = g.n(E.MaterialExpressionWorldPosition, -2100, 600); gu = g.code('return float2(W.x, W.z) * 0.006;', 2, {'W': (w, '')}, -1700, 600); n = g.tex('Mugre', T('RG_pintura'), ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 500, (gu, ''))
    g.out(g.vec('Tint', (0.012, 0.040, 0.034, 1), -300), P.MP_BASE_COLOR); g.out(g.code('return O * lerp(1.3, 0.8, N);', 1, {'O': (g.sc('Opacity', 0.10, 100), ''), 'N': (n, 'R')}, -600, 100), P.MP_OPACITY); g.out(g.sc('Rough', 0.06, 200), P.MP_ROUGHNESS); g.out(g.sc('Specular', 0.45, 300), P.MP_SPECULAR); return g.done()
# los masters solo se rehacen a pedido (RG_MASTERS=1): vaciar el grafo de un material ya cargado a veces voltea el editor ("!IsRooted()")
def master(name, build): p = FE + '/Materials/' + name; return build() if os.environ.get('RG_MASTERS') or not eal.does_asset_exist(p) else unreal.load_asset(p)
MR, MP_, MV = master('M_RG', m_rg), master('M_RG_Pintura', m_paint), master('M_RG_Vidrio', m_glass); MF, MC = unreal.load_asset(FE + '/Materials/M_FE'), unreal.load_asset(FE + '/Materials/M_FE_Card')

# ---------------------------------------------------------------- instancias
def inst(name, parent, sc={}, ve={}, tx={}, sw={}):
    p = FE + '/Materials/MI_' + name; writable(p)
    mi = unreal.load_asset(p) if eal.does_asset_exist(p) else at.create_asset('MI_' + name, FE + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, parent)
    for k, v in sc.items(): M.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in ve.items(): M.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*(v if len(v) == 4 else (*v, 1))))
    for k, v in tx.items():
        t = T(v)
        if not t: L('falta textura', name, v); continue
        M.set_material_instance_texture_parameter_value(mi, k, t)
    for k, v in sw.items(): M.set_material_instance_static_switch_parameter_value(mi, k, v)
    M.update_material_instance(mi); eal.save_loaded_asset(mi, False); return mi
def tri(n, s='_c'): return dict(Color=n + s, Normal=n + '_n', Gloss=n + '_g')
gris = lambda v, b=0.0: (v, v * (1 + b * .3), v * (1 + b))
fm = json.load(open(SRC + '../frontend/manifest.json'))['materials']; RUB, PAN = fm['xmaterial_20149a042055eaa1']['tex'], fm['xmaterial_2926e1fd8ba5571f']['tex']
CLEAN, HEAVY, STEEL, GALV, RUBB = KI + 'metal_painted_clean_01', KI + 'paint_metal_heavy', KI + 'metal_steel_painted', BR + 'un_metal_galvanized_bare_01', BR + 'rubber_sheet_scratched'
SLOT = {}
def add(slot, name, *a, **k): inst(name, *a, **k); SLOT[slot] = 'MI_' + name
for s, v in (('a', 0.52), ('b', 0.575), ('c', 0.47)): add('rg_goma_' + s, 'rg_goma_' + s, MR, {'Gloss Scale': 0.65, 'Mugre fuerza': 0.20, 'Normal Strength': 0.8}, {'Tint': gris(v, 0.10)}, {'Color': RUB['0x0'], 'NOG': RUB['0x4']})
for s, v in (('', 0.27), ('_alta', 0.165)): add('rg_pantalla' + s, 'rg_pantalla%s_plaster' % s, MR, {'Gloss Scale': 0.7, 'Mugre fuerza': 0.20, 'Picado': 0.55, 'Picado Tiling': 2.7}, {'Tint': gris(v, 0.09)}, {'Color': PAN['0x0'], 'NOG': PAN['0x4']})
CAR = [fm['xmaterial_' + k]['tex'] for k in ('399c42f9092d4df8', '4400d752510dd069')]
for s, q in zip('ab', CAR): add('rg_carro_' + s, 'rg_carro_%s_metal' % s, MR, {'Gloss Scale': 0.9, 'Mugre fuerza': 0.3, 'Metallic': 0.35}, {'Tint': gris(0.36, 0.10)}, {'Color': q['0x0'], 'NOG': q['0x4']})
add('rg_acero', 'rg_acero_steel', MF, {'Tiling': 0.8, 'Gloss Scale': 1.0, 'Normal Strength': 0.35}, {'Tint': (0.030, 0.037, 0.043)}, tri(HEAVY))
add('rg_tubo', 'rg_tubo_metal', MF, {'Tiling': 1.0, 'Gloss Scale': 1.25}, {'Tint': gris(0.05, 0.1)}, tri(HEAVY))
add('rg_acero_claro', 'rg_metal_claro', MF, {'Tiling': 0.7, 'Gloss Scale': 1.0}, {'Tint': gris(0.30, 0.03)}, tri(STEEL, '_cs'))
add('rg_listel', 'rg_listel_metal', MF, {'Tiling': 0.5}, {'Tint': gris(0.42, 0.03)}, tri(STEEL, '_cs'))
add('rg_chapa', 'rg_chapa_metal', MF, {'Tiling': 0.6}, {'Tint': gris(0.20, 0.06)}, tri(STEEL, '_cs'))
add('rg_panel', 'rg_panel_metal', MF, {'Tiling': 0.6}, {'Tint': gris(0.33, 0.06)}, tri(CLEAN))
add('rg_gabinete', 'rg_gabinete_metal', MF, {'Tiling': 0.5, 'Gloss Scale': 0.75, 'Normal Strength': 0.3}, {'Tint': (0.075, 0.082, 0.088)}, tri(HEAVY)); add('rg_lona', 'rg_lona_sand', MF, {'Tiling': 1.6, 'Gloss Scale': 0.8, 'Normal Strength': 0.35, 'Specular': 0.3}, {'Tint': (0.062, 0.070, 0.066)}, dict(Color=CLEAN + '_c', Normal=KI + 'fabric_truck_cargo_cover_01_n', Gloss=CLEAN + '_g'))
add('rg_espuma', 'rg_espuma', MF, {'Tiling': 2.0, 'Gloss Scale': 0.3, 'Specular': 0.15}, {'Tint': gris(0.55)}, tri(RUBB))
add('rg_pantalla_neg', 'rg_pantallita_metal', MF, {'Gloss Scale': 1.6}, {'Tint': gris(0.012)}, tri(CLEAN))
add('rg_repisa', 'rg_repisa_metal', MF, {'Tiling': 1.0, 'Gloss Scale': 1.2, 'Normal Strength': 0.4}, {'Tint': gris(0.045, 0.08)}, tri(HEAVY)); add('rg_filo', 'rg_filo_metal', MF, {'Gloss Scale': 1.2}, {'Tint': gris(0.85)}, tri(CLEAN))
add('rg_goma_borde', 'rg_goma_borde', MF, {'Tiling': 1.0, 'Gloss Scale': 0.9}, {'Tint': (4.2, 4.6, 4.7)}, tri(RUBB)); add('rg_malla', 'rg_malla', MF, {'Tiling': 1.0, 'Specular': 0.4}, {'Tint': gris(1.5)}, dict(Color='RG_malla_c', Normal='RG_malla_n', Gloss='RG_malla_g'))
add('rg_canto', 'rg_canto_glass', MF, {'Gloss Scale': 1.3}, {'Tint': (0.30, 0.52, 0.45)}, tri(CLEAN)); add('rg_vidrio', 'rg_vidrio_glass', MV, {}, {'Transmitancia': (0.235, 0.375, 0.325)})
for s, v in (('franja', 0.5), ('cinta', 0.9)): add('rg_' + s, 'rg_%s_metal' % s, MF, {'Normal Strength': 0.0, 'Gloss Scale': 0.9}, {'Tint': gris(v)}, {'Color': 'RG_' + s, 'Gloss': CLEAN + '_g'})
add('rg_junta', 'rg_junta', MF, {'Gloss Scale': 0.3, 'Specular': 0.1}, {'Tint': gris(0.01)}, tri(CLEAN)); add('rg_placa', 'rg_placa_plaster', MF, {'Tiling': 1.2, 'Gloss Scale': 0.6}, {'Tint': gris(0.40, 0.10)}, tri(KI + 'plaster_painted_white_01')); add('rg_difusor', 'rg_difusor_metal', MF, {'Gloss Scale': 0.9}, {'Tint': gris(0.55, 0.10)}, tri(CLEAN))
# pisos (cajas con proyeccion por mundo: UV en metros de rg_piso)
add('rg_piso_tunel', 'rg_piso_tunel', MF, {'Tiling': 0.36, 'Gloss Scale': 1.0}, {'Tint': (0.60, 0.596, 0.592)}, tri(BR + 'concrete_smooth_cracked_01')); add('rg_piso_sala', 'rg_piso_sala', MF, {'Tiling': 0.33, 'Gloss Scale': 1.35}, {'Tint': (0.52, 0.555, 0.55)}, tri(BR + 'concrete_smooth_cracked_01'))
# calcomanias
ROJO = (0.62, 0.150, 0.145)
inst('rg_dec_franja', MP_, {'Wear': 0.35, 'Opacity': 0.95}, {'Tint': ROJO}); inst('rg_dec_piso_rojo', MP_, {'Wear': 0.4, 'Opacity': 0.92, 'Rough': 0.5}, {'Tint': (0.25, 0.090, 0.084)}); inst('rg_dec_blanco', MP_, {'Wear': 0.75}, {'Tint': (0.72, 0.73, 0.72)})
inst('rg_dec_mugre', MP_, {'Wear': 1.0, 'Opacity': 0.24, 'Rough': 0.8, 'Wear Scale': 0.0032, 'Wear Scale 2': 0.0123}, {'Tint': (0.13, 0.12, 0.11)}); inst('rg_dec_mugre_sala', MP_, {'Wear': 1.0, 'Opacity': 0.18, 'Rough': 0.35, 'Wear Scale': 0.0041, 'Wear Scale 2': 0.013}, {'Tint': (0.30, 0.31, 0.31)})
inst('rg_dec_cinta', MP_, {'Wear': 0.35}, {'Tint': (1, 1, 1)}, {'Color': 'RG_cinta_piso'}, {'UsarColor': True})
for s in ('1', '2', '3', '10', '25', '50'): inst('rg_dec_' + s, MP_, {'Wear': 0.45, 'Opacity': 0.85}, {'Tint': (0.80, 0.81, 0.80)}, {'Mascara': 'RG_num_' + s}, {'UsarMascara': True})
# los de IW que leian el alfa como metal: textura ya corregida, solo refrescar
L('materiales', len(SLOT))

# ---------------------------------------------------------------- mallas
if ONLY != 'mat':
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.OBJ 0'); tasks = []
    for me in man['meshes']:
        ui = unreal.FbxImportUI(); writable(FE + '/Meshes/' + me['name'])
        for a, b in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items(): ui.set_editor_property(a, b)
        sd = ui.static_mesh_import_data
        for a, b in dict(combine_meshes=True, generate_lightmap_u_vs=False, auto_generate_collision=False, remove_degenerates=True, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, build_nanite=False).items(): sd.set_editor_property(a, b)
        t = unreal.AssetImportTask(); t.filename = SRC + 'meshes/' + me['name'] + '.obj'; t.destination_path = FE + '/Meshes'; t.destination_name = me['name']; t.automated = True; t.replace_existing = True; t.save = False; t.options = ui; tasks.append(t)
    at.import_asset_tasks(tasks)
for me in man['meshes']:
    sm = unreal.load_asset(FE + '/Meshes/' + me['name'])
    if not isinstance(sm, unreal.StaticMesh): L('FALLO', me['name']); continue
    writable(FE + '/Meshes/' + me['name']); ss = sm.get_editor_property('static_materials'); new = []
    for s in ss:
        nm = str(s.material_slot_name); nm = nm[:-3] if nm.endswith('Mat') else nm; k = nm if nm in me['mats'] else max((q for q in me['mats'] if nm.startswith(q)), key=len, default=None)
        if not k: L('slot?', me['name'], nm)
        else: s.set_editor_property('material_interface', unreal.load_asset(FE + '/Materials/' + SLOT.get(k, 'MI_' + k)))
        new.append(s)
    ns = sm.get_editor_property('nanite_settings'); ns.set_editor_property('enabled', me['name'] == 'rg_muro'); sm.set_editor_property('nanite_settings', ns)
    sm.set_editor_property('static_materials', new); sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE); eal.save_loaded_asset(sm, False)
    b = sm.get_bounding_box(); L('malla', me['name'], [round(q) for q in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)], len(new), 'ranuras')
# las mallas de IW del campo (mesas, valijas, rieles, bultos) habian quedado con el material a cuadros de Unreal: cada ranura lleva el nombre de su material
for p in eal.list_assets(FE + '/Meshes', False):
    sm = unreal.load_asset(p); hit = 0
    if not isinstance(sm, unreal.StaticMesh): continue
    ss = sm.get_editor_property('static_materials'); new = []
    for s in ss:
        i = s.material_interface; nm = str(s.material_slot_name); nm = nm[:-3] if nm.endswith('Mat') else nm; q = FE + '/Materials/MI_' + nm
        if (not i or i.get_name() == 'WorldGridMaterial') and nm.startswith('xmaterial'):
            if eal.does_asset_exist(q): s.set_editor_property('material_interface', unreal.load_asset(q)); hit += 1
            else: L('sin instancia', sm.get_name(), nm)
        new.append(s)
    if hit: writable(p.split('.')[0]); sm.set_editor_property('static_materials', new); eal.save_loaded_asset(sm, False); L('a cuadros -> su material', sm.get_name(), hit)
L('FIN')

"""Materiales de los dos origenes del nivel frontend (commandlet):
  1) mp_frontend10 (menu real de MW19): master propio M_FE + calcomanias M_FE_Decal + fondos pintados M_FE_Card, una instancia por material.
  2) campo de tiro de MWII/MWIII (Saved/MapImport/frontend, fe_convert.py): texturas, instancias de IW9_Base y mallas.
Las mallas de mp_frontend10 se importan despues con ue_import_map.py (MAPIMPORT_MAP=mp_frontend10, MAPIMPORT_PHASES=meshes).
"""
import unreal, json, os, re
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; E = unreal; ST = unreal.MaterialSamplerType
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/', '/Game/Maps/mp_frontend10', '/Game/Maps/frontend'], True)
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/'
F10 = '/Game/Maps/mp_frontend10'; FE = '/Game/Maps/frontend'
SRC10 = 'D:/Unreal Assets/Lobby Walking 10 - mp_frontend10/exported_maps/modern_warfare_4/mp_frontend10_mats.json'
L = lambda *a: unreal.log_warning('[FE] ' + ' '.join(str(x) for x in a))
safe = lambda n: re.sub(r'[^A-Za-z0-9_]', '_', n)
def writable(p):
    f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p[len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
def new_mat(name, folder=FE + '/Materials'):
    p = folder + '/' + name; writable(p)
    if eal.does_asset_exist(p):
        m = unreal.load_asset(p)
        for _ in range(8): M.delete_all_material_expressions(m)
        return m
    return at.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
def inst(name, folder, parent):
    p = folder + '/' + name; writable(p)
    mi = unreal.load_asset(p) if eal.does_asset_exist(p) else at.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, parent); return mi

class G:
    def __init__(s, m): s.m = m
    def n(s, c, x, y, **k):
        e = M.create_material_expression(s.m, c, x, y)
        for a, v in k.items(): e.set_editor_property(a, v)
        return e
    def c(s, a, ao, b, bi):
        if not M.connect_material_expressions(a, ao, b, bi): unreal.log_error('[FE] no conecta %s.%s -> %s.%s' % (a.get_name(), ao, b.get_name(), bi))
    def p(s, a, ao, prop):
        if not M.connect_material_property(a, ao, prop): unreal.log_error('[FE] propiedad %s' % prop)
    def tex(s, n, t, st, y): return s.n(E.MaterialExpressionTextureSampleParameter2D, -1200, y, parameter_name=n, texture=t, sampler_type=st, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    def sc(s, n, v, y): return s.n(E.MaterialExpressionScalarParameter, -1200, y, parameter_name=n, default_value=v)
    def vec(s, n, v, y): return s.n(E.MaterialExpressionVectorParameter, -1200, y, parameter_name=n, default_value=unreal.LinearColor(*v))
    def mul(s, a, ao, b, bo, x, y):
        e = s.n(E.MaterialExpressionMultiply, x, y); s.c(a, ao, e, 'A'); s.c(b, bo, e, 'B'); return e
GLOSS = 'float g=saturate(Gloss*Mul); float r=pow(2.0/(1.0+exp2(12.0*g)),0.25); return saturate(r*RMul);'   # mismo gloss que IW9_Base (k = 12)

T10 = {a.split('/')[-1].split('.')[0]: a for a in eal.list_assets(F10 + '/Textures', False)}
def t10(n): return unreal.load_asset(T10[n]) if n in T10 else None
dc, dn, dg, dr = t10('concrete_polished_01_c'), t10('concrete_polished_01_n'), t10('concrete_polished_01_g'), t10('concrete_stain_01_dec_r')

def surface(m, decal):
    g = G(m)
    if decal:
        m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL); m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    uv = g.n(E.MaterialExpressionTextureCoordinate, -1700, 0); tl = g.sc('Tiling', 1.0, 100); uvs = g.mul(uv, '', tl, '', -1450, 0)
    col = g.tex('Color', dc, ST.SAMPLERTYPE_COLOR, -500); nr = g.tex('Normal', dn, ST.SAMPLERTYPE_NORMAL, -200); gl = g.tex('Gloss', dg, ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 100)
    for t in (col, nr, gl): g.c(uvs, '', t, 'UVs')
    tint = g.vec('Tint', (1, 1, 1, 1), -700); bc = g.mul(col, 'RGB', tint, '', -700, -600)
    # contraste de la textura alrededor de su media: el hormigon del menu de MW19 es oscuro con manchas marcadas
    g.p(bc, '', P.MP_BASE_COLOR)
    fl = g.n(E.MaterialExpressionConstant3Vector, -900, -150, constant=unreal.LinearColor(0, 0, 1, 1)); ns = g.sc('Normal Strength', 1.0, -50)
    ln = g.n(E.MaterialExpressionLinearInterpolate, -700, -200); g.c(fl, '', ln, 'A'); g.c(nr, 'RGB', ln, 'B'); g.c(ns, '', ln, 'Alpha'); g.p(ln, '', P.MP_NORMAL)
    ro = g.n(E.MaterialExpressionCustom, -700, 100, code=GLOSS, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description='GlossIW')
    ins = []
    for n in ('Gloss', 'Mul', 'RMul'):
        i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    ro.set_editor_property('inputs', ins); g.c(gl, 'R', ro, 'Gloss'); g.c(g.sc('Gloss Scale', 1.0, 250), '', ro, 'Mul'); g.c(g.sc('Roughness Scale', 1.0, 330), '', ro, 'RMul'); g.p(ro, '', P.MP_ROUGHNESS)
    if decal:
        rv = g.tex('Reveal', dr, ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 500); g.c(uvs, '', rv, 'UVs'); g.p(g.mul(rv, 'R', g.sc('Opacity', 1.0, 700), '', -700, 500), '', P.MP_OPACITY)
    else:
        sw = g.n(E.MaterialExpressionStaticSwitchParameter, -700, 450, parameter_name='Metal en alpha', default_value=False)
        ze = g.n(E.MaterialExpressionConstant, -900, 520, r=0.0); g.c(col, 'A', sw, 'True'); g.c(ze, '', sw, 'False')
        mx = g.n(E.MaterialExpressionMax, -500, 450); g.c(sw, '', mx, 'A'); g.c(g.sc('Metallic', 0.0, 600), '', mx, 'B'); g.p(mx, '', P.MP_METALLIC)
        g.p(g.sc('Specular', 0.5, 750), '', P.MP_SPECULAR)
        m.set_editor_property('used_with_nanite', True) if 'used_with_nanite' in dir(m) else None
        try: M.set_base_material_usage(m, unreal.MaterialUsage.MATUSAGE_NANITE)
        except Exception as e: L('nanite', e)
    M.recompile_material(m); eal.save_loaded_asset(m, False); return m
def card(m):                 # fondos pintados: ya traen su luz, van sin iluminar
    g = G(m); m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT); m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED); m.set_editor_property('two_sided', True)
    col = g.tex('Color', dc, ST.SAMPLERTYPE_COLOR, -300); tint = g.vec('Tint', (1, 1, 1, 1), -500); a = g.mul(col, 'RGB', tint, '', -800, -400)
    g.p(g.mul(a, '', g.sc('Brillo', 1.0, 0), '', -500, -300), '', P.MP_EMISSIVE_COLOR)
    rv = g.tex('Reveal', dr, ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 200); sw = g.n(E.MaterialExpressionStaticSwitchParameter, -700, 200, parameter_name='UseReveal', default_value=False)
    g.c(rv, 'R', sw, 'True'); g.c(g.n(E.MaterialExpressionConstant, -900, 350, r=1.0), '', sw, 'False'); g.p(sw, '', P.MP_OPACITY_MASK)
    M.recompile_material(m); eal.save_loaded_asset(m, False); return m
mS, mD, mC = surface(new_mat('M_FE'), False), surface(new_mat('M_FE_Decal'), True), card(new_mat('M_FE_Card'))

mats = json.load(open(SRC10)); man = json.load(open(SAVED + 'mp_frontend10/manifest.json'))
CARD = ('do_back_plate', 'military_frontend_gunrange_01', 'black_solid', 'unlit')
LOOK = {   # tintes que en MW19 son constantes del material y el exportador no trae
    'concrete_polished_01_ssr_dark_frontend': dict(Tint=(0.16, 0.16, 0.165), **{'Gloss Scale': 1.5}),
    'concrete_polished_01_ssr_dark_frontend_2': dict(Tint=(0.16, 0.16, 0.165), **{'Gloss Scale': 1.5}),
    'concrete_polished_01_ssr_dark_frontend_store': dict(Tint=(0.13, 0.13, 0.135), **{'Gloss Scale': 1.5}),
    'concrete_polished_01_frontend': dict(Tint=(0.22, 0.22, 0.225)),
    'micro_wood_maple_01': dict(Tint=(0.30, 0.19, 0.11)),
    'drywall_wallpaper_02_tan': dict(Tint=(0.42, 0.34, 0.25)), '28n': dict(Tint=(0.42, 0.34, 0.25)),
}
used = sorted({r for me in man['meshes'] for r in me['mats_raw']}); n = 0
for r in used:
    v = mats.get(r) or {}; tx = {k: safe(x['Name']) for k, x in v.get('Textures', {}).items()}; tech = v.get('TechSet', '').split('_'); kind = tech[3] if len(tech) > 3 else 'rpl'
    is_card = r.startswith(CARD) and not r.endswith('holder'); is_dec = kind in ('bad', 'bar') and not is_card and 'mag_glass' not in r
    mi = inst('MI_' + safe(r), F10 + '/Materials', mC if is_card else mD if is_dec else mS)
    c, nm, gl, rv = (t10(tx.get(k, '')) for k in ('colorMap', 'normalMap', 'glossMap', 'revealMap'))
    if c: M.set_material_instance_texture_parameter_value(mi, 'Color', c)
    if rv: M.set_material_instance_texture_parameter_value(mi, 'Reveal', rv)
    if is_card: M.set_material_instance_static_switch_parameter_value(mi, 'UseReveal', rv is not None)
    else:
        if nm: M.set_material_instance_texture_parameter_value(mi, 'Normal', nm)
        else: M.set_material_instance_scalar_parameter_value(mi, 'Normal Strength', 0.0)
        if gl: M.set_material_instance_texture_parameter_value(mi, 'Gloss', gl)
        if not is_dec: M.set_material_instance_static_switch_parameter_value(mi, 'Metal en alpha', tx.get('colorMap', '').endswith('_cs'))
    for k, val in LOOK.get(r, {}).items():
        if isinstance(val, tuple): M.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*val, 1))
        else: M.set_material_instance_scalar_parameter_value(mi, k, val)
    M.update_material_instance(mi); eal.save_loaded_asset(mi, False); n += 1
L('instancias mp_frontend10', n)

# ---------------------------------------------------------------- campo de tiro MWII/MWIII
fm = json.load(open(SAVED + 'frontend/manifest.json')); base = unreal.load_asset('/IWToUE/Shading/IW/IW9/IW9_Base')
L('IW9_Base texturas', [str(x) for x in M.get_texture_parameter_names(base)], 'blend', base.get_editor_property('blend_mode'))
tasks = []
for i, role in fm['textures'].items():
    if eal.does_asset_exist(FE + '/Textures/' + i): continue
    t = unreal.AssetImportTask(); t.filename = SAVED + 'frontend/textures/' + i + '.tga'; t.destination_path = FE + '/Textures'; t.destination_name = i; t.automated = True; t.save = False; tasks.append((t, role))
at.import_asset_tasks([t for t, _ in tasks])
for t, role in tasks:
    x = unreal.load_asset(FE + '/Textures/' + t.destination_name)
    if not x: L('sin textura', t.destination_name); continue
    x.set_editor_property('srgb', role != 'nog'); x.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7); x.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD); eal.save_loaded_asset(x, False)
for k, v in fm['materials'].items():
    mi = inst('MI_' + k, FE + '/Materials', base)
    for s in ('0x0', '0x4', '0xC'):
        i = v['tex'].get(s)
        if i and i.startswith('ximage'): M.set_material_instance_texture_parameter_value(mi, 'unk_semantic_' + s, unreal.load_asset(FE + '/Textures/' + i))
    M.set_material_instance_scalar_parameter_value(mi, 'Default Spec', 0.0)
    M.update_material_instance(mi); eal.save_loaded_asset(mi, False)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.OBJ 0')
tasks = []
for me in fm['meshes']:
    ui = unreal.FbxImportUI()
    for a, b in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items(): ui.set_editor_property(a, b)
    sd = ui.static_mesh_import_data
    for a, b in dict(combine_meshes=True, generate_lightmap_u_vs=False, auto_generate_collision=False, remove_degenerates=True, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, build_nanite=False).items(): sd.set_editor_property(a, b)
    t = unreal.AssetImportTask(); t.filename = SAVED + 'frontend/meshes/' + me['name'] + '.obj'; t.destination_path = FE + '/Meshes'; t.destination_name = me['name']; t.automated = True; t.replace_existing = True; t.save = False; t.options = ui; tasks.append(t)
at.import_asset_tasks(tasks)
for me in fm['meshes']:
    sm = unreal.load_asset(FE + '/Meshes/' + me['name'])
    if not isinstance(sm, unreal.StaticMesh): L('FALLO', me['name']); continue
    ss = sm.get_editor_property('static_materials')
    for s in ss:
        nm = str(s.material_slot_name); nm = nm[:-3] if nm.endswith('Mat') else nm; k = next((q for q in me['mats'] if nm.startswith(q)), None)
        if not k: L('slot?', me['name'], nm)
        else: s.set_editor_property('material_interface', unreal.load_asset(FE + '/Materials/MI_' + k))
    sm.set_editor_property('static_materials', ss); sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE); eal.save_loaded_asset(sm, False)
    b = sm.get_bounding_box(); L('malla', me['name'], [round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)], [round(v) for v in me['min'] + me['max']])
L('FIN')

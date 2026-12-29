"""Importa la utileria de props_convert.py a /Game/Maps/frontend/{Textures,Materials,Meshes} (commandlet)."""
import unreal, json, os
M = unreal.MaterialEditingLibrary; eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/', '/Game/Maps/frontend', '/Game/Maps/mp_frontend10'], True)
SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'MapImport/fe_props/'
FE = '/Game/Maps/frontend'; F10 = '/Game/Maps/mp_frontend10'
L = lambda *a: unreal.log_warning('[FE] ' + ' '.join(str(x) for x in a))
def writable(p):
    f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + p[len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
def inst(name, parent):
    p = FE + '/Materials/' + name; writable(p)
    mi = unreal.load_asset(p) if eal.does_asset_exist(p) else at.create_asset(name, FE + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, parent); return mi
man = json.load(open(SRC + 'manifest.json')); tasks = []
for i, role in man['textures'].items():
    if eal.does_asset_exist(FE + '/Textures/' + i): continue
    t = unreal.AssetImportTask(); t.filename = SRC + 'textures/' + i + '.tga'; t.destination_path = FE + '/Textures'; t.destination_name = i; t.automated = True; t.save = False; tasks.append((t, role))
at.import_asset_tasks([t for t, _ in tasks])
TC = unreal.TextureCompressionSettings; TG = unreal.TextureGroup
for t, role in tasks:
    x = unreal.load_asset(FE + '/Textures/' + t.destination_name)
    if not x: L('sin textura', t.destination_name); continue
    x.set_editor_property('compression_settings', TC.TC_NORMALMAP if role == 'normal' else TC.TC_DEFAULT if role == 'color' and 'crate01' in t.destination_name else TC.TC_BC7)
    x.set_editor_property('srgb', role == 'color'); x.set_editor_property('lod_group', TG.TEXTUREGROUP_WORLD_NORMAL_MAP if role == 'normal' else TG.TEXTUREGROUP_WORLD); eal.save_loaded_asset(x, False)
BASE = {k: unreal.load_asset('/IWToUE/Shading/IW/%s/%s_Base' % (k.upper(), k.upper())) for k in ('iw8', 'iw9', 't10')}; BASE['t7'] = unreal.load_asset(FE + '/Materials/M_FE')
def f10(n): return unreal.load_asset(F10 + '/Textures/' + n)
OLIVA, GOMA = (0.105, 0.10, 0.055), (0.05, 0.05, 0.052)
for k, v in man['materials'].items():
    mi = inst('MI_' + k, BASE[v['kind']]); tx = {s: unreal.load_asset(FE + '/Textures/' + i) for s, i in v['tex'].items() if i}
    if v['kind'] == 't7':
        if 'color' in tx: M.set_material_instance_texture_parameter_value(mi, 'Color', tx['color'])
        if 'normal' in tx: M.set_material_instance_texture_parameter_value(mi, 'Normal', tx['normal'])
        else: M.set_material_instance_scalar_parameter_value(mi, 'Normal Strength', 0.0)
        M.set_material_instance_scalar_parameter_value(mi, 'Gloss Scale', 0.7)
        if 'jerrycan' in k:          # el bidon viene rojo y con mezcla de capas de BO3: pintura verde oliva gastada
            M.set_material_instance_texture_parameter_value(mi, 'Color', f10('concrete_polished_01_c')); M.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(OLIVA[0] * 1.9, OLIVA[1] * 1.9, OLIVA[2] * 1.9, 1)); M.set_material_instance_scalar_parameter_value(mi, 'Gloss Scale', 1.0)
        if 'spool' in k: M.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(*GOMA, 1))
    else:
        for s, t in tx.items(): M.set_material_instance_texture_parameter_value(mi, 'unk_semantic_' + s, t)
        M.set_material_instance_scalar_parameter_value(mi, 'Default Spec', 0.0)
    M.update_material_instance(mi); eal.save_loaded_asset(mi, False)
# telas y redes con recorte y tinte: en MW19 el color sale de constantes del material que el exportador no trae
def tela(name, src, tint, reveal):
    p = FE + '/Materials/M_FE_Tela'
    if not eal.does_asset_exist(p):
        m = at.create_asset('M_FE_Tela', FE + '/Materials', unreal.Material, unreal.MaterialFactoryNew()); E = unreal; ST = unreal.MaterialSamplerType; P = unreal.MaterialProperty
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED); m.set_editor_property('two_sided', True); m.set_editor_property('opacity_mask_clip_value', 0.4)
        def tx(n, st, y, t):
            e = M.create_material_expression(m, E.MaterialExpressionTextureSampleParameter2D, -900, y); e.set_editor_property('parameter_name', n); e.set_editor_property('sampler_type', st); e.set_editor_property('texture', t); return e
        T = src[0] + '/Textures/' + src[1]; c = tx('Color', ST.SAMPLERTYPE_COLOR, -300, unreal.load_asset(T + '_c')); n = tx('Normal', ST.SAMPLERTYPE_NORMAL, 0, unreal.load_asset(T + '_n')); g = tx('Gloss', ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 300, unreal.load_asset(T + '_g')); r = tx('Reveal', ST.SAMPLERTYPE_LINEAR_GRAYSCALE, 600, unreal.load_asset(T + '_r'))
        v = M.create_material_expression(m, E.MaterialExpressionVectorParameter, -900, -500); v.set_editor_property('parameter_name', 'Tint'); v.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
        mu = M.create_material_expression(m, E.MaterialExpressionMultiply, -500, -400); M.connect_material_expressions(c, 'RGB', mu, 'A'); M.connect_material_expressions(v, '', mu, 'B'); M.connect_material_property(mu, '', P.MP_BASE_COLOR); M.connect_material_property(n, 'RGB', P.MP_NORMAL)
        o = M.create_material_expression(m, E.MaterialExpressionOneMinus, -500, 300); M.connect_material_expressions(g, 'R', o, ''); M.connect_material_property(o, '', P.MP_ROUGHNESS)
        sw = M.create_material_expression(m, E.MaterialExpressionStaticSwitchParameter, -500, 600); sw.set_editor_property('parameter_name', 'UseReveal'); sw.set_editor_property('default_value', True); on = M.create_material_expression(m, E.MaterialExpressionConstant, -700, 750); on.set_editor_property('r', 1.0)
        M.connect_material_expressions(r, 'R', sw, 'True'); M.connect_material_expressions(on, '', sw, 'False'); M.connect_material_property(sw, '', P.MP_OPACITY_MASK)
        try: m.set_editor_property('used_with_nanite', True)      # sin la marca, en -game una malla Nanite sale a cuadros
        except Exception as e: L('nanite', e)
        M.recompile_material(m); eal.save_loaded_asset(m, False)
    mi = inst(name, unreal.load_asset(p)); T = src[0] + '/Textures/' + src[1]
    for k, s in (('Color', '_c'), ('Normal', '_n'), ('Gloss', '_g'), ('Reveal', '_r')):
        if eal.does_asset_exist(T + s): M.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(T + s))
    M.set_material_instance_static_switch_parameter_value(mi, 'UseReveal', reveal); M.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(*tint, 1)); M.update_material_instance(mi); eal.save_loaded_asset(mi, False)
tela('MI_FE_RedCamuflaje', ('/Game/Maps/mp_killhouse', 'fabric_camo_netting_desert_01'), (0.20, 0.185, 0.10), True)
tela('MI_FE_LonaVerde', ('/Game/Maps/mp_m_king', 'un_building_tarp_construction'), (0.10, 0.16, 0.12), False)
tela('MI_FE_LonaGris', ('/Game/Maps/mp_m_king', 'un_building_tarp_construction'), (0.24, 0.25, 0.26), False)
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
    ss = sm.get_editor_property('static_materials'); new = []
    for s in ss:
        nm = str(s.material_slot_name); nm = nm[:-3] if nm.endswith('Mat') else nm; k = max((q for q in me['mats'] if nm.startswith(q)), key=len, default=None) or next((q for q in me['mats'] if q.startswith(nm)), None)
        if not k: L('slot?', me['name'], nm)
        else: s.set_editor_property('material_interface', unreal.load_asset(FE + '/Materials/MI_' + k))
        new.append(s)
    ns = sm.get_editor_property('nanite_settings'); ns.set_editor_property('enabled', False); sm.set_editor_property('nanite_settings', ns)
    sm.set_editor_property('static_materials', new); sm.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE); eal.save_loaded_asset(sm, False)
    b = sm.get_bounding_box(); L('malla', me['name'], [round(q) for q in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
L('FIN')

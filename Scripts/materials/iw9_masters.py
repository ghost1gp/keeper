# Ghost (2026-12-27): masters de IW9 del plugin IWToUE. Ver Docs/IW9_MATERIALS.md. Respaldo: Saved/Backup_materials_1227.
#  - IW9_Base / IW9_Cloth: el metal sale del alpha de 0x0 (salida A explicita) y la curvatura de la normal suma rugosidad (sin chispas).
#    La normal y el gloss se corrigen en Shaders/NOGConvert.usf.
#  - IW9_Glass: antes opacidad = Fresnel(base = 0xC blanca) = 1 siempre (plastico negro opaco) y sin ViewmodelDepthScale. Se rehace:
#    capa fina ahumada (Glass Opacity) + reflejo especular entero (AlphaComposite) + el mismo WPO del viewmodel.
import unreal, os
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty; E = unreal
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/'], True)
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_plugins_dir()) + 'IWToUE/Content'
L = lambda s: unreal.log('[IW9M] ' + s)
def save(m):
    f = ROOT + m.get_path_name().split('.')[0][len('/IWToUE'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
    M.recompile_material(m); L('%s guardado=%s' % (m.get_name(), unreal.EditorAssetLibrary.save_loaded_asset(m, False)))
for n in ('IW9_Base', 'IW9_Cloth'):
    m = unreal.load_asset('/IWToUE/Shading/IW/IW9/' + n)
    lerp = M.get_material_property_input_node(m, P.MP_METALLIC); tex = M.get_inputs_for_material_expression(m, lerp)[0]
    L('%s metal: %s' % (n, M.connect_material_expressions(tex, 'A', lerp, 'A')))
    m.set_editor_property('normal_curvature_to_roughness', True)
    if not any(str(x) == 'Roughness Scale' for x in M.get_scalar_parameter_names(m)):   # ajuste por material (MP5 de MW19: mas pulida)
        r0 = M.get_material_property_input_node(m, P.MP_ROUGHNESS); ro = M.get_material_property_input_node_output_name(m, P.MP_ROUGHNESS)
        sc = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 900); sc.set_editor_property('parameter_name', 'Roughness Scale'); sc.set_editor_property('default_value', 1.0)
        mu = M.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 850)
        L('%s Roughness Scale %s %s %s' % (n, M.connect_material_expressions(r0, ro, mu, 'A'), M.connect_material_expressions(sc, '', mu, 'B'), M.connect_material_property(mu, '', P.MP_ROUGHNESS)))
    save(m)
def glass(path, pc, pn, po, dirt_k):
    g = unreal.load_asset(path)
    for _ in range(8):   # borra mientras recorre la lista: hay que repetir
        M.delete_all_material_expressions(g)
    for e in [x for x in unreal.ObjectIterator(unreal.MaterialExpression) if x.get_outer() == g or (x.get_outer() and x.get_outer().get_outer() == g)]: M.delete_material_expression(g, e)
    g.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ALPHA_COMPOSITE); g.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g.set_editor_property('two_sided', False); g.set_editor_property('used_with_skeletal_mesh', True); g.set_editor_property('use_material_attributes', False)
    N = lambda c, x, y: M.create_material_expression(g, c, x, y)
    def C(a, ao, b, bi):
        if not M.connect_material_expressions(a, ao, b, bi): unreal.log_error('[IW9M] no conecta %s.%s -> %s.%s' % (a.get_name(), ao, b.get_name(), bi))
    def T(n, tex, samp, y):
        e = N(E.MaterialExpressionTextureSampleParameter2D, -1200, y); e.set_editor_property('parameter_name', n); e.set_editor_property('texture', unreal.load_asset('/IWToUE/Shading/BaseTextures/' + tex)); e.set_editor_property('sampler_type', samp); return e
    def S(n, v, y):
        e = N(E.MaterialExpressionScalarParameter, -1200, y); e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', v); return e
    def Mul(a, ao, b, bo, x, y):
        e = N(E.MaterialExpressionMultiply, x, y); C(a, ao, e, 'A'); C(b, bo, e, 'B'); return e
    ST = unreal.MaterialSamplerType
    col = T(pc, '_black_color', ST.SAMPLERTYPE_COLOR, -600); nog = T(pn, '_identitypackednog', ST.SAMPLERTYPE_LINEAR_COLOR, -300); op = T(po, '_white_diffuse', ST.SAMPLERTYPE_COLOR, 0)
    tint = N(E.MaterialExpressionVectorParameter, -1200, -800); tint.set_editor_property('parameter_name', 'Glass Tint'); tint.set_editor_property('default_value', unreal.LinearColor(0.010, 0.010, 0.011, 1))
    dens = S('Glass Opacity', 0.22, 300); edge = S('Glass Edge Opacity', 0.55, 400); rmul = S('Glass Roughness', 1.0, 500); spec = S('Glass Specular', 0.5, 600); depth = S('ViewmodelDepthScale', 1.0, 700)
    cu = N(E.MaterialExpressionCustom, -800, -300); cu.set_editor_property('code', 'float3 N; NOGConvert(NOG, N, AmbientOcclusion, Roughness); return N;'); cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3); cu.set_editor_property('description', 'NOGConvert'); cu.set_editor_property('include_file_paths', ['/IWToUE/NOGConvert.usf'])
    i = unreal.CustomInput(); i.set_editor_property('input_name', 'NOG'); cu.set_editor_property('inputs', [i]); outs = []
    for n in ('AmbientOcclusion', 'Roughness'):
        o = unreal.CustomOutput(); o.set_editor_property('output_name', n); o.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1); outs.append(o)
    cu.set_editor_property('additional_outputs', outs); C(nog, 'RGBA', cu, 'NOG')
    fr = N(E.MaterialExpressionFresnel, -800, 350); fr.set_editor_property('exponent', 5.0); fr.set_editor_property('base_reflect_fraction', 0.0)
    lp = N(E.MaterialExpressionLinearInterpolate, -550, 300); C(dens, '', lp, 'A'); C(edge, '', lp, 'B'); C(fr, '', lp, 'Alpha')
    # remaches y suciedad de la tira: lo que tiene color en 0x0 es opaco (el plastico es negro puro)
    dirt = Mul(col, 'R', S('Glass Dirt', dirt_k, 200), '', -800, 150); mx = N(E.MaterialExpressionMax, -450, 200); C(lp, '', mx, 'A'); C(dirt, '', mx, 'B')
    sat = N(E.MaterialExpressionSaturate, -400, 260); C(mx, '', sat, ''); o = Mul(sat, '', op, 'R', -350, 250)
    add = N(E.MaterialExpressionAdd, -800, -650); C(col, 'RGB', add, 'A'); C(tint, '', add, 'B'); bc = Mul(add, '', o, '', -350, -550)
    wp = N(E.MaterialExpressionWorldPosition, -800, 700); wp.set_editor_property('world_position_shader_offset', unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    cam = N(E.MaterialExpressionCameraPositionWS, -800, 800); sub = N(E.MaterialExpressionSubtract, -600, 720); C(cam, '', sub, 'A'); C(wp, '', sub, 'B')
    om = N(E.MaterialExpressionOneMinus, -600, 850); C(depth, '', om, ''); w = Mul(sub, '', om, '', -350, 750)
    r = Mul(cu, 'Roughness', rmul, '', -350, 0); w.set_editor_property('desc', 'WPO')
    for a, ao, p in ((bc, '', P.MP_BASE_COLOR), (spec, '', P.MP_SPECULAR), (r, '', P.MP_ROUGHNESS), (o, '', P.MP_OPACITY), (cu, 'return', P.MP_NORMAL), (cu, 'AmbientOcclusion', P.MP_AMBIENT_OCCLUSION), (op, 'R', P.MP_OPACITY_MASK)):
        if not M.connect_material_property(a, ao, p): unreal.log_error('[IW9M] propiedad %s' % p)
    unreal.SystemLibrary.execute_console_command(None, 'cg_matWpo %s.%s' % (path, path.split('/')[-1]))
    save(g)
glass('/IWToUE/Shading/IW/IW9/IW9_Glass', 'unk_semantic_0x0', 'unk_semantic_0x4', 'unk_semantic_0xC', 90.0)
glass('/IWToUE/Shading/IW/IW8/IW8_Glass', 'unk_semantic_0x0', 'unk_semantic_0x9', 'unk_semantic_0x1B', 3.0)   # lente de la linterna MP5, reloj
L('fin')

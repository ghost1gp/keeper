# Ghost (2026-12-27, ronda 2): cuello de los maniquies y ventana del cargador AR15. Ver Docs/IW9_MATERIALS.md.
import unreal, os
M = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/'], True)
CONT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()); PLUG = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_plugins_dir()) + 'IWToUE/Content'
L = lambda s: unreal.log('[IW9P] ' + s)
def disk(o):
    p = o.get_path_name().split('.')[0]; f = (PLUG + p[len('/IWToUE'):] if p.startswith('/IWToUE') else CONT + p[len('/Game/'):]) + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
def save(o): disk(o); L('%s guardado=%s' % (o.get_name(), unreal.EditorAssetLibrary.save_loaded_asset(o, False)))
# 1) IW9_Base / IW9_Cloth: especular de lo rugoso. Medido contra las capturas de MW: blanco / tela oscura = 18x en MW y 7,6x aca. UE le suma
#    a la tela negra un especular parejo (F0 0,04 con lobulo ancho) que la lava. 'Rough Specular' = cuanto queda en gloss bajo; la oclusion
#    tambien tapa el reflejo. 'Dark Area Roughness' (0 = apagado): vuelve mate lo oscuro de un material mixto (cara brillante + cuello de tela).
CODE = '''float g = NOG.x;
float s = 0.5 * lerp(RoughSpec, 1.0, smoothstep(0.12, 0.5, g)) * lerp(1.0, NOG.z, 0.8);
float m = Dark > 0.001 ? (1.0 - smoothstep(0.03, 0.07, dot(Col, float3(0.3, 0.6, 0.1)))) * step(g, 0.96) : 0.0;
Spec = lerp(s, s * 0.35, m);
Tint = lerp(1.0, DarkTint, m);
return lerp(R, max(R, Dark), m);'''
for n in ('IW9_Base', 'IW9_Cloth'):
    m = unreal.load_asset('/IWToUE/Shading/IW/IW9/' + n)
    if any(str(x) == 'Rough Specular' for x in M.get_scalar_parameter_names(m)):   # ya esta: solo refresca el codigo
        c = M.get_material_property_input_node(m, P.MP_ROUGHNESS); c.set_editor_property('code', CODE); M.recompile_material(m); save(m); continue
    r0 = M.get_material_property_input_node(m, P.MP_ROUGHNESS); ro = M.get_material_property_input_node_output_name(m, P.MP_ROUGHNESS)
    sp = M.get_material_property_input_node(m, P.MP_SPECULAR); L('%s especular previo: %s' % (n, sp.get_name() if sp else 'ninguno (0,5)'))
    T = {}
    for e in unreal.ObjectIterator(unreal.MaterialExpressionTextureSampleParameter2D):
        if e.get_outer().get_path_name().startswith(m.get_path_name()): T[str(e.get_editor_property('parameter_name'))] = e
    nog, col = T.get('unk_semantic_0x4'), T.get('unk_semantic_0x0')
    if not nog or not col: unreal.log_error('[IW9P] faltan texturas en %s %s' % (n, list(T))); continue
    def S(k, v, y):
        f = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, y); f.set_editor_property('parameter_name', k); f.set_editor_property('default_value', v); return f
    rs, dk, dt = S('Rough Specular', float(os.environ.get('ROUGH_SPEC', '0.3')), 1050), S('Dark Area Roughness', 0.0, 1130), S('Dark Area Tint', 1.0, 1210)
    c = M.create_material_expression(m, unreal.MaterialExpressionCustom, -150, 950); c.set_editor_property('code', CODE); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1); c.set_editor_property('description', 'IWSpec')
    ins = []
    for k in ('R', 'NOG', 'Col', 'RoughSpec', 'Dark', 'DarkTint'): i = unreal.CustomInput(); i.set_editor_property('input_name', k); ins.append(i)
    c.set_editor_property('inputs', ins)
    outs = []
    for k in ('Spec', 'Tint'): o = unreal.CustomOutput(); o.set_editor_property('output_name', k); o.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1); outs.append(o)
    c.set_editor_property('additional_outputs', outs)
    b0 = M.get_material_property_input_node(m, P.MP_BASE_COLOR); bo = M.get_material_property_input_node_output_name(m, P.MP_BASE_COLOR); bm = M.create_material_expression(m, unreal.MaterialExpressionMultiply, -50, -200)
    ok = [M.connect_material_expressions(r0, ro, c, 'R'), M.connect_material_expressions(nog, 'RGBA', c, 'NOG'), M.connect_material_expressions(col, 'RGB', c, 'Col'), M.connect_material_expressions(rs, '', c, 'RoughSpec'), M.connect_material_expressions(dk, '', c, 'Dark'), M.connect_material_expressions(dt, '', c, 'DarkTint'),
          M.connect_material_expressions(b0, bo, bm, 'A'), M.connect_material_expressions(c, 'Tint', bm, 'B'), M.connect_material_property(bm, '', P.MP_BASE_COLOR),
          M.connect_material_property(c, 'return', P.MP_ROUGHNESS), M.connect_material_property(c, 'Spec', P.MP_SPECULAR)]
    L('%s conexiones %s' % (n, ok)); M.recompile_material(m); save(m)
# 2) Cuello de los maniquies (comparte material con la cara)
A = '/Game/_main/placeholder/agents/'
for fo in ('red_dummy', 'white_dummy'):
    for x in unreal.EditorAssetLibrary.list_assets(A + fo, True, False):
        if '/Materials' in x or '/Textures' in x: continue
        o = unreal.load_asset(x)
        if not isinstance(o, unreal.SkeletalMesh) or not o.get_name().startswith('head'): continue
        mi = o.get_editor_property('materials')[1].get_editor_property('material_interface')
        M.set_material_instance_scalar_parameter_value(mi, 'Dark Area Roughness', float(os.environ.get('NECK_R', '0.85'))); M.set_material_instance_scalar_parameter_value(mi, 'Dark Area Tint', float(os.environ.get('NECK_T', '0.5'))); M.update_material_instance(mi); L('%s -> %s' % (o.get_name(), mi.get_name())); save(mi)
# 3) Ventana del cargador AR15
W = '/Game/_main/placeholder/weapon/'
m = unreal.load_asset(W + 'mike4/att_vm_p01_ar_mike4_mag_v0_LOD0/Materials/wpn_p01_ar_mike4_mag_556n_trans_v0')
#    El velo del vidrio se ajusta con el sol del juego (en el estudio las luces de area no iluminan lo traslucido): con 0,05 tapaba las balas.
t = [float(v) for v in os.environ.get('GLASS_TINT', '0.012,0.010,0.008').split(',')]
M.set_material_instance_vector_parameter_value(m, 'Glass Tint', unreal.LinearColor(t[0], t[1], t[2], 1))
for k, v in (('Glass Opacity', float(os.environ.get('GLASS_OP', '0.34'))), ('Glass Edge Opacity', 0.6), ('Glass Roughness', 1.8)): M.set_material_instance_scalar_parameter_value(m, k, v)
M.update_material_instance(m); save(m)
#    Cartuchos: en MW el laton es palido (200,180,90), con brillo ancho, y entre brillo y brillo se ve marron (45,38,30), no negro. Laton con
#    menos metal (deja difuso que rellena lo oscuro), mas rugoso y con la textura desaturada (T_Ammo_556n_win_c).
SRC = os.environ.get('ROUND_TGA')
if SRC and os.path.exists(SRC):
    k = unreal.AssetImportTask(); k.filename = SRC; k.destination_path = '/Game/_main/fx/rounds'; k.destination_name = 'T_Ammo_556n_win_c'; k.automated = True; k.replace_existing = True; k.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([k])
tx = unreal.load_asset('/Game/_main/fx/rounds/T_Ammo_556n_win_c'); mi = unreal.load_asset('/Game/_main/fx/rounds/MI_Ammo_556n')
if tx: M.set_material_instance_texture_parameter_value(mi, 'unk_semantic_0x0', tx)
for k, v in (('Default Spec', float(os.environ.get('RND_M', '0.18'))), ('Roughness Scale', float(os.environ.get('RND_R', '1.15')))): M.set_material_instance_scalar_parameter_value(mi, k, v)
M.update_material_instance(mi); save(mi); L('fin')

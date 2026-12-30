# Ghost (2026-12-29): operadores "bajo la lluvia" (MilSim, Thirst, Barrage). Ver Docs/IW9_MATERIALS.md, ronda 3.
#  1) Con 'Default Spec' = 0 el master toma el ALFA del color como metal. En piel, pasamontañas, lentes y chaleco ese alfa no es metal
#     (parejo en 0,28-0,68): quedaban medio metalicos = mojados. Van con 'Default Spec' = 1 (metal 0).
#  2) El importador puso toda la tela en IW9_Base; la de Ghost usa IW9_Cloth, que es IW9_Base con la rugosidad x1,8. Se iguala con
#     'Roughness Scale' en cada tela (nudillos, hebillas, cascos, lentes y cargadores quedan como estaban).
#  3) Lente naranja de MilSim (Rangers I): era negra opaca -> IW9_Glass.
import unreal, os
M = unreal.MaterialEditingLibrary
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/IWToUE/'], True)
CONT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
L = lambda s: unreal.log('[OPW] ' + s)
E = lambda k, d: float(os.environ.get(k, d))
CLOTH, SKIN = E('CLOTH_R', '1.8'), E('SKIN_R', '1.4')
PIEL = '67b54fee 1878f89f 71c6f408 66f7edcb 48fadac2 66f64dcb 1b2eb2d3 1b2ed0d3 2e5d9dc7 2e5d9fc7 7c832df4'.split()
NO_METAL = '40cdb9be 6547ada4 6547aea4 378c6074 186b408c 720e0be9'.split()
TELA = ('122754c7 332c550a 43f11572 4433bff5 44586b27 46dfc057 50bb4cd8 535387ba 56b874fb 5ce11aa0 7d9ae272 e4319328 e4b43a1d f322cef0 11f36f0f 19384224 4d35aa93 '
        '5f46763d 4a8b1ead ade66397 cb92f480 d0fc8e1d e2c22453 f7580acc bae6579d f6199c5e 2316116d 278cd37f f0397cea 9f7b30ff 671cbe1b '
        '447e8f98 3b35bdef 53f39430 6cea2a07 f56f1c21 477b0ce1 51f390dd 40cdb9be 2ba6e377 452c90a2 78f196dc 68ce3c9f 4dcdd274').split()
VIDRIO = {'3ac1bed2': (0.42, 0.13, 0.015)}
ops = {}; seen = set()
for d in ('MilSim', 'Thirst', 'Barrage'):
    o = unreal.load_asset('/Game/_main/operators/DA_Oper_' + d) or next((unreal.load_asset(x) for x in unreal.EditorAssetLibrary.list_assets('/Game/_main', True, False) if x.endswith('.DA_Oper_' + d)), None)
    ar = unreal.AssetRegistryHelpers.get_asset_registry(); opt = unreal.AssetRegistryDependencyOptions(True, True, False, False, False)
    for me in ar.get_dependencies(o.get_outermost().get_name(), opt) or []:
        a = unreal.load_asset(str(me))
        if not isinstance(a, unreal.SkeletalMesh): continue
        for sm in a.get_editor_property('materials'):
            mi = sm.get_editor_property('material_interface')
            if isinstance(mi, unreal.MaterialInstanceConstant): ops[mi.get_path_name()] = mi
L('%d materiales' % len(ops))
for path, mi in ops.items():
    n = mi.get_name(); k = n[10:18] if n.startswith('xmaterial_') else n
    S = {}
    if k in PIEL: S = {'Default Spec': 1.0, 'Roughness Scale': SKIN}
    if k in NO_METAL: S['Default Spec'] = 1.0
    if k in TELA: S['Roughness Scale'] = CLOTH
    if k in VIDRIO:
        g = unreal.load_asset('/IWToUE/Shading/IW/IW9/IW9_Glass'); M.set_material_instance_parent(mi, g)
        c = VIDRIO[k]; M.set_material_instance_vector_parameter_value(mi, 'Glass Tint', unreal.LinearColor(c[0], c[1], c[2], 1))
        S = {'Glass Opacity': E('LENS_OP', '0.45'), 'Glass Edge Opacity': 0.8, 'Glass Dirt': 0.0}
    if not S: continue
    seen.add(k)
    for a, v in S.items(): M.set_material_instance_scalar_parameter_value(mi, a, v)
    M.update_material_instance(mi)
    f = CONT + path.split('.')[0][len('/Game/'):] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666)
    L('%s %s guardado=%s' % (n, S, unreal.EditorAssetLibrary.save_loaded_asset(mi, False)))
L('sin encontrar: %s' % [k for k in PIEL + NO_METAL + TELA + list(VIDRIO) if k not in seen]); L('fin')

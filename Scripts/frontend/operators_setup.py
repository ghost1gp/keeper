"""Arma los operadores (/Game/_main/operators/DA_Oper_*): nombre, faccion, mallas, clips del menu y retrato. Commandlet; se puede volver a correr.
Antes: operators_stage.py + operators_import.py (mallas), import_menu_clips.py (clips) y, para los retratos, portraits.py.
Las facciones salen de MWII/MWIII (fuentes en Docs/FRONTEND.md); los aspectos llevan el nombre del modelo de IW.
"""
import unreal, os
eal = unreal.EditorAssetLibrary; at = unreal.AssetToolsHelpers.get_asset_tools()
AG = '/Game/_main/placeholder/agents/'; AN = '/Game/_main/placeholder/anim/frontend/'; OUT = '/Game/_main/operators'; FACE = '/Game/_main/ui/operators/'
S, K = unreal.MW19Faction.SPEC_GRU, unreal.MW19Faction.KOR_TAC
SEL = 'iw9_fe_op_select_%s_idle_01'
# clave, orden, operador, aspecto, faccion, carpeta de mallas, clip de cuerpo entero, clip de la pagina de facciones, descripcion
OPS = [
 ('Ghost', 0, 'Ghost', 'Predeterminado', S, 'ghost', SEL % 'ghost_west', SEL % 'ghost_west', 'Teniente Simon Riley, Task Force 141. Nadie le vio la cara y volvió para contarlo.'),
 ('GhostClasico', 1, 'Ghost', 'Ghost clásico', S, 'ghostc', SEL % 'ghost_west', SEL % 'ghost_west', 'El pasamontañas y los auriculares de su primera campaña.'),
 ('MilSim', 10, 'Mil-Sim', 'Rangers I', S, 'specgru', SEL % 'fender_east', SEL % 'fender_east', 'Equipo reglamentario de los Rangers del Ejército de los Estados Unidos.'),
 ('Barrage', 11, 'Mil-Sim', 'Barrage', S, 'barrage', SEL % 'gus_west', SEL % 'gus_west', 'Contratista con el equipo negro de Shadow Company.'),
 ('Jabber', 20, 'Jabber', 'Predeterminado', S, 'white_dummy', SEL % 'generic_male_west', SEL % 'generic_male_west', 'Un maniquí de ensayo de choques que se cansó de esperar en el campo de tiro.'),
 ('Thirst', 0, 'Thirst', 'Rasp', K, 'thirst', SEL % 'klaus_east', SEL % 'klaus_east', 'Mercenario de KorTac. Va cubierto de la cabeza a los pies y no habla con nadie.'),
 ('Scorch', 10, 'Scorch', 'Dorado', K, 'scorch', SEL % 'oni_east', SEL % 'oni_east', 'Traje dorado de pies a cabeza, sin cara, y una corona encima. Quiere que lo vean.'),
 ('Bale', 20, 'Bale', 'Agent Orange', K, 'bale', SEL % 'generic_male_east', SEL % 'generic_male_east', 'Desertor de las fuerzas especiales rusas, especialista en entrar y salir sin que lo vean.'),
 ('BBQ', 30, 'BBQ', 'Predeterminado', K, 'red_dummy', SEL % 'nikto_east', SEL % 'nikto_east', 'El maniquí que sobrevivió a todas las pruebas de fuego.'),
]
def mesh(folder, part):
    for p in eal.list_assets(AG + folder, True, False):
        n = p.rsplit('/', 1)[-1].split('.')[0]
        if '/Materials' in p or n.endswith(('_Skeleton', '_PhysicsAsset')): continue
        if n.startswith(part + '_') or '_%s_' % part in n:
            m = unreal.load_asset(p)
            if isinstance(m, unreal.SkeletalMesh): return m
# los brazos usan el esqueleto de los del maniqui: el Animation Blueprint (ABP_Arms) solo corre en ese
ARMS = AG + 'white_dummy/vm_c_jup_mp_mike_28_LOD0/vm_c_jup_mp_mike_28_LOD0'
def share_arms(m):
    base = unreal.load_asset(ARMS).get_editor_property('skeleton')
    if m and m.get_editor_property('skeleton') != base: unreal.SystemLibrary.execute_console_command(None, 'cg_shareSkeleton %s %s' % (m.get_path_name(), ARMS))
    return m and m.get_editor_property('skeleton') == base
for key, order, name, skin, fac, folder, clip, fclip, about in OPS:
    path = OUT + '/DA_Oper_' + key; f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[6:] + '.uasset'
    if os.path.exists(f): os.chmod(f, 0o666); d = unreal.load_asset(path)
    else:
        fa = unreal.DataAssetFactory(); fa.set_editor_property('data_asset_class', unreal.MW19OperatorDataAsset); d = at.create_asset('DA_Oper_' + key, OUT, unreal.MW19OperatorDataAsset, fa)
    b, h, a = mesh(folder, 'body'), mesh(folder, 'head'), mesh({'red_dummy': 'bbq'}.get(folder, folder), 'vm'); shared = share_arms(a)
    v = dict(operator_name=name, skin_name=skin, description=about, faction=fac, order=order, body=b, head=h, arms=a, menu_clip=unreal.load_asset(AN + clip), faction_clip=unreal.load_asset(AN + fclip))
    if eal.does_asset_exist(FACE + 'T_Oper_' + key): v['portrait'] = unreal.load_asset(FACE + 'T_Oper_' + key)
    for p, x in v.items(): d.set_editor_property(p, x)
    ok = eal.save_loaded_asset(d, False)
    unreal.log_warning('[OPER] %s: %s %s %s %s retrato=%s brazos=%s guardado %s' % (key, b and b.get_name(), h and h.get_name(), a and a.get_name(), clip, 'portrait' in v, shared, ok))
unreal.log_warning('[OPER] FIN')

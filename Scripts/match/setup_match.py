"""Partidas: importa los disparos ajenos (npc_fire_stage.py), crea el bus SMX_RemoteFire, le dice a cada arma como la oyen los demas y pone
AMW19GameMode de padre de BP_GameMode. Commandlet, con -AllowCommandletAudio. Se puede repetir: saltea lo que ya esta."""
import unreal, os
EAL = unreal.EditorAssetLibrary; AT = unreal.AssetToolsHelpers.get_asset_tools()
L = lambda *a: unreal.log_warning('[MATCHSETUP] ' + ' '.join(str(x) for x in a))
SRC, DST, MIX = 'D:/Unreal Projects/keeper/Saved/MatchStage/npcfire', '/Game/_main/audio/npcfire', '/Game/_main/audio/mix'

jobs = []
for f in sorted(os.listdir(SRC)):
    n = f[:-4]
    if EAL.does_asset_exist('%s/%s' % (DST, n)): continue
    t = unreal.AssetImportTask()
    for k, v in dict(filename='%s/%s' % (SRC, f), destination_path=DST, destination_name=n, automated=True, save=True, replace_existing=False).items(): t.set_editor_property(k, v)
    jobs.append(t)
if jobs: AT.import_asset_tasks(jobs)
L('sonidos nuevos', len(jobs), 'en la carpeta', len(EAL.list_assets(DST)))

world, p = unreal.load_asset(MIX + '/SMX_World'), MIX + '/SMX_RemoteFire'
bus = unreal.load_asset(p) if EAL.does_asset_exist(p) else AT.create_asset('SMX_RemoteFire', MIX, unreal.SoundSubmix, unreal.SoundSubmixFactory())
if bus.get_editor_property('parent_submix') != world:
    unreal.SystemLibrary.execute_console_command(None, 'snd_setSubmixParent %s %s' % (bus.get_path_name(), world.get_path_name()))
EAL.save_loaded_asset(bus, False)
L('SMX_RemoteFire padre', bus.get_editor_property('parent_submix'))

for da, group in {'DA_Weapon_Kastov762': 'akilo47', 'DA_Weapon_AR15': 'mike4', 'DA_Weapon_MP5': 'mpapa5'}.items():
    a = unreal.load_asset('/Game/_main/' + da)
    if a.get_editor_property('remote_fire_sounds') != group:
        a.set_editor_property('remote_fire_sounds', group); EAL.save_loaded_asset(a, False)
    L(da, a.get_editor_property('remote_fire_sounds'))

bp = unreal.load_asset('/Game/_main/BP_GameMode')
cdo = lambda: unreal.get_default_object(bp.generated_class())
if not isinstance(cdo(), unreal.MW19GameMode):
    keep = {k: cdo().get_editor_property(k) for k in ('default_pawn_class', 'player_controller_class')}
    unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.MW19GameMode)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    for k, v in keep.items():
        if cdo().get_editor_property(k) != v: cdo().set_editor_property(k, v)
    EAL.save_loaded_asset(bp, False)
c = cdo()
L('BP_GameMode', type(c).__name__, isinstance(c, unreal.MW19GameMode), *[str(c.get_editor_property(k)) for k in ('default_pawn_class', 'hud_class', 'player_controller_class', 'player_state_class', 'game_state_class')])
L('FIN')

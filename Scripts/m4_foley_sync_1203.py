# Ghost (2026-12-03): los sonidos de recarga e inspect de la M4 sonaban desfasados de lo que se ve.
# Los tiempos ya eran los de los notetracks ps_wfoly_plr_ar_mike4_*_0N de vm_p01_ar_mike4_*.seanim (MWII, 30 fps), pero
# setup_m4.py asignó los .wav a cada notetrack por orden de nombre, sin mirar la animación. Medido en el juego con
# cg_gripLog (cargador j_mag1 y cerrojo en el espacio de j_gun, mano izquierda contra el cargador):
#  - inspect: el cargador sale a 0,65-0,9 s (notetrack 02), entra a 1,5-2,17 (03 y 04, encastre), el cerrojo va atrás a
#    3,0-3,2 (05) y vuelve a 3,7 (06). Sonaban mvt2 / magout / magbump / magin / charge / return corridos un lugar.
#  - recarga: el cargador sale a 0,78 s = notetrack 03 (0,6 + pico del wav 0,175); magout estaba en 02 (0,33), con la mano
#    todavía yendo al chaleco. Se cambian 02 y 03.
#  - recarga en vacío: ya coincidía (magout 0,27, grab 0,76, maghit 1,39 con el encastre 1,38-1,42, bolt 1,92).
import unreal

d = unreal.load_asset("/Game/_main/DA_Weapon_M4")
cues = list(d.get_editor_property("action_sounds"))
by_name = {}
for c in cues:
    for s in c.get_editor_property("sounds"):
        if s:
            by_name[s.get_name()] = s

P = "p01_ar_mike4_"
# (clip, tiempo del notetrack) -> wav
NEW = {
    ("vm_p01_ar_mike4_reload", 10): P + "reload_mvt1",
    ("vm_p01_ar_mike4_reload", 18): P + "reload_magout",
    ("vm_p01_ar_mike4_inspect", 17): P + "inspect_magout",
    ("vm_p01_ar_mike4_inspect", 44): P + "inspect_magin",
    ("vm_p01_ar_mike4_inspect", 57): P + "inspect_magbump",
    ("vm_p01_ar_mike4_inspect", 87): P + "inspect_charge",
    ("vm_p01_ar_mike4_inspect", 108): P + "inspect_return",
    ("vm_p01_ar_mike4_inspect", 119): P + "inspect_mvt2",
}
changed = []
for c in cues:
    key = (str(c.get_editor_property("clip_name")), int(round(c.get_editor_property("time") * 30.0)))
    if key in NEW:
        snd = by_name.get(NEW[key])
        if not snd:
            raise RuntimeError("falta el sonido " + NEW[key])
        old = [s.get_name() for s in c.get_editor_property("sounds")]
        # Sounds no es editable por instancia: se rearma el cue entero (mismo clip, tiempo y volumen).
        c.import_text('(ClipName="%s",Time=%f,Sounds=("%s"),Volume=%f)' % (
            key[0], c.get_editor_property("time"), snd.get_path_name(), c.get_editor_property("volume")))
        changed.append("%s f%d: %s -> %s" % (key[0][-16:], key[1], old, NEW[key]))
d.set_editor_property("action_sounds", cues)
ok = unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[M4FOLEY1203] guardado=%s cambios=%d" % (ok, len(changed)))
for x in changed:
    unreal.log("[M4FOLEY1203] " + x)

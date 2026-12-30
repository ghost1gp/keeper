# Velocidades de sprint de todas las armas en UNA misma escala (2026-12-29, pedido de Ghost: la MP5 no puede correr menos que un fusil).
#
# Antes cada arma venía de una tabla distinta: la AR15 traía el "sprint" de la ficha del juego (6,92), que infla todos los sprints
# ~10 %; la Kastov la velocidad real (6,1); la MP5 un 5,6 suelto; y el cuchillo la tabla de MWIII, donde todo corre menos.
# Referencia: video de MW19, minimapa registrado cuadro a cuadro (Scripts/video/minimap_speed.py), llevado a m/s con la AR15 a 4,70.
# Ver Docs/MOVEMENT_SPEEDS.md.
#
# Uso (editor cerrado): UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=".../sprint_speeds.py"
import os, stat, unreal
#                      sprint, sprint táctico (apagado: cg_superSprint 0)
VALUES = {
    "DA_Weapon_Kastov762": (6.10, 7.10),
    "DA_Weapon_AR15":      (6.18, 7.26),
    "DA_Weapon_MP5":       (6.33, 7.55),
    "DA_Weapon_Knife":     (6.80, 8.10),
    "DA_Weapon_Fists":     (6.80, 8.10),
}
for name, (sprint, tac) in VALUES.items():
    f = os.path.join(unreal.Paths.project_content_dir(), "_main", name + ".uasset")
    os.chmod(f, stat.S_IWRITE | stat.S_IREAD)
    d = unreal.load_asset("/Game/_main/" + name)
    st = d.get_editor_property("stats"); m = st.get_editor_property("mobility")
    old = (m.get_editor_property("move_speed"), m.get_editor_property("sprint_speed"), m.get_editor_property("super_sprint_speed"))
    m.set_editor_property("sprint_speed", sprint); m.set_editor_property("super_sprint_speed", tac)
    st.set_editor_property("mobility", m); d.set_editor_property("stats", st)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(d, False)
    m = unreal.load_asset("/Game/_main/" + name).get_editor_property("stats").get_editor_property("mobility")
    unreal.log("[SPEEDS] %s guardado=%s antes=%.2f/%.2f/%.2f ahora=%s" % (name, ok, *old, m.export_text()))

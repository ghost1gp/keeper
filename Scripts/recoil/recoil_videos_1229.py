# Retroceso al apuntar de la AR15 y la Kastov medido en video, tiro por tiro (2026-12-29, pedido de Ghost: "armas ultra láser").
#
# Referencias (seguimiento del fondo con flujo óptico, FOV de ADS 71,4 -> focal 1336 px a 1080p):
#   AR15 / M4A1 MW19, m4a1-all-basics.mp4, 4 cargadores: sube 221-245 px y va 123-138 px a la derecha en 2,25 s (~10° / 5,5°).
#   Kastov 762, videos del 2026-11-26, cargador entero: 345-365 px y 81-152 px a la derecha (~13,4° / 5,4°).
# V y H son grados POR TIRO. El motor normaliza por la media de V, así que la escala sale de ADSRecoilScale.
# La cadera se compensa con HipRecoilScale: igual que antes en el primer segundo por "cadera", para que el cargador entero no quede más blando
# (el patrón medido afloja al final).
#
# Uso (editor cerrado): UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=".../recoil_videos_1229.py"
import os, stat, tempfile, unreal
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
ART = unreal.Paths.project_content_dir()

DATA = {
    "AR15": dict(
        V=[.72, .72, .70, .62, .54, .48, .43, .40, .38, .37, .37, .36, .34, .24, .18, .17, .16, .17, .19, .22, .24, .23, .21, .20, .19, .18, .17, .16, .15, .15],
        H=[.02, .04, .08, .12, .15, .18, .19, .20, .21, .22, .25, .28, .30, .31, .31, .30, .28, .25, .22, .19, .17, .16, .16, .15, .15, .14, .13, .12, .12, .12],
        rampa=[1.5, 1.25], cadera=1.25),
    "Kastov762": dict(
        V=[.42, .46, .54, .64, .74, .80, .80, .76, .72, .70, .67, .60, .52, .44, .39, .37, .37, .39, .42, .44, .46, .46, .46, .45, .45, .44, .43, .42, .42, .42],
        H=[.06, .10, .17, .23, .25, .22, .15, .10, .08, .10, .16, .23, .28, .29, .26, .21, .18, .18, .20, .23, .25, .26, .26, .25, .24, .23, .22, .22, .22, .22],
        rampa=[1.0, 1.0], cadera=1.27),
}


def curve(name, vals):
    path = "/Game/_main/curves/" + name
    f = os.path.join(ART, "_main/curves", name + ".uasset")
    if os.path.exists(f):
        os.chmod(f, stat.S_IWRITE | stat.S_IREAD)
    csv = os.path.join(tempfile.gettempdir(), name + ".csv")
    with open(csv, "w") as h:
        h.writelines("%d,%f\n" % (i, v) for i, v in enumerate(vals))
    fac = unreal.CSVImportFactory(); st = unreal.CSVImportSettings()
    st.set_editor_property("import_type", unreal.CSVImportType.ECSV_CURVE_FLOAT)
    fac.set_editor_property("automated_import_settings", st)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=csv, destination_path="/Game/_main/curves", destination_name=name, automated=True,
                     replace_existing=True, save=True, factory=fac).items():
        t.set_editor_property(k, v)
    AT.import_asset_tasks([t])
    c = unreal.load_asset(path)
    unreal.log("[REC] curva %s: %s" % (name, [round(c.get_float_value(float(i)), 3) for i in (0, 5, 12, 20)]))
    return c


for w, d in DATA.items():
    f = os.path.join(ART, "_main/DA_Weapon_%s.uasset" % w)
    os.chmod(f, stat.S_IWRITE | stat.S_IREAD)
    da = unreal.load_asset("/Game/_main/DA_Weapon_" + w)
    s = da.get_editor_property("stats"); r = s.get_editor_property("recoil")
    g = r.get_editor_property
    # los primeros tiros ya llevan la rampa StartingKickPercent: se descuenta de la curva
    V = list(d["V"]); H = list(d["H"])
    for i, k in enumerate(d["rampa"]):
        V[i] /= k; H[i] /= k
    mean = sum(V) / len(V)
    rpm = da.get_editor_property("base_rounds_per_minute")
    kick = g("recoil_deg_per_second") / (rpm / 60.0) * g("aim_kick_scale")
    old_ads = g("ads_recoil_scale")
    n1 = int(rpm / 60.0)                                   # tiros del primer segundo
    ramp1 = sum(d["rampa"]) - 2.0
    hip = n1 * (1 + ramp1 / n1) / (sum(d["V"][:n1]) / mean)
    r.set_editor_property("vertical_pattern_curve", curve("Curve_%s_RecoilVertical" % w, V))
    r.set_editor_property("horizontal_pattern_curve", curve("Curve_%s_RecoilHorizontal" % w, H))
    r.set_editor_property("horizontal_bias_ratio", 0.0)
    r.set_editor_property("hip_horizontal_bias_ratio", -99.0)
    r.set_editor_property("ads_recoil_scale", mean / kick)
    r.set_editor_property("hip_recoil_scale", hip * d["cadera"])
    s.set_editor_property("recoil", r); da.set_editor_property("stats", s)
    ok = EAL.save_loaded_asset(da, False)
    unreal.log("[REC] %s guardado=%s ADS %.3f -> %.3f, cadera x%.3f, cargador %.1f° / %.1f°" % (w, ok, old_ads, mean / kick, hip, sum(d["V"]), sum(d["H"])))

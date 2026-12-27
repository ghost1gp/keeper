# Genera Source/keeper/Private/MW19ShotMotionData.inl: movimiento del arma (tag_weapon) de los clips de disparo ORIGINALES de MW19.
#   Fire / AdsFire: por tiro. Recoil: aditivo de fuego sostenido (reloj de la rafaga). BaseHip / BaseAds: lo que ya mueve el clip que
#   toca el ABP de keeper (shot_base_dump.py), para restarlo. Todo relativo al reposo, 60 Hz, espacio de Unreal (Y a la derecha).
#   python shot_motion_inl.py [carpeta de xanims]
import struct, sys, json, os, numpy as np
SRC = sys.argv[1] if len(sys.argv) > 1 else "D:/Unreal Assets/xanims_mw19/xanims"
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
def load(p):
    d = open(p, "rb").read(); o = 10
    _, _, pr, pf, _, _, fps, fc, bc, mc = struct.unpack_from("<BBBBBBfiiB", d, o); o += 22
    nc, = struct.unpack_from("<i", d, o); o += 4; N = []
    for _ in range(bc): e = d.index(b"\0", o); N.append(d[o:e].decode()); o = e + 1
    o += mc * struct.calcsize("<" + ("B" if bc <= 255 else "H") + "B")
    fi = "B" if fc <= 255 else "H"; fl = "d" if pf & 1 else "f"; B = {}
    for n in N:
        o += 1; r = {}
        for bit, k, c in ((1, "loc", 3), (2, "rot", 4), (4, "scl", 3)):
            if not pr & bit: continue
            cnt, = struct.unpack_from("<" + fi, d, o); o += struct.calcsize(fi); f = "<" + fi + fl * c; z = struct.calcsize(f)
            r[k] = np.array([struct.unpack_from(f, d, o + z * i) for i in range(cnt)]); o += z * cnt
        B[n] = r
    return fps, fc, B
def qmul(a, b): x, y, z, w = a; X, Y, Z, W = b; return np.array([w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X, w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z])
def qinv(q): return np.array([-q[0], -q[1], -q[2], q[3]])
def track(name):
    fps, fc, B = load(f"{SRC}/{name}.seanim"); T = B["tag_weapon"]; L = T["loc"]; R = T["rot"]; n = int(round((fc - 1) / fps * 60)) + 1; o = []
    for q in range(1, len(R)):
        if np.dot(R[q, 1:], R[q-1, 1:]) < 0: R[q, 1:] *= -1
    for i in range(n):
        f = i / 60 * fps; p = [np.interp(f, L[:, 0], L[:, k]) for k in (1, 2, 3)]; q = np.array([np.interp(f, R[:, 0], R[:, k]) for k in (1, 2, 3, 4)]); q /= np.linalg.norm(q)
        o.append([p[0], -p[1], p[2], -q[0], q[1], -q[2], q[3]])
    return np.array(o)
def rel(T):
    p0 = T[0, :3].copy(); q0 = qinv(T[0, 3:]); return np.array([list(t[:3] - p0) + list(qmul(t[3:], q0)) for t in T])
out = ["// Generado por Scripts/anim/shot_motion_inl.py. No editar a mano.", "// tag_weapon de los clips de disparo originales de MW19, 60 Hz, espacio de Unreal: px py pz qx qy qz qw."]
def emit(n, T):
    out.append(f"static const float GShot{n}[] = {{"); out.extend("\t" + " ".join("%.5gf," % x if "." in "%.5g" % x or "e" in "%.5g" % x else "%.5g.f," % x for x in t) for t in T); out.append("};")
base = json.load(open(ROOT + "/Saved/shot_base_clips.json"))
for w, (h, a, r) in {"Akilo47": ("vm_ar_akilo47_fire", "vm_ar_akilo47_ads_fire", "vm_ar_akilo47_recoil"), "Mike4": ("vm_ar_mike4_fire", "vm_ar_mike4_ads_fire", "vm_ar_mike4_recoil"),
                      "Mpapa5": ("vm_sm_mpapa5_fire", "vm_sm_mpapa5_ads_fire", "vm_sm_mpapa5_recoil")}.items():
    emit(w + "Hip", rel(track(h))); emit(w + "Ads", rel(track(a))); emit(w + "Recoil", track(r))
    emit(w + "BaseHip", rel(np.array(base[w + "Hip"]))); emit(w + "BaseAds", rel(np.array(base[w + "Ads"])))
open(ROOT + "/Source/keeper/Private/MW19ShotMotionData.inl", "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n"); print("filas", len(out))

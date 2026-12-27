"""Junta en Saved/MeleeStage los .seanim del cuerpo a cuerpo y le acomoda la mano izquierda a los culatazos de la Kastov.
python -I no: usa melee_list de esta carpeta.  python Scripts/melee/melee_stage.py   (Python del sistema)
Tambien deja notes.json: los eventos de cada clip (sonidos ps_*, impacto), que usa setup_melee.py.
"""
import json, math, os, shutil, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from melee_list import ARMS, M8, M9, STAGE, TPC


def parse(d):
    """(cuadros, fps, {hueso: [(cuadro, desplazamiento_en_archivo_del_cuaternion)]}, notas) de un .seanim."""
    assert d[:6] == b'SEAnim'
    hs, = struct.unpack_from('<H', d, 8)
    _, _, pf, dpf, _, _, fps, fc, bc, bmc, nc = struct.unpack_from('<BBBBBBfIIB3xI', d, 10)
    o = 8 + hs
    ft = 'B' if fc <= 0xFF else 'H' if fc <= 0xFFFF else 'I'; fs = struct.calcsize(ft)
    bs = 1 if bc <= 0xFF else 2; vs = 8 if dpf & 1 else 4
    names = []
    for _ in range(bc):
        e = d.index(b'\0', o); names.append(d[o:e].decode('latin1')); o = e + 1
    o += bmc * (bs + 1)
    rot = {}
    for n in names:
        o += 1
        for bit, comps in ((1, 3), (2, 4), (4, 3)):
            if not pf & bit: continue
            c, = struct.unpack_from('<' + ft, d, o); o += fs
            for _ in range(c):
                f, = struct.unpack_from('<' + ft, d, o); o += fs
                if bit == 2: rot.setdefault(n, []).append((f, o))
                o += comps * vs
    notes = []
    for _ in range(nc):
        f, = struct.unpack_from('<' + ft, d, o); o += fs
        e = d.index(b'\0', o); notes.append((f, d[o:e].decode('latin1'))); o = e + 1
    assert vs == 4
    return fc, fps, rot, notes


def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return (aw*bx + ax*bw + ay*bz - az*by, aw*by - ax*bz + ay*bw + az*bx, aw*bz + ax*by - ay*bx + az*bw, aw*bw - ax*bx - ay*by - az*bz)


def qpow(q, w):
    x, y, z, s = q if q[3] >= 0 else tuple(-c for c in q)
    h = math.acos(max(-1, min(1, s))); k = math.sin(h * w) / math.sin(h) if h > 1e-6 else w
    return (x * k, y * k, z * k, math.cos(h * w))


Q = lambda d, o: struct.unpack_from('<4f', d, o)


def fix_left_hand(d, idle_from, idle_to, out0=0, out1=4, in0=26, in1=29):
    """Gira el brazo izquierdo lo que difieren los dos reposos mientras la mano agarra el arma (IK de IW: sale en 0-4, vuelve en 26-29)."""
    d = bytearray(d); _, _, rot, _ = parse(d); _, _, ra, _ = parse(idle_from); _, _, rb, _ = parse(idle_to); mx = 0
    smooth = lambda x: x * x * (3 - 2 * x)
    for n, keys in rot.items():
        if not n.endswith('_le') and '_le_' not in n or n not in ra or n not in rb: continue
        a, b = Q(idle_from, ra[n][0][1]), Q(idle_to, rb[n][0][1])
        delta = qmul((-a[0], -a[1], -a[2], a[3]), b)
        mx = max(mx, math.degrees(2 * math.acos(min(1, abs(delta[3])))))
        for f, o in keys:
            w = 1 - smooth(max(0, min(1, (f - out0) / (out1 - out0)))) if f < in0 else smooth(max(0, min(1, (f - in0) / (in1 - in0))))
            if w > 0: struct.pack_into('<4f', d, o, *qmul(Q(d, o), qpow(delta, w)))
    return bytes(d), mx


def zero_clip(d):
    """El mismo clip con todos los huesos quietos: suma cero. Los puños y el cuchillo no traen pose_l / pose_r, y en el AnimGraph de los
    brazos una capa vacía del reposo no suma cero sino la pose de referencia entera (las manos se iban de la pantalla)."""
    hs, = struct.unpack_from('<H', d, 8)
    at, af, _, _, r0, r1, fps, _, bc, _, _ = struct.unpack_from('<BBBBBBfIIB3xI', d, 10)
    o = 8 + hs
    names = []
    for _ in range(bc):
        e = d.index(b'\0', o); names.append(d[o:e + 1]); o = e + 1
    out = d[:10] + struct.pack('<BBBBBBfIIB3xI', at, af, 3, 0, r0, r1, fps, 2, bc, 0, 0) + b''.join(names)
    return out + (b'\0' + b'\1\0' + struct.pack('<3f', 0, 0, 0) + b'\1\0' + struct.pack('<4f', 0, 0, 0, 1)) * bc


rd = lambda p: open(p, 'rb').read()
shutil.rmtree(STAGE + '/anims', ignore_errors=True)
notes = {}; missing = 0
groups = [('arms_' + k, src, names) for k, (src, names) in ARMS.items()] + [('tp', src, names) for src, names in TPC.items()]
for g, src, names in groups:
    os.makedirs('%s/anims/%s' % (STAGE, g), exist_ok=True)
    for n in names:
        p = '%s/%s.seanim' % (src, n)
        if not os.path.exists(p): print('FALTA', n); missing += 1; continue
        d = rd(p)
        if g == 'arms_kastov762':
            d, mx = fix_left_hand(d, rd(M8 + '/vm_ar_akilo47_idle.seanim'), rd(M9 + '/vm_p04_ar_akilo_idle.seanim')); print(n, 'mano izquierda corregida, max %.1f grados' % mx)
        open('%s/anims/%s/%s.seanim' % (STAGE, g, n), 'wb').write(d)
        fc, fps, _, nt = parse(d); notes[n] = dict(frames=fc, fps=fps, notes=nt)
open(STAGE + '/anims/arms_fists/vm_fists_zero_additive.seanim', 'wb').write(zero_clip(rd(M9 + '/vm_fists_walk_offset_additive.seanim')))
json.dump(notes, open(STAGE + '/notes.json', 'w'), indent=0)
print({g: len(os.listdir('%s/anims/%s' % (STAGE, g))) for g, *_ in {x[0]: x for x in groups}.values()}, 'faltan', missing)

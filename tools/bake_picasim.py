#!/usr/bin/env python3
"""Bakes PicaSim data (aeroplane XML, aerofoil XML, panorama heightmap) into C headers.

The formulas follow PicaSim 1.9.0 (source/AerofoilDefinition.cpp, source/PicaSim/Wing.cpp,
source/Framework/Helpers.cpp, source/Heightfield/HeightfieldGenerator.cpp) so the CYD port
uses the real PicaSim numbers and the same generated lift curves.
"""
import math
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VENDOR = ROOT / "vendor" / "picasim"
OUT = ROOT / "src" / "data"

GRAPH_N = 128
MAX_PANELS = 32
MAX_AEROFOILS = 8
MAX_FUSELAGES = 8
MAX_SHAPES = 8

# ------------------------------------------------------------------ helpers
def fattr(e, name, default=0.0):
    v = e.get(name) if e is not None else None
    if v is None:
        return default
    v = v.strip()
    if v.lower() in ("true", "false"):
        return 1.0 if v.lower() == "true" else 0.0
    return float(v)

def battr(e, name, default=False):
    return fattr(e, name, 1.0 if default else 0.0) != 0.0

def sattr(e, name, default=""):
    v = e.get(name) if e is not None else None
    return default if v is None else v.strip()

def vec(e, name, default=(0.0, 0.0, 0.0)):
    return (fattr(e, name + "X", default[0]), fattr(e, name + "Y", default[1]),
            fattr(e, name + "Z", default[2]))

# ------------------------------------------------------------------ 3x3 math (row vectors, like PicaSim)
def mat_mul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) for i in range(3))

def mat_vec(m, v):
    return tuple(sum(m[i][k] * v[k] for k in range(3)) for i in range(3))

def axis_angle(axis, angle):
    x, y, z = axis
    l = math.sqrt(x * x + y * y + z * z)
    if l > 0:
        x, y, z = x / l, y / l, z / l
    c, s, t = math.cos(angle), math.sin(angle), 1.0 - math.cos(angle)
    return ((t * x * x + c, t * x * y - s * z, t * x * z + s * y),
            (t * x * y + s * z, t * y * y + c, t * y * z - s * x),
            (t * x * z - s * y, t * y * z + s * x, t * z * z + c))

def euler_zyx(x, y, z):
    """Bullet's btMatrix3x3::setEulerZYX(x, y, z) (roll, pitch, yaw)."""
    ci, cj, ch = math.cos(x), math.cos(y), math.cos(z)
    si, sj, sh = math.sin(x), math.sin(y), math.sin(z)
    cc, cs, sc, ss = ci * ch, ci * sh, si * ch, si * sh
    return ((cj * ch, sj * sc - cs, sj * cc + ss),
            (cj * sh, sj * ss + cc, sj * cs - sc),
            (-sj, cj * si, cj * ci))

def mat_to_axis_angle_deg(m):
    angle = math.acos(max(-1.0, min(1.0, (m[0][0] + m[1][1] + m[2][2] - 1.0) * 0.5)))
    if angle < 1e-6:
        return (1.0, 0.0, 0.0, 0.0)
    axis = ((m[2][1] - m[1][2]) / (2 * math.sin(angle)),
            (m[0][2] - m[2][0]) / (2 * math.sin(angle)),
            (m[1][0] - m[0][1]) / (2 * math.sin(angle)))
    return (axis[0], axis[1], axis[2], angle)

def apply_roll_pitch_yaw(roll, pitch, yaw, rotation_deg):
    """Port of ApplyRollPitchYawToRotationDegrees (Helpers.cpp)."""
    if roll == 0 and pitch == 0 and yaw == 0:
        return rotation_deg
    angle = math.radians(math.sqrt(sum(v * v for v in rotation_deg)))
    if angle > 0:
        l = math.sqrt(sum(v * v for v in rotation_deg))
        axis = tuple(v / l for v in rotation_deg)
    else:
        axis = (1.0, 0.0, 0.0)
    m1 = axis_angle(axis, angle)
    m2 = euler_zyx(math.radians(roll), math.radians(pitch), math.radians(yaw))
    m = mat_mul(m1, m2)
    ax, ay, az, ang = mat_to_axis_angle_deg(m)
    return (ax * ang * 180.0 / math.pi, ay * ang * 180.0 / math.pi, az * ang * 180.0 / math.pi)

# ------------------------------------------------------------------ aerofoil graph (AerofoilDefinition.cpp)
class DataPoint:
    __slots__ = ("angle", "cl", "flying", "turb")
    def __init__(self, angle, cl, flying, turb):
        self.angle, self.cl, self.flying, self.turb = angle, cl, flying, turb

def smooth_step(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)

def add_stall_region(pts, n, angle_start, angle_range, cl0, cl_per_deg, drag_bucket_factor):
    for i in range(n):
        frac = i / (n - 1.0)
        ang = angle_start + frac * angle_range
        cl = cl0 + cl_per_deg * ang
        flying = 0.5 + 0.5 * math.cos(frac * math.pi)
        drag = 1.0 - flying
        drag = drag_bucket_factor + (1.0 - drag_bucket_factor) * drag
        pts.append(DataPoint(math.radians(ang), cl, flying, drag))

def add_mid_range(pts, n, angle_start, angle_end, cl0, cl_per_deg, drag_bucket_factor,
                  bucket_lo, bucket_hi, transition_distance):
    mid_bucket = 0.5 * (bucket_lo + bucket_hi)
    half_width = 0.5 * (bucket_hi - bucket_lo)
    for i in range(1, n - 1):
        frac = i / (n - 1.0)
        ang = angle_start + frac * (angle_end - angle_start)
        cl = cl0 + cl_per_deg * ang
        a = abs(ang - mid_bucket)
        t = (a - half_width) / transition_distance
        s = smooth_step(t)
        pts.append(DataPoint(math.radians(ang), cl, 1.0, s * drag_bucket_factor))

def get_aerodynamic_data(angle, pts):
    if angle > math.pi:
        angle -= 2.0 * math.pi
    elif angle < -math.pi:
        angle += 2.0 * math.pi
    n = len(pts)
    for i in range(n):
        d0 = pts[i]
        if d0.angle <= angle:
            d1 = pts[(i + 1) % n]
            a1 = d1.angle + (2.0 * math.pi if i == n - 1 else 0.0)
            if a1 >= angle:
                frac = (angle - d0.angle) / (a1 - d0.angle)
                cl = frac * d1.cl + (1.0 - frac) * d0.cl
                flying = frac * d1.flying + (1.0 - frac) * d0.flying
                turb = max(0.0, min(1.0, frac * d1.turb + (1.0 - frac) * d0.turb))
                return cl, flying, turb
    return 0.0, 0.0, 0.0

def build_aerofoil(path):
    e = ET.parse(path).getroot()
    p = {
        "liftFwd": fattr(e, "liftPositionOffsetFractionForwards", 0.5),
        "liftRev": fattr(e, "liftPositionOffsetFractionReverse", -0.5),
        "CDFlying": fattr(e, "CDFlying", 0.006),
        "CDStalled": fattr(e, "CDStalled", 1.7),
        "CM0": fattr(e, "CM0", 0.0),
        "CMPerDeg": fattr(e, "CMPerDeg", 0.0),
        "refRe": fattr(e, "refRe", 200000.0),
        "minReFrac": fattr(e, "minReFrac", 0.1),
        "CDPower": fattr(e, "CDPower", -0.15),
    }
    pts = []
    use_data = battr(e, "useData", True)
    if use_data:
        for d in e.findall("Data"):
            ang = math.radians(fattr(d, "angle"))
            cl = fattr(d, "CL")
            flying = fattr(d, "flying")
            turb = 1.0 - abs(flying)
            turb = fattr(d, "turbulentDrag", turb)
            pts.append(DataPoint(ang, cl, flying, turb))
    if not pts:
        cl0 = fattr(e, "CL0", 0.0)
        cl_per_deg = fattr(e, "CLPerDeg", 0.1)
        pos_att = fattr(e, "positiveAttachedAngle", 9.0)
        pos_range = fattr(e, "positiveStallRange", 10.0)
        neg_att = fattr(e, "negativeAttachedAngle", -9.0)
        neg_range = fattr(e, "negativeStallRange", -10.0)
        bucket_factor = fattr(e, "dragBucketFactor", 0.2)
        bucket_lo = fattr(e, "dragBucketLowerAngle", neg_att)
        bucket_hi = fattr(e, "dragBucketUpperAngle", pos_att)
        cl0_rev = -cl0 * 0.25
        pts += [DataPoint(math.radians(160.0), -0.1, 0.0, 1.0),
                DataPoint(math.radians(170.0), cl0_rev - 1.0, -1.0, 1.0),
                DataPoint(math.radians(-180.0), cl0_rev, -1.0, 1.0),
                DataPoint(math.radians(-170.0), cl0_rev + 1.0, -1.0, 1.0),
                DataPoint(math.radians(-160.0), 0.1, 0.0, 1.0)]
        transition = 0.2 * (bucket_hi - bucket_lo)
        pts.append(DataPoint(math.radians(-90.0), 0.0, 0.0, 1.0))
        add_stall_region(pts, 32, neg_att, neg_range, cl0, cl_per_deg, bucket_factor)
        add_mid_range(pts, 32, neg_att, pos_att, cl0, cl_per_deg, bucket_factor,
                      bucket_lo, bucket_hi, transition)
        add_stall_region(pts, 32, pos_att, pos_range, cl0, cl_per_deg, bucket_factor)
        pts.append(DataPoint(math.radians(90.0), 0.0, 0.0, 1.0))
    pts.sort(key=lambda d: d.angle)
    graph = []
    for i in range(GRAPH_N):
        graph.append(get_aerodynamic_data(i * 2.0 * math.pi / GRAPH_N, pts))
    p["graph"] = graph
    return p

# ------------------------------------------------------------------ aeroplane XML (Wing.cpp)
class WingData:
    def __init__(self):
        self.name = ""
        self.aerofoil = ""
        self.num_sections = 1
        self.num_pieces = 1
        self.position = (0.0, 0.0, 0.0)
        self.rotation = (0.0, 0.0, 0.0)
        self.extents = (1.0, 1.0, 1.0)
        self.shadow = (0.0, 0.0, 0.0)
        self.aspect_ratio = 1.0
        self.span_efficiency = 0.9
        self.control_half_speed = 100.0
        self.roll = self.pitch = self.yaw = 0.0
        self.ground_effect_span = 0.0
        self.ground_effect = 0.0
        self.mass = 1.0
        self.collide = True
        self.is_main = False
        self.control_rate = 10.0
        self.control_clamp = 1e30
        self.trim_control = 0.0
        self.cl_per_deg = self.cd_per_deg = self.cm_per_deg = 0.0
        self.degrees_per_control = 0.0
        self.flap_fraction = 0.0
        self.slop_degrees_per_newton = 0.0
        self.per = [0.0] * 7
        self.abs_ = [0.0] * 7
        self.diff = [0.0] * 7
        self.exp = [1.0] * 7

def read_wing(e, w):
    w.name = sattr(e, "name", w.name)
    w.mass = max(fattr(e, "mass", w.mass), 1e-8)
    w.collide = battr(e, "collide", w.collide)
    w.is_main = battr(e, "isMainWing", w.is_main)
    for i in range(7):
        w.per[i] = fattr(e, "controlPerChannel%d" % i, w.per[i])
        w.abs_[i] = fattr(e, "controlPerAbsChannel%d" % i, w.abs_[i])
        w.diff[i] = fattr(e, "controlDifferentialPerChannel%d" % i, w.diff[i])
        w.exp[i] = fattr(e, "controlExpPerChannel%d" % i, w.exp[i])
    w.control_rate = fattr(e, "controlRate", w.control_rate)
    w.control_clamp = fattr(e, "controlClamp", w.control_clamp)
    w.trim_control = fattr(e, "trimControl", w.trim_control)
    w.cl_per_deg = fattr(e, "CLPerDegree", w.cl_per_deg)
    w.cd_per_deg = fattr(e, "CDPerDegree", w.cd_per_deg)
    w.cm_per_deg = fattr(e, "CMPerDegree", w.cm_per_deg)
    w.degrees_per_control = fattr(e, "degreesPerControl", w.degrees_per_control)
    w.flap_fraction = fattr(e, "flapFraction", w.flap_fraction)
    w.slop_degrees_per_newton = fattr(e, "slopDegreesPerNewton", w.slop_degrees_per_newton)
    w.aerofoil = sattr(e, "aerofoil", w.aerofoil)
    w.num_sections = int(fattr(e, "numSections", w.num_sections))
    w.num_pieces = int(fattr(e, "numPieces", w.num_pieces))
    w.position = vec(e, "position", w.position)
    w.rotation = vec(e, "rotation", w.rotation)
    w.extents = vec(e, "extents", w.extents)
    w.shadow = vec(e, "shadow", w.shadow)
    w.aspect_ratio = fattr(e, "wingAspectRatio", w.aspect_ratio)
    w.span_efficiency = fattr(e, "wingSpanEfficiency", w.span_efficiency)
    w.control_half_speed = fattr(e, "controlHalfSpeed", w.control_half_speed)
    w.roll = fattr(e, "roll", w.roll)
    w.pitch = fattr(e, "pitch", w.pitch)
    w.yaw = fattr(e, "yaw", w.yaw)
    w.ground_effect_span = fattr(e, "groundEffectSpan", w.ground_effect_span)
    ge = e.get("groundEffect")
    if ge is not None:
        w.ground_effect = 1.0 if ge.strip().lower() == "true" else fattr(e, "groundEffect", w.ground_effect)

def parse_glider(path):
    # Aeroplane.xml has several root elements (Physics, Graphics, Audio), so wrap it.
    text = path.read_text(encoding="utf-8", errors="replace")
    tree = ET.fromstring("<Root>" + text + "</Root>")
    aero = tree.find("Physics/Aerodynamics")
    wings = []
    for we in aero.findall("Wing"):
        w = WingData()
        copy = sattr(we, "copy")
        if copy:
            for other in aero.findall("Wing"):
                if sattr(other, "name") == copy:
                    read_wing(other, w)
                    break
        read_wing(we, w)
        if battr(we, "mirror"):
            w.position = (w.position[0], -w.position[1], w.position[2])
            w.extents = (w.extents[0], -w.extents[1], w.extents[2])
            w.rotation = (-w.rotation[0], w.rotation[1], -w.rotation[2])
            w.shadow = (w.shadow[0], -w.shadow[1], w.shadow[2])
            w.roll = -w.roll
            w.yaw = -w.yaw
            w.per[0] *= -1.0
            w.per[2] *= -1.0
        rot = apply_roll_pitch_yaw(w.roll, w.pitch, w.yaw, w.rotation)
        wings.append((w, rot))

    fuselages = []
    for fe in aero.findall("Fuselage"):
        f = {"name": sattr(fe, "name"), "mass": fattr(fe, "mass", 1.0),
             "position": vec(fe, "position"), "rotation": vec(fe, "rotation"),
             "extents": vec(fe, "extents", (1, 1, 1)),
             "CD": vec(fe, "CD", (1, 1, 1)), "collide": battr(fe, "collide", True)}
        fuselages.append(f)

    shapes = []
    for se in tree.findall("Physics/Geometry/Shape"):
        shapes.append({"type": sattr(se, "type"), "mass": max(fattr(se, "mass"), 1e-8),
                       "position": vec(se, "position"), "rotation": vec(se, "rotation"),
                       "extents": vec(se, "extents", (0.1, 0.1, 0.1)),
                       "collide": battr(se, "collide", True)})
    return wings, fuselages, shapes

def parse_engine(path):
    """Port of PropellerEngine::ReadFromXML/Init for the first engine."""
    text = path.read_text(encoding="utf-8", errors="replace")
    tree = ET.fromstring("<Root>" + text + "</Root>")
    e = tree.find("Physics/Aerodynamics/PropellerEngine")
    if e is None:
        return None
    max_rpm = fattr(e, "maxRPM", 0.0)
    if max_rpm == 0.0:
        max_rpm = 10000.0
    min_rpm = fattr(e, "minRPM", 0.0)
    channel = 3
    for i in range(7):
        if fattr(e, "controlPerChannel%d" % i, 0.0) != 0.0:
            channel = i
            break
    return {
        "numBlades": int(fattr(e, "numBlades", 2)),
        "radius": fattr(e, "radius", 0.1905),
        "pitch": fattr(e, "pitch", 0.18),
        "bladeChord": fattr(e, "bladeChord", 0.015),
        "cl0": fattr(e, "CL0", 0.5),
        "clPerDegree": fattr(e, "CLPerDegree", 0.1),
        "cd0": fattr(e, "CD0", 0.05),
        "cdInduced": fattr(e, "CDInducedMultiplier", 2.0),
        "stallAngleDeg": fattr(e, "stallAngle", 10.0),
        "inertia": fattr(e, "inertia", 0.001),
        "maxTorque": fattr(e, "maxTorque", 10.0),
        "maxOmega": max_rpm * 2.0 * math.pi / 60.0,
        "minOmega": min_rpm * 2.0 * math.pi / 60.0,
        "frictionTorque": fattr(e, "frictionTorque", 0.0),
        "aeroTorqueScale": fattr(e, "aeroTorqueScale", 1.0),
        "diskAreaScale": fattr(e, "propDiskAreaScale", 0.4),
        "controlRate": fattr(e, "controlRate", 20.0),
        "controlExp": fattr(e, "controlExp", 1.0),
        "position": vec(e, "position"),
        "controlChannel": channel,
    }

# ------------------------------------------------------------------ assembly
def transform(rot, trans):
    return (rot[0], rot[1], rot[2], trans)

def box_inertia(mass, extents):
    ex, ey, ez = extents
    return (mass / 12.0 * (ey * ey + ez * ez), mass / 12.0 * (ex * ex + ez * ez),
            mass / 12.0 * (ex * ex + ey * ey))

def add_box(mass, extents, rot, trans, com_acc, inertia):
    # inertia in world axes about the origin
    ib = box_inertia(mass, extents)
    # rotate the diagonal box inertia: I_world = R diag(ib) R^T
    r = rot
    for i in range(3):
        for j in range(3):
            s = 0.0
            for k in range(3):
                s += r[i][k] * ib[k] * r[j][k]
            inertia[i][j] += s
    # parallel axis
    d2 = sum(t * t for t in trans)
    for i in range(3):
        for j in range(3):
            inertia[i][j] += mass * ((d2 if i == j else 0.0) - trans[i] * trans[j])
    com_acc[0] += mass * trans[0]
    com_acc[1] += mass * trans[1]
    com_acc[2] += mass * trans[2]

def invert3(m):
    det = (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
           - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
           + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))
    inv = [[(m[(j + 1) % 3][(i + 1) % 3] * m[(j + 2) % 3][(i + 2) % 3]
             - m[(j + 1) % 3][(i + 2) % 3] * m[(j + 2) % 3][(i + 1) % 3]) / det
            for j in range(3)] for i in range(3)]
    return tuple(tuple(r) for r in inv)

def fmt(v):
    if abs(v) < 1e-7:
        return "0"
    if abs(v) >= 1e5 or (abs(v) < 1e-4):
        return "%.6ef" % v
    s = ("%.7f" % v).rstrip("0").rstrip(".")
    return s if s not in ("-0", "") else "0"

def emit_mat(name, m):
    return "{%s}" % ", ".join("{%s}" % ", ".join(fmt(v) for v in row) for row in m)

def emit_transform(rot, trans):
    return "{{%s}, {%s}}" % (", ".join("{%s}" % ", ".join(fmt(v) for v in row) for row in rot),
                            ", ".join(fmt(v) for v in trans))

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    glider_name = sys.argv[1] if len(sys.argv) > 1 else "Weasel"
    out_name = sys.argv[2] if len(sys.argv) > 2 else "glider_data"
    symbol = sys.argv[3] if len(sys.argv) > 3 else "kWeasel"
    ap_xml = VENDOR / "data/SystemData/Aeroplanes" / glider_name / "Aeroplane.xml"
    wings, fuselages, shapes = parse_glider(ap_xml)
    engine = parse_engine(ap_xml)

    # Aerofoils (by name, shared)
    aero_cache = {}
    panels = []
    total_mass = 0.0
    com_acc = [0.0, 0.0, 0.0]
    inertia = [[0.0] * 3 for _ in range(3)]

    for w, rot_deg in wings:
        angle = math.radians(math.sqrt(sum(v * v for v in rot_deg)))
        if angle > 0:
            l = math.sqrt(sum(v * v for v in rot_deg))
            axis = tuple(v / l for v in rot_deg)
        else:
            axis = (1.0, 0.0, 0.0)
        rot = axis_angle(axis, angle)
        wing_tm_rot = rot
        wing_tm_trans = (w.position[0] + rot[1][0] * w.extents[1] * 0.5,
                         w.position[1] + rot[1][1] * w.extents[1] * 0.5,
                         w.position[2] + rot[1][2] * w.extents[1] * 0.5)
        # whole wing as a box for mass/inertia (as Bullet's compound shape)
        add_box(w.mass, w.extents, wing_tm_rot, wing_tm_trans, com_acc, inertia)
        total_mass += w.mass

        ext_x = abs(w.extents[0] / w.num_pieces)
        ext_y = abs(w.extents[1] / w.num_sections)
        for piece in range(w.num_pieces):
            for sect in range(w.num_sections):
                f = (sect + 0.5) / w.num_sections
                g = piece + 0.5
                pos = list(w.position)
                pos[0] -= rot[0][0] * (w.num_pieces * w.extents[0] * 0.5)
                pos[1] -= rot[0][1] * (w.num_pieces * w.extents[0] * 0.5)
                pos[2] -= rot[0][2] * (w.num_pieces * w.extents[0] * 0.5)
                pos[0] += rot[0][0] * w.extents[0] * g
                pos[1] += rot[0][1] * w.extents[0] * g
                pos[2] += rot[0][2] * w.extents[0] * g
                pos[0] += rot[1][0] * w.extents[1] * f
                pos[1] += rot[1][1] * w.extents[1] * f
                pos[2] += rot[1][2] * w.extents[1] * f
                if w.aerofoil not in aero_cache:
                    aero_cache[w.aerofoil] = build_aerofoil(
                        VENDOR / "data" / (w.aerofoil + ".xml"))
                ge_span = w.ground_effect_span if w.ground_effect_span > 0 else \
                    ext_x * w.aspect_ratio * w.ground_effect
                panels.append({
                    "wing": w, "rot": rot, "pos": tuple(pos), "ext_x": ext_x, "ext_y": ext_y,
                    "aero": list(aero_cache).index(w.aerofoil), "ground_effect_span": ge_span,
                })

    def axis_from_deg(rot_deg):
        length = math.sqrt(sum(v * v for v in rot_deg))
        angle = math.radians(length)
        axis = tuple(v / length for v in rot_deg) if length > 0 else (1.0, 0.0, 0.0)
        return axis_angle(axis, angle)

    for f in fuselages:
        rot = axis_from_deg(f["rotation"])
        add_box(f["mass"], f["extents"], rot, f["position"], com_acc, inertia)
        total_mass += f["mass"]

    for s in shapes:
        rot = axis_from_deg(s["rotation"])
        add_box(s["mass"], s["extents"], rot, s["position"], com_acc, inertia)
        total_mass += s["mass"]

    com = tuple(c / total_mass for c in com_acc)
    # inertia about the CoM
    inertia = [[inertia[i][j] - total_mass * ((sum(c * c for c in com) if i == j else 0.0)
                                              - com[i] * com[j]) for j in range(3)] for i in range(3)]
    inertia = tuple(tuple(row) for row in inertia)
    inertia_inv = invert3(inertia)

    print("glider %s: mass %.3f kg, CoM (%.3f, %.3f, %.3f), panels %d, aerofoils %d"
          % (glider_name, total_mass, com[0], com[1], com[2], len(panels), len(aero_cache)))
    print("inertia diag %.4f %.4f %.4f" % (inertia[0][0], inertia[1][1], inertia[2][2]))

    # ---------------------------------------------------------------- emit C
    tag = glider_name.upper()
    lines = []
    add = lines.append
    add("// Generated by tools/bake_picasim.py from PicaSim 1.9.0 - do not edit.")
    add("// Source: vendor/picasim/data/SystemData/Aeroplanes/%s/Aeroplane.xml" % glider_name)
    guard = "PICASIM_" + out_name.upper() + "_H"
    add("#ifndef " + guard)
    add("#define " + guard)
    add("")
    add("#include \"sim/glider_types.h\"")
    add("")
    # A namespace per baked aeroplane: the arrays inside have generic names
    # (kAerofoils, kPanels, ...) and two of these headers are included together.
    add("namespace %s_ns {" % out_name)
    add("")
    add("static const GAerofoilDef kAerofoils[%d] = {" % len(aero_cache))
    for name, a in aero_cache.items():
        add("  // %s" % name.split("/")[-1])
        add("  {%s, %s, %s, %s, %s, %s, %s, %s, %s, %s}," % (
            fmt(a["liftFwd"]), fmt(a["liftRev"]), fmt(a["CDFlying"]), fmt(a["CDStalled"]),
            fmt(a["CM0"]), fmt(a["CMPerDeg"]), fmt(a["refRe"]), fmt(a["minReFrac"]),
            fmt(a["CDPower"]),
            "{%s}" % ", ".join(
                "{%s, %s, %s}" % (fmt(g[0]), fmt(g[1]), fmt(g[2])) for g in a["graph"])))
    add("};")
    add("")
    add("static const GPanelDef kPanels[%d] = {" % len(panels))
    for p in panels:
        w = p["wing"]
        pos = tuple(p["pos"][i] - com[i] for i in range(3))
        add("  { // %s" % w.name)
        add("    %s," % emit_transform(p["rot"], pos))
        add("    %s, %s, %s, %s, %s, %s," % (fmt(p["ext_x"]), fmt(p["ext_y"]),
                                             fmt(p["ext_x"] * p["ext_y"]), fmt(w.aspect_ratio),
                                             fmt(w.span_efficiency), fmt(w.control_half_speed)))
        add("    %d, %s, %s, %s, %s, %s, %s, %s, %s," % (
            p["aero"], fmt(p["ground_effect_span"]), fmt(w.cl_per_deg), fmt(w.cd_per_deg),
            fmt(w.cm_per_deg), fmt(w.degrees_per_control), fmt(w.flap_fraction),
            fmt(w.trim_control), fmt(w.control_rate)))
        add("    %s," % fmt(w.control_clamp))
        add("    {%s}," % ", ".join(fmt(v) for v in w.per))
        add("    {%s}," % ", ".join(fmt(v) for v in w.abs_))
        add("    {%s}," % ", ".join(fmt(v) for v in w.diff))
        add("    {%s}," % ", ".join(fmt(v) for v in w.exp))
        add("    {%s}," % ", ".join(fmt(v) for v in w.shadow))
        add("  },")
    add("};")
    add("")
    add("static const GFuselageDef kFuselages[%d] = {" % max(1, len(fuselages)))
    if not fuselages:
        add("  {{0}},  // none")
    for f in fuselages:
        pos = tuple(f["position"][i] - com[i] for i in range(3))
        rot_deg = f["rotation"]
        length = math.sqrt(sum(v * v for v in rot_deg))
        angle = math.radians(length)
        rot = axis_angle(tuple(v / length for v in rot_deg) if length > 0 else (1, 0, 0), angle)
        add("  {%s, {%s}, {%s}, %s}," % (emit_transform(rot, pos),
                                        ", ".join(fmt(v) for v in f["extents"]),
                                        ", ".join(fmt(v) for v in f["CD"]), fmt(f["mass"])))
    add("};")
    add("")
    add("static const GliderDef %s = {" % symbol)
    add("  \"%s\"," % glider_name)
    add("  %s, %d, %d," % (fmt(total_mass), len(panels), len(aero_cache)))
    add("  {%s}," % ", ".join(fmt(v) for v in (inertia[0][0], inertia[1][1], inertia[2][2],
                                               inertia[0][1], inertia[0][2], inertia[1][2])))
    add("  {%s}," % ", ".join(fmt(v) for v in (inertia_inv[0][0], inertia_inv[1][1],
                                               inertia_inv[2][2], inertia_inv[0][1],
                                               inertia_inv[0][2], inertia_inv[1][2])))
    add("  kPanels, kAerofoils, kFuselages, %d," % len(fuselages))
    add("  %s, %s, %s, %s, %s, %s," % (fmt(6.0), fmt(-5.0), fmt(1.3), fmt(1.5), fmt(-1.5), fmt(1.0)))
    if engine is not None:
        epos = tuple(engine["position"][i] - com[i] for i in range(3))
        add("  // PropellerEngine: %d blades, %.4f m radius, %.1f RPM max" %
            (engine["numBlades"], engine["radius"], engine["maxOmega"] * 60.0 / (2.0 * math.pi)))
        add("  {%s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, {%s}, %d, %d}," % (
            fmt(engine["maxTorque"]), fmt(engine["maxOmega"]), fmt(engine["minOmega"]),
            fmt(engine["frictionTorque"]), fmt(engine["radius"]), fmt(engine["pitch"]),
            fmt(engine["bladeChord"]), fmt(engine["inertia"]), fmt(engine["cl0"]),
            fmt(engine["clPerDegree"]), fmt(engine["cd0"]), fmt(engine["cdInduced"]),
            fmt(engine["stallAngleDeg"]), fmt(engine["aeroTorqueScale"]),
            fmt(engine["diskAreaScale"]), fmt(engine["controlRate"]), fmt(engine["controlExp"]),
            ", ".join(fmt(v) for v in epos), engine["numBlades"], engine["controlChannel"]))
        # Fixed per-plane elevator trim is applied on top of the baked airframe
        # (content.cpp fills it); 0 keeps every glider's existing trim.
        lines[-1] += " 0.0f,"
    else:
        add("  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, {0, 0, 0}, 0, 0}, 0.0f,")
    add("};")
    add("")
    add("}  // namespace %s_ns" % out_name)
    add("")
    add("#endif")
    (OUT / (out_name + ".h")).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("wrote src/data/%s.h (%d lines, %s)" % (out_name, len(lines), symbol))

    # ---------------------------------------------------------------- terrain
    # A slope site: the Mountains heightmap, cropped around the steepest flyable slope.
    pano = VENDOR / "data/SystemData/Panoramas/Mountains/Panorama.xml"
    pe = ET.parse(pano).getroot()
    nx = int(fattr(pe, "nx"))
    dx = fattr(pe, "dx")
    zmin, zmax = fattr(pe, "minZ"), fattr(pe, "maxZ")
    raw = (VENDOR / "data/SystemData/Panoramas/Mountains/heightmap.raw").read_bytes()
    vals = struct.unpack("<%dH" % (nx * nx), raw)

    def z_at(i, j):
        return zmin + (zmax - zmin) * vals[j * nx + i] / 65535.0

    # Steepest slope with a decent height, away from the map edge.
    best = (-1e9, nx // 2, nx // 2)
    for j in range(30, nx - 30, 6):
        for i in range(30, nx - 30, 6):
            gx = (z_at(i + 8, j) - z_at(i - 8, j)) / (16 * dx)
            gy = (z_at(i, j + 8) - z_at(i, j - 8)) / (16 * dx)
            score = math.hypot(gx, gy) * 100.0 + z_at(i, j) / 10.0
            if score > best[0]:
                best = (score, i, j)
    _, li, lj = best
    launch_x, launch_y = li * dx, lj * dx
    launch_z = z_at(li, lj)
    gx = (z_at(li + 8, lj) - z_at(li - 8, lj)) / (16 * dx)
    gy = (z_at(li, lj + 8) - z_at(li, lj - 8)) / (16 * dx)

    # Crop 128 samples at 10 m around the launch point.
    step = 2
    half = 64
    i0 = max(0, min(nx - 1 - (128 - 1) * step, li - half))
    j0 = max(0, min(nx - 1 - (128 - 1) * step, lj - half))
    hm = []
    for j in range(128):
        for i in range(128):
            hm.append(int(round(z_at(i0 + i * step, j0 + j * step) * 100.0)))
    tlines = ["// Generated by tools/bake_picasim.py from PicaSim 1.9.0 - do not edit.",
              "// Source: vendor/picasim/data/SystemData/Panoramas/Mountains/heightmap.raw",
              "#ifndef PICASIM_TERRAIN_DATA_H", "#define PICASIM_TERRAIN_DATA_H", "",
              "static const float kTerrainCellSize = %s;" % fmt(dx * step),
              "static const float kTerrainOriginX = %s;" % fmt(i0 * dx),
              "static const float kTerrainOriginY = %s;" % fmt(j0 * dx),
              "static const int kTerrainN = 128;",
              "static const float kTerrainPlainHeight = %s;" % fmt(fattr(pe, "plainHeight")),
              "static const float kTerrainWindBearing = %s;" % fmt(fattr(pe, "windBearing")),
              "// Slope launch point and the uphill direction (the wind blows into the slope).",
              "static const float kLaunchX = %s;" % fmt(launch_x),
              "static const float kLaunchY = %s;" % fmt(launch_y),
              "static const float kLaunchZ = %s;" % fmt(launch_z),
              "static const float kLaunchGradX = %s;" % fmt(gx),
              "static const float kLaunchGradY = %s;" % fmt(gy), "",
              "static const int16_t kTerrainHeights[128 * 128] = {"]
    for j in range(128):
        row = hm[j * 128:(j + 1) * 128]
        tlines.append("  " + ", ".join(str(v) for v in row) + ",")
    tlines += ["};", "", "#endif"]
    (OUT / "terrain_data.h").write_text("\n".join(tlines) + "\n", encoding="utf-8")
    print("wrote src/data/terrain_data.h (128x128, %.0f m cells, origin %.0f,%.0f, launch %.0f,%.0f z=%.1f grad %.2f,%.2f)"
          % (dx * step, i0 * dx, j0 * dx, launch_x, launch_y, launch_z, gx, gy))

if __name__ == "__main__":
    main()

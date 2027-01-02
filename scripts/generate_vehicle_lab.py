#!/usr/bin/env python3
"""Deterministic authoring tool for the Vehicle Lab assets.

Generates:
  assets/scenes/vehicle-lab.vkscene
  assets/models/vehicles/builtin/*.vkvehicle
  assets/models/vehicles/parts/*.vkpart

All geometry is expressed in the engine's existing vehicle component SDF
schema (VehicleGeometry: rounded boxes, boxes, ellipsoids, spheres, cylinders,
capsules, tapered capsules, tori and CSG operations) and executed by the
engine octree raymarcher. The script is an authoring convenience only; the
generated JSON files are the runtime source of truth.
"""
import json
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCENES = os.path.join(ROOT, "assets", "scenes")
VEHICLES = os.path.join(ROOT, "assets", "models", "vehicles")
BUILTIN = os.path.join(VEHICLES, "builtin")
PARTS = os.path.join(VEHICLES, "parts")


def v3(x, y, z):
    def one(v):
        return v if isinstance(v, str) else round(float(v), 5)
    return [one(x), one(y), one(z)]


def prim(kind, pos=(0, 0, 0), rot=(0, 0, 0), **kw):
    out = {"type": kind, "position": v3(*pos), "rotationDeg": v3(*rot)}
    out.update(kw)
    return out


def box(hx, hy, hz, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("box", pos, rot, half=v3(hx, hy, hz))


def rb(hx, hy, hz, pos=(0, 0, 0), rot=(0, 0, 0), r=0.04):
    return prim("roundedBox", pos, rot, half=v3(hx, hy, hz),
                cornerRadius=max(0.003, min(r, hx, hy, hz) * 0.9))


def ell(rx, ry, rz, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("ellipsoid", pos, rot, radii=v3(rx, ry, rz))


def sphere(r, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("sphere", pos, rot, radius=r)


def cyl(radius, height, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("cylinder", pos, rot, radius=radius, height=height)


def cap(radius, half_length, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("capsule", pos, rot, radius=radius, halfLength=half_length)


def tcap(r1, r2, half_length, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("taperedCapsule", pos, rot, radiusA=r1, radiusB=r2,
                halfLength=half_length)


def torus(major, minor, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("torus", pos, rot, majorRadius=major, minorRadius=minor)


def prism(sides, radius, half_depth, pos=(0, 0, 0), rot=(0, 0, 0)):
    return prim("prism", pos, rot, sides=sides, radius=radius,
                halfDepth=half_depth)


def union(*children):
    return {"type": "union", "children": list(children)}


def smooth(*children, k=0.04):
    return {"type": "smoothUnion", "smoothness": k, "children": list(children)}


def inter(*children):
    return {"type": "intersection", "children": list(children)}


def sub(base, *cuts):
    return {"type": "subtraction", "children": [base, *cuts]}


def ssub(base, *cuts, k=0.04):
    return {"type": "smoothSubtraction", "smoothness": k,
            "children": [base, *cuts]}


def transform(child, pos=(0, 0, 0), rot=(0, 0, 0), scale=1.0):
    scale_value = (v3(*scale) if isinstance(scale, (tuple, list))
                   else round(float(scale), 5))
    return {"type": "transform", "position": v3(*pos),
            "rotationDeg": v3(*rot), "scale": scale_value, "child": child}


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def q_from_axis_angle(axis, angle):
    length = math.sqrt(sum(c * c for c in axis))
    if length < 1e-9:
        return (0.0, 0.0, 0.0, 1.0)
    x, y, z = [c / length for c in axis]
    s = math.sin(angle * 0.5)
    return (x * s, y * s, z * s, math.cos(angle * 0.5))


def q_from_euler(yaw, pitch, roll):
    qy = q_from_axis_angle((0, 1, 0), math.radians(yaw))
    qx = q_from_axis_angle((1, 0, 0), math.radians(pitch))
    qz = q_from_axis_angle((0, 0, 1), math.radians(roll))
    return qmul(qmul(qy, qx), qz)


def euler_from_quat(q):
    x, y, z, w = q
    # Rotation matrix columns (matches glm::mat3_cast).
    r00 = 1 - 2 * (y * y + z * z)
    r10 = 2 * (x * y + z * w)
    r20 = 2 * (x * z - y * w)
    r01 = 2 * (x * y - z * w)
    r11 = 1 - 2 * (x * x + z * z)
    r21 = 2 * (y * z + x * w)
    r02 = 2 * (x * z + y * w)
    r12 = 2 * (y * z - x * w)
    r22 = 1 - 2 * (x * x + y * y)
    # m[col][row] == r(row, col)
    pitch = math.asin(max(-1.0, min(1.0, -r12)))
    if abs(r12) < 0.9999:
        yaw = math.atan2(r02, r22)
        roll = math.atan2(r10, r11)
    else:
        yaw = math.atan2(-r20, r00)
        roll = 0.0
    return (math.degrees(yaw), math.degrees(pitch), math.degrees(roll))


def align_y_euler(direction):
    dx, dy, dz = direction
    length = math.sqrt(dx * dx + dy * dy + dz * dz)
    if length < 1e-9:
        return (0.0, 0.0, 0.0)
    dx, dy, dz = dx / length, dy / length, dz / length
    dot = max(-1.0, min(1.0, dy))
    if dot > 0.999999:
        return (0.0, 0.0, 0.0)
    if dot < -0.999999:
        return (0.0, 0.0, 180.0)
    axis = (-dz, 0.0, dx)  # cross((0,1,0),(dx,dy,dz))
    angle = math.acos(dot)
    q = q_from_axis_angle(axis, angle)
    return euler_from_quat(q)


def midpoint(a, b):
    return tuple((a[i] + b[i]) * 0.5 for i in range(3))


def sub3(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def length3(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def capsule_between(a, b, radius, inflate=0.0):
    delta = sub3(b, a)
    half = max(0.0, length3(delta) * 0.5 - radius + inflate)
    return cap(radius, half, midpoint(a, b), align_y_euler(delta))


def cylinder_between(a, b, radius):
    delta = sub3(b, a)
    return cyl(radius, max(0.002, length3(delta)), midpoint(a, b),
               align_y_euler(delta))


def bars_geometry(center, bars):
    nodes = []
    for a, b, radius in bars:
        la = sub3(a, center)
        lb = sub3(b, center)
        nodes.append(capsule_between(la, lb, radius))
    return nodes[0] if len(nodes) == 1 else union(*nodes)


def srgb_to_linear(c):
    c = max(0.0, min(1.0, float(c)))
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def srgb(r, g, b):
    return [round(srgb_to_linear(r), 5), round(srgb_to_linear(g), 5),
            round(srgb_to_linear(b), 5)]


def hsv_to_linear_rgb(hsv):
    h = float(hsv[0]) % 360.0
    sat = max(0.0, min(1.0, float(hsv[1])))
    val = max(0.0, min(1.0, float(hsv[2])))
    c = val * sat
    hp = h / 60.0
    x = c * (1.0 - abs((hp % 2.0) - 1.0))
    if hp < 1: r, g, b = c, x, 0.0
    elif hp < 2: r, g, b = x, c, 0.0
    elif hp < 3: r, g, b = 0.0, c, x
    elif hp < 4: r, g, b = 0.0, x, c
    elif hp < 5: r, g, b = x, 0.0, c
    else: r, g, b = c, 0.0, x
    m = val - c
    return [round(srgb_to_linear(r + m), 5), round(srgb_to_linear(g + m), 5),
            round(srgb_to_linear(b + m), 5)]


def material_entry(base, hsv, procedural=True, painter_scale=1.0, **kw):
    # Generated assets use the automotive PBR path: base/procedural remain
    # legacy-compatible fields (0 / false in generated files) while albedo and
    # the lighting lobes are explicit linear values.
    entry = {
        "procedural": False,
        "base": 0,
        "hsv": v3(*hsv),
        "painterScale": round(float(painter_scale), 5),
        "albedo": hsv_to_linear_rgb(hsv),
        "roughness": 0.5,
        "metallic": 0.0,
        "clearcoat": 0.0,
        "clearcoatRoughness": 0.08,
        "ior": 1.5,
        "transmission": 0.0,
        "thickness": 0.0,
        "microVariation": 0.0,
    }
    if "albedo" in kw:
        entry["albedo"] = [round(float(c), 5) for c in kw.pop("albedo")]
    if "clearcoat_roughness" in kw:
        entry["clearcoatRoughness"] = round(float(kw.pop("clearcoat_roughness")), 5)
    if "micro_variation" in kw:
        entry["microVariation"] = round(float(kw.pop("micro_variation")), 5)
    entry.update(kw)
    return entry


def mp(hsv, **kw):
    return material_entry(0, hsv, **kw)


def palette(paint_hsv, caliper_hsv, leather_hsv, interior_dark=True):
    mats = {
        "paint.body": mp(paint_hsv, roughness=0.38, metallic=0.45,
                         clearcoat=0.95, clearcoat_roughness=0.035,
                         micro_variation=0.22),
        "paint.secondary": mp((paint_hsv[0], paint_hsv[1] * 0.85,
                               max(0.08, paint_hsv[2] * 0.55)),
                              roughness=0.42, metallic=0.38, clearcoat=0.90,
                              clearcoat_roughness=0.045, micro_variation=0.20),
        "paint.race": mp((35.0, 0.85, 0.62), roughness=0.36, metallic=0.25,
                         clearcoat=0.90, clearcoat_roughness=0.04,
                         micro_variation=0.18),
        "trim.dark": mp((0.0, 0.2, 0.12), albedo=[0.022, 0.023, 0.025],
                        roughness=0.62),
        "plastic.dark": mp((0.0, 0.2, 0.12), albedo=[0.018, 0.018, 0.020],
                           roughness=0.55),
        "trim.gloss": mp((0.0, 0.1, 0.08), albedo=[0.008, 0.008, 0.009],
                         roughness=0.16, clearcoat=0.92,
                         clearcoat_roughness=0.045),
        "trim.chrome": mp((0.0, 0.1, 0.85), albedo=[0.55, 0.56, 0.58],
                          roughness=0.07, metallic=1.0),
        "plastic.light": mp((0.0, 0.05, 0.55), albedo=srgb(0.48, 0.48, 0.46),
                            roughness=0.52),
        "glass.tinted": mp((210.0, 0.62, 0.24), albedo=[0.040, 0.065, 0.065],
                           roughness=0.035, ior=1.52, transmission=0.68,
                           thickness=0.005),
        "rubber.tyre": mp((0.0, 0.35, 0.10), albedo=[0.012, 0.012, 0.013],
                          roughness=0.86),
        "rubber.trim": mp((0.0, 0.3, 0.10), albedo=[0.015, 0.015, 0.016],
                          roughness=0.80),
        "rubber.hose": mp((0.0, 0.3, 0.10), albedo=[0.014, 0.014, 0.015],
                          roughness=0.78),
        "metal.alloy": mp((0.0, 0.05, 0.72), albedo=[0.44, 0.45, 0.47],
                          roughness=0.24, metallic=0.95, clearcoat=0.25,
                          clearcoat_roughness=0.10),
        "metal.chrome": mp((0.0, 0.02, 0.90), albedo=[0.62, 0.63, 0.65],
                           roughness=0.07, metallic=1.0),
        "metal.steel": mp((0.0, 0.10, 0.46), albedo=[0.30, 0.31, 0.33],
                          roughness=0.38, metallic=0.88),
        "metal.cast": mp((0.0, 0.12, 0.36), albedo=[0.20, 0.20, 0.21],
                         roughness=0.58, metallic=0.72),
        "metal.dark": mp((0.0, 0.20, 0.16), albedo=[0.055, 0.057, 0.062],
                         roughness=0.46, metallic=0.80),
        "metal.spring": mp((0.0, 0.30, 0.38), albedo=[0.24, 0.20, 0.16],
                           roughness=0.36, metallic=0.78, clearcoat=0.25,
                           clearcoat_roughness=0.12),
        "metal.exhaust": mp((0.0, 0.18, 0.34), albedo=[0.27, 0.23, 0.19],
                            roughness=0.40, metallic=0.88),
        "brake.disc": mp((0.0, 0.06, 0.56), albedo=[0.32, 0.32, 0.33],
                         roughness=0.30, metallic=0.92),
        "brake.caliper": mp(caliper_hsv, roughness=0.30, metallic=0.12,
                            clearcoat=0.88, clearcoat_roughness=0.05),
        "brake.pad": mp((0.0, 0.2, 0.08), albedo=[0.020, 0.019, 0.018],
                        roughness=0.90),
        "light.head": mp((45.0, 0.08, 0.82), albedo=[0.42, 0.43, 0.40],
                         roughness=0.08, clearcoat=1.0,
                         clearcoat_roughness=0.03, emissive=True,
                         emission=v3(0.9, 0.88, 0.78), emissionIntensity=0.32),
        "light.tail": mp((0.0, 0.78, 0.42), albedo=[0.20, 0.008, 0.006],
                         roughness=0.12, clearcoat=1.0,
                         clearcoat_roughness=0.03, emissive=True,
                         emission=v3(0.8, 0.04, 0.025), emissionIntensity=0.42),
        "light.amber": mp((35.0, 0.85, 0.55), albedo=[0.32, 0.13, 0.01],
                          roughness=0.14, clearcoat=1.0,
                          clearcoat_roughness=0.03, emissive=True,
                          emission=v3(0.9, 0.42, 0.03), emissionIntensity=0.34),
        "light.white": mp((0.0, 0.03, 0.82), albedo=[0.42, 0.43, 0.45],
                          roughness=0.12, clearcoat=1.0,
                          clearcoat_roughness=0.03, emissive=True,
                          emission=v3(0.86, 0.88, 0.93), emissionIntensity=0.30),
        "int.leather": mp(leather_hsv, roughness=0.46, clearcoat=0.14,
                          clearcoat_roughness=0.28, micro_variation=0.06),
        "int.fabric": mp((leather_hsv[0], 0.35, 0.20),
                         albedo=srgb(0.22, 0.21, 0.20), roughness=0.88),
        "int.dashboard": mp((0.0, 0.3, 0.09), albedo=[0.018, 0.019, 0.021],
                            roughness=0.64),
        "int.trim": mp((0.0, 0.08, 0.52), albedo=[0.32, 0.33, 0.35],
                       roughness=0.26, metallic=0.75, clearcoat=0.55,
                       clearcoat_roughness=0.08),
        "int.wood": mp((25.0, 0.52, 0.30), roughness=0.36, clearcoat=0.55,
                       clearcoat_roughness=0.07),
        "int.carpet": mp((0.0, 0.25, 0.12), albedo=[0.016, 0.015, 0.014],
                         roughness=0.94),
        "int.headliner": mp((40.0, 0.06, 0.22), albedo=srgb(0.20, 0.19, 0.18),
                            roughness=0.84),
        "display.screen": mp((205.0, 0.5, 0.28), albedo=[0.008, 0.010, 0.014],
                             roughness=0.08, clearcoat=0.85,
                             clearcoat_roughness=0.04, emissive=True,
                             emission=v3(0.05, 0.16, 0.25),
                             emissionIntensity=0.7),
        "gauge.face": mp((210.0, 0.22, 0.10), albedo=[0.008, 0.009, 0.010],
                         roughness=0.34),
        "gauge.needle": mp((0.0, 0.85, 0.65), albedo=[0.30, 0.03, 0.01],
                           roughness=0.24, emissive=True,
                           emission=v3(0.9, 0.2, 0.03), emissionIntensity=0.5),
        "pedal.rubber": mp((0.0, 0.35, 0.10), albedo=[0.018, 0.018, 0.019],
                           roughness=0.82),
        "plate.white": mp((0.0, 0.03, 0.78), albedo=srgb(0.82, 0.82, 0.80),
                          roughness=0.42),
    }
    if not interior_dark:
        mats["int.fabric"] = mp((leather_hsv[0], 0.30, 0.42),
                                albedo=srgb(0.55, 0.47, 0.38), roughness=0.88)
    return mats

BODY_STYLE_INFO = {
    "hatchback": dict(waist_inset=0.06, shell_thickness=0.07, skirt_ratio=0.88, cowl_frac=0.60, nose_drop=0.045, belt_rise=0.045,
                      nose_lift=0.09, tail_lift=0.10, deck=False,
                      deck_above_belt=0.0, rear_above_belt=0.04,
                      tail_drop=0.035, shelf_base=0.20, trunk_base=0.0,
                      top_tail=0.82, default_hood=1.22, default_front_slope=34.0,
                      default_rear_slope=48.0, default_fender=0.45,
                      default_rear_arch=0.55, quarter=False, coupe=False,
                      side_doors=4, bed_floor_drop=0.0),
    "sedan": dict(waist_inset=0.085, shell_thickness=0.07, skirt_ratio=0.9, cowl_frac=0.59, nose_drop=0.050, belt_rise=0.065,
                  nose_lift=0.075, tail_lift=0.085, deck=True,
                  deck_above_belt=0.030, rear_above_belt=0.0,
                  tail_drop=0.055, shelf_base=0.0, trunk_base=0.88,
                  top_tail=0.80, default_hood=1.30, default_front_slope=38.0,
                  default_rear_slope=34.0, default_fender=0.55,
                  default_rear_arch=0.55, quarter=False, coupe=False,
                  side_doors=4, bed_floor_drop=0.0),
    "sportscoupe": dict(waist_inset=0.11, shell_thickness=0.068, skirt_ratio=0.88, cowl_frac=0.56, nose_drop=0.065, belt_rise=0.050,
                        nose_lift=0.065, tail_lift=0.08, deck=True,
                        deck_above_belt=0.025, rear_above_belt=0.0,
                        tail_drop=0.035, shelf_base=0.0, trunk_base=0.50,
                        top_tail=0.78, default_hood=1.42,
                        default_front_slope=32.0, default_rear_slope=29.0,
                        default_fender=0.78, default_rear_arch=0.45,
                        quarter=False, coupe=True, side_doors=2,
                        bed_floor_drop=0.0),
    "stationwagon": dict(waist_inset=0.07, shell_thickness=0.07, skirt_ratio=0.89, cowl_frac=0.60, nose_drop=0.045, belt_rise=0.050,
                         nose_lift=0.09, tail_lift=0.10, deck=False,
                         deck_above_belt=0.0, rear_above_belt=0.030,
                         tail_drop=0.030, shelf_base=0.10, trunk_base=0.0,
                         top_tail=0.84, default_hood=1.30,
                         default_front_slope=33.0, default_rear_slope=64.0,
                         default_fender=0.50, default_rear_arch=0.60,
                         quarter=True, coupe=False, side_doors=4,
                         bed_floor_drop=0.0),
    "suv": dict(waist_inset=0.05, shell_thickness=0.075, skirt_ratio=0.94, cowl_frac=0.61, nose_drop=0.040, belt_rise=0.060,
                nose_lift=0.14, tail_lift=0.14, deck=False,
                deck_above_belt=0.0, rear_above_belt=0.035,
                tail_drop=0.035, shelf_base=0.09, trunk_base=0.0,
                top_tail=0.86, default_hood=1.30, default_front_slope=36.0,
                default_rear_slope=72.0, default_fender=0.55,
                default_rear_arch=0.60, quarter=True, coupe=False,
                side_doors=4, bed_floor_drop=0.0),
    "pickup": dict(waist_inset=0.04, shell_thickness=0.08, skirt_ratio=0.95, cowl_frac=0.62, nose_drop=0.040, belt_rise=0.055,
                   nose_lift=0.15, tail_lift=0.15, deck=False,
                   deck_above_belt=0.0, rear_above_belt=0.020,
                   tail_drop=0.015, shelf_base=0.0, trunk_base=0.0,
                   top_tail=0.90, default_hood=1.42, default_front_slope=40.0,
                   default_rear_slope=76.0, default_fender=0.65,
                   default_rear_arch=0.50, quarter=False, coupe=False,
                   side_doors=4, bed_floor_drop=0.36),
    "supercar": dict(waist_inset=0.125, shell_thickness=0.062, skirt_ratio=0.85, cowl_frac=0.54, nose_drop=0.110, belt_rise=0.050,
                     nose_lift=0.06, tail_lift=0.075, deck=False,
                     deck_above_belt=0.0, rear_above_belt=0.055,
                     tail_drop=0.020, shelf_base=0.08, trunk_base=0.0,
                     top_tail=0.80, default_hood=1.32,
                     default_front_slope=24.0, default_rear_slope=18.0,
                     default_fender=0.92, default_rear_arch=0.50,
                     quarter=False, coupe=True, side_doors=2,
                     bed_floor_drop=0.0),
}

def bound_box(length, width, height):
    # Tight door-opening-safe root cube: covers the body plus swung-door
    # clearance while avoiding the old 10.4 m cube that doubled octree depth.
    half_l = length * 0.5 + 1.4
    half_w = width * 0.5 + 1.2
    half_size = max(half_l, half_w, height * 0.5 + 0.6)
    return {"min": v3(-half_size, -0.35, -half_size),
            "length": round(max(2.0 * half_size, height + 0.8), 5)}


class VehicleBuilder:
    def __init__(self, params):
        self.p = params
        self.materials = palette(params["paint_hsv"], params["caliper_hsv"],
                                 params["leather_hsv"],
                                 params.get("interior_dark", True))
        if params.get("trim_wood"):
            self.materials["int.trim"] = self.materials["int.wood"]
        self.components = []
        self.sockets = {}
        self.ids = set()
        self.halfL = params["length"] * 0.5
        self.halfW = params["width"] * 0.5
        self.height = params["height"]
        self.wheelbase = params["wheelbase"]
        self.track = params["track"]
        self.wheelR = params["wheel_radius"]
        self.wheelW = params["wheel_width"]
        self.clearance = params["ground_clearance"]
        self.frontR = params.get("front_wheel_radius", self.wheelR)
        self.rearR = params.get("rear_wheel_radius", self.wheelR)
        self.length = params["length"]
        self.frontOverhang = params.get(
            "front_overhang", max(0.5, (self.length - self.wheelbase) * 0.5))
        self.rearOverhang = params.get(
            "rear_overhang", max(0.5, (self.length - self.wheelbase) * 0.5))
        self.axleFront = self.length * 0.5 - self.frontOverhang
        self.axleRear = -self.length * 0.5 + self.rearOverhang
        self.bodyStyle = params["body_style"]
        self.bodyCategory = params.get("body_category", "sedan")
        info = BODY_STYLE_INFO[self.bodyCategory]
        self.design = {
            "category": self.bodyCategory,
            "length": self.length,
            "width": params["width"],
            "height": self.height,
            "wheelbase": self.wheelbase,
            "frontOverhang": self.frontOverhang,
            "rearOverhang": self.rearOverhang,
            "frontTrack": params.get("front_track", self.track),
            "rearTrack": params.get("rear_track", self.track),
            "wheelRadius": self.wheelR,
            "tireWidth": self.wheelW,
            "groundClearance": self.clearance,
            "hoodLength": params.get("hood_length", info["default_hood"]),
            "cabinPosition": params.get("cabin_position", 0.0),
            "roofCurvature": params.get("roof_curvature", 0.04),
            "frontSlope": params.get("front_slope", info["default_front_slope"]),
            "rearSlope": params.get("rear_slope", info["default_rear_slope"]),
            "fenderShape": params.get("fender_shape", info["default_fender"]),
            "rearBodyArchitecture": params.get(
                "rear_body_architecture", info["default_rear_arch"]),
        }
        self.doors = params["doors"]
        self.sideDoors = info["side_doors"]
        self.drive = params["drive"]
        self.transverse = self.drive == "FWD"
        self.roofY = self.height - 0.02
        self.cabinFront = params.get("cabin_front", 0.72)
        self.cabinRear = params.get("cabin_rear", -1.30 if self.bodyStyle != "suv" else -1.62)
        self.cabinCenter = (self.cabinFront + self.cabinRear) * 0.5
        self.cabinHalf = (self.cabinFront - self.cabinRear) * 0.5
        self.paintTile = 0.05
        self.detailTile = 0.035
        self.designInfo = info

    def bodyLayout(self):
        d = self.design
        info = self.designInfo
        hL = d["length"] * 0.5
        hW = d["width"] * 0.5
        H = d["height"]
        GC = d["groundClearance"]
        span = H - GC
        cowlZ = hL - d["hoodLength"]
        cowlY = GC + span * info["cowl_frac"]
        noseTop = cowlY - span * info["nose_drop"]
        beltFront = cowlY - 0.025
        beltRear = beltFront + info["belt_rise"]
        bottomNose = GC + info["nose_lift"]
        bottomTail = GC + info["tail_lift"]
        fasciaLo = bottomNose + 0.02
        fasciaHi = noseTop - 0.015
        fasciaMid = 0.5 * (fasciaLo + fasciaHi)
        rearY = min(H - 0.05, beltRear + info["rear_above_belt"])
        tailTop = rearY - info["tail_drop"]
        frontRun = max(0.25, (H - cowlY) / math.tan(math.radians(d["frontSlope"])))
        roofFront = cowlZ - frontRun + d["cabinPosition"]
        if info["deck"]:
            trunk = max(0.25, info["trunk_base"] +
                        (d["rearBodyArchitecture"] - 0.5) * 0.4)
            glassBaseZ = -hL + trunk
            rearY = beltRear + info["deck_above_belt"]
            tailTop = rearY - info["tail_drop"]
        elif self.bodyCategory == "pickup":
            bedLen = max(1.0, 1.98 + (d["rearBodyArchitecture"] - 0.5) * 0.60)
            bedStartZ = -hL + bedLen
            glassBaseZ = bedStartZ + 0.09
            rearY = beltRear + info["rear_above_belt"]
            tailTop = rearY - info["tail_drop"]
        else:
            glassBaseZ = -hL + info["shelf_base"]
            rearY = beltRear + info["rear_above_belt"]
            tailTop = rearY - info["tail_drop"]
        rearRun = max(0.12, (H - rearY) / math.tan(math.radians(d["rearSlope"])))
        roofRear = glassBaseZ + rearRun + d["cabinPosition"]
        return dict(hL=hL, hW=hW, H=H, GC=GC, cowlZ=cowlZ, cowlY=cowlY,
                    noseTop=noseTop, beltFront=beltFront, beltRear=beltRear,
                    bottomNose=bottomNose, bottomTail=bottomTail,
                    fasciaLo=fasciaLo, fasciaHi=fasciaHi,
                    fasciaMid=fasciaMid, glassBaseZ=glassBaseZ,
                    rearY=rearY, tailTop=tailTop, roofFront=roofFront,
                    roofRear=roofRear)

    def bodyNode(self, region, pos=(0, 0, 0)):
        node = {"type": "automotiveBody", "region": region,
                "position": v3(*pos), "design": dict(self.design)}
        return node

    # ------------------------------------------------------------------ helpers
    def add(self, cid, name, category, parent, pos=(0, 0, 0), rot=(0, 0, 0),
            geometry=None, material=None, tile=0.05, tags=None, slot="",
            pivot=None, pivot_axis=(0, 1, 0), anchors=None, scale=1.0,
            visible=True, enabled=True):
        if cid in self.ids:
            raise ValueError("duplicate component id " + cid)
        self.ids.add(cid)
        comp = {
            "id": cid,
            "name": name,
            "category": category,
            "parent": parent,
            "position": v3(*pos),
            "rotationDeg": v3(*rot),
            "scale": v3(scale, scale, scale),
            "visible": visible,
            "enabled": enabled,
            "tile": round(tile, 4),
        }
        if geometry is not None:
            comp["geometry"] = geometry
        if material:
            comp["material"] = material
        if tags:
            comp["tags"] = tags
        if slot:
            comp["slot"] = slot
        if pivot is not None:
            comp["pivot"] = v3(*pivot)
            comp["pivotAxis"] = v3(*pivot_axis)
        if anchors:
            comp["anchors"] = {k: v3(*v) for k, v in anchors.items()}
        self.components.append(comp)
        return cid

    def group(self, cid, name, category, parent, pos=(0, 0, 0), rot=(0, 0, 0),
              tags=None, pivot=None, pivot_axis=(0, 1, 0), anchors=None):
        return self.add(cid, name, category, parent, pos, rot, None, None, 0.05,
                        tags, "", pivot, pivot_axis, anchors)

    def socket(self, name, parent, pos=(0, 0, 0)):
        self.sockets[name] = {"parent": parent, "position": v3(*pos)}

    # ------------------------------------------------------------ body structure
    def build_chassis(self):
        g = "chassis"
        self.group(g, "Chassis", "Chassis", "")
        floor_half_z = self.axleFront + 0.55
        self.add("chassis.floor", "Floor Pan", "Chassis", g, (0, 0, 0),
                 geometry=rb(self.halfW - 0.18, 0.045, floor_half_z,
                             pos=(0, self.clearance + 0.05, 0.0), r=0.02),
                 material="metal.dark", tile=0.07,
                 anchors={"frontMount": (0.42, self.clearance + 0.10, 0.60),
                          "rearMount": (0.42, self.clearance + 0.10, -0.60)})
        rail_y = self.clearance + 0.15
        for side, sign in (("left", -1), ("right", 1)):
            self.add(f"chassis.front-rail.{side}", f"Front Crash Rail {side.title()}",
                     "Chassis", g, (0, 0, 0),
                     geometry=rb(0.035, 0.055, 0.74,
                                 pos=(sign * 0.42, rail_y, 1.20), r=0.02),
                     material="metal.steel", tile=0.06)
            self.add(f"chassis.rear-rail.{side}", f"Rear Structure Rail {side.title()}",
                     "Chassis", g, (0, 0, 0),
                     geometry=rb(0.035, 0.055, 0.68,
                                 pos=(sign * 0.42, rail_y, -1.22), r=0.02),
                     material="metal.steel", tile=0.06)
            self.add(f"chassis.sill.{side}", f"Sill Reinforcement {side.title()}",
                     "Chassis", g, (0, 0, 0),
                     geometry=rb(0.045, 0.075, 0.95,
                                 pos=(sign * (self.halfW - 0.14),
                                      self.clearance + 0.07, -0.05), r=0.02),
                     material="metal.dark", tile=0.06)
        self.add("chassis.front-crossmember", "Front Crossmember", "Chassis", g,
                 (0, 0, 0),
                 geometry=rb(0.60, 0.045, 0.06, pos=(0, rail_y, 1.72), r=0.02),
                 material="metal.steel", tile=0.06)
        self.add("chassis.rear-crossmember", "Rear Crossmember", "Chassis", g,
                 (0, 0, 0),
                 geometry=rb(0.58, 0.045, 0.06, pos=(0, rail_y, -1.82), r=0.02),
                 material="metal.steel", tile=0.06)
        self.add("chassis.firewall", "Firewall / Bulkhead", "Chassis", g,
                 (0, 0, 0),
                 geometry=rb(self.halfW - 0.16, 0.20, 0.025,
                             pos=(0, self.clearance + 0.45, 0.68), r=0.015),
                 material="metal.dark", tile=0.06)
        self.add("chassis.floor-tunnel", "Transmission Tunnel", "Chassis", g,
                 (0, 0, 0),
                 geometry=rb(0.13, 0.06, 1.00,
                             pos=(0, self.clearance + 0.10, -0.15), r=0.04),
                 material="metal.dark", tile=0.06)
        # Wheel house shells (visible with wheels removed).
        for corner, sx, axle_z, radius in (
                ("fl", -1, self.axleFront, self.frontR),
                ("fr", 1, self.axleFront, self.frontR),
                ("rl", -1, self.axleRear, self.rearR),
                ("rr", 1, self.axleRear, self.rearR)):
            self.add(f"chassis.wheel-house.{corner}",
                     f"Wheel House {corner.upper()}", "Chassis", g, (0, 0, 0),
                     geometry=ssub(
                         rb(0.10, radius + 0.015, radius * 0.80,
                            pos=(sx * (self.halfW - 0.27), radius + 0.015, axle_z),
                            r=0.03),
                         cyl(radius + 0.04, 0.40,
                             pos=(sx * (self.halfW - 0.20), radius, axle_z),
                             rot=(0, 0, 90)), k=0.012),
                     material="metal.dark", tile=0.06)
        if self.bodyCategory in ("suv", "pickup"):
            self.add("chassis.skid-plate.front", "Front Skid Plate", "Chassis", g,
                     (0, 0, 0),
                     geometry=rb(0.36, 0.020, 0.14,
                                 pos=(0, self.clearance + 0.015,
                                      self.halfL - 0.48), rot=(0, 5, 0), r=0.018),
                     material="metal.steel", tile=0.05)
            self.add("chassis.skid-plate.rear", "Rear Skid Plate", "Chassis", g,
                     (0, 0, 0),
                     geometry=rb(0.34, 0.020, 0.13,
                                 pos=(0, self.clearance + 0.015,
                                      -self.halfL + 0.46), rot=(0, -5, 0), r=0.018),
                     material="metal.steel", tile=0.05)

    # ------------------------------------------------------------ exterior body
    def build_exterior(self):
        g = "exterior"
        self.group(g, "Exterior Bodywork", "Exterior", "")
        hw = self.halfW
        hl = self.halfL
        H = self.height
        GC = self.clearance
        lay = self.bodyLayout()
        design = self.design

        # Continuous analytic body shell (painted): lower body, sculpted
        # fenders, hood curvature, integrated wheel arches, roof/pillars,
        # bumpers and fascia in one profile-driven SDF.
        shellPos = (0.0, H * 0.48, 0.0)
        self.add("exterior.body-shell", "Lower Body Structure", "Exterior", g,
                 shellPos,
                 geometry=self.bodyNode("shell", shellPos),
                 material="paint.body", tile=self.paintTile)

        # Roof representative group (kept for hierarchy/inspection/camera
        # references; the actual curved roof surface is part of the shell).
        self.group("exterior.roof", "Roof Panel", "Exterior", g,
                   (0.0, self.roofY, self.cabinCenter - 0.03))

        # Hood and tailgate/boot lid analytic panels (openable overlays that
        # follow the same body surface, with hinge pivots).
        hoodPos = (0.0, lay["cowlY"] - 0.02,
                   hl - 0.5 * design["hoodLength"])
        hoodHinge = (0.0, lay["cowlY"], lay["cowlZ"])
        self.add("exterior.bonnet", "Bonnet / Hood", "Exterior", g, hoodPos,
                 geometry=self.bodyNode("hoodPanel", hoodPos),
                 material="paint.body", tile=self.paintTile,
                 tags=["panel:bonnet"],
                 pivot=(hoodHinge[0] - hoodPos[0], hoodHinge[1] - hoodPos[1],
                        hoodHinge[2] - hoodPos[2]),
                 pivot_axis=(1, 0, 0),
                 anchors={"hinge": (hoodHinge[0] - hoodPos[0],
                                    hoodHinge[1] - hoodPos[1],
                                    hoodHinge[2] - hoodPos[2])})
        bootZ = 0.5 * (lay["glassBaseZ"] - hl) + 0.25
        bootPos = (0.0, lay["tailTop"] * 0.92, bootZ)
        bootHinge = (0.0, lay["beltRear"], lay["glassBaseZ"])
        self.add("exterior.boot-lid", "Boot Lid / Tailgate", "Exterior", g,
                 bootPos, geometry=self.bodyNode("tailgatePanel", bootPos),
                 material="paint.body", tile=self.paintTile,
                 tags=["panel:boot"],
                 pivot=(bootHinge[0] - bootPos[0], bootHinge[1] - bootPos[1],
                        bootHinge[2] - bootPos[2]),
                 pivot_axis=(1, 0, 0),
                 anchors={"hinge": (bootHinge[0] - bootPos[0],
                                    bootHinge[1] - bootPos[1],
                                    bootHinge[2] - bootPos[2])})

        # Glazing follows the analytic cabin/window surfaces.
        wsPos = (0.0, GC + (H - GC) * 0.80, lay["cowlZ"] - 0.42)
        self.add("exterior.windshield", "Front Windshield", "Exterior", g,
                 wsPos, geometry=self.bodyNode("windshield", wsPos),
                 material="glass.tinted", tile=0.03)
        rwPos = (0.0, GC + (H - GC) * 0.76,
                 -hl + self.rearOverhang * 0.50)
        self.add("exterior.rear-window", "Rear Windshield", "Exterior", g,
                 rwPos, geometry=self.bodyNode("rearWindow", rwPos),
                 material="glass.tinted", tile=0.03)

        # Front/rear bumper fascia reference groups (the painted bumpers are
        # integrated into the analytic shell); crisp primitive grille, lamps,
        # intake, diffuser, plates and skirts sit on the sculpted surface.
        grilleY = lay["fasciaMid"] + 0.025
        self.group("exterior.front-bumper", "Front Bumper", "Exterior", g,
                   (0.0, lay["fasciaMid"], hl - 0.06))
        self.group("exterior.rear-bumper", "Rear Bumper", "Exterior", g,
                   (0.0, 0.5 * (lay["bottomTail"] + lay["tailTop"]),
                    -hl + 0.06))

        # Grille: dark recessed slatted panel inside a chrome surround.
        g_half = hw * (0.32 if self.bodyCategory not in ("suv", "pickup") else 0.35)
        g_h = 0.072 if self.bodyCategory not in ("suv", "pickup") else 0.088
        if self.bodyCategory == "supercar":
            g_half = hw * 0.38
            g_h = 0.052
        grille_z = hl - 0.048
        grille_y_actual = lay["fasciaLo"] + 0.47 * (lay["fasciaHi"] - lay["fasciaLo"])
        slats = [rb(g_half * 0.94, 0.009, 0.045,
                    pos=(0, -g_h * 0.62 + i * g_h * 0.31, 0.016), r=0.004)
                 for i in range(5)]
        self.add("exterior.grille", "Front Grille", "Exterior", g,
                 (0.0, grille_y_actual, grille_z),
                 geometry=sub(rb(g_half, g_h, 0.030, pos=(0, 0, 0), r=0.025),
                              *slats),
                 material="trim.gloss", tile=0.03, slot="grille.front")
        self.socket("grille.front", "exterior",
                    (0.0, grille_y_actual, grille_z - 0.02))
        self.add("exterior.grille-trim", "Grille Surround Trim", "Exterior", g,
                 (0.0, grille_y_actual, grille_z - 0.012),
                 geometry=union(
                     rb(g_half + 0.025, 0.014, 0.018, pos=(0, g_h + 0.012, 0), r=0.01),
                     rb(g_half + 0.025, 0.014, 0.018, pos=(0, -g_h - 0.012, 0), r=0.01),
                     rb(0.016, g_h + 0.012, 0.018, pos=(-g_half - 0.012, 0, 0), r=0.01),
                     rb(0.016, g_h + 0.012, 0.018, pos=(g_half + 0.012, 0, 0), r=0.01)),
                 material="trim.chrome", tile=0.025)
        intakeY = lay["fasciaLo"] + 0.12 * (lay["fasciaHi"] - lay["fasciaLo"])
        self.add("exterior.intake-panel", "Lower Front Intake", "Exterior", g,
                 (0.0, intakeY, hl - 0.075),
                 geometry=smooth(
                     rb(hw * 0.48, 0.045, 0.035, pos=(0, 0, 0), r=0.025),
                     rb(hw * 0.38, 0.028, 0.030, pos=(0, -0.012, 0.008), r=0.02),
                     k=0.02),
                 material="trim.dark", tile=0.03)
        lampY = lay["fasciaHi"] - 0.21 * (lay["fasciaHi"] - lay["fasciaLo"])
        for side, sx in (("left", -1), ("right", 1)):
            hlPos = (sx * hw * 0.50, lampY, hl - 0.105)
            self.add(f"exterior.headlight.{side}", f"Headlight {side.title()}",
                     "Exterior", g, hlPos,
                     geometry=transform(
                         smooth(
                             rb(hw * 0.175, 0.029, 0.080, pos=(0, 0, 0),
                                r=0.024),
                             rb(hw * 0.115, 0.022, 0.052,
                                pos=(sx * 0.025, 0, -0.028), r=0.020),
                             k=0.018),
                         rot=(0, sx * 24.0, 0)),
                     material="light.head", tile=0.025)
            tailY = lay["tailTop"] - 0.18
            tlPos = (sx * hw * 0.48, tailY, -hl + 0.085)
            self.add(f"exterior.taillight.{side}",
                     f"Tail Light {side.title()}", "Exterior", g, tlPos,
                     geometry=transform(
                         smooth(
                             rb(hw * 0.185, 0.034, 0.046, pos=(0, 0, 0),
                                r=0.024),
                             rb(hw * 0.13, 0.024, 0.035,
                                pos=(sx * 0.025, 0.0, 0.014), r=0.018),
                             k=0.016),
                         rot=(0, -sx * 18.0, 0)),
                     material="light.tail", tile=0.025)
        plate_y = lay["fasciaLo"] + 0.26 * (lay["fasciaHi"] - lay["fasciaLo"])
        self.add("exterior.front-plate", "Front Registration Plate Area",
                 "Exterior", g,
                 (0.0, plate_y, hl - 0.035),
                 geometry=rb(0.21, 0.046, 0.013, pos=(0, 0, 0), r=0.008),
                 material="plate.white", tile=0.028)
        self.add("exterior.rear-plate", "Rear Registration Plate Area",
                 "Exterior", g,
                 (0.0, lay["bottomTail"] + 0.22, -hl + 0.015),
                 geometry=rb(0.21, 0.050, 0.013, pos=(0, 0, 0), r=0.008),
                 material="plate.white", tile=0.028)
        diffPos = (0.0, lay["bottomTail"] + 0.085, -hl + 0.095)
        self.add("exterior.rear-diffuser", "Rear Diffuser / Lower Trim",
                 "Exterior", g, diffPos,
                 geometry=smooth(
                     rb(hw * 0.55, 0.045, 0.055, pos=(0, 0, 0), r=0.025),
                     rb(hw * 0.40, 0.028, 0.045, pos=(0, 0.038, -0.005), r=0.02),
                     k=0.02),
                 material="trim.dark", tile=0.035)
        for side, sx in (("left", -1), ("right", 1)):
            sk_len = max(0.35, 0.5 * abs(self.axleFront - self.axleRear) -
                         self.wheelR - 0.22)
            self.add(f"exterior.side-skirt.{side}",
                     f"Side Skirt {side.title()}", "Exterior", g,
                     (sx * hw * self.designInfo["skirt_ratio"],
                      GC + 0.105, 0.5 * (self.axleFront + self.axleRear)),
                     geometry=rb(0.022, 0.040, sk_len, pos=(0, 0, 0), r=0.020),
                     material="trim.dark", tile=0.04)
        if self.bodyCategory == "pickup":
            bed_c = 0.5 * (lay["glassBaseZ"] + 0.09 - hl)
            bed_pos = (0.0, lay["tailTop"] - 0.10, bed_c)
            self.add("exterior.bed-liner", "Cargo Bed Liner", "Exterior", g,
                     bed_pos,
                     geometry=self.bodyNode("bedLiner", bed_pos),
                     material="trim.dark", tile=0.045)

        # Roof rails for SUV / wagon / pickup.
        if self.bodyCategory == "suv":
            railLen = max(0.55, self.cabinHalf * 0.78)
            for side, sx in (("left", -1), ("right", 1)):
                self.add(f"exterior.roof-rail.{side}",
                         f"Roof Rail {side.title()}", "Exterior", g,
                         (sx * (hw - 0.30), self.roofY + 0.045,
                          self.cabinCenter),
                         geometry=rb(0.022, 0.022, railLen, pos=(0, 0, 0),
                                     r=0.018),
                         material="metal.steel", tile=0.035)

        # Doors: analytic skins and side glass attached to hinged door groups.
        zB = self.cabinRear + 0.58 * (self.cabinFront - self.cabinRear)
        door_y = GC + 0.45 * (H - GC)
        if self.sideDoors == 4:
            door_specs = [
                ("front-left", "Front Left Door", -1,
                 0.5 * (self.cabinFront + zB),
                 max(0.28, 0.5 * (self.cabinFront - zB) - 0.025),
                 "panel:driver-door", "door.fl", "doorFrontLeft", "sideFrontLeft"),
                ("front-right", "Front Right Door", 1,
                 0.5 * (self.cabinFront + zB),
                 max(0.28, 0.5 * (self.cabinFront - zB) - 0.025),
                 "panel:passenger-door", "door.fr", "doorFrontRight", "sideFrontRight"),
                ("rear-left", "Rear Left Door", -1,
                 0.5 * (zB + self.cabinRear),
                 max(0.24, 0.5 * (zB - self.cabinRear) - 0.025),
                 "panel:rear-left-door", "door.rl", "doorRearLeft", "sideRearLeft"),
                ("rear-right", "Rear Right Door", 1,
                 0.5 * (zB + self.cabinRear),
                 max(0.24, 0.5 * (zB - self.cabinRear) - 0.025),
                 "panel:rear-right-door", "door.rr", "doorRearRight", "sideRearRight"),
            ]
        else:
            dz = max(0.42, 0.5 * (self.cabinFront - self.cabinRear) - 0.06)
            zc = 0.5 * (self.cabinFront + self.cabinRear) + 0.10
            door_specs = [
                ("front-left", "Left Door", -1, zc, dz,
                 "panel:driver-door", "door.fl", "doorFrontLeft", "sideFrontLeft"),
                ("front-right", "Right Door", 1, zc, dz,
                 "panel:passenger-door", "door.fr", "doorFrontRight", "sideFrontRight"),
            ]
        for code, label, sx, zc, dz, tag, slot, doorRegion, windowRegion in door_specs:
            gid = f"exterior.door.{code}"
            gpos = (sx * (hw - 0.035), door_y, zc)
            self.group(gid, label, "Exterior", g, gpos,
                       tags=["openable", tag],
                       pivot=(0, 0, dz), pivot_axis=(0, 1 if sx < 0 else -1, 0),
                       anchors={"hinge": (0, 0, dz),
                                "handle": (0, 0.07, -dz * 0.72)})
            self.add(f"{gid}.skin", f"{label} Panel", "Exterior", gid,
                     (0, 0, 0),
                     geometry=self.bodyNode(doorRegion, gpos),
                     material="paint.body", tile=self.paintTile)
            self.add(f"{gid}.window", f"{label} Window Glass", "Exterior",
                     gid, (0, 0, 0),
                     geometry=self.bodyNode(windowRegion, gpos),
                     material="glass.tinted", tile=0.03)
            self.add(f"{gid}.handle", f"{label} Handle", "Exterior", gid,
                     (sx * 0.03, 0.085, -dz * 0.62),
                     geometry=rb(0.018, 0.018, 0.075, pos=(0, 0, 0), r=0.012),
                     material="metal.chrome", tile=0.025)
            waist_ratio = 1.0 - self.designInfo["waist_inset"] * \
                self.design["fenderShape"]
            inner_x = hw * waist_ratio - self.designInfo["shell_thickness"] - 0.040
            card_in = max(0.10, (hw - 0.035) - inner_x)
            card_x = -sx * card_in
            self.add(f"{gid}.card", f"{label} Interior Trim Panel", "Interior",
                     gid, (card_x, -0.02, -0.02),
                     geometry=smooth(
                         rb(0.014, 0.20, dz - 0.04, pos=(0, 0, 0), r=0.028),
                         rb(0.020, 0.05, dz * 0.6, pos=(-sx * 0.025, -0.10, 0),
                            r=0.024), k=0.02),
                     material="int.leather", tile=0.045)
            self.add(f"{gid}.armrest", f"{label} Armrest", "Interior", gid,
                     (card_x - sx * 0.040, -0.07, -0.04),
                     geometry=rb(0.030, 0.028, dz * 0.52, pos=(0, 0, 0),
                                 r=0.02),
                     material="int.leather", tile=0.04)
            self.add(f"{gid}.speaker", f"{label} Speaker Grille", "Interior",
                     gid, (card_x - sx * 0.022, -0.16, dz * 0.55),
                     geometry=torus(0.050, 0.010, pos=(0, 0, 0),
                                    rot=(0, 0, 90)),
                     material="trim.dark", tile=0.025)
            self.add(f"{gid}.window-switch", f"{label} Window Switch",
                     "Interior", gid, (card_x - sx * 0.032, -0.035, -0.04),
                     geometry=rb(0.012, 0.012, 0.045, pos=(0, 0, 0), r=0.006),
                     material="trim.gloss", tile=0.025)
            self.add(f"{gid}.pocket", f"{label} Door Storage Pocket",
                     "Interior", gid, (card_x - sx * 0.020, -0.145, -dz * 0.35),
                     geometry=rb(0.024, 0.055, dz * 0.38, pos=(0, 0, 0), r=0.02),
                     material="int.dashboard", tile=0.04)
            if code.startswith("front"):
                mirror_gid = f"{gid}.mirror"
                self.group(mirror_gid, f"{label} Side Mirror", "Exterior", gid,
                           (sx * 0.11, 0.25, dz * 0.78))
                self.add(f"{mirror_gid}.housing",
                         f"{label} Mirror Housing", "Exterior", mirror_gid,
                         (0, 0, 0),
                         geometry=smooth(
                             ell(0.085, 0.062, 0.10, pos=(0, 0, 0)),
                             rb(0.05, 0.035, 0.065, pos=(-sx * 0.04, 0, 0),
                                r=0.025), k=0.025),
                         material="paint.body", tile=self.detailTile)
                self.add(f"{mirror_gid}.glass",
                         f"{label} Mirror Glass", "Exterior", mirror_gid,
                         (-sx * 0.070, 0.0, -0.015),
                         geometry=rb(0.022, 0.045, 0.075, pos=(0, 0, 0),
                                     r=0.015),
                         material="metal.chrome", tile=0.025)

        # Quarter windows behind the rear doors (wagon / SUV).
        if self.designInfo["quarter"]:
            qz = max(self.cabinRear + 0.25,
                     0.5 * (self.cabinRear + lay["glassBaseZ"]) + 0.35)
            for side, sx in (("left", -1), ("right", 1)):
                qpos = (sx * (hw - 0.06), GC + (H - GC) * 0.78, qz)
                self.add(f"exterior.quarter-window.{side}",
                         f"Rear Quarter Window {side.title()}", "Exterior", g,
                         qpos,
                         geometry=self.bodyNode(
                             "quarterLeft" if sx < 0 else "quarterRight",
                             qpos),
                         material="glass.tinted", tile=0.03)

        # Windscreen wipers resting at the base of the windshield.
        for i, (wx, wz, angled) in enumerate(((-0.24, lay["cowlZ"] - 0.055, 8.0),
                                             (0.18, lay["cowlZ"] - 0.055, 8.0))):
            self.add(f"exterior.wiper.{i+1}", f"Windscreen Wiper {i+1}",
                     "Exterior", g, (wx, lay["cowlY"] + 0.012, wz),
                     rot=(0, 0, angled),
                     geometry=union(
                         capsule_between((0, 0, -0.15), (0, 0, 0.15), 0.006),
                         rb(0.007, 0.010, 0.050, pos=(0.26, 0, 0.03), r=0.004)),
                     material="trim.dark", tile=0.022)

    # -------------------------------------------------------- wheels and brakes
    def build_wheel(self, code, label, sx, axle_z, radius, front):
        gid = f"wheel.{code}.corner"
        tags = ["steer-corner"] if front else []
        self.group(gid, f"{label} Wheel Corner", "Wheels", "wheels",
                   (sx * self.track * 0.5, radius, axle_z), tags=tags,
                   pivot=(0, 0, 0), pivot_axis=(0, 1, 0),
                   anchors={"wheelCentre": (0, 0, 0)})
        if front:
            self.sockets[f"steering.{'fl' if sx < 0 else 'fr'}"] = {
                "parent": gid, "position": v3(0, 0, 0)}
        self.socket(f"wheel.{code}", gid, (0, 0, 0))
        self.socket(f"brake.{code}", gid, (0, 0, 0))
        spin_tags = ["wheel-spin"]
        spin_pivot_axis = (1, 0, 0)
        rimR = radius * 0.665
        tyreW = self.wheelW
        minor = max(0.045, (radius - rimR) * 0.5 + 0.008)
        major = (radius + rimR) * 0.5
        tyre_nodes = []
        torus_tyre = torus(major, minor, pos=(0, 0, 0), rot=(0, 0, 90))
        # Widen the tyre cross-section along the axle only (parent X after the
        # torus rotation); a uniform scale would also inflate the wheel radius.
        wide = max(1.0, (tyreW * 0.5) / minor * 0.92)
        tyre_nodes.append(transform(torus_tyre, scale=(wide, 1.0, 1.0)))
        # Smooth rounded tyre body only: sub-tile tread lugs and thin rings
        # alias into serrated silhouettes at the wheel tile, so the profile is
        # represented by a clean torus at a resolvable wheel tile instead.
        tyre_geom = transform(torus(major, minor, pos=(0, 0, 0), rot=(0, 0, 90)),
                              scale=(wide, 1.0, 1.0))
        self.add(f"wheel.{code}.tyre", f"{label} Tyre", "Wheels", gid,
                 (0, 0, 0), geometry=tyre_geom,
                 material="rubber.tyre", tile=0.03, tags=spin_tags,
                 slot=f"wheel.{code}", pivot=(0, 0, 0),
                 pivot_axis=spin_pivot_axis)
        # Rim barrel and spokes.
        spoke_count = 7 if self.p["wheel_design"] == "multi" else 5
        barrel = sub(
            cyl(rimR, tyreW * 0.82, pos=(0, 0, 0), rot=(0, 0, 90)),
            cyl(rimR - 0.024, tyreW * 0.90, pos=(0, 0, 0), rot=(0, 0, 90)))
        rim_parts = [barrel]
        for side_sign in (-1, 1):
            rim_parts.append(transform(
                torus(rimR - 0.004, 0.010, pos=(side_sign * tyreW * 0.39, 0, 0),
                      rot=(0, 0, 90)), scale=(1.0, 1.0, 1.0)))
        spoke_inner = 0.045
        spoke_outer = rimR - 0.006
        spoke_len = (spoke_outer - spoke_inner) * 0.5
        spoke_center_r = (spoke_outer + spoke_inner) * 0.5
        for i in range(spoke_count):
            ang = 2.0 * math.pi * i / spoke_count
            y = spoke_center_r * math.cos(ang)
            z = spoke_center_r * math.sin(ang)
            deg = math.degrees(ang)
            rim_parts.append(rb(tyreW * 0.30, spoke_len, 0.022,
                                pos=(0, y, z), rot=(0, deg, 0), r=0.008))
        rim_geom = union(*rim_parts)
        self.add(f"wheel.{code}.rim", f"{label} Alloy Rim", "Wheels", gid,
                 (0, 0, 0), geometry=rim_geom, material="metal.alloy",
                 tile=0.022, tags=spin_tags, slot=f"wheel.{code}",
                 pivot=(0, 0, 0), pivot_axis=spin_pivot_axis)
        hub_geom = union(
            cyl(0.065, tyreW * 0.68, pos=(0, 0, 0), rot=(0, 0, 90)),
            cyl(0.086, 0.026, pos=(0, 0, 0), rot=(0, 0, 90)))
        self.add(f"wheel.{code}.hub", f"{label} Wheel Hub", "Wheels", gid,
                 (0, 0, 0), geometry=hub_geom, material="metal.steel",
                 tile=0.025, tags=spin_tags, slot=f"wheel.{code}",
                 pivot=(0, 0, 0), pivot_axis=spin_pivot_axis)
        cap_geom = union(
            cyl(0.036, tyreW * 0.86, pos=(0, 0, 0), rot=(0, 0, 90)),
            sphere(0.020, pos=(tyreW * 0.43, 0, 0)),
            sphere(0.020, pos=(-tyreW * 0.43, 0, 0)))
        self.add(f"wheel.{code}.center-cap", f"{label} Centre Cap", "Wheels",
                 gid, (0, 0, 0), geometry=cap_geom,
                 material="metal.chrome", tile=0.022, tags=spin_tags,
                 slot=f"wheel.{code}", pivot=(0, 0, 0),
                 pivot_axis=spin_pivot_axis)
        lug_nodes = []
        for i in range(5):
            ang = 2.0 * math.pi * i / 5.0
            y = 0.046 * math.cos(ang)
            z = 0.046 * math.sin(ang)
            lug_nodes.append(cyl(0.011, tyreW * 0.90, pos=(0, y, z),
                                 rot=(0, 0, 90)))
        self.add(f"wheel.{code}.lug-bolts", f"{label} Lug Bolts", "Wheels",
                 gid, (0, 0, 0), geometry=union(*lug_nodes),
                 material="metal.chrome", tile=0.022, tags=spin_tags,
                 slot=f"wheel.{code}", pivot=(0, 0, 0),
                 pivot_axis=spin_pivot_axis)

        # Brakes: rotating disc + stationary caliper assembly.
        disc_r = 0.185 if self.p.get("performance_brakes") else 0.168
        if self.bodyStyle == "suv":
            disc_r = 0.185
        disc_thick = 0.040 if self.p.get("performance_brakes") else 0.034
        holes = []
        for i in range(10 if self.p.get("performance_brakes") else 8):
            count_holes = 10 if self.p.get("performance_brakes") else 8
            ang = 2.0 * math.pi * i / count_holes
            holes.append(cyl(0.011, disc_thick + 0.02,
                             pos=(0, 0.118 * math.cos(ang),
                                  0.118 * math.sin(ang)), rot=(0, 0, 90)))
        disc_geom = sub(
            union(
                cyl(disc_r, disc_thick, pos=(0, 0, 0), rot=(0, 0, 90)),
                # vented friction ring shoulder + hat
                torus(disc_r * 0.76, 0.012, pos=(0, 0, 0), rot=(0, 0, 90)),
                cyl(disc_r * 0.48, 0.05, pos=(0, 0, 0), rot=(0, 0, 90)),
                cyl(disc_r * 0.36, 0.068, pos=(0, 0, 0), rot=(0, 0, 90)),
                cyl(0.070, 0.078, pos=(0, 0, 0), rot=(0, 0, 90))),
            *holes)
        self.add(f"brake.{code}.disc", f"{label} Brake Disc", "Braking", gid,
                 (0, 0, 0), geometry=disc_geom, material="brake.disc",
                 tile=0.024, tags=spin_tags, slot=f"brake.{code}",
                 pivot=(0, 0, 0), pivot_axis=spin_pivot_axis)
        caliper_pos = (0.0, disc_r * 0.72, -disc_r * 0.72)
        caliper_geom = smooth(
            rb(0.055, 0.055, 0.085, pos=(0, 0, 0), r=0.025),
            rb(0.040, 0.085, 0.040, pos=(0, 0.035, 0.03), r=0.02),
            rb(0.026, 0.032, 0.032, pos=(0.068, 0.0, 0.015), r=0.012),
            rb(0.026, 0.032, 0.032, pos=(-0.068, 0.0, 0.015), r=0.012),
            k=0.02)
        self.add(f"brake.{code}.caliper", f"{label} Brake Caliper", "Braking",
                 gid, caliper_pos, geometry=caliper_geom,
                 material="brake.caliper", tile=0.024,
                 slot=f"brake.{code}", tags=["stationary"])
        pad_geom = union(
            rb(0.020, 0.048, 0.072, pos=(0.055, 0, 0), r=0.012),
            rb(0.020, 0.048, 0.072, pos=(-0.055, 0, 0), r=0.012))
        self.add(f"brake.{code}.pads", f"{label} Brake Pads", "Braking", gid,
                 caliper_pos, geometry=pad_geom, material="brake.pad",
                 tile=0.024, slot=f"brake.{code}", tags=["stationary"])
        bracket_pos = (0.0, disc_r * 0.72 + 0.055, -disc_r * 0.72 - 0.055)
        self.add(f"brake.{code}.bracket", f"{label} Caliper Bracket",
                 "Braking", gid, bracket_pos,
                 geometry=rb(0.045, 0.045, 0.036, pos=(0, 0, 0), r=0.015),
                 material="metal.cast", tile=0.03, slot=f"brake.{code}",
                 tags=["stationary"])
        # Brake line from caliper inward/upwards.
        line_start = (caliper_pos[0] - 0.05, caliper_pos[1] + 0.05,
                      caliper_pos[2] - 0.04)
        line_end = (-0.18, 0.30, -0.16)
        self.add(f"brake.{code}.line", f"{label} Brake Line", "Braking", gid,
                 (0, 0, 0),
                 geometry=capsule_between(line_start, line_end, 0.007),
                 material="rubber.hose", tile=0.025, slot=f"brake.{code}",
                 tags=["stationary"])

    def build_wheels_and_brakes(self):
        self.group("wheels", "Wheels and Brakes", "Wheels", "")
        for code, label, sx, axle_z, radius, front in (
                ("fl", "Front Left", -1, self.axleFront, self.frontR, True),
                ("fr", "Front Right", 1, self.axleFront, self.frontR, True),
                ("rl", "Rear Left", -1, self.axleRear, self.rearR, False),
                ("rr", "Rear Right", 1, self.axleRear, self.rearR, False)):
            self.build_wheel(code, label, sx, axle_z, radius, front)

    # -------------------------------------------------- suspension / steering
    def build_suspension_steering(self):
        self.group("suspension", "Suspension", "Suspension", "")
        top_y = self.clearance + (0.88 if self.bodyStyle == "suv" else 0.78)
        top_y = min(top_y, self.height - 0.56)
        for code, label, sx, axle_z, radius, front in (
                ("fl", "Front Left", -1, self.axleFront, self.frontR, True),
                ("fr", "Front Right", 1, self.axleFront, self.frontR, True),
                ("rl", "Rear Left", -1, self.axleRear, self.rearR, False),
                ("rr", "Rear Right", 1, self.axleRear, self.rearR, False)):
            corner = f"wheel.{code}.corner"
            sub_id = f"suspension.{code}"
            self.group(sub_id, f"{label} Suspension", "Suspension", "suspension")
            bottom = (sx * (self.track * 0.5 - 0.10), radius + 0.055, axle_z)
            top = (sx * (self.track * 0.5 - 0.18), top_y, axle_z + 0.02)
            delta = sub3(top, bottom)
            strut_len = length3(delta)
            strut_rot = align_y_euler(delta)
            mid = midpoint(bottom, top)
            # Skipping malformed non-finite values early is better than
            # emitting an invalid document.
            strut_geom = union(
                cylinder_between((0, -strut_len * 0.42, 0),
                                 (0, strut_len * 0.25, 0), 0.026),
                cylinder_between((0, strut_len * 0.25, 0),
                                 (0, strut_len * 0.5, 0), 0.016),
                rb(0.040, 0.035, 0.040, pos=(0, -strut_len * 0.48, 0), r=0.015))
            self.add(f"{sub_id}.shock", f"{label} Shock Absorber", "Suspension",
                     sub_id, mid, rot=strut_rot, geometry=strut_geom,
                     material="metal.steel", tile=0.04,
                     anchors={"lowerMount": (0, -strut_len * 0.5, 0),
                              "upperMount": (0, strut_len * 0.5, 0)})
            # Coil spring: stacked torus rings around the strut axis.
            spring_len = strut_len * 0.52
            rings = [
                rb(0.072, 0.012, 0.072, pos=(0, -spring_len * 0.5 - 0.01, 0),
                   r=0.012),
                rb(0.072, 0.012, 0.072, pos=(0, spring_len * 0.5 + 0.01, 0),
                   r=0.012),
            ]
            ring_count = 8
            for i in range(ring_count):
                y = -spring_len * 0.5 + spring_len * i / (ring_count - 1)
                rings.append(torus(0.062, 0.017, pos=(0, y, 0)))
            self.add(f"{sub_id}.spring", f"{label} Coil Spring", "Suspension",
                     sub_id,
                     (mid[0], mid[1] + 0.025, mid[2]),
                     rot=strut_rot, geometry=union(*rings),
                     material="metal.spring", tile=0.03,
                     anchors={"lowerSeat": (0, -spring_len * 0.5, 0),
                              "upperSeat": (0, spring_len * 0.5, 0)})
            self.add(f"{sub_id}.dust-boot", f"{label} Strut Dust Boot",
                     "Suspension", sub_id,
                     (mid[0], mid[1] + strut_len * 0.16, mid[2]),
                     rot=strut_rot,
                     geometry=union(
                         cyl(0.036, strut_len * 0.30,
                             pos=(0, 0, 0)),
                         torus(0.036, 0.010, pos=(0, strut_len * 0.15, 0)),
                         torus(0.036, 0.010, pos=(0, -strut_len * 0.15, 0))),
                     material="rubber.trim", tile=0.035)
            mount_geom = union(
                cyl(0.055, 0.035, pos=(0, 0.015, 0)),
                rb(0.075, 0.025, 0.065, pos=(0, -0.02, 0), r=0.02))
            self.add(f"{sub_id}.mount", f"{label} Strut Mount", "Suspension",
                     sub_id, top, rot=strut_rot, geometry=mount_geom,
                     material="rubber.trim", tile=0.04)
            # Lower control arm (A-arm) from chassis mounts to ball joint.
            arm_inner_front = (sx * 0.42, self.clearance + 0.12,
                               axle_z + 0.22)
            arm_inner_rear = (sx * 0.42, self.clearance + 0.12,
                              axle_z - 0.22)
            arm_outer = (sx * (self.track * 0.5 - 0.17), radius + 0.01,
                         axle_z)
            arm_center = arm_outer
            arm_local = bars_geometry(arm_center, [
                (arm_inner_front, arm_outer, 0.022),
                (arm_inner_rear, arm_outer, 0.022),
                (midpoint(arm_inner_front, arm_inner_rear), arm_outer, 0.018),
            ])
            self.add(f"{sub_id}.control-arm", f"{label} Lower Control Arm",
                     "Suspension", sub_id, arm_center, geometry=arm_local,
                     material="metal.cast", tile=0.045,
                     anchors={"ballJoint": (0, 0, 0),
                              "frontBush": sub3(arm_inner_front, arm_center),
                              "rearBush": sub3(arm_inner_rear, arm_center)})
            self.add(f"{sub_id}.bushing-front", f"{label} Front Arm Bushing",
                     "Suspension", sub_id, arm_inner_front,
                     geometry=cyl(0.030, 0.065, rot=(0, 0, 90)),
                     material="rubber.trim", tile=0.03)
            self.add(f"{sub_id}.bushing-rear", f"{label} Rear Arm Bushing",
                     "Suspension", sub_id, arm_inner_rear,
                     geometry=cyl(0.030, 0.065, rot=(0, 0, 90)),
                     material="rubber.trim", tile=0.03)
            self.add(f"{sub_id}.ball-joint", f"{label} Lower Ball Joint",
                     "Suspension", sub_id, arm_outer,
                     geometry=union(sphere(0.026),
                                    cyl(0.014, 0.05, pos=(0, -0.02, 0))),
                     material="metal.steel", tile=0.03)
            if not front:
                upper_inner = (sx * 0.44, self.clearance + 0.40,
                               axle_z - 0.10)
                upper_outer = (sx * (self.track * 0.5 - 0.15),
                               radius + 0.14, axle_z)
                upper_local = bars_geometry(upper_outer, [
                    (upper_inner, upper_outer, 0.018)])
                self.add(f"{sub_id}.upper-link", f"{label} Upper Control Link",
                         "Suspension", sub_id, upper_outer,
                         geometry=upper_local, material="metal.cast",
                         tile=0.045)
            # Steering knuckle / hub carrier parented to the wheel corner so
            # front steering rotates it coherently with the wheel and brake.
            knuckle_pos = (sx * (self.track * 0.5 - 0.115), radius, axle_z)
            knuckle_geom = smooth(
                rb(0.055, 0.095, 0.070, pos=(0, 0, 0), r=0.03),
                cyl(0.062, 0.085, pos=(sx * 0.03, 0, 0), rot=(0, 0, 90)),
                rb(0.035, 0.050, 0.040, pos=(0, 0.075, 0.03), r=0.02), k=0.025)
            knuckle_local = (-sx * 0.115, 0.0, 0.0)
            self.add(f"{sub_id}.knuckle", f"{label} Steering Knuckle",
                     "Suspension", corner, knuckle_local, geometry=knuckle_geom,
                     material="metal.cast", tile=0.035,
                     anchors={"hub": (sx * 0.03, 0, 0),
                              "lowerBallJoint": (-0.03, -0.09, 0),
                              "steeringArm": (0, 0.01, 0.11),
                              "tieRod": (0, 0.01, 0.15)})
            # Anti-roll-bar link from strut to ARB end.
            arb_end = (sx * (self.track * 0.5 - 0.22),
                       self.clearance + 0.20, axle_z - 0.28)
            link_start = (bottom[0] - sx * 0.02, bottom[1] + 0.12, bottom[2])
            self.add(f"{sub_id}.arb-link", f"{label} Anti-Roll Bar Link",
                     "Suspension", sub_id, (0, 0, 0),
                     geometry=capsule_between(link_start, arb_end, 0.012),
                     material="metal.steel", tile=0.03)
        # Front and rear anti-roll bars.
        for name, axle_z, y in (("front", self.axleFront - 0.28,
                                 self.clearance + 0.20),
                                ("rear", self.axleRear - 0.20,
                                 self.clearance + 0.18)):
            end_x = self.track * 0.5 - 0.22
            path = [
                ((-end_x, y + 0.09, axle_z), (-end_x, y, axle_z), 0.016),
                ((-end_x, y, axle_z), (end_x, y, axle_z), 0.017),
                ((end_x, y, axle_z), (end_x, y + 0.09, axle_z), 0.016),
            ]
            self.add(f"suspension.arb.{name}", f"{name.title()} Anti-Roll Bar",
                     "Suspension", "suspension", (0, y, axle_z),
                     geometry=bars_geometry((0, y, axle_z), path),
                     material="metal.spring", tile=0.04,
                     anchors={"leftEnd": (-end_x, 0.09, 0),
                              "rightEnd": (end_x, 0.09, 0)})

        # Steering system.
        self.group("steering", "Steering", "Steering", "")
        rack_z = self.axleFront - 0.22
        rack_y = self.clearance + 0.21
        rack_center = (0, rack_y, rack_z)
        rack_geom = union(
            cylinder_between((-0.42, 0, 0), (0.42, 0, 0), 0.042),
            rb(0.11, 0.055, 0.055, pos=(-0.14, 0.0, 0.0), r=0.02),
            cyl(0.050, 0.06, pos=(0.36, 0, 0), rot=(0, 0, 90)),
            cyl(0.050, 0.06, pos=(-0.36, 0, 0), rot=(0, 0, 90)))
        self.add("steering.rack", "Steering Rack Housing", "Steering",
                 "steering", rack_center, geometry=rack_geom,
                 material="metal.cast", tile=0.04,
                 anchors={"leftEnd": (-0.42, 0, 0), "rightEnd": (0.42, 0, 0),
                          "pinion": (-0.14, 0.06, 0)})
        for side, sx in (("left", -1), ("right", 1)):
            boot_center = (sx * 0.42, rack_y, rack_z)
            self.add(f"steering.rack-boot.{side}",
                     f"Steering Rack Boot {side.title()}", "Steering",
                     "steering", boot_center,
                     geometry=union(
                         cyl(0.048, 0.055, rot=(0, 0, 90)),
                         cyl(0.036, 0.055, pos=(sx * 0.06, 0, 0),
                             rot=(0, 0, 90)),
                         cyl(0.052, 0.015, pos=(sx * 0.032, 0, 0),
                             rot=(0, 0, 90))),
                     material="rubber.trim", tile=0.03)
            tie_outer = (sx * (self.track * 0.5 - 0.155),
                         self.frontR + 0.02, self.axleFront + 0.14)
            tie_inner = (sx * 0.48, rack_y, rack_z)
            self.add(f"steering.tie-rod.{side}", f"Tie Rod {side.title()}",
                     "Steering", "steering", (0, 0, 0),
                     geometry=union(
                         capsule_between(tie_inner, tie_outer, 0.012),
                         sphere(0.025, pos=tie_inner),
                         sphere(0.022, pos=tie_outer)),
                     material="metal.steel", tile=0.03,
                     anchors={"inner": tie_inner, "outer": tie_outer})
            self.add(f"steering.arm.{side}", f"Steering Arm {side.title()}",
                     "Steering", f"wheel.{'fl' if sx < 0 else 'fr'}.corner",
                     (-sx * 0.16, 0.01, 0.07),
                     geometry=union(
                         capsule_between((0, 0, 0), (sx * 0.03, 0.01, 0.10),
                                         0.016),
                         sphere(0.024, pos=(sx * 0.03, 0.01, 0.10))),
                     material="metal.cast", tile=0.03,
                     anchors={"tieRod": (sx * 0.03, 0.01, 0.10)})
        # Steering column from rack pinion to cabin steering wheel.
        wheel_x = -0.36
        wheel_y = self.clearance + 0.74
        wheel_z = 0.30
        pinion = (-0.14, rack_y + 0.04, rack_z)
        column_lower = (wheel_x * 0.35, self.clearance + 0.42, rack_z + 0.10)
        column_mid = (wheel_x, wheel_y - 0.08, wheel_z - 0.18)
        self.add("steering.column", "Steering Column and Shaft", "Steering",
                 "steering", (0, 0, 0),
                 geometry=union(
                     capsule_between(pinion, column_lower, 0.016),
                     capsule_between(column_lower, column_mid, 0.014),
                     capsule_between(column_mid, (wheel_x, wheel_y, wheel_z),
                                     0.016),
                     sphere(0.028, pos=column_lower),
                     sphere(0.026, pos=column_mid)),
                 material="metal.steel", tile=0.035,
                 anchors={"rackEnd": pinion, "wheelEnd": (wheel_x, wheel_y, wheel_z)})
        self.add("steering.column-cover", "Steering Column Shroud", "Steering",
                 "steering", (-0.24, wheel_y - 0.14, 0.34),
                 rot=(0, 20, 0),
                 geometry=union(
                     rb(0.075, 0.055, 0.14, pos=(0, 0, 0), r=0.035),
                     rb(0.095, 0.06, 0.09, pos=(0, -0.08, 0.06), r=0.035)),
                 material="int.dashboard", tile=0.035)
        self.socket("steering.wheel", "steering", (wheel_x, wheel_y, wheel_z))

    # ----------------------------------------------------- drivetrain / transmission
    def build_drivetrain(self):
        self.group("drivetrain", "Drivetrain", "Drivetrain", "")
        self.group("transmission", "Transmission", "Transmission", "")
        engine_transverse = self.transverse
        if self.drive == "FWD":
            trans_center = (-0.33, self.clearance + 0.40, 1.12)
            self.add("transmission.bell-housing", "Bell Housing", "Transmission",
                     "transmission", (-0.06, self.clearance + 0.40, 1.12),
                     geometry=cyl(0.20, 0.18, rot=(0, 0, 90)),
                     material="metal.cast", tile=0.045)
            self.add("transmission.gearbox", "Transaxle Gearbox Housing",
                     "Transmission", "transmission", trans_center,
                     geometry=smooth(
                         rb(0.24, 0.19, 0.20, pos=(0, 0, 0), r=0.07),
                         rb(0.16, 0.13, 0.14, pos=(-0.16, -0.04, -0.06), r=0.05),
                         k=0.04),
                     material="metal.cast", tile=0.045)
            self.add("transmission.differential", "Integrated Differential",
                     "Transmission", "transmission",
                     (0.02, self.frontR + 0.02, self.axleFront - 0.10),
                     geometry=ell(0.16, 0.14, 0.15),
                     material="metal.cast", tile=0.04)
            self.add("transmission.mount", "Transmission Mount",
                     "Transmission", "transmission",
                     (-0.36, self.clearance + 0.18, 0.95),
                     geometry=rb(0.07, 0.045, 0.10, r=0.02),
                     material="rubber.trim", tile=0.035)
            self.add("transmission.gearbox-cover", "Gearbox External Cover",
                     "Transmission", "transmission",
                     (-0.33, self.clearance + 0.60, 1.12),
                     geometry=rb(0.16, 0.025, 0.12, r=0.03),
                     material="metal.dark", tile=0.04)
            self.add("transmission.selector-cable", "Selector Cable",
                     "Transmission", "transmission", (0, 0, 0),
                     geometry=capsule_between(
                         (-0.33, self.clearance + 0.55, 1.00),
                         (0.0, self.clearance + 0.48, 0.36), 0.008),
                     material="rubber.trim", tile=0.03)
            # Front half-shafts + CV joints to driven wheels.
            for code, sx in (("fl", -1), ("fr", 1)):
                diff = (sx * 0.14, self.frontR + 0.02, self.axleFront - 0.06)
                hub = (sx * (self.track * 0.5 - 0.14), self.frontR,
                       self.axleFront)
                self.add(f"drivetrain.half-shaft.front.{code}",
                         f"Front Half-Shaft {code.upper()}", "Drivetrain",
                         "drivetrain", (0, 0, 0),
                         geometry=cylinder_between(diff, hub, 0.020),
                         material="metal.steel", tile=0.035,
                         anchors={"inner": diff, "outer": hub})
                for end, point in (("inner", diff), ("outer", hub)):
                    self.add(f"drivetrain.cv-joint.front.{code}.{end}",
                             f"Front {end.title()} CV Joint {code.upper()}",
                             "Drivetrain", "drivetrain", point,
                             geometry=union(
                                 sphere(0.045),
                                 tcap(0.050, 0.034, 0.025,
                                      pos=(sx * 0.03, 0, 0),
                                      rot=(0, 0, 90))),
                             material="rubber.trim", tile=0.03)
            self.p["driven"] = "front"
            return

        # Longitudinal (RWD / AWD) gearbox behind the engine.
        gearbox_center = (0, self.clearance + 0.36, 0.68)
        self.add("transmission.bell-housing", "Bell Housing", "Transmission",
                 "transmission", (0, self.clearance + 0.42, 0.88),
                 geometry=tcap(0.21, 0.17, 0.10, rot=(0, 90, 0)),
                 material="metal.cast", tile=0.045)
        self.add("transmission.gearbox", "Gearbox Housing", "Transmission",
                 "transmission", gearbox_center,
                 geometry=smooth(
                     rb(0.17, 0.17, 0.34, pos=(0, 0, 0), r=0.07),
                     rb(0.13, 0.12, 0.22, pos=(0, -0.05, -0.20), r=0.05),
                     k=0.04),
                 material="metal.cast", tile=0.045)
        self.add("transmission.mount", "Transmission Mount", "Transmission",
                 "transmission", (0, self.clearance + 0.18, 0.58),
                 geometry=rb(0.18, 0.045, 0.07, r=0.02),
                 material="rubber.trim", tile=0.035)
        self.add("transmission.gearbox-cover", "Gearbox External Cover",
                 "Transmission", "transmission",
                 (0, self.clearance + 0.55, 0.66),
                 geometry=rb(0.13, 0.025, 0.24, r=0.03),
                 material="metal.dark", tile=0.04)
        self.add("transmission.selector-linkage", "Selector Linkage",
                 "Transmission", "transmission", (0, 0, 0),
                 geometry=capsule_between(
                     (0.10, self.clearance + 0.45, 0.62),
                     (0.02, self.clearance + 0.48, 0.28), 0.010),
                 material="metal.steel", tile=0.03)
        if self.drive == "AWD":
            self.add("transmission.transfer-case", "Transfer Case",
                     "Transmission", "transmission",
                     (0.18, self.clearance + 0.34, 0.46),
                     geometry=rb(0.11, 0.12, 0.14, r=0.045),
                     material="metal.cast", tile=0.04)
            for code, sx in (("fl", -1), ("fr", 1)):
                diff = (sx * 0.22, self.clearance + 0.32, 0.44)
                hub = (sx * (self.track * 0.5 - 0.14), self.frontR,
                       self.axleFront)
                self.add(f"drivetrain.half-shaft.front.{code}",
                         f"Front Half-Shaft {code.upper()}", "Drivetrain",
                         "drivetrain", (0, 0, 0),
                         geometry=cylinder_between(diff, hub, 0.018),
                         material="metal.steel", tile=0.035)
                for end, point in (("inner", diff), ("outer", hub)):
                    self.add(f"drivetrain.cv-joint.front.{code}.{end}",
                             f"Front {end.title()} CV Joint {code.upper()}",
                             "Drivetrain", "drivetrain", point,
                             geometry=union(sphere(0.042),
                                            tcap(0.046, 0.032, 0.022,
                                                 pos=(0, 0.02, 0),
                                                 rot=(0, -70, 0))),
                             material="rubber.trim", tile=0.03)
        # Rear differential and half-shafts (RWD and AWD).
        diff_center = (0, self.rearR + 0.02, self.axleRear)
        self.add("drivetrain.differential", "Rear Differential Housing",
                 "Drivetrain", "drivetrain", diff_center,
                 geometry=smooth(
                     ell(0.17, 0.145, 0.17, pos=(0, 0, 0)),
                     rb(0.08, 0.09, 0.08, pos=(0, 0.02, 0.17), r=0.03), k=0.04),
                 material="metal.cast", tile=0.04,
                 anchors={"input": (0, 0.02, 0.24),
                          "leftOutput": (-0.14, 0, 0),
                          "rightOutput": (0.14, 0, 0)})
        driveshaft_rear = (-0.02, self.clearance + 0.24, 0.34)
        driveshaft_front = (0, self.rearR + 0.02, self.axleRear + 0.18)
        self.add("drivetrain.driveshaft", "Propeller Shaft", "Drivetrain",
                 "drivetrain", (0, 0, 0),
                 geometry=union(
                     cylinder_between(driveshaft_rear, driveshaft_front, 0.028),
                     sphere(0.040, pos=driveshaft_rear),
                     sphere(0.042, pos=driveshaft_front)),
                 material="metal.steel", tile=0.035,
                 anchors={"frontJoint": driveshaft_rear,
                          "rearJoint": driveshaft_front})
        self.add("drivetrain.driveshaft-support",
                 "Driveshaft Centre Support", "Drivetrain", "drivetrain",
                 midpoint(driveshaft_rear, driveshaft_front),
                 geometry=rb(0.06, 0.04, 0.035, r=0.02),
                 material="rubber.trim", tile=0.035)
        for code, sx in (("rl", -1), ("rr", 1)):
            diff = (sx * 0.14, self.rearR + 0.02, self.axleRear)
            hub = (sx * (self.track * 0.5 - 0.14), self.rearR, self.axleRear)
            self.add(f"drivetrain.half-shaft.rear.{code}",
                     f"Rear Half-Shaft {code.upper()}", "Drivetrain",
                     "drivetrain", (0, 0, 0),
                     geometry=cylinder_between(diff, hub, 0.022),
                     material="metal.steel", tile=0.035,
                     anchors={"inner": diff, "outer": hub})
            for end, point in (("inner", diff), ("outer", hub)):
                self.add(f"drivetrain.cv-joint.rear.{code}.{end}",
                         f"Rear {end.title()} CV Joint {code.upper()}",
                         "Drivetrain", "drivetrain", point,
                         geometry=union(
                             sphere(0.048),
                             tcap(0.052, 0.036, 0.026,
                                  pos=(sx * 0.03, 0, 0), rot=(0, 0, 90))),
                         material="rubber.trim", tile=0.03)
        self.p["driven"] = "rear" if self.drive == "RWD" else "all"

    # --------------------------------------------------- engine / cooling / air
    def build_engine_and_systems(self):
        self.group("engine", "Engine Assembly", "Engine", "")
        transverse = self.transverse
        ecy = self.clearance + 0.30
        ecz = 1.15
        ecx = 0.10 if transverse else 0.0
        if transverse:
            block = rb(0.34, 0.19, 0.23, pos=(0, 0, 0), r=0.06)
            head = rb(0.35, 0.085, 0.21, pos=(0, 0.255, 0), r=0.05)
            cover = rb(0.31, 0.055, 0.17, pos=(0, 0.365, 0), r=0.045)
            pan = rb(0.28, 0.075, 0.19, pos=(0, -0.25, 0), r=0.05)
            block_center = (ecx, ecy, ecz)
        else:
            block = rb(0.22, 0.19, 0.38, pos=(0, 0, 0), r=0.06)
            head = rb(0.21, 0.085, 0.40, pos=(0, 0.255, 0), r=0.05)
            cover = rb(0.17, 0.055, 0.34, pos=(0, 0.365, 0), r=0.045)
            pan = rb(0.18, 0.075, 0.34, pos=(0, -0.25, 0), r=0.05)
            block_center = (ecx, ecy, ecz)
        self.add("engine.block", "Engine Block", "Engine", "engine",
                 block_center, geometry=union(block,
                     rb(0.02, 0.14, 0.12, pos=(-0.28 if transverse else 0.0,
                                               0, -0.25 if transverse else 0),
                        r=0.012) if False else rb(0.31, 0.05, 0.21,
                        pos=(0, 0.07, 0), r=0.03)),
                 material="metal.cast", tile=0.04,
                 anchors={"mountLeft": (-0.28, -0.05, 0),
                          "mountRight": (0.28, -0.05, 0),
                          "transmission": (-0.34 if transverse else 0.0,
                                           0.02, 0.0 if transverse else -0.38)})
        self.add("engine.cylinder-head", "Cylinder Head", "Engine", "engine",
                 (ecx, ecy, ecz), geometry=head,
                 material="metal.cast", tile=0.035)
        self.add("engine.valve-cover", "Valve Cover", "Engine", "engine",
                 (ecx, ecy, ecz), geometry=union(
                     cover,
                     rb(0.05, 0.02, 0.06,
                        pos=(0.18 if transverse else 0.0, 0.39,
                             0.0 if transverse else 0.20), r=0.015)),
                 material=self.p.get("engine_cover_material", "plastic.dark"),
                 tile=0.035, slot="engine.cover")
        self.add("engine.oil-pan", "Oil Pan", "Engine", "engine",
                 (ecx, ecy, ecz), geometry=pan,
                 material="metal.dark", tile=0.04)
        self.add("engine.front-cover", "Timing / Front Cover", "Engine",
                 "engine", (ecx, ecy, ecz), geometry=union(
                     cyl(0.17, 0.05,
                         pos=(0.35 if transverse else 0.0, 0.0,
                              -0.22 if transverse else 0.40),
                         rot=(0, 0, 90) if transverse else (0, 0, 0)),
                     cyl(0.07, 0.06,
                         pos=(0.38 if transverse else 0.0, -0.08,
                              -0.18 if transverse else 0.36),
                         rot=(0, 0, 90) if transverse else (0, 0, 0))),
                 material="metal.steel", tile=0.035)
        # Exhaust manifold on the firewall side (transverse) or side (longitudinal).
        manifold_side = -1  # -Z side
        runners = []
        if transverse:
            for i in range(4):
                x = -0.24 + i * 0.16
                runners.append(capsule_between((x, 0.18, -0.22),
                                               (x * 0.85, 0.02, -0.34), 0.026))
            runners.append(cylinder_between((-0.20, 0.02, -0.34),
                                            (0.20, 0.02, -0.34), 0.035))
        else:
            for i in range(6):
                z = -0.30 + i * 0.12
                runners.append(capsule_between((-0.22, 0.18, z),
                                               (-0.30, 0.02, z * 0.8), 0.024))
            runners.append(cylinder_between((-0.30, 0.02, -0.30),
                                            (-0.30, 0.02, 0.30), 0.032))
        self.add("engine.exhaust-manifold", "Exhaust Manifold", "Engine",
                 "engine", (ecx, ecy, ecz), geometry=union(*runners),
                 material="metal.exhaust", tile=0.035,
                 anchors={"collector": (-0.20 if transverse else -0.30, -0.15,
                                        -0.50 if transverse else -0.18)})
        # Intake manifold / throttle body / air box / ducting.
        intake_offset = 0.36 if transverse else 0.22
        if transverse:
            plenum = rb(0.29, 0.07, 0.10, pos=(0, 0.19, intake_offset), r=0.04)
            intake_runners = [
                capsule_between((-0.22 + i * 0.145, 0.12, 0.21),
                                (-0.22 + i * 0.145, 0.20,
                                 intake_offset - 0.04), 0.024)
                for i in range(4)]
        else:
            plenum = rb(0.10, 0.07, 0.33, pos=(intake_offset, 0.19, 0), r=0.04)
            intake_runners = [
                capsule_between((0.21, 0.12, -0.30 + i * 0.12),
                                (intake_offset - 0.04, 0.20,
                                 -0.30 + i * 0.12), 0.024)
                for i in range(6)]
        self.add("engine.intake-manifold", "Intake Manifold", "Engine", "engine",
                 (ecx, ecy, ecz), geometry=union(plenum, *intake_runners),
                 material="metal.cast", tile=0.035)
        throttle_pos = (ecx + (0.32 if transverse else 0.0),
                        ecy + 0.19, ecz + (0.0 if transverse else 0.33))
        self.add("engine.throttle-body", "Throttle Body", "Engine", "engine",
                 throttle_pos,
                 geometry=union(cyl(0.048, 0.085,
                                    rot=(0, 90, 0) if transverse else (90, 0, 0)),
                                rb(0.035, 0.035, 0.035, r=0.015)),
                 material="metal.steel", tile=0.03)
        # Engine mounts.
        for side, sx in (("left", -1), ("right", 1)):
            mount_x = ecx + sx * (0.30 if transverse else 0.22)
            mount_z = ecz + (0.0 if transverse else (-0.30 if side == "left" else 0.30))
            self.add(f"engine.mount.{side}", f"Engine Mount {side.title()}",
                     "Engine", "engine",
                     (mount_x, ecy - 0.02, mount_z),
                     geometry=rb(0.055, 0.055, 0.065, r=0.02),
                     material="rubber.trim", tile=0.035)
        # Accessories on the front (+Z for transverse, +Z for longitudinal).
        acc_z = ecz + (0.31 if transverse else 0.43)
        self.add("engine.alternator", "Alternator", "Engine", "engine",
                 (ecx + (0.28 if transverse else -0.16),
                  ecy - 0.04, acc_z - 0.02),
                 geometry=union(
                     cyl(0.085, 0.12, rot=(0, 90, 0)),
                     cyl(0.040, 0.05, pos=(0, 0, -0.09), rot=(0, 90, 0)),
                     rb(0.035, 0.035, 0.05, pos=(0.06, -0.07, 0), r=0.02)),
                 material="metal.cast", tile=0.035)
        self.add("engine.starter-motor", "Starter Motor", "Engine", "engine",
                 (ecx + (-0.26 if transverse else 0.14), ecy - 0.17, ecz + 0.22),
                 geometry=union(
                     cyl(0.060, 0.17,
                         rot=(0, 0, 90) if transverse else (90, 0, 0)),
                     cyl(0.042, 0.07,
                         pos=(0, -0.02, 0), rot=(0, 0, 90) if transverse else (0, 0, 0))),
                 material="metal.dark", tile=0.035)
        self.add("engine.water-pump", "Water Pump", "Engine", "engine",
                 (ecx + (0.12 if transverse else 0.14),
                  ecy - 0.02, acc_z - 0.03),
                 geometry=union(cyl(0.070, 0.05, rot=(0, 90, 0)),
                                cyl(0.030, 0.05, pos=(0, 0, 0.035),
                                    rot=(0, 90, 0))),
                 material="metal.cast", tile=0.035)
        self.add("engine.oil-filter", "Oil Filter", "Engine", "engine",
                 (ecx + (0.20 if transverse else 0.17),
                  ecy - 0.20, ecz + (0.12 if transverse else 0.10)),
                 geometry=cyl(0.048, 0.12, rot=(0, 12, 0)),
                 material="metal.dark", tile=0.03)
        # Pulleys and belt loop at the engine front face.
        pulley_nodes = []
        for px, py, pr in ((0.10, 0.0, 0.085), (0.28, -0.04, 0.052),
                           (0.12, -0.02, 0.060)):
            pulley_nodes.append(cyl(pr, 0.032,
                                    pos=(ecx + px, ecy + py, acc_z + 0.06),
                                    rot=(0, 90, 0)))
        self.add("engine.pulleys", "Accessory Belt Pulleys", "Engine", "engine",
                 (0, 0, 0), geometry=union(*pulley_nodes),
                 material="metal.steel", tile=0.03)
        belt_center = (ecx + 0.19, ecy - 0.015, acc_z + 0.08)
        belt_nodes = []
        # Stretched belt loop represented by two arcs + straight runs.
        for i in range(12):
            ang = 2.0 * math.pi * i / 12.0
            x = belt_center[0] + 0.105 * math.cos(ang)
            y = belt_center[1] + 0.075 * math.sin(ang)
            belt_nodes.append(sphere(0.012, pos=(x, y, belt_center[2])))
        self.add("engine.accessory-belt", "Accessory Drive Belt", "Engine",
                 "engine", (0, 0, 0), geometry=union(*belt_nodes),
                 material="rubber.trim", tile=0.02)
        self.add("engine.belt-tensioner", "Belt Tensioner", "Engine", "engine",
                 (ecx + 0.22, ecy + 0.075, acc_z + 0.02),
                 geometry=union(cyl(0.028, 0.035, rot=(0, 90, 0)),
                                rb(0.025, 0.045, 0.025, pos=(0.02, -0.02, 0),
                                   r=0.012)),
                 material="metal.steel", tile=0.03)
        self.add("engine.dipstick", "Oil Dipstick", "Engine", "engine",
                 (ecx + (0.26 if transverse else 0.15), ecy + 0.20,
                  ecz + (-0.12 if transverse else -0.1)),
                 geometry=capsule_between((0, 0, 0), (0, 0.14, 0.02), 0.006),
                 material="trim.chrome", tile=0.025)

        # Cooling system.
        self.group("cooling", "Cooling System", "Cooling", "")
        rad_z = self.halfL - 0.22
        rad_y = self.clearance + 0.37
        self.add("cooling.radiator", "Radiator Core", "Cooling", "cooling",
                 (0, rad_y, rad_z),
                 geometry=union(
                     rb(self.halfW - 0.34, 0.20, 0.045, r=0.025),
                     union(*[rb(self.halfW - 0.36, 0.008, 0.052,
                                pos=(0, -0.16 + i * 0.04, 0.005), r=0.004)
                             for i in range(9)])),
                 material="metal.steel", tile=0.035,
                 anchors={"upperHose": (0.28, 0.18, 0),
                          "lowerHose": (-0.28, -0.16, 0)})
        fan_z = rad_z - 0.11
        self.add("cooling.fan-housing", "Fan Shroud", "Cooling", "cooling",
                 (0, rad_y, fan_z),
                 geometry=union(
                     torus(0.19, 0.022, rot=(0, 90, 0)),
                     rb(self.halfW - 0.36, 0.24, 0.020, pos=(0, 0, -0.05),
                        r=0.03)),
                 material="plastic.dark", tile=0.04)
        blade_nodes = [cyl(0.05, 0.055, rot=(0, 90, 0))]
        for i in range(7):
            ang = 2.0 * math.pi * i / 7.0
            y = 0.10 * math.cos(ang)
            z = 0.10 * math.sin(ang)
            blade_nodes.append(rb(0.055, 0.014, 0.042,
                                  pos=(0, y, z),
                                  rot=(0, math.degrees(ang), 0), r=0.008))
        self.add("cooling.fan", "Radiator Cooling Fan", "Cooling", "cooling",
                 (0, rad_y, fan_z + 0.005),
                 geometry=union(*blade_nodes),
                 material="plastic.dark", tile=0.03)
        self.add("cooling.expansion-tank", "Coolant Expansion Tank",
                 "Cooling", "cooling",
                 (self.halfW - 0.30, rad_y + 0.10, rad_z - 0.16),
                 geometry=smooth(
                     rb(0.09, 0.085, 0.10, r=0.045),
                     cyl(0.040, 0.04, pos=(0, 0.08, 0)), k=0.03),
                 material="plastic.light", tile=0.035)
        upper_start = (ecx + (0.12 if transverse else 0.0),
                       ecy + 0.24, ecz + (0.30 if transverse else 0.36))
        upper_end = (0.28, rad_y + 0.20, rad_z - 0.02)
        self.add("cooling.upper-hose", "Upper Radiator Hose", "Cooling",
                 "cooling", (0, 0, 0),
                 geometry=union(
                     capsule_between(upper_start,
                                     midpoint(upper_start, upper_end)
                                     if False else
                                     ((upper_start[0] + upper_end[0]) * 0.5,
                                      max(upper_start[1], upper_end[1]) + 0.03,
                                      (upper_start[2] + upper_end[2]) * 0.5),
                                     0.026),
                     capsule_between(
                         ((upper_start[0] + upper_end[0]) * 0.5,
                          max(upper_start[1], upper_end[1]) + 0.03,
                          (upper_start[2] + upper_end[2]) * 0.5),
                         upper_end, 0.024)),
                 material="rubber.hose", tile=0.03,
                 anchors={"engineEnd": upper_start, "radiatorEnd": upper_end})
        lower_start = (ecx + (-0.10 if transverse else 0.0),
                       ecy - 0.16, ecz + (0.28 if transverse else 0.34))
        lower_end = (-0.28, rad_y - 0.16, rad_z - 0.02)
        self.add("cooling.lower-hose", "Lower Radiator Hose", "Cooling",
                 "cooling", (0, 0, 0),
                 geometry=union(
                     capsule_between(lower_start,
                                     (lower_start[0] * 0.5 + lower_end[0] * 0.5,
                                      min(lower_start[1], lower_end[1]) - 0.02,
                                      lower_end[2] - 0.02), 0.024),
                     capsule_between(
                         (lower_start[0] * 0.5 + lower_end[0] * 0.5,
                          min(lower_start[1], lower_end[1]) - 0.02,
                          lower_end[2] - 0.02), lower_end, 0.022)),
                 material="rubber.hose", tile=0.03)
        self.add("cooling.reservoir-hose", "Coolant Reservoir Hose", "Cooling",
                 "cooling", (0, 0, 0),
                 geometry=capsule_between(
                     (self.halfW - 0.34, rad_y + 0.08, rad_z - 0.20),
                     (0.25, rad_y + 0.17, rad_z - 0.05), 0.010),
                 material="rubber.hose", tile=0.03)
        for side, sx in (("left", -1), ("right", 1)):
            self.add(f"cooling.radiator-bracket.{side}",
                     f"Radiator Support Bracket {side.title()}", "Cooling",
                     "cooling", (sx * (self.halfW - 0.34), rad_y, rad_z - 0.04),
                     geometry=rb(0.025, 0.14, 0.06, r=0.015),
                     material="metal.steel", tile=0.035)

        # Fuel / air system.
        self.group("fuelair", "Fuel and Air System", "FuelAir", "")
        airbox_pos = (ecx + (0.44 if transverse else 0.32),
                      ecy + 0.16, ecz + (0.0 if transverse else 0.18))
        self.add("fuelair.air-filter-housing", "Air Filter Housing", "FuelAir",
                 "fuelair", airbox_pos,
                 geometry=smooth(
                     rb(0.13, 0.085, 0.15, r=0.045),
                     rb(0.10, 0.035, 0.12, pos=(0, 0.06, 0), r=0.03), k=0.03),
                 material="plastic.dark", tile=0.04)
        duct_start = (airbox_pos[0] - (0.10 if transverse else 0.0),
                      airbox_pos[1] + 0.04,
                      airbox_pos[2] + (0.0 if transverse else -0.10))
        duct_end = throttle_pos
        self.add("fuelair.intake-duct", "Air Intake Duct", "FuelAir", "fuelair",
                 (0, 0, 0),
                 geometry=union(
                     capsule_between(duct_start, midpoint(duct_start, duct_end),
                                     0.042),
                     capsule_between(midpoint(duct_start, duct_end), duct_end,
                                     0.036)),
                 material="rubber.hose", tile=0.035,
                 anchors={"airbox": duct_start, "throttle": duct_end})
        self.add("fuelair.intake-pipe", "Air Intake Pipe", "FuelAir", "fuelair",
                 (0, 0, 0),
                 geometry=capsule_between(
                     (ecx + (0.44 if transverse else 0.32),
                      ecy + 0.20, ecz + (0.0 if transverse else 0.18)),
                     (self.halfW - 0.32, ecy + 0.24,
                      self.halfL - 0.40), 0.040),
                 material="plastic.dark", tile=0.035)
        # Fuel rail and injectors on the intake side.
        rail_y = ecy + 0.20
        if transverse:
            rail_a = (ecx - 0.24, rail_y, ecz + 0.26)
            rail_b = (ecx + 0.24, rail_y, ecz + 0.26)
            injectors = [capsule_between((ecx - 0.20 + i * 0.13, rail_y,
                                          ecz + 0.26),
                                         (ecx - 0.20 + i * 0.13, rail_y - 0.06,
                                          ecz + 0.30), 0.012)
                         for i in range(4)]
        else:
            rail_a = (ecx + 0.26, rail_y, ecz - 0.28)
            rail_b = (ecx + 0.26, rail_y, ecz + 0.28)
            injectors = [capsule_between((ecx + 0.26, rail_y,
                                          ecz - 0.26 + i * 0.10),
                                         (ecx + 0.30, rail_y - 0.06,
                                          ecz - 0.26 + i * 0.10), 0.012)
                         for i in range(6)]
        self.add("fuelair.fuel-rail", "Fuel Rail", "FuelAir", "fuelair",
                 (0, 0, 0),
                 geometry=union(cylinder_between(rail_a, rail_b, 0.012),
                                *injectors),
                 material="metal.steel", tile=0.03,
                 anchors={"inlet": rail_a})
        tank_pos = (0, self.clearance + 0.12, -1.05)
        self.add("fuelair.fuel-tank", "Fuel Tank", "FuelAir", "fuelair",
                 tank_pos,
                 geometry=smooth(
                     rb(0.52, 0.10, 0.34, r=0.07),
                     rb(0.12, 0.04, 0.08, pos=(0.30, 0.09, 0.15), r=0.03),
                     k=0.03),
                 material="metal.dark", tile=0.05)
        self.add("fuelair.fuel-line", "Fuel Supply Line", "FuelAir", "fuelair",
                 (0, 0, 0),
                 geometry=union(
                     capsule_between((0.30, self.clearance + 0.20, -0.80),
                                     (0.34, self.clearance + 0.16, 0.10),
                                     0.008),
                     capsule_between((0.34, self.clearance + 0.16, 0.10),
                                     (0.36, self.clearance + 0.42, 0.72),
                                     0.008),
                     capsule_between((0.36, self.clearance + 0.42, 0.72),
                                     (rail_a[0] + 0.08, ecy + 0.16, ecz + 0.22),
                                     0.008)),
                 material="rubber.hose", tile=0.025)

        # Exhaust system from manifold to rear tips.
        self.group("exhaust", "Exhaust System", "Exhaust", "")
        manifold_collector = (ecx + (-0.20 if transverse else -0.30),
                              ecy - 0.15,
                              ecz + (-0.50 if transverse else -0.18))
        downpipe_bottom = (0.22, self.clearance + 0.105, 0.78)
        cat_pos = (0.24, self.clearance + 0.105, 0.32)
        mid_start = (0.25, self.clearance + 0.105, 0.10)
        mid_end = (0.22, self.clearance + 0.10, -1.05)
        resonator_pos = (0.22, self.clearance + 0.10, -0.72)
        self.add("exhaust.downpipe", "Exhaust Downpipe", "Exhaust", "exhaust",
                 (0, 0, 0),
                 geometry=union(
                     capsule_between(manifold_collector,
                                     (manifold_collector[0] + 0.12,
                                      downpipe_bottom[1] + 0.16,
                                      manifold_collector[2] - 0.10), 0.030),
                     capsule_between(
                         (manifold_collector[0] + 0.12,
                          downpipe_bottom[1] + 0.16,
                          manifold_collector[2] - 0.10),
                         downpipe_bottom, 0.030)),
                 material="metal.exhaust", tile=0.035,
                 anchors={"manifold": manifold_collector,
                          "catalyst": downpipe_bottom})
        self.add("exhaust.catalytic-converter", "Catalytic Converter",
                 "Exhaust", "exhaust", cat_pos,
                 geometry=union(
                     cyl(0.075, 0.34, pos=(0, 0, 0), rot=(0, 90, 0)),
                     tcap(0.075, 0.035, 0.06, pos=(0, 0, 0.20),
                          rot=(0, 90, 0)),
                     tcap(0.035, 0.075, 0.06, pos=(0, 0, -0.20),
                          rot=(0, -90, 0))),
                 material="metal.exhaust", tile=0.04)
        self.add("exhaust.pipe", "Exhaust Piping", "Exhaust", "exhaust",
                 (0, 0, 0),
                 geometry=union(
                     capsule_between(downpipe_bottom, cat_pos, 0.030),
                     capsule_between(cat_pos, mid_start, 0.028),
                     capsule_between(mid_start, mid_end, 0.028)),
                 material="metal.exhaust", tile=0.04)
        self.add("exhaust.resonator", "Exhaust Resonator", "Exhaust", "exhaust",
                 resonator_pos,
                 geometry=cyl(0.060, 0.28, rot=(0, 90, 0)),
                 material="metal.exhaust", tile=0.035)
        muffler_pos = (0.16, self.clearance + 0.10, -1.72)
        self.add("exhaust.muffler", "Rear Muffler", "Exhaust", "exhaust",
                 muffler_pos,
                 geometry=smooth(
                     rb(0.34, 0.085, 0.16, r=0.06),
                     cyl(0.040, 0.20, pos=(0.30, 0, 0), rot=(0, 0, 90)),
                     cyl(0.040, 0.20, pos=(-0.30, 0, 0), rot=(0, 0, 90)),
                     k=0.035),
                 material="metal.exhaust", tile=0.04)
        for side, sx in (("left", -1), ("right", 1)):
            tip_start = (0.16 + sx * 0.20, self.clearance + 0.12, -1.86)
            tip_end = (0.16 + sx * 0.22, self.clearance + 0.14,
                       -(self.halfL - 0.02))
            self.add(f"exhaust.tip.{side}", f"Exhaust Tip {side.title()}",
                     "Exhaust", "exhaust", tip_end,
                     rot=align_y_euler((0, 0, -1)),
                     geometry=union(
                         cyl(0.042, 0.18, pos=(0, 0, -0.09)),
                         cyl(0.034, 0.16, pos=(0, 0, -0.08))),
                     material="metal.chrome", tile=0.03)
            self.add(f"exhaust.hanger.{side}", f"Exhaust Hanger {side.title()}",
                     "Exhaust", "exhaust",
                     (0.30 + sx * 0.16, self.clearance + 0.17, -1.25),
                     geometry=capsule_between((0, 0, 0), (0, 0.07, 0), 0.009),
                     material="rubber.trim", tile=0.03)

    # -------------------------------------------------------------- interior
        # Additional serviceable engine-bay detail (recognisable at inspection distance).
        self.add("engine.oil-filler-cap", "Oil Filler Cap", "Engine", "engine",
                 (ecx + (0.18 if transverse else 0.0), ecy + 0.39,
                  ecz + (0.12 if transverse else 0.22)),
                 geometry=cyl(0.030, 0.026, pos=(0, 0, 0)),
                 material="plastic.light", tile=0.028)
        self.add("engine.battery", "12V Battery", "Engine", "engine",
                 (ecx + (0.18 if transverse else -0.24), ecy + 0.03,
                  ecz + (0.08 if transverse else 0.18)),
                 geometry=smooth(
                     rb(0.115, 0.085, 0.155, pos=(0, 0, 0), r=0.02),
                     rb(0.085, 0.018, 0.135, pos=(0, 0.092, 0), r=0.012),
                     k=0.015),
                 material="plastic.dark", tile=0.035)
        self.add("engine.coolant-pipe", "Coolant Crossover Pipe", "Engine",
                 "engine", (ecx - 0.02, ecy + 0.08, ecz - 0.25),
                 geometry=capsule_between((-0.34, 0.05, 0.0), (0.30, -0.02, 0.06),
                                          0.018),
                 material="metal.cast", tile=0.03)

    def build_interior(self):
        g = "interior"
        self.group(g, "Interior", "Interior", "")
        seat_y = self.clearance + 0.28
        floor_y = self.clearance + 0.13
        # Dashboard main structure follows cabin base, slightly curved.
        dash_y = self.clearance + 0.58
        dash_z = self.cabinFront - 0.12
        self.group("interior.dashboard", "Dashboard Assembly", "Interior", g)
        self.add("interior.dashboard.structure", "Dashboard Main Structure",
                 "Interior", "interior.dashboard",
                 (0, dash_y, dash_z),
                 geometry=smooth(
                     rb(self.halfW - 0.20, 0.085, 0.18, r=0.07),
                     rb(self.halfW - 0.24, 0.045, 0.12, pos=(0, 0.085, -0.03),
                        r=0.05),
                     rb(self.halfW - 0.26, 0.055, 0.10, pos=(0, -0.09, 0.04),
                        r=0.04), k=0.04),
                 material="int.dashboard", tile=0.05,
                 anchors={"cluster": (-0.36, 0.05, -0.08),
                          "centreStack": (0.0, 0.01, -0.16),
                          "glovebox": (0.34, -0.05, -0.12)})
        self.add("interior.dashboard.trim", "Dashboard Trim Inlay", "Interior",
                 "interior.dashboard",
                 (0, dash_y + 0.02, dash_z - 0.18),
                 geometry=rb(self.halfW - 0.30, 0.022, 0.022, r=0.012),
                 material="int.trim" if not self.p.get("trim_wood")
                 else "int.wood", tile=0.035)
        self.add("interior.dashboard.lower-driver",
                 "Lower Dashboard Driver Panel", "Interior",
                 "interior.dashboard",
                 (-0.36, dash_y - 0.14, dash_z - 0.08),
                 geometry=rb(0.30, 0.075, 0.10, r=0.04),
                 material="int.dashboard", tile=0.045)
        self.add("interior.dashboard.lower-passenger",
                 "Lower Dashboard Passenger Panel", "Interior",
                 "interior.dashboard",
                 (0.36, dash_y - 0.14, dash_z - 0.08),
                 geometry=rb(0.30, 0.075, 0.10, r=0.04),
                 material="int.dashboard", tile=0.045)
        self.add("interior.gloves-box", "Glove Compartment", "Interior",
                 "interior.dashboard",
                 (0.38, dash_y - 0.03, dash_z - 0.19),
                 geometry=rb(0.22, 0.065, 0.035, r=0.025),
                 material="int.dashboard", tile=0.04)
        self.add("interior.gloves-box-handle", "Glove Compartment Handle",
                 "Interior", "interior.dashboard",
                 (0.38, dash_y - 0.01, dash_z - 0.23),
                 geometry=rb(0.045, 0.012, 0.012, r=0.006),
                 material="trim.chrome", tile=0.025)
        # Instrument cluster: hood, gauges, needles, display.
        cluster_pos = (-0.36, dash_y + 0.07, dash_z - 0.12)
        self.group("interior.instrument-cluster", "Instrument Cluster",
                   "Interior", "interior.dashboard", cluster_pos)
        self.add("interior.cluster.hood", "Instrument Cluster Hood", "Interior",
                 "interior.instrument-cluster", (0, 0.04, 0.03),
                 geometry=smooth(
                     rb(0.20, 0.035, 0.09, r=0.03),
                     rb(0.20, 0.09, 0.025, pos=(0, -0.03, 0.06), r=0.02),
                     k=0.025),
                 material="int.dashboard", tile=0.035)
        self.add("interior.cluster.face", "Instrument Cluster Face", "Interior",
                 "interior.instrument-cluster", (0, 0.0, 0.0),
                 geometry=rb(0.17, 0.065, 0.012, r=0.025),
                 material="gauge.face", tile=0.03)
        self.add("interior.cluster.speedometer", "Speedometer Gauge", "Interior",
                 "interior.instrument-cluster", (-0.085, 0.0, 0.015),
                 geometry=union(torus(0.052, 0.008, rot=(0, 90, 0)),
                                cyl(0.050, 0.008, rot=(0, 90, 0))),
                 material="gauge.face", tile=0.022)
        self.add("interior.cluster.tachometer", "Tachometer Gauge", "Interior",
                 "interior.instrument-cluster", (0.02, 0.0, 0.015),
                 geometry=union(torus(0.052, 0.008, rot=(0, 90, 0)),
                                cyl(0.050, 0.008, rot=(0, 90, 0))),
                 material="gauge.face", tile=0.022)
        for i, x in enumerate((-0.085, 0.02)):
            self.add(f"interior.cluster.needle-{i+1}", f"Gauge Needle {i+1}",
                     "Interior", "interior.instrument-cluster",
                     (x, 0.0, 0.025), rot=(0, 0, 35.0 + i * 40.0),
                     geometry=rb(0.036, 0.004, 0.003, pos=(0, 0, 0), r=0.002),
                     material="gauge.needle", tile=0.02)
        self.add("interior.cluster.display", "Central Information Display",
                 "Interior", "interior.instrument-cluster", (0.115, 0.0, 0.014),
                 geometry=rb(0.045, 0.045, 0.010, r=0.012),
                 material="display.screen", tile=0.022)
        self.add("interior.cluster.fuel-gauge", "Fuel Indicator Gauge",
                 "Interior", "interior.instrument-cluster", (-0.085, -0.055, 0.014),
                 geometry=cyl(0.018, 0.008, rot=(0, 90, 0)),
                 material="gauge.needle", tile=0.02)
        self.add("interior.cluster.temp-gauge", "Temperature Indication Gauge",
                 "Interior", "interior.instrument-cluster", (0.02, -0.055, 0.014),
                 geometry=cyl(0.018, 0.008, rot=(0, 90, 0)),
                 material="gauge.needle", tile=0.02)
        for i, x in enumerate((-0.04, -0.01, 0.02)):
            self.add(f"interior.cluster.warning-{i+1}",
                     f"Warning Indicator {i+1}", "Interior",
                     "interior.instrument-cluster", (x, 0.052, 0.014),
                     geometry=rb(0.008, 0.006, 0.004, r=0.002),
                     material="light.amber" if i != 1 else "display.screen",
                     tile=0.02)
        # Dashboard air vents (central + side), infotainment display/controls.
        for i, (x, y_offset) in enumerate(((-0.10, 0.0), (0.10, 0.0),
                                           (-0.62, 0.02), (0.62, 0.02))):
            self.add(f"interior.vent.{i+1}", f"Dashboard Air Vent {i+1}",
                     "Interior", "interior.dashboard",
                     (x, dash_y + 0.01 + y_offset, dash_z - 0.185),
                     geometry=union(
                         rb(0.075, 0.028, 0.020, r=0.015),
                         rb(0.068, 0.005, 0.022, pos=(0, 0.012, 0.002),
                            r=0.003),
                         rb(0.068, 0.005, 0.022, pos=(0, -0.012, 0.002),
                            r=0.003)),
                     material="trim.gloss", tile=0.03)
        centre_z = dash_z - 0.185
        self.add("interior.centre-display", "Centre Infotainment Display",
                 "Interior", "interior.dashboard",
                 (0, dash_y + 0.075, centre_z + 0.015),
                 geometry=rb(0.15, 0.085, 0.016, r=0.025),
                 material="display.screen", tile=0.03)
        self.add("interior.centre-display-bezel", "Infotainment Bezel",
                 "Interior", "interior.dashboard",
                 (0, dash_y + 0.075, centre_z + 0.005),
                 geometry=sub(rb(0.17, 0.10, 0.020, r=0.03),
                              rb(0.155, 0.087, 0.024, r=0.024)),
                 material="trim.gloss", tile=0.03)
        self.add("interior.centre-controls", "Centre Stack Controls", "Interior",
                 "interior.dashboard", (0, dash_y - 0.015, centre_z + 0.01),
                 geometry=union(
                     rb(0.14, 0.035, 0.025, r=0.02),
                     *[cyl(0.018, 0.024, pos=(-0.09 + i * 0.045, 0, 0.02),
                           rot=(0, 90, 0)) for i in range(5)]),
                 material="trim.gloss", tile=0.028)
        self.add("interior.airbag-cover-passenger",
                 "Passenger Dashboard Airbag Cover", "Safety",
                 "interior.dashboard", (0.36, dash_y + 0.05, dash_z - 0.15),
                 geometry=rb(0.20, 0.045, 0.012, r=0.02),
                 material="int.dashboard", tile=0.035)
        # Steering wheel group (tilted column axis; local Y is the rotation axis).
        wc = (-0.36, self.clearance + 0.74, 0.30)
        wheel_tilt = align_y_euler((0.0, 0.42, -0.91))
        self.group("interior.steering-wheel", "Steering Wheel", "Interior", g,
                   wc, rot=wheel_tilt,
                   tags=["steering-wheel"], pivot=(0, 0, 0),
                   pivot_axis=(0, 1, 0),
                   anchors={"centre": (0, 0, 0)})
        self.add("interior.steering-wheel.rim", "Steering Wheel Rim",
                 "Interior", "interior.steering-wheel", (0, 0, 0),
                 geometry=torus(0.165, 0.022),
                 material="int.leather", tile=0.035)
        self.add("interior.steering-wheel.hub", "Steering Wheel Hub", "Interior",
                 "interior.steering-wheel", (0, 0, 0),
                 geometry=union(cyl(0.055, 0.045),
                                tcap(0.045, 0.030, 0.04, pos=(0, 0.06, 0))),
                 material="int.dashboard", tile=0.035)
        spoke_nodes = []
        for ang_deg in (0, 120, 240):
            ang = math.radians(ang_deg)
            end = (0.12 * math.cos(ang), 0.0, 0.12 * math.sin(ang))
            spoke_nodes.append(capsule_between((0, 0, 0), end, 0.018))
        self.add("interior.steering-wheel.spokes", "Steering Wheel Spokes",
                 "Interior", "interior.steering-wheel", (0, 0, 0),
                 geometry=union(*spoke_nodes),
                 material="metal.alloy", tile=0.03)
        self.add("interior.steering-wheel.airbag-cover",
                 "Driver Airbag Cover", "Safety", "interior.steering-wheel",
                 (0, 0.025, 0),
                 geometry=rb(0.058, 0.012, 0.058, r=0.03),
                 material="int.dashboard", tile=0.03)
        # Centre console.
        console_y = self.clearance + 0.30
        console_z = 0.02
        self.group("interior.centre-console", "Centre Console", "Interior", g)
        self.add("interior.console.housing", "Centre Console Housing",
                 "Interior", "interior.centre-console",
                 (0, console_y, console_z),
                 geometry=smooth(
                     rb(0.105, 0.11, 0.46, r=0.04),
                     rb(0.075, 0.18, 0.09, pos=(0, 0.13, 0.39), r=0.03),
                     k=0.035),
                 material="int.dashboard", tile=0.045,
                 anchors={"armrest": (0, 0.12, -0.22),
                          "gearSelector": (0, 0.125, 0.12),
                          "cupHolders": (0, 0.125, 0.0)})
        self.add("interior.console.armrest", "Centre Console Armrest",
                 "Interior", "interior.centre-console",
                 (0, console_y + 0.13, console_z - 0.22),
                 geometry=smooth(
                     rb(0.095, 0.045, 0.20, r=0.035),
                     rb(0.085, 0.025, 0.16, pos=(0, 0.035, 0), r=0.025), k=0.02),
                 material="int.leather", tile=0.04)
        self.add("interior.console.gear-selector", "Gear Selector", "Interior",
                 "interior.centre-console",
                 (0, console_y + 0.14, console_z + 0.12),
                 geometry=union(
                     rb(0.035, 0.045, 0.035, r=0.02),
                     cyl(0.012, 0.06, pos=(0, 0.05, 0)),
                     sphere(0.028, pos=(0, 0.085, 0),
                            rot=(0, 0, 0))),
                 material="trim.gloss", tile=0.03)
        for i, z in enumerate((-0.02, -0.11)):
            self.add(f"interior.console.cup-holder.{i+1}",
                     f"Cup Holder {i+1}", "Interior", "interior.centre-console",
                     (0, console_y + 0.115, console_z + z),
                     geometry=sub(
                         cyl(0.042, 0.03),
                         cyl(0.033, 0.05)),
                     material="trim.gloss", tile=0.025)
        self.add("interior.console.buttons", "Console Control Buttons",
                 "Interior", "interior.centre-console",
                 (0, console_y + 0.115, console_z + 0.28),
                 geometry=rb(0.07, 0.012, 0.035, r=0.012),
                 material="trim.gloss", tile=0.028)
        self.add("interior.console.storage", "Console Storage Compartment",
                 "Interior", "interior.centre-console",
                 (0, console_y + 0.02, console_z - 0.32),
                 geometry=rb(0.075, 0.09, 0.035, r=0.025),
                 material="int.dashboard", tile=0.035)
        # Electronic parking brake control.
        self.add("interior.parking-brake", "Electronic Parking Brake Control",
                 "Interior", "interior.centre-console",
                 (0.05, console_y + 0.12, console_z + 0.21),
                 geometry=rb(0.018, 0.016, 0.04, r=0.01),
                 material="metal.chrome", tile=0.025)
        # Seats.
        front_seats = [("driver", "Driver Seat", -0.36, -0.15),
                       ("passenger", "Front Passenger Seat", 0.36, -0.15)]
        for code, label, x, z in front_seats:
            gid = f"interior.seat.{code}"
            self.group(gid, label, "Interior", g)
            self.add(f"{gid}.cushion", f"{label} Cushion", "Interior", gid,
                     (x, seat_y, z),
                     geometry=smooth(
                         rb(0.25, 0.075, 0.27, r=0.055),
                         rb(0.20, 0.04, 0.23, pos=(0, 0.06, 0.0), r=0.045),
                         *[rb(0.045, 0.07, 0.24, pos=(sx * 0.23, 0.06, 0),
                               r=0.035) for sx in (-1, 1)], k=0.03),
                     material="int.leather", tile=0.045,
                     anchors={"backrestPivot": (0, 0.07, -0.24)})
            self.add(f"{gid}.backrest", f"{label} Backrest", "Interior", gid,
                     (x, seat_y + 0.34, z - 0.28), rot=(0, -12, 0),
                     geometry=smooth(
                         rb(0.23, 0.31, 0.075, r=0.055),
                         *[rb(0.045, 0.26, 0.06, pos=(sx * 0.21, 0.02, 0.03),
                               r=0.035) for sx in (-1, 1)], k=0.03),
                     material="int.leather", tile=0.045)
            self.add(f"{gid}.headrest", f"{label} Headrest", "Interior", gid,
                     (x, seat_y + 0.74, z - 0.33), rot=(0, -12, 0),
                     geometry=union(
                         smooth(rb(0.12, 0.075, 0.065, r=0.035),
                                rb(0.08, 0.045, 0.055, pos=(0, 0, 0.015),
                                   r=0.03), k=0.02),
                         cyl(0.012, 0.08, pos=(-0.04, -0.10, 0)),
                         cyl(0.012, 0.08, pos=(0.04, -0.10, 0))),
                     material="int.leather", tile=0.04)
            self.add(f"{gid}.frame", f"{label} Seat Frame and Rails",
                     "Interior", gid, (x, seat_y - 0.105, z),
                     geometry=union(
                         rb(0.22, 0.035, 0.24, r=0.02),
                         rb(0.025, 0.018, 0.36, pos=(-0.18, -0.035, 0),
                            r=0.01),
                         rb(0.025, 0.018, 0.36, pos=(0.18, -0.035, 0),
                            r=0.01)),
                     material="metal.steel", tile=0.04)
            self.add(f"{gid}.adjuster", f"{label} Adjustment Controls",
                     "Interior", gid, (x + 0.26, seat_y - 0.02, z + 0.08),
                     geometry=union(
                         rb(0.035, 0.018, 0.06, r=0.01),
                         cyl(0.020, 0.025, rot=(0, 0, 90))),
                     material="trim.dark", tile=0.025)
            self.add(f"{gid}.buckle", f"{label} Seatbelt Buckle", "Safety", gid,
                     (x + 0.24, seat_y + 0.10, z - 0.12),
                     geometry=union(rb(0.025, 0.055, 0.025, r=0.012),
                                    capsule_between((0, 0, 0), (0, -0.09, 0),
                                                    0.012)),
                     material="trim.gloss", tile=0.025)
            belt_start = (x + (0.28 if x < 0 else -0.28),
                          self.roofY - 0.28, z - 0.35)
            belt_mid = (x + (0.22 if x < 0 else -0.22),
                        seat_y + 0.42, z - 0.22)
            belt_end = (x + 0.24, seat_y + 0.10, z - 0.12)
            self.add(f"{gid}.seatbelt", f"{label} Front Seat Belt", "Safety",
                     gid, (0, 0, 0),
                     geometry=union(
                         capsule_between(belt_start, belt_mid, 0.018),
                         capsule_between(belt_mid, belt_end, 0.018)),
                     material="trim.dark", tile=0.03,
                     anchors={"upperGuide": belt_start, "buckle": belt_end})
            self.socket(f"seat.{code}", gid, (0, 0, 0))
        # Rear bench seat (two thirds + center, shared bench group).
        rear_z = self.cabinRear + 0.48 if self.bodyStyle != "suv" else self.cabinRear + 0.55
        self.group("interior.seat.rear", "Rear Seat Bench", "Interior", g)
        bench_half = min(0.66, self.halfW - 0.24)
        self.add("interior.rear-seat.cushion", "Rear Seat Cushion", "Interior",
                 "interior.seat.rear", (0, seat_y - 0.02, rear_z),
                 geometry=smooth(
                     rb(bench_half, 0.08, 0.24, r=0.055),
                     rb(bench_half - 0.04, 0.04, 0.20, pos=(0, 0.06, 0),
                        r=0.045), k=0.03),
                 material="int.leather", tile=0.05)
        self.add("interior.rear-seat.backrest", "Rear Seat Backrest", "Interior",
                 "interior.seat.rear", (0, seat_y + 0.34, rear_z - 0.27),
                 rot=(0, -15, 0),
                 geometry=smooth(
                     rb(bench_half, 0.29, 0.075, r=0.055),
                     rb(bench_half - 0.06, 0.24, 0.05,
                        pos=(0, 0.02, 0.035), r=0.04), k=0.03),
                 material="int.leather", tile=0.05)
        for i, x in enumerate((-0.40, 0.0, 0.40)):
            self.add(f"interior.rear-seat.headrest-{i+1}",
                     f"Rear Headrest {i+1}", "Interior", "interior.seat.rear",
                     (x, seat_y + 0.69, rear_z - 0.31), rot=(0, -15, 0),
                     geometry=union(rb(0.10, 0.06, 0.055, r=0.03),
                                    cyl(0.010, 0.06, pos=(0, -0.08, 0))),
                     material="int.leather", tile=0.04)
        self.add("interior.rear-seat.belt-left", "Rear Left Seat Belt",
                 "Safety", "interior.seat.rear",
                 (0, 0, 0),
                 geometry=capsule_between(
                     (-bench_half + 0.06, self.roofY - 0.38, rear_z - 0.35),
                     (-0.30, seat_y + 0.12, rear_z - 0.05), 0.016),
                 material="trim.dark", tile=0.03)
        self.add("interior.rear-seat.belt-right", "Rear Right Seat Belt",
                 "Safety", "interior.seat.rear",
                 (0, 0, 0),
                 geometry=capsule_between(
                     (bench_half - 0.06, self.roofY - 0.38, rear_z - 0.35),
                     (0.30, seat_y + 0.12, rear_z - 0.05), 0.016),
                 material="trim.dark", tile=0.03)
        self.add("interior.rear-seat.belt-center", "Rear Centre Seat Belt",
                 "Safety", "interior.seat.rear",
                 (0, 0, 0),
                 geometry=capsule_between(
                     (0.0, self.roofY - 0.40, rear_z - 0.38),
                     (0.0, seat_y + 0.12, rear_z - 0.05), 0.014),
                 material="trim.dark", tile=0.03)
        self.socket("seat.rear", "interior.seat.rear", (0, 0, 0))
        # Footwells and pedals.
        self.add("interior.footwell.driver", "Driver Footwell", "Interior", g,
                 (-0.36, floor_y, 0.42),
                 geometry=rb(0.26, 0.02, 0.28, r=0.02),
                 material="int.carpet", tile=0.04)
        self.add("interior.footwell.passenger", "Passenger Footwell",
                 "Interior", g, (0.36, floor_y, 0.42),
                 geometry=rb(0.26, 0.02, 0.28, r=0.02),
                 material="int.carpet", tile=0.04)
        self.add("interior.footwell.mat-driver", "Driver Floor Mat",
                 "Interior", g, (-0.36, floor_y + 0.025, 0.30),
                 geometry=rb(0.22, 0.008, 0.24, r=0.01),
                 material="rubber.trim", tile=0.035)
        self.add("interior.footwell.mat-passenger", "Passenger Floor Mat",
                 "Interior", g, (0.36, floor_y + 0.025, 0.30),
                 geometry=rb(0.22, 0.008, 0.24, r=0.01),
                 material="rubber.trim", tile=0.035)
        self.add("interior.pedal-mount", "Pedal Mounting Structure",
                 "Interior", g, (-0.36, self.clearance + 0.47, 0.66),
                 geometry=union(
                     rb(0.11, 0.03, 0.05, r=0.015),
                     capsule_between((-0.09, 0, 0), (0.09, 0, 0), 0.018)),
                 material="metal.steel", tile=0.03)
        self.add("interior.pedal-accelerator", "Accelerator Pedal",
                 "Interior", g, (-0.27, self.clearance + 0.34, 0.59),
                 rot=(0, 28, 0),
                 geometry=union(
                     rb(0.035, 0.075, 0.014, r=0.012),
                     capsule_between((0, 0.07, 0), (0, 0.14, 0), 0.010)),
                 material="pedal.rubber", tile=0.025)
        self.add("interior.pedal-brake", "Brake Pedal", "Interior", g,
                 (-0.40, self.clearance + 0.36, 0.57),
                 rot=(0, 24, 0),
                 geometry=union(
                     rb(0.045, 0.055, 0.016, r=0.012),
                     rb(0.035, 0.065, 0.012, pos=(0, 0.07, 0), r=0.01)),
                 material="pedal.rubber", tile=0.025)
        self.add("interior.pedal-footrest", "Driver Footrest / Dead Pedal",
                 "Interior", g, (-0.63, self.clearance + 0.32, 0.50),
                 rot=(0, 25, 22),
                 geometry=rb(0.055, 0.09, 0.015, r=0.012),
                 material="plastic.dark", tile=0.03)
        # Interior headliner, pillar trims, sun visors, rear-view mirror,
        # dome light, grab handles, parcel shelf.
        roof_inner_half = max(0.27, self.halfW * 0.52)
        self.add("interior.headliner", "Roof Headliner", "Interior", g,
                 (0, self.roofY - 0.105, self.cabinCenter - 0.03),
                 geometry=rb(roof_inner_half, 0.012,
                             max(0.35, self.cabinHalf * 0.76), r=0.02),
                 material="int.headliner", tile=0.055)
        zB_trim = self.cabinRear + 0.58 * (self.cabinFront - self.cabinRear)
        trim_x = self.halfW - 0.38
        for side, sx in (("left", -1), ("right", 1)):
            self.add(f"interior.pillar-a.{side}", f"A-Pillar Trim {side.title()}",
                     "Interior", g,
                     (sx * trim_x,
                      self.roofY - 0.30,
                      self.cabinFront - 0.20),
                     rot=(0, 34 if self.bodyCategory not in ("suv", "pickup") else 28,
                          sx * -10),
                     geometry=rb(0.022, 0.026, 0.28, r=0.018),
                     material="int.headliner", tile=0.04)
            self.add(f"interior.pillar-b.{side}", f"B-Pillar Trim {side.title()}",
                     "Interior", g,
                     (sx * trim_x, self.roofY - 0.30, zB_trim),
                     geometry=rb(0.022, 0.24, 0.035, r=0.02),
                     material="int.headliner", tile=0.04)
            self.add(f"interior.pillar-c.{side}", f"C-Pillar Trim {side.title()}",
                     "Interior", g,
                     (sx * trim_x, self.roofY - 0.32,
                      self.cabinRear + 0.20),
                     geometry=rb(0.022, 0.22, 0.055, r=0.022),
                     material="int.headliner", tile=0.04)
            self.add(f"interior.sun-visor.{side}",
                     f"Sun Visor {side.title()}", "Interior", g,
                     (sx * 0.25, self.roofY - 0.135,
                      self.cabinFront - 0.44),
                     rot=(0, 12, 0),
                     geometry=rb(0.18, 0.012, 0.085, r=0.018),
                     material="int.headliner", tile=0.04)
            self.add(f"interior.grab-handle.{side}",
                     f"Grab Handle {side.title()}", "Interior", g,
                     (sx * (roof_inner_half - 0.04), self.roofY - 0.15,
                      self.cabinCenter - 0.1),
                     geometry=capsule_between((-0.10, 0, 0), (0.10, 0, 0),
                                             0.020),
                     material="int.leather", tile=0.03)
        self.add("interior.rear-view-mirror", "Interior Rear-View Mirror",
                 "Interior", g,
                 (0, self.roofY - 0.17, self.cabinFront - 0.30),
                 geometry=union(
                     rb(0.10, 0.032, 0.018, r=0.018),
                     capsule_between((0, 0.03, 0), (0, 0.10, 0.02), 0.009)),
                 material="trim.gloss", tile=0.03)
        self.add("interior.dome-light", "Dome Light Housing", "Interior", g,
                 (0, self.roofY - 0.125, self.cabinCenter - 0.05),
                 geometry=union(rb(0.09, 0.012, 0.06, r=0.02),
                                rb(0.07, 0.008, 0.04, pos=(0, -0.008, 0),
                                   r=0.015)),
                 material="light.white", tile=0.03)
        if self.bodyCategory in ("sedan", "sportscoupe"):
            self.add("interior.parcel-shelf", "Rear Parcel Shelf", "Interior", g,
                     (0, self.clearance + 0.79,
                      self.cabinRear + 0.10),
                     geometry=rb(self.halfW - 0.26, 0.015, 0.18, r=0.02),
                     material="int.dashboard", tile=0.045)
        elif self.bodyCategory in ("suv", "stationwagon"):
            self.add("interior.cargo-cover", "Rear Cargo Cover", "Interior", g,
                     (0, self.clearance + 0.79, self.cabinRear + 0.35),
                     geometry=rb(self.halfW - 0.24, 0.018, 0.30, r=0.02),
                     material="int.dashboard", tile=0.045)


    def build(self):
        self.build_chassis()
        self.build_exterior()
        self.build_wheels_and_brakes()
        self.build_suspension_steering()
        self.build_drivetrain()
        self.build_engine_and_systems()
        self.build_interior()
        p = self.p
        seat_y = self.clearance + 0.28
        if self.bodyCategory == "supercar":
            for comp in self.components:
                if comp["id"].startswith("engine.") or comp["id"].startswith("transmission."):
                    px, py, pz = comp["position"]
                    comp["position"] = v3(px, py, pz - 1.75)
                elif comp["id"].startswith("fuelair.air-filter") or comp["id"].startswith("fuelair.intake"):
                    px, py, pz = comp["position"]
                    comp["position"] = v3(px, py, pz - 1.75)
                elif comp["id"].startswith("cooling."):
                    px, py, pz = comp["position"]
                    comp["position"] = v3(px, py - 0.04, pz - 2.95)
        # Squash/offset low-clearance engine assemblies under the sculpted bonnet.
        engine_scale_y = {"sportscoupe": 0.72, "supercar": 0.72, "hatchback": 0.90}.get(self.bodyCategory, 1.0)
        engine_offset_y = {"sportscoupe": 0.10, "supercar": 0.16}.get(self.bodyCategory, 0.0)
        if engine_scale_y != 1.0 or engine_offset_y != 0.0:
            for comp in self.components:
                if comp["id"] == "engine":
                    comp["position"] = v3(0.0, engine_offset_y, 0.0)
                    comp["scale"] = v3(1.0, engine_scale_y, 1.0)
        for comp in self.components:
            if comp["id"].startswith("interior.seat.driver.") and "geometry" in comp:
                comp["slot"] = "seat.driver"
            elif comp["id"].startswith("interior.seat.passenger.") and "geometry" in comp:
                comp["slot"] = "seat.passenger"
        self.sockets["seat.driver"] = {"parent": "interior",
            "position": v3(-0.36, seat_y, -0.15)}
        self.sockets["seat.passenger"] = {"parent": "interior",
            "position": v3(0.36, seat_y, -0.15)}
        configuration = {
            "dimensions": {
                "length": p["length"],
                "width": p["width"],
                "height": p["height"],
                "wheelbase": p["wheelbase"],
                "trackWidth": p["track"],
                "frontTrack": self.design["frontTrack"],
                "rearTrack": self.design["rearTrack"],
                "frontOverhang": self.frontOverhang,
                "rearOverhang": self.rearOverhang,
                "groundClearance": p["ground_clearance"],
                "rideHeight": p["ground_clearance"],
                "wheelRadius": p["wheel_radius"],
                "frontWheelRadius": self.frontR,
                "rearWheelRadius": self.rearR,
                "tireWidth": self.wheelW,
                "doorCount": self.doors,
                "seatCount": p["seats"],
            },
            "category": p["category"],
            "driveLayout": p["drive"],
            "engine": p["engine"],
            "transmission": p["transmission"],
            "variant": p["variant"],
            "wheelDesign": p["wheel_design"],
            "parametric": dict({"version": 2}, **self.design),
            "sockets": self.sockets,
        }
        doc = {
            "format": "vulkan-vehicle",
            "version": 1,
            "metadata": {
                "name": p["name"],
                "description": p["description"],
                "engineVersion": "0.1.0",
                "createdUtc": "2026-12-29T00:00:00Z",
            },
            "id": p["id"],
            "category": p["category"],
            "variant": p["variant"],
            "baseTemplate": p.get("base_template", p["id"]),
            "bounds": bound_box(p["length"], p["width"], p["height"]),
            "paintMaterial": "paint.body",
            "configuration": configuration,
            "materials": self.materials,
            "components": self.components,
        }
        return doc


def vehicle_params():
    return [
        dict(
            id="vehicle.hatchback.standard", name="Metro Hatch",
            variant="Standard", category="Hatchback", body_style="hatchback",
            body_category="hatchback", doors=5, seats=5,
            description="Compact five-door hatchback with short rear overhang, "
                        "tall tapering hatch and city-friendly wheelbase.",
            length=4.10, width=1.78, height=1.48, wheelbase=2.58,
            front_overhang=0.86, rear_overhang=0.66,
            track=1.53, front_track=1.54, rear_track=1.52,
            wheel_radius=0.32, wheel_width=0.205, ground_clearance=0.16,
            drive="FWD", engine="inline-4", transmission="automatic",
            wheel_design="multi",
            paint_hsv=(12.0, 0.68, 0.46), caliper_hsv=(0.0, 0.25, 0.45),
            leather_hsv=(20.0, 0.30, 0.16), trim_wood=False,
            cabin_front=0.55, cabin_rear=-1.45,
            hood_length=1.22, front_slope=34.0, rear_slope=48.0,
            roof_curvature=0.05, fender_shape=0.45,
            rear_body_architecture=0.55,
            engine_cover_material="plastic.dark",
        ),
        dict(
            id="vehicle.sedan.standard", name="Atlas Sedan", variant="Standard",
            category="Sedan", body_style="sedan", body_category="sedan",
            doors=4, seats=5,
            description="Complete four-door passenger sedan with distinct hood, "
                        "cabin and trunk proportions, transverse four-cylinder "
                        "engine and full interior and exterior assemblies.",
            length=4.62, width=1.82, height=1.46, wheelbase=2.75,
            front_overhang=0.935, rear_overhang=0.935,
            track=1.56, front_track=1.56, rear_track=1.56,
            wheel_radius=0.34, wheel_width=0.235, ground_clearance=0.18,
            drive="FWD", engine="inline-4", transmission="automatic",
            wheel_design="multi",
            paint_hsv=(220.0, 0.55, 0.32), caliper_hsv=(0.0, 0.25, 0.45),
            leather_hsv=(20.0, 0.35, 0.16), trim_wood=False,
            cabin_front=0.70, cabin_rear=-1.30,
            engine_cover_material="plastic.dark",
        ),
        dict(
            id="vehicle.sedan.sport", name="Atlas Sedan Sport",
            variant="Sport", category="Sedan", body_style="sedan",
            body_category="sedan", doors=4, seats=5,
            description="Sport variant: lower/stiffer suspension, larger "
                        "multi-spoke wheels, performance brakes, red paint and "
                        "sport interior trim.",
            length=4.62, width=1.82, height=1.44, wheelbase=2.75,
            front_overhang=0.935, rear_overhang=0.935,
            track=1.58, front_track=1.58, rear_track=1.58,
            wheel_radius=0.36, wheel_width=0.245, ground_clearance=0.16,
            drive="FWD", engine="inline-4 turbo", transmission="automatic",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(2.0, 0.78, 0.42), caliper_hsv=(0.0, 0.82, 0.42),
            leather_hsv=(0.0, 0.20, 0.12), trim_wood=False,
            hood_length=1.32, front_slope=39.0, rear_slope=36.0,
            roof_curvature=0.038, fender_shape=0.60,
            rear_body_architecture=0.50,
            cabin_front=0.70, cabin_rear=-1.30,
            engine_cover_material="trim.gloss",
            base_template="vehicle.sedan.standard",
        ),
        dict(
            id="vehicle.sedan.luxury", name="Atlas Sedan Luxury",
            variant="Luxury", category="Sedan", body_style="sedan",
            body_category="sedan", doors=4, seats=5,
            description="Executive luxury sedan with long rear deck, deep green "
                        "metallic paint, chrome trim, wood inlay and tan leather.",
            length=4.66, width=1.82, height=1.47, wheelbase=2.78,
            front_overhang=0.93, rear_overhang=0.95,
            track=1.56, front_track=1.56, rear_track=1.56,
            wheel_radius=0.35, wheel_width=0.235, ground_clearance=0.18,
            drive="FWD", engine="inline-4", transmission="automatic",
            wheel_design="multi", trim_wood=True,
            paint_hsv=(150.0, 0.55, 0.22), caliper_hsv=(0.0, 0.02, 0.75),
            leather_hsv=(32.0, 0.48, 0.46), interior_dark=False,
            cabin_front=0.70, cabin_rear=-1.34,
            hood_length=1.34, front_slope=39.0, rear_slope=32.0,
            roof_curvature=0.04, fender_shape=0.50,
            rear_body_architecture=0.68,
            engine_cover_material="trim.chrome",
            base_template="vehicle.sedan.standard",
        ),
        dict(
            id="vehicle.sportscoupe.standard", name="Veloce Sports Coupé",
            variant="Standard", category="Sports Coupé",
            body_style="coupe", body_category="sportscoupe", doors=2,
            seats=4,
            description="Low, wide two-door sports coupé with long sculpted hood, "
                        "compact two-seat cabin and fastback rear quarters.",
            length=4.40, width=1.88, height=1.28, wheelbase=2.58,
            front_overhang=0.95, rear_overhang=0.87,
            track=1.63, front_track=1.62, rear_track=1.64,
            wheel_radius=0.355, wheel_width=0.265, ground_clearance=0.13,
            drive="RWD", engine="V6", transmission="dual-clutch",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(42.0, 0.85, 0.55), caliper_hsv=(0.0, 0.82, 0.42),
            leather_hsv=(0.0, 0.20, 0.10), trim_wood=False,
            cabin_front=0.45, cabin_rear=-1.15,
            hood_length=1.42, front_slope=32.0, rear_slope=29.0,
            roof_curvature=0.035, fender_shape=0.78,
            rear_body_architecture=0.45,
            engine_cover_material="trim.gloss",
        ),
        dict(
            id="vehicle.sportscoupe.performance",
            name="Veloce Sports Coupé Performance", variant="Performance",
            category="Sports Coupé", body_style="coupe",
            body_category="sportscoupe", doors=2, seats=4,
            description="Performance coupé with wider rear tyres, larger brakes, "
                        "graphite paint, dark wheels and race-striped trim.",
            length=4.40, width=1.90, height=1.27, wheelbase=2.58,
            front_overhang=0.95, rear_overhang=0.87,
            track=1.65, front_track=1.64, rear_track=1.66,
            wheel_radius=0.355, wheel_width=0.275, ground_clearance=0.12,
            front_wheel_radius=0.355, rear_wheel_radius=0.365,
            drive="RWD", engine="V6 twin-turbo", transmission="dual-clutch",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(215.0, 0.18, 0.26), caliper_hsv=(42.0, 0.85, 0.52),
            leather_hsv=(0.0, 0.25, 0.08), trim_wood=False,
            cabin_front=0.45, cabin_rear=-1.15,
            hood_length=1.44, front_slope=32.0, rear_slope=30.0,
            roof_curvature=0.032, fender_shape=0.84,
            rear_body_architecture=0.42,
            engine_cover_material="trim.chrome",
            base_template="vehicle.sportscoupe.standard",
        ),
        dict(
            id="vehicle.stationwagon.standard", name="Atlas Touring Wagon",
            variant="Standard", category="Station Wagon",
            body_style="wagon", body_category="stationwagon", doors=5,
            seats=5,
            description="Extended-roof station wagon with long cargo glazing, "
                        "steep integrated tailgate and three-window side band.",
            length=4.80, width=1.84, height=1.50, wheelbase=2.85,
            front_overhang=0.97, rear_overhang=0.98,
            track=1.58, front_track=1.58, rear_track=1.58,
            wheel_radius=0.345, wheel_width=0.235, ground_clearance=0.17,
            drive="FWD", engine="inline-4", transmission="automatic",
            wheel_design="multi",
            paint_hsv=(202.0, 0.52, 0.34), caliper_hsv=(0.0, 0.25, 0.45),
            leather_hsv=(24.0, 0.34, 0.18), trim_wood=True,
            cabin_front=0.62, cabin_rear=-1.75,
            hood_length=1.30, front_slope=33.0, rear_slope=64.0,
            roof_curvature=0.04, fender_shape=0.50,
            rear_body_architecture=0.60,
            engine_cover_material="plastic.dark",
        ),
        dict(
            id="vehicle.suv.standard", name="Trailhead SUV", variant="Standard",
            category="SUV", body_style="suv", body_category="suv", doors=5,
            seats=5,
            description="Five-door SUV with elevated cabin, tall upright "
                        "greenhouse, substantial sculpted arches, all-wheel drive "
                        "and four-wheel drivetrain.",
            length=4.68, width=1.92, height=1.72, wheelbase=2.82,
            front_overhang=0.93, rear_overhang=0.93,
            track=1.66, front_track=1.66, rear_track=1.66,
            wheel_radius=0.38, wheel_width=0.255, ground_clearance=0.24,
            drive="AWD", engine="inline-4 turbo", transmission="automatic",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(145.0, 0.42, 0.24), caliper_hsv=(0.0, 0.25, 0.45),
            leather_hsv=(28.0, 0.30, 0.22), trim_wood=False,
            cabin_front=0.62, cabin_rear=-1.75,
            hood_length=1.30, front_slope=36.0, rear_slope=72.0,
            roof_curvature=0.05, fender_shape=0.55,
            rear_body_architecture=0.60,
            engine_cover_material="plastic.dark",
        ),
        dict(
            id="vehicle.suv.offroad", name="Trailhead SUV Off-road",
            variant="Off-road", category="SUV", body_style="suv",
            body_category="suv", doors=5, seats=5,
            description="Off-road SUV with raised suspension, larger all-terrain "
                        "tyres, skid plates, olive paint and durable interior.",
            length=4.68, width=1.94, height=1.78, wheelbase=2.82,
            front_overhang=0.93, rear_overhang=0.93,
            track=1.68, front_track=1.68, rear_track=1.68,
            wheel_radius=0.40, wheel_width=0.27, ground_clearance=0.27,
            drive="AWD", engine="inline-4 turbo", transmission="automatic",
            wheel_design="multi", performance_brakes=False,
            paint_hsv=(78.0, 0.42, 0.28), caliper_hsv=(0.0, 0.20, 0.32),
            leather_hsv=(30.0, 0.35, 0.25), trim_wood=False,
            cabin_front=0.62, cabin_rear=-1.75,
            hood_length=1.30, front_slope=35.0, rear_slope=73.0,
            roof_curvature=0.05, fender_shape=0.62,
            rear_body_architecture=0.58,
            engine_cover_material="plastic.dark",
            base_template="vehicle.suv.standard",
        ),
        dict(
            id="vehicle.pickup.standard", name="Ridgecrest Pickup",
            variant="Crew Cab", category="Pickup", body_style="pickup",
            body_category="pickup", doors=5, seats=5,
            description="Four-door crew-cab pickup with distinct cab and open "
                        "cargo bed, sculpted bed walls, tailgate and chassis "
                        "integration.",
            length=5.35, width=1.98, height=1.84, wheelbase=3.30,
            front_overhang=0.96, rear_overhang=1.09,
            track=1.68, front_track=1.68, rear_track=1.68,
            wheel_radius=0.40, wheel_width=0.275, ground_clearance=0.27,
            drive="AWD", engine="V6", transmission="automatic",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(210.0, 0.48, 0.30), caliper_hsv=(0.0, 0.25, 0.45),
            leather_hsv=(26.0, 0.32, 0.20), trim_wood=False,
            cabin_front=0.70, cabin_rear=-0.42,
            hood_length=1.42, front_slope=40.0, rear_slope=76.0,
            roof_curvature=0.035, fender_shape=0.65,
            rear_body_architecture=0.50,
            engine_cover_material="plastic.dark",
        ),
        dict(
            id="vehicle.supercar.standard", name="Apex Supercar",
            variant="Standard", category="Supercar", body_style="supercar",
            body_category="supercar", doors=2, seats=2,
            description="Very low mid-engine supercar with sculpted high-haunch "
                        "fenders, low teardrop cabin, long rear deck and "
                        "aerodynamic wedge front fascia.",
            length=4.55, width=1.98, height=1.16, wheelbase=2.66,
            front_overhang=0.97, rear_overhang=0.92,
            track=1.72, front_track=1.70, rear_track=1.74,
            wheel_radius=0.36, wheel_width=0.295, ground_clearance=0.11,
            drive="RWD", engine="V8", transmission="dual-clutch",
            wheel_design="multi", performance_brakes=True,
            paint_hsv=(0.0, 0.85, 0.58), caliper_hsv=(45.0, 0.85, 0.55),
            leather_hsv=(0.0, 0.20, 0.09), trim_wood=False,
            cabin_front=0.35, cabin_rear=-0.80,
            hood_length=1.32, front_slope=24.0, rear_slope=18.0,
            roof_curvature=0.035, fender_shape=0.92,
            rear_body_architecture=0.50,
            engine_cover_material="trim.chrome",
        ),
    ]



# ---------------------------------------------------------------- parts library
def part_materials_local(caliper_hsv=(0.0, 0.5, 0.3), leather_hsv=(20.0, 0.35, 0.16)):
    full = palette((220.0, 0.55, 0.32), caliper_hsv, leather_hsv)
    names = ["rubber.tyre", "metal.alloy", "metal.steel", "metal.chrome",
             "metal.cast", "brake.disc", "brake.caliper", "brake.pad",
             "rubber.hose", "trim.dark", "trim.gloss", "plastic.dark",
             "metal.dark"]
    out = {name: dict(full[name]) for name in names}
    out["leather"] = dict(full["int.leather"])
    out["fabric"] = dict(full["int.fabric"])
    return out

def part_wheel_components(radius, width, spoke_count, caliper_part=False,
                          caliper_hsv=(0.0, 0.5, 0.3), spoke_width=None):
    comps = []
    rimR = radius * 0.665
    minor = max(0.045, (radius - rimR) * 0.5 + 0.008)
    major = (radius + rimR) * 0.5
    wide = max(1.0, (width * 0.5) / minor * 0.92)
    tyre_nodes = [transform(torus(major, minor, pos=(0, 0, 0),
                                  rot=(0, 0, 90)), scale=(wide, 1.0, 1.0))]
    for side_sign in (-1, 1):
        tyre_nodes.append(transform(
            torus(major * 0.92, 0.007, pos=(side_sign * 0.012, 0, 0),
                  rot=(0, 0, 90)), scale=(wide * 0.94, 1.0, 1.0)))
        tyre_nodes.append(rb(width * 0.06, 0.012, 0.012,
                             pos=(side_sign * width * 0.43, rimR + 0.006, 0.0),
                             r=0.005))
    block_count = 20
    r_tread = radius - 0.011
    for i in range(block_count):
        ang = 2.0 * math.pi * i / block_count
        y = r_tread * math.cos(ang)
        z = r_tread * math.sin(ang)
        deg = math.degrees(ang)
        half_tangent = max(0.020, math.pi * radius / block_count * 0.42)
        tyre_nodes.append(rb(width * 0.34, 0.012, half_tangent,
                             pos=(0, y, z), rot=(0, deg, 0), r=0.006))
        shoulder_side = 1 if i % 4 < 2 else -1
        tyre_nodes.append(rb(width * 0.11, 0.010, half_tangent * 0.85,
                             pos=(shoulder_side * width * 0.29, y, z),
                             rot=(0, deg, 0), r=0.005))
        if i % 2 == 0:
            tyre_nodes.append(rb(width * 0.11, 0.010, half_tangent * 0.85,
                                 pos=(-shoulder_side * width * 0.29, y, z),
                                 rot=(0, deg, 0), r=0.005))
    comps.append({"id": "tyre", "name": "Tyre", "category": "Wheels",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.03, "material": "rubber.tyre",
                  "geometry": union(*tyre_nodes),
                  "tags": ["wheel-spin"], "pivot": v3(0, 0, 0),
                  "pivotAxis": v3(1, 0, 0)})
    barrel = sub(
        cyl(rimR, width * 0.82, rot=(0, 0, 90)),
        cyl(rimR - 0.024, width * 0.90, rot=(0, 0, 90)))
    rim_parts = [barrel]
    for side_sign in (-1, 1):
        rim_parts.append(transform(
            torus(rimR - 0.004, 0.010, pos=(side_sign * width * 0.39, 0, 0),
                  rot=(0, 0, 90)), scale=(1.0, 1.0, 1.0)))
    spoke_inner = 0.045
    spoke_outer = rimR - 0.006
    spoke_len = (spoke_outer - spoke_inner) * 0.5
    spoke_center_r = (spoke_outer + spoke_inner) * 0.5
    for i in range(spoke_count):
        ang = 2.0 * math.pi * i / spoke_count
        y = spoke_center_r * math.cos(ang)
        z = spoke_center_r * math.sin(ang)
        deg = math.degrees(ang)
        rim_parts.append(prim(
            "roundedBox", (0, y, z), (0, deg, 0),
            half=[round(width * 0.30, 5), round(spoke_len, 5),
                  spoke_width if spoke_width is not None else 0.022],
            cornerRadius=0.008))
    comps.append({"id": "rim", "name": "Alloy Rim", "category": "Wheels",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.022, "material": "metal.alloy",
                  "geometry": union(*rim_parts), "tags": ["wheel-spin"],
                  "pivot": v3(0, 0, 0), "pivotAxis": v3(1, 0, 0)})
    comps.append({"id": "hub", "name": "Wheel Hub", "category": "Wheels",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.025, "material": "metal.steel",
                  "geometry": union(
                      cyl(0.065, width * 0.68, rot=(0, 0, 90)),
                      cyl(0.086, 0.026, rot=(0, 0, 90))),
                  "tags": ["wheel-spin"], "pivot": v3(0, 0, 0),
                  "pivotAxis": v3(1, 0, 0)})
    comps.append({"id": "center-cap", "name": "Centre Cap", "category": "Wheels",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.022, "material": "metal.chrome",
                  "geometry": union(
                      cyl(0.036, width * 0.86, rot=(0, 0, 90)),
                      sphere(0.020, pos=(width * 0.43, 0, 0)),
                      sphere(0.020, pos=(-width * 0.43, 0, 0))),
                  "tags": ["wheel-spin"], "pivot": v3(0, 0, 0),
                  "pivotAxis": v3(1, 0, 0)})
    lugs = []
    for i in range(5):
        ang = 2.0 * math.pi * i / 5.0
        lugs.append(cyl(0.011, width * 0.90,
                        pos=(0, 0.046 * math.cos(ang), 0.046 * math.sin(ang)),
                        rot=(0, 0, 90)))
    comps.append({"id": "lug-bolts", "name": "Lug Bolts", "category": "Wheels",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.022, "material": "metal.chrome",
                  "geometry": union(*lugs), "tags": ["wheel-spin"],
                  "pivot": v3(0, 0, 0), "pivotAxis": v3(1, 0, 0)})
    return comps


def part_brake_components(radius, width, performance):
    comps = []
    disc_r = 0.185 if performance else 0.168
    disc_thick = 0.028 if performance else 0.022
    holes = []
    hole_count = 8 if performance else 6
    for i in range(hole_count):
        ang = 2.0 * math.pi * i / hole_count
        holes.append(cyl(0.011, disc_thick + 0.02,
                         pos=(0, 0.118 * math.cos(ang), 0.118 * math.sin(ang)),
                         rot=(0, 0, 90)))
    disc_geom = sub(
        union(
            cyl(disc_r, disc_thick, rot=(0, 0, 90)),
            torus(disc_r * 0.76, 0.012, rot=(0, 0, 90)),
            cyl(disc_r * 0.48, 0.05, rot=(0, 0, 90)),
            cyl(disc_r * 0.36, 0.068, rot=(0, 0, 90)),
            cyl(0.070, 0.078, rot=(0, 0, 90))),
        *holes)
    comps.append({"id": "disc", "name": "Brake Disc", "category": "Braking",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.024, "material": "brake.disc",
                  "geometry": disc_geom, "tags": ["wheel-spin"],
                  "pivot": v3(0, 0, 0), "pivotAxis": v3(1, 0, 0)})
    caliper_pos = (0.0, disc_r * 0.72, -disc_r * 0.72)
    comps.append({"id": "caliper", "name": "Brake Caliper",
                  "category": "Braking", "position": v3(*caliper_pos),
                  "rotationDeg": v3(0, 0, 0), "tile": 0.024,
                  "material": "brake.caliper",
                  "geometry": smooth(
                      rb(0.055, 0.055, 0.085, r=0.025),
                      rb(0.040, 0.085, 0.040, pos=(0, 0.035, 0.03), r=0.02),
                      rb(0.026, 0.032, 0.032, pos=(0.068, 0.0, 0.015), r=0.012),
                      rb(0.026, 0.032, 0.032, pos=(-0.068, 0.0, 0.015), r=0.012),
                      k=0.02), "tags": ["stationary"]})
    comps.append({"id": "pads", "name": "Brake Pads", "category": "Braking",
                  "position": v3(*caliper_pos), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.024, "material": "brake.pad",
                  "geometry": union(
                      rb(0.020, 0.048, 0.072, pos=(0.055, 0, 0), r=0.012),
                      rb(0.020, 0.048, 0.072, pos=(-0.055, 0, 0), r=0.012)),
                  "tags": ["stationary"]})
    bracket_pos = (0.0, disc_r * 0.72 + 0.055, -disc_r * 0.72 - 0.055)
    comps.append({"id": "bracket", "name": "Caliper Bracket",
                  "category": "Braking", "position": v3(*bracket_pos),
                  "rotationDeg": v3(0, 0, 0), "tile": 0.03,
                  "material": "metal.cast",
                  "geometry": rb(0.045, 0.045, 0.036, r=0.015),
                  "tags": ["stationary"]})
    line_start = (caliper_pos[0] - 0.05, caliper_pos[1] + 0.05,
                  caliper_pos[2] - 0.04)
    comps.append({"id": "line", "name": "Brake Line", "category": "Braking",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.025, "material": "rubber.hose",
                  "geometry": capsule_between(line_start,
                                              (-0.18, 0.30, -0.16), 0.007),
                  "tags": ["stationary"]})
    return comps


def part_seat_components(style):
    comps = []
    leather = "leather" if style != "fabric" else "fabric"
    comps.append({"id": "cushion", "name": "Seat Cushion", "category": "Interior",
                  "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.045, "material": leather,
                  "geometry": smooth(
                      rb(0.25, 0.075, 0.27, r=0.055),
                      rb(0.20, 0.04, 0.23, pos=(0, 0.06, 0), r=0.045),
                      *[rb(0.045, 0.07, 0.24, pos=(sx * 0.23, 0.06, 0),
                            r=0.035) for sx in (-1, 1)], k=0.03)})
    comps.append({"id": "backrest", "name": "Seat Backrest", "category": "Interior",
                  "position": v3(0, 0.34, -0.28), "rotationDeg": v3(-12, 0, 0),
                  "tile": 0.045, "material": leather,
                  "geometry": smooth(
                      rb(0.23, 0.31, 0.075, r=0.055),
                      *[rb(0.050 if style == "sport" else 0.042, 0.27, 0.065,
                            pos=(sx * 0.21, 0.02, 0.03), r=0.035)
                        for sx in (-1, 1)], k=0.03)})
    comps.append({"id": "headrest", "name": "Seat Headrest", "category": "Interior",
                  "position": v3(0, 0.74, -0.33), "rotationDeg": v3(-12, 0, 0),
                  "tile": 0.04, "material": leather,
                  "geometry": union(
                      smooth(rb(0.12, 0.075, 0.065, r=0.035),
                             rb(0.08, 0.045, 0.055, pos=(0, 0, 0.015), r=0.03),
                             k=0.02),
                      cyl(0.012, 0.08, pos=(-0.04, -0.10, 0)),
                      cyl(0.012, 0.08, pos=(0.04, -0.10, 0)))})
    comps.append({"id": "frame", "name": "Seat Frame and Rails", "category": "Interior",
                  "position": v3(0, -0.105, 0), "rotationDeg": v3(0, 0, 0),
                  "tile": 0.04, "material": "metal.steel",
                  "geometry": union(
                      rb(0.22, 0.035, 0.24, r=0.02),
                      rb(0.025, 0.018, 0.36, pos=(-0.18, -0.035, 0), r=0.01),
                      rb(0.025, 0.018, 0.36, pos=(0.18, -0.035, 0), r=0.01))})
    comps.append({"id": "adjuster", "name": "Seat Adjustment Controls",
                  "category": "Interior", "position": v3(0.26, -0.02, 0.08),
                  "rotationDeg": v3(0, 0, 0), "tile": 0.025,
                  "material": "trim.dark",
                  "geometry": union(rb(0.035, 0.018, 0.06, r=0.01),
                                    cyl(0.020, 0.025, rot=(0, 0, 90)))})
    return comps


def part_grille_components(style, slat_height=0.010, slat_depth=0.012):
    slats = [prim("roundedBox", (0, -0.06 + i * 0.03, 0.02), (0, 0, 0),
                  half=[0.375, slat_height, slat_depth], cornerRadius=0.004)
             for i in range(5)]
    geom = union(
        rb(0.40, 0.012, 0.026, pos=(0, 0.085, 0), r=0.008),
        rb(0.40, 0.012, 0.026, pos=(0, -0.085, 0), r=0.008),
        rb(0.014, 0.085, 0.026, pos=(-0.39, 0, 0), r=0.008),
        rb(0.014, 0.085, 0.026, pos=(0.39, 0, 0), r=0.008),
        *slats)
    return [{
        "id": "front", "name": "Sport Front Grille", "category": "Exterior",
        "position": v3(0, 0, 0), "rotationDeg": v3(0, 0, 0), "tile": 0.03,
        "material": "trim.gloss", "geometry": geom,
    }]


def part_document(pid, name, desc, category, subcategory, slots, categories,
                  requires, materials, components, variants=None, parameters=None):
    doc = {
        "format": "vulkan-vehicle-part",
        "version": 1,
        "metadata": {
            "name": name,
            "description": desc,
            "engineVersion": "0.1.0",
            "createdUtc": "2026-12-29T00:00:00Z",
        },
        "id": pid,
        "name": name,
        "description": desc,
        "category": category,
        "subcategory": subcategory,
        "version": "1.0.0",
        "slots": slots,
        "vehicleCategories": categories,
        "constraints": {"requires": requires},
        "parameters": parameters or {},
        "variants": variants or {},
        "materials": materials,
        "components": components,
    }
    return doc


def build_parts():
    parts = []
    # Wheel definitions.
    wheel_mats = part_materials_local()
    wheel_defs = [
        ("wheel.alloy16", "16-inch Touring Wheel & Tyre", 0.34, 0.225, 5,
         ["Sedan", "Sports Coupé"], {"wheelRadiusMin": 0.33, "wheelRadiusMax": 0.36}),
        ("wheel.sport18", "18-inch Sport Wheel & Tyre", 0.36, 0.245, 7,
         ["Sedan", "Sports Coupé"], {"wheelRadiusMin": 0.34, "wheelRadiusMax": 0.37}),
        ("wheel.offroad17", "17-inch Off-road Wheel & All-Terrain Tyre", 0.40, 0.27, 5,
         ["SUV"], {"wheelRadiusMin": 0.37, "wheelRadiusMax": 0.42}),
        ("wheel.performance19", "19-inch Performance Wheel & Tyre", 0.365, 0.275, 7,
         ["Sports Coupé", "Sedan"], {"wheelRadiusMin": 0.34, "wheelRadiusMax": 0.38}),
    ]
    for pid, name, radius, width, spokes, cats, req in wheel_defs:
        parts.append(part_document(
            pid, name, f"Reusable wheel assembly: rounded tyre with tread blocks, "
                       f"{7 if spokes == 7 else 5}-spoke alloy rim, hub, centre cap and "
                       f"lug bolts. Replaces the wheel components in one matching socket.",
            "Wheels", "Wheel and Tyre Assemblies", ["wheel.*"], cats, req,
            wheel_mats,
            part_wheel_components(radius, width, spokes, spoke_width="$spokeWidth"),
            variants={"motorsport": {"spokeWidth": 0.026},
                      "forged": {"spokeWidth": 0.018}},
            parameters={"spokeWidth": 0.022}))
    brake_mats = part_materials_local(caliper_hsv=(0.0, 0.45, 0.35))
    brake_perf_mats = part_materials_local(caliper_hsv=(0.0, 0.82, 0.42))
    parts.append(part_document(
        "brake.standard", "Standard Brake Assembly",
        "Single-piston front/rear brake assembly with drilled steel disc, caliper, "
        "pads, mounting bracket and brake line.",
        "Braking", "Disc and Caliper", ["brake.*"], ["Sedan", "Sports Coupé", "SUV"],
        {"wheelRadiusMin": 0.30}, brake_mats,
        part_brake_components(0.34, 0.235, False)))
    parts.append(part_document(
        "brake.performance", "Performance Brake Assembly",
        "Larger ventilated/drilled disc with rigid caliper, performance pads, "
        "bracket and braided line for high-performance configurations.",
        "Braking", "Disc and Caliper", ["brake.*"], ["Sedan", "Sports Coupé", "SUV"],
        {"wheelRadiusMin": 0.33}, brake_perf_mats,
        part_brake_components(0.36, 0.25, True)))
    # Interior seat variants.
    for style, pid, name, mat_entry, cats in (
            ("sport", "seat.sport", "Sport Bucket Seat",
             "leather", ["Sedan", "Sports Coupé", "SUV"]),
            ("luxury", "seat.luxury", "Luxury Comfort Seat",
             "fabric", ["Sedan", "SUV"]),
            ("fabric", "seat.fabric", "Fabric Touring Seat",
             None, ["Sedan", "Sports Coupé", "SUV"])):
        mats = part_materials_local()
        if style == "luxury":
            mats["leather"] = material_entry(90, (32.0, 0.48, 0.46), roughness=0.4)
            mats["fabric"] = material_entry(56, (24.0, 0.3, 0.32), roughness=0.88)
        elif style == "sport":
            mats["leather"] = material_entry(90, (0.0, 0.2, 0.09), roughness=0.38)
        else:
            mats["leather"] = material_entry(56, (25.0, 0.35, 0.2), roughness=0.88)
        parts.append(part_document(
            pid, name, "Complete seat assembly with contoured cushion, backrest, "
                        "headrest, frame/rails and adjustment controls. Installs into "
                        "matching seat sockets.",
            "Interior", "Seats", ["seat.driver", "seat.passenger"], cats, {"seatCountMin": 2},
            mats, part_seat_components(style)))
    # Exterior grille.
    grille_mats = part_materials_local()
    parts.append(part_document(
        "grille.sport", "Sport Front Grille",
        "Reusable front grille insert with surround frame and horizontal slats; "
        "installs into the front grille socket.",
        "Exterior", "Grilles and Trim", ["grille.front"], ["Sedan", "Sports Coupé"],
        {}, grille_mats,
        part_grille_components("sport", slat_height="$slatHeight",
                               slat_depth="$slatDepth"),
        variants={"heavy": {"slatHeight": 0.016, "slatDepth": 0.018},
                  "fine": {"slatHeight": 0.007, "slatDepth": 0.009}},
        parameters={"slatHeight": 0.010, "slatDepth": 0.012}))
    return parts


def build_scene():
    scene = {
        "format": "vulkan-scene",
        "compatibilityFormat": "vulkan-engine-scene",
        "version": 1,
        "metadata": {
            "name": "Vehicle Lab",
            "description": "Independent Automotive Design & Engineering Studio: neutral "
                           "cyclorama, soft key/fill/rim studio lighting, seamless display "
                           "pad and the complete markup-free vehicle assembly library "
                           "(hatchback, executive sedan, sports coupé, station wagon, SUV, pickup and supercar).",
            "engineVersion": "0.1.0",
            "createdUtc": "2026-12-29T00:00:00Z",
        },
        "sceneType": "vehicle-lab",
        "sceneName": "Vehicle Lab",
        "worldSize": 64,
        "chunkSize": 8,
        "seed": "0",
        "presentation": {
            "displayName": "Vehicle Lab",
            "category": "Test & Tools",
            "testShapePicker": False,
            "musicReactive": False,
            "editable": True,
            "globalForest": False,
            "sceneForest": False,
        },
        "camera": {
            "valid": True,
            "position": [4.3, 1.9, 6.0],
            "yawDeg": 35.6,
            "pitchDeg": -12.2,
            "rollDeg": 0.0,
            "farPlane": 110.0,
        },
        "lights": [
            {
                "type": "directional",
                "name": "Studio Key",
                "enabled": True,
                "castShadows": True,
                "color": [1.0, 0.965, 0.915],
                "intensity": 1.25,
                "direction": [-0.48, -0.72, -0.50],
            },
            {
                "type": "directional",
                "name": "Studio Fill",
                "enabled": True,
                "castShadows": False,
                "color": [0.80, 0.87, 1.0],
                "intensity": 0.38,
                "direction": [0.66, -0.32, 0.68],
            },
            {
                "type": "directional",
                "name": "Studio Rim",
                "enabled": True,
                "castShadows": False,
                "color": [0.88, 0.93, 1.0],
                "intensity": 0.70,
                "direction": [0.12, -0.26, 0.96],
            },
            {
                "type": "directional",
                "name": "Studio Top Softbox",
                "enabled": True,
                "castShadows": False,
                "color": [0.96, 0.97, 1.0],
                "intensity": 0.28,
                "direction": [0.0, -1.0, 0.08],
            },
        ],
        "initialEnvironment": {
            "weather": {"season": "Summer", "preset": "Clear",
                        "timeOfDay": "Afternoon", "enabled": True},
            "snow": {"enabled": False, "amount": 0.0},
            "sky": {"horizonColor": [0.60, 0.62, 0.66],
                    "zenithColor": [0.30, 0.33, 0.38],
                    "warmth": 0.0, "exponent": 1.0},
            "clouds": {"enabled": False, "lowCoverage": 0.0, "midCoverage": 0.0,
                       "highCoverage": 0.0},
        },
        "sceneConfiguration": {
            "sceneKind": "vehicle-lab",
            "painterScale": 1.0,
            "rootHalfExtent": 16.0,
            "vehicleLibrary": {
                "defaultVehicle": "vehicle.sedan.standard",
            },
            "objects": [
                {
                    # Neutral satin studio floor (shared smooth studio slot 289 with
                    # the pad); lower than the raised display pad top so
                    # coplanar overlapping slabs never produce moire patterns.
                    "id": "studio-ground",
                    "layer": 0,
                    "shape": "roundedBox",
                    "center": [0.0, -0.07, 0.0],
                    "halfExtents": [15.5, 0.03, 15.5],
                    "cornerRadius": 0.4,
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.35,
                    "materialSlot": 289,
                    "label": "vehicle-lab-studio-floor",
                },
                {
                    "id": "studio-ground-inner",
                    # Flush satin display pad (slot 289): top at y=0, 4 cm
                    # raised above the outer floor (y=-0.04).
                    "layer": 0,
                    "shape": "roundedBox",
                    "center": [0.0, -0.03, 0.0],
                    "halfExtents": [5.6, 0.03, 3.3],
                    "cornerRadius": 0.4,
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.22,
                    "simplifier": 0.02,
                    "materialSlot": 289,
                    "label": "vehicle-lab-display-pad",
                },
                {
                    # Seamless cyclorama backdrop wall (slot 288), extending
                    # below the floor into the outer slabs so no seam opens.
                    "id": "studio-cyclorama-wall",
                    "layer": 0,
                    "shape": "box",
                    "center": [0.0, 5.5, -11.9],
                    "halfExtents": [14.8, 6.0, 0.5],
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.5,
                    "materialSlot": 288,
                    "label": "vehicle-lab-cyclorama-wall",
                },
                {
                    # Curved floor-to-wall cove transition (same wall slot).
                    "id": "studio-cyclorama-cove",
                    "layer": 0,
                    "shape": "roundedBox",
                    "center": [0.0, 0.22, -11.35],
                    "halfExtents": [14.7, 0.64, 0.85],
                    "cornerRadius": 0.58,
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.42,
                    "materialSlot": 288,
                    "label": "vehicle-lab-cyclorama-cove",
                },
                {
                    "id": "studio-front-wall",
                    "layer": 0,
                    "shape": "box",
                    "center": [0.0, 5.5, 11.9],
                    "halfExtents": [14.8, 6.0, 0.5],
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.5,
                    "materialSlot": 288,
                    "label": "vehicle-lab-studio-front-wall",
                },
                {
                    "id": "studio-side-wall-left",
                    "layer": 0,
                    "shape": "box",
                    "center": [-14.5, 5.0, -0.5],
                    "halfExtents": [0.45, 5.8, 11.2],
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.6,
                    "materialSlot": 288,
                    "label": "vehicle-lab-studio-side-left",
                },
                {
                    "id": "studio-side-wall-right",
                    "layer": 0,
                    "shape": "box",
                    "center": [14.5, 5.0, -0.5],
                    "halfExtents": [0.45, 5.8, 11.2],
                    "rotationDeg": [0.0, 0.0, 0.0],
                    "tileSize": 0.6,
                    "materialSlot": 288,
                    "label": "vehicle-lab-studio-side-right",
                },
            ],
        },
        "terrainConfiguration": {},
        "proceduralSeeds": {},
        "materials": {},
        "dynamicLayers": [
            {
                "id": 26,
                "name": "Vehicle",
                "renderer": "solid",
                "role": "vehicle",
                "enabled": True,
            },
        ],
        "objects": [],
        "assets": [],
        "requiredFeatures": ["scene-document-v1", "vehicle-lab"],
        "dependencyVersions": {"vehicle-lab": "1.0.0"},
    }
    return scene

def write_json(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def main():
    for target in (BUILTIN, PARTS):
        os.makedirs(target, exist_ok=True)
    builders = []
    for params in vehicle_params():
        builder = VehicleBuilder(params)
        doc = builder.build()
        filename = "-".join(params["id"].split(".")[1:]) + ".vkvehicle"
        write_json(os.path.join(BUILTIN, filename), doc)
        builders.append((params, builder))
        print(f"wrote {params['id']}: {len(builder.components)} components, "
              f"{len(builder.materials)} materials")
    for part in build_parts():
        write_json(os.path.join(PARTS, part["id"] + ".vkpart"), part)
        print(f"wrote part {part['id']}")
    scene = build_scene()
    write_json(os.path.join(SCENES, "vehicle-lab.vkscene"), scene)
    print("wrote vehicle-lab.vkscene")
    return 0


if __name__ == "__main__":
    sys.exit(main())

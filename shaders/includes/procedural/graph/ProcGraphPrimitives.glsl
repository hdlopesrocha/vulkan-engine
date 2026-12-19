#ifndef PROC_GRAPH_PRIMITIVES_GLSL
#define PROC_GRAPH_PRIMITIVES_GLSL

#include "ProcGraphCommon.glsl"

float procGraphPrimitive(uint op, vec3 p, vec4 a, vec4 b, float seed) {
    if (op == PROC_GRAPH_OP_SPHERE) {
        return procSdSphere(p, max(a.x, 0.005));
    }
    if (op == PROC_GRAPH_OP_ROUND_BOX || op == PROC_GRAPH_OP_BRICK ||
        op == PROC_GRAPH_OP_PLANK) {
        return procSdRoundBox(p, max(a.xyz, vec3(0.004)), max(a.w, 0.0));
    }
    if (op == PROC_GRAPH_OP_BOX) {
        return procSdBox(p, max(a.xyz, vec3(0.004)));
    }
    if (op == PROC_GRAPH_OP_ELLIPSOID || op == PROC_GRAPH_OP_LEAF) {
        return procSdEllipsoid(p, max(a.xyz, vec3(0.004)));
    }
    if (op == PROC_GRAPH_OP_CAPSULE) {
        const float h = max(a.y, 0.004);
        return procSdCapsule(p, vec3(0.0, -h, 0.0), vec3(0.0, h, 0.0),
                             max(a.x, 0.004));
    }
    if (op == PROC_GRAPH_OP_CYLINDER) {
        return procSdCylinder(p, max(a.y, 0.004), max(a.x, 0.004));
    }
    if (op == PROC_GRAPH_OP_CONE) {
        return procSdTruncatedCone(p, max(a.y, 0.004), max(a.x, 0.004),
                                   max(a.z, 0.001));
    }
    if (op == PROC_GRAPH_OP_TORUS) {
        return procSdTorus(p, vec2(max(a.x, 0.004), max(a.y, 0.003)));
    }
    if (op == PROC_GRAPH_OP_HEX_PRISM) {
        return procSdHexPrism(p, vec2(max(a.x, 0.004), max(a.y, 0.004)));
    }
    if (op == PROC_GRAPH_OP_PEBBLE) {
        return procSdRoundedPebble(p, max(a.xyz, vec3(0.004)),
                                   clamp(a.w, 0.0, 1.0), max(b.x, 0.0), seed);
    }
    if (op == PROC_GRAPH_OP_CRYSTAL) {
        const int sides = clamp(int(a.z + 0.5), 3, 12);
        return procSdCrystal(p, max(a.x, 0.004), max(a.y, 0.004), sides,
                             a.w, seed);
    }
    if (op == PROC_GRAPH_OP_BLADE) {
        return procSdCurvedBlade(p, vec3(0.0, -0.42, 0.0),
                                 vec3(b.x, 0.0, b.y), max(a.y, 0.05),
                                 max(a.x, 0.004), 0.35);
    }
    if (op == PROC_GRAPH_OP_FRACTURED) {
        return procSdFracturedSolid(p, max(a.xyz, vec3(0.004)),
                                    clamp(a.w, 0.0, 1.0), seed + b.x * 10.0);
    }
    return procSdRoundBox(p, vec3(0.35), 0.03);
}

#endif // PROC_GRAPH_PRIMITIVES_GLSL

#ifndef OCTREE_RAYMARCH_DEBUG_HELPERS_GLSL
#define OCTREE_RAYMARCH_DEBUG_HELPERS_GLSL

// Octree raymarch debug-view colour/heat/cell helpers.
#include "RaymarchPrelude.glsl"

// ── Octree SDF debug view helpers (DEBUG_MODE_OCTREE_SDF_RAYMARCH) ─────────
// Stable per-layer hue: Layer::Id is a stable handle, so a layer keeps its
// colour across table rebuilds. Golden-ratio hue spacing keeps neighbouring
// ids far apart.
vec3 rmLayerDebugColor(int layerId) {
    float hue = fract(float(layerId) * 0.618033988749895) * 360.0;
    return hsvToRgb(vec3(hue, 0.68, 0.95));
}

// Blue -> green -> red heat ramp for the LOD diagnostics.
vec3 rmLodHeat(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 heat = mix(vec3(0.15, 0.25, 1.0), vec3(0.0, 1.0, 0.25),
                    clamp(t * 2.0, 0.0, 1.0));
    return mix(heat, vec3(1.0, 0.15, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
}

// One hue per stored-cell level, cycling every eight levels. Used by the
// "Raymarch Hit LOD" view: adjacent levels are unmistakable (a continuous
// ramp hides them), so the distance LOD gate and RM_WATER_LOD_SCALE show up
// as flat colour bands across the terrain and water.
vec3 rmLevelColor(float level) {
    const vec3 bands[8] = vec3[](
        vec3(0.10, 0.25, 0.95),  // +0 root level: blue
        vec3(0.10, 0.75, 0.95),  // +1 cyan
        vec3(0.10, 0.90, 0.45),  // +2 green
        vec3(0.65, 0.95, 0.10),  // +3 lime
        vec3(1.00, 0.90, 0.10),  // +4 yellow
        vec3(1.00, 0.45, 0.10),  // +5 orange
        vec3(0.95, 0.10, 0.10),  // +6 red
        vec3(0.85, 0.15, 0.85)); // +7 magenta
    const int band = int(mod(level + 0.5, 8.0));
    return bands[clamp(band, 0, 7)];
}

// Cheap integer hash in [0,1) so adjacent leaf cells get different tints.
float rmHash01(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0x00ffffffu) * (1.0 / 16777216.0);
}

// Cell-local coordinates (0..1 per axis) of the leaf cube that produced the
// hit. rmNodeMin/rmNodeSize are the exact cube the CPU stored for this node.
vec3 rmCellLocal(uint node, vec3 p) {
    return clamp((p - rmNodeMin(node)) / max(rmNodeSize(node), 1e-8), 0.0, 1.0);
}

// Distance to the nearest of the 12 leaf-cube edges in cell-local space. Using
// edges (not the 6 faces) is deliberate: a surface that lies exactly on a cell
// face would otherwise cover the whole face with a "grid line". An edge is
// close only where the two nearest face distances are both small, so the
// lattice stays a thin outline along the surface patch's cell rim.
float rmCellEdge(vec3 l) {
    vec3 f = min(l, 1.0 - l); // distances to the six faces
    float a = min(f.x, min(f.y, f.z));
    float c = max(f.x, max(f.y, f.z));
    float b = f.x + f.y + f.z - a - c;
    float edgeDist = sqrt(a * a + b * b);
    return 1.0 - smoothstep(0.0, 0.06, edgeDist);
}

// Refinement depth: 0 at the layer root, 1 for cells 2^16 smaller. Deeper
// leaves are brighter so the refinement gradient is visible.
float rmCellDepth(uint rootNode, uint node) {
    float rootSize = rmNodeSize(rootNode);
    float nodeSize = rmNodeSize(node);
    if (rootSize <= 0.0 || nodeSize <= 0.0) return 0.0;
    return clamp(log2(rootSize / max(nodeSize, 1e-8)) / 16.0, 0.0, 1.0);
}

#endif // RAYMARCHDEBUGHELPERS_GLSL

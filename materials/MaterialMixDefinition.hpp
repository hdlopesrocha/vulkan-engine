#pragma once

#include <cstdint>
#include <string>

// A compact, reusable mix definition referenced by one octree brush index.
// The octree keeps storing a single int per vertex: the brush index selects a
// material (for shading parameters and the brush map) and that material's
// brush-map entry resolves to one of these definitions. No extra per-vertex
// data, no per-vertex weights and no per-vertex noise.
struct MaterialMixDefinition {
    std::string name;
    // Terrain Group Mixer (level 2) used by this definition.
    uint32_t terrainMixer = 0;
    // Material index used for parameters when the mix is disabled or when a
    // consumer that cannot evaluate the mix (e.g. the Blender exporter) needs
    // a representative material.
    uint32_t fallbackMaterial = 0;
    // Reserved flags (debug tinting, vegetation evaluation toggles).
    uint32_t flags = 0;
    uint32_t id = 0;
};

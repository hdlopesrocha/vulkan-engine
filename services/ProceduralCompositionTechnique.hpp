#pragma once

#include <cstdint>

// How the 3D procedural evaluator composes a material's SDF components.
// Mirrored as float ids in componentB.z of ProceduralTextureParamsGpu and by
// the PROC3_TECH_* constants in ProceduralMaterial3D.glsl:
//   Union        — separate solid SDFs (particles, blocks, blades, plates) are
//                  unioned with per-component colours/materials and carved
//                  joints; the raymarcher evaluates them as CSG volumes.
//   Intersection — a structural slab/body is clipped by a cutter/motif field
//                  (octagon/hex tiles, barrel roof tiles, crystal shards).
//   SurfaceShift — one continuous base surface is shifted by a signed height
//                  field (plasters, sand ripples, raw grain, brushed metal);
//                  the raymarcher applies it as a scalar surface displacement.
enum class ProceduralCompositionTechnique : uint32_t {
    Union = 0,
    Intersection = 1,
    SurfaceShift = 2,
    Count,
};

inline constexpr uint32_t kProceduralCompositionTechniqueCount =
    static_cast<uint32_t>(ProceduralCompositionTechnique::Count);

const char* proceduralCompositionTechniqueName(
    ProceduralCompositionTechnique technique);

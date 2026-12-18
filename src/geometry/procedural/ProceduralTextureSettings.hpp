#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include "src/geometry/procedural/ProceduralCompositionTechnique.hpp"
#include "src/core/types/ProceduralSdfSettings.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"

// Complete CPU description of the procedural counterpart of one source
// texture. Every field is consumed by the shared 3D SDF evaluator (packed into
// ProceduralTextureParamsGpu, 256 bytes); src/geometry/materials/catalog.cpp fills sensible
// per-texture defaults from the texture name, family and subtype. The widget
// exposes every field so individual textures can be tuned as deeply as the
// generated pattern allows.
//
// The material is a true 3D composite SDF built from four components (primary,
// secondary, joint/crevice and accent/moss/rust). The percentages below select
// the component coverage; the same evaluator runs at every ray-march step and
// at shading time, while the compute generator bakes a representative 3D slice
// into the existing texture arrays as preview/fallback.
//
// Colours are linear RGB, matching the linearized values stored in the
// engine's RGBA8 UNORM material arrays.
struct ProceduralTextureSettings {
    // Subtype inside the material's family (brick bond, rock kind, sand kind,
    // wood layout, ...); see ProceduralTextureFamily.hpp.
    uint32_t subtype = 0;
    // Deterministic seed for all tileable noise/cell hashes.
    uint32_t seed = 1337u;

    // ── Colour roles ────────────────────────────────────────────────────
    glm::vec3 primaryColor{0.35f, 0.33f, 0.30f};
    glm::vec3 secondaryColor{0.50f, 0.47f, 0.42f};
    // Grout / joint / crevice / crack colour.
    glm::vec3 jointColor{0.12f, 0.11f, 0.10f};
    // Moss, lichen, rust, glaze highlight or pattern accent colour.
    glm::vec3 accentColor{0.20f, 0.32f, 0.12f};
    float colorVariation = 0.55f;  // low-frequency primary<->secondary blend
    float secondaryMix = 0.50f;    // patch/feature coverage of the secondary
    float jointTint = 0.55f;       // how much joint colour bleeds into faces
    float accentAmount = 0.15f;    // coverage of moss/rust/pattern accent

    // ── Pattern structure ───────────────────────────────────────────────
    float patternScale = 6.0f;     // cells/rows per tile
    float patternAspect = 1.5f;    // cell width / height
    float jointWidth = 0.06f;      // junction/seam width in cell units
    float jointDepth = 0.55f;      // junction/seam recess height
    float detailScale = 4.0f;      // medium-detail noise frequency
    float warp = 0.35f;            // domain warp / organic irregularity
    float erosion = 0.35f;         // edge chipping / noise erosion
    float bumpAmplitude = 1.0f;    // overall height contrast

    // ── Micro surface / imperfections ───────────────────────────────────
    float grainScale = 18.0f;      // fine grain / speckle frequency
    float porosity = 0.25f;        // pitting / pores / voids
    float crackAmount = 0.20f;     // fracture/crack network amount
    float mossAmount = 0.10f;      // organic growth/lichen coverage
    float strataScale = 5.0f;      // strata/banding frequency
    float bevel = 0.25f;           // edge rounding / bevel softness
    float edgeWear = 0.20f;        // exposed/brightened edge wear
    float relief = 0.75f;          // main structure height scale

    // ── Shading response ────────────────────────────────────────────────
    float roughness = 0.78f;       // base roughness [0.02..1]
    float shininess = 0.35f;       // specular emphasis (lowers roughness)
    float metallic = 0.0f;         // metallic look: smooths/brightens response
    float wetness = 0.0f;          // darkens and glosses crevices/surfaces
    float aoStrength = 0.75f;      // cavity/junction occlusion depth
    float microDetail = 0.65f;     // fine-detail contribution
    float roughnessVariation = 0.35f; // organic roughness breakup
    float glaze = 0.0f;            // ceramic glaze / polish layer

    // ── Large scale / feature variation ────────────────────────────────
    float macroScale = 1.5f;       // low-frequency colour/height variation
    float fiberScale = 8.0f;       // wood/bark fibre frequency
    float cellJitter = 0.75f;      // voronoi/jittered feature irregularity
    float hueJitter = 0.25f;       // per-cell hue/value variation

    // ── 3D SDF component composition ────────────────────────────────────
    // Target surface-area percentages (normalized by the evaluator). Primary
    // and secondary structural solids split the solid area; joint/crevice
    // owns the recessed gaps between solids; accent grows moss/rust/glaze/
    // crystal patches with a 3D noise threshold (biased into crevices).
    float primaryFraction = 65.0f;   // % primary structural component
    float secondaryFraction = 15.0f; // % secondary colour/structure component
    float jointFraction = 12.0f;     // % joint/crevice/mortar component
    float accentFraction = 8.0f;     // % accent/moss/rust/glaze component
    // Organic mixing strength [0..1]: widens/noises component boundaries so
    // biomes and ground components blend organically instead of switching.
    float organicBlend = 0.65f;
    // True 3D SDF displacement amplitude in metres at the material surface.
    // Scaled by relief * bumpAmplitude in the shared evaluator.
    float sdfRelief = 1.0f;
    // Master switch for the live 3D SDF material path (ray-march geometry +
    // world-space shading). When off the baked texture-array layer is used.
    bool sdfEnabled = true;
    // Per-material SDF composition technique (packed into componentB.z):
    // union of separate SDF components, intersection with a cutter/motif, or
    // a scalar surface shift only.
    ProceduralCompositionTechnique technique =
        ProceduralCompositionTechnique::Union;
};

// Reset `settings` to the authored defaults for source material `baseIndex`
// (0..112). Out-of-range indices get neutral defaults in the Ground family.
void resetProceduralTextureSettings(uint32_t baseIndex,
                                    ProceduralTextureSettings& settings);

// Pack a profile into the 288-byte std430 GPU record for `baseIndex` (family
// comes from the catalogue), and compare all editable fields. `quality`
// supplies the qualityParams block (nullptr = Balanced preset); the appended
// lipParams and precomputed cellParams/cellOffset come from ProceduralSdfBounds.
ProceduralTextureParamsGpu packProceduralTextureParameters(
    uint32_t baseIndex, const ProceduralTextureSettings& settings,
    uint32_t resolution, const ProceduralSdfSettings* quality = nullptr);
bool proceduralTextureSettingsEqual(const ProceduralTextureSettings& a,
                                    const ProceduralTextureSettings& b);

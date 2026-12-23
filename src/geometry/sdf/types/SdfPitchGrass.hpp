#pragma once

// CPU authoring / packing / analytic-marking twin for the dedicated
// football-pitch SDF grass primitive (`SdfPrimitiveType::PitchGrass`).
//
// Shader twin: `shaders/includes/sdf/SdfPitchGrass.glsl` (`sdPitchGrassPatch`,
// `sdfVegPitchGrassColor`, `sdfPitchLineMask`). Parameter packing (48 B
// SdfDefinition unchanged):
//   params0 = (pitchHalfX, pitchHalfZ, maxBladeLength, requestedCellSize)
//   params1.x = maxBladeRadius (= 0.5 * bladeWidthMax)
//   params1.y = packed byte record (LE): bladesPerCell, coverage*255,
//               minLengthFraction*255, minWidthFraction*255
//   params1.z = packed byte record (LE): stripeWidth/0.05,
//               greenVariation/0.5*255, lineWidth/0.002, lineWear*255
//   params1.w = packed byte record (LE): windMaxLean/0.005,
//               windGain/0.0005, lodNear/0.5, lodFar/1.0
// Packed records are stored bit-for-bit as float bits (`bit_cast` on the CPU,
// `floatBitsToUint` in GLSL) so the 48 B definition carries twelve scalars.
//
// Material mapping for PitchGrass (surface mode):
//   baseColor.rgb = light mowing stripe green
//   emission.rgb  = dark mowing stripe green
//   density/absorption/scattering = line paint colour RGB
//   roughness = turf roughness (shading mixes to a smoother paint lobe)
//   turbulence = 0 (keeps the renderer's fire/smoke skip radius unchanged)
#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/sdf/types/SdfDefinition.hpp"
#include "src/geometry/sdf/types/SdfMaterial.hpp"
#include "src/geometry/sdf/types/SdfPitchGrassConfig.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"

namespace geojson {
struct Value;
}

class SdfPitchGrass {
public:
    // Local slab thickness below the turf top (metres); mirrored by the
    // shader's PITCH_GRASS_SLAB_THICKNESS and SdfScene bounds.
    inline static constexpr float kSlabThickness = 0.02f;
    // Centre/penalty spot radius (metres).
    inline static constexpr float kSpotRadius = 0.15f;
    // Hard per-cell blade loop bound shared with the shader.
    inline static constexpr int kMaxBladesPerCell = 64;
    // Maximum per-blade tip curve as a fraction of blade height; root inset
    // in both twins reserves room for kMaxCurve + sin(windMaxLean).
    inline static constexpr float kMaxCurve = 0.22f;

    // Parses sceneConfiguration JSON (uses `pitch` length/width/runOff/topY as
    // fallbacks and `pitchGrass` overrides). Missing block -> disabled config.
    static SdfPitchGrassConfig configFromConfiguration(
        const geojson::Value& sceneConfiguration);

    // Clamps fields to the shader-supported ranges and quantisation envelope.
    static void sanitize(SdfPitchGrassConfig& config);

    static SdfDefinition makeDefinition(const SdfPitchGrassConfig& config);
    static SdfMaterial makeMaterial(const SdfPitchGrassConfig& config);

    // Packs sanitized scalar params (length/width are reconstructed as 2x the
    // stored half extents; colours/seed/roughness are not part of the params).
    static glm::vec4 packParams0(const SdfPitchGrassConfig& config);
    static glm::vec4 packParams1(const SdfPitchGrassConfig& config);

    // Decodes the packed definition params back into quantised config scalar
    // fields (authoring-only fields keep their defaults).
    static SdfPitchGrassConfig decodePacked(const SdfDefinition& definition);

    // One PitchGrass definition + material + instance + tight container at
    // `surfaceY + config.baseLift`; returns an empty scene when disabled.
    static sdf_gpu::SdfScene buildScene(const SdfPitchGrassConfig& config,
                                        float surfaceY);

    // Average blades per square metre at full coverage (actual cell grid after
    // ceil-fitting the requested cell size to the pitch rectangle).
    static float bladeDensityPerSquareMeter(
        const SdfPitchGrassConfig& config);

    // Analytic football marking mask in pitch-local metres (0..1, includes
    // soft edges and deterministic wear); CPU twin of sdfPitchLineMask().
    static float lineMask(float x, float z,
                          const SdfPitchGrassConfig& config);

    // Mowing stripe selector (0 = light stripe, 1 = dark stripe) and colour.
    static float stripeFactor(float x, const SdfPitchGrassConfig& config);
    static glm::vec3 stripeColor(float x,
                                 const SdfPitchGrassConfig& config);

private:
    static float hash1(float n);
};

#pragma once

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// CPU-side configuration, reserved marker helpers and flow math for the
// procedural painted-river surface.
//
// Rivers in Lisbon and Madeira are painted into the opaque terrain octree with
// RiverPaintBrush (material/HSV only; geometry is untouched) and shaded by
// shaders/includes/octree/RiverSurface.glsl. The constants below mirror the
// shader constants and are exercised by tests/river_surface_test.cpp; keep
// both sides in sync when tuning the look.
//
// `sceneConfiguration.riverPaint` in the .vkscene document accepts:
//   enabled (bool), width (metres), flowSpeed (m/s base), waterColor ([r,g,b]),
//   foam, wetness, tile (metres).
struct RiverSurfaceConfig {
    bool enabled = true;
    // Minimum painted corridor width in metres. A wider OSM `width` tag wins.
    float width = kDefaultWidth;
    // Downstream advection speed at slope 1.0, metres/second. Steeper terrain
    // scales this by flowSpeedScale() in both the CPU helper and the shader.
    float flowSpeed = kDefaultFlowSpeed;
    // Deep water body tint (linear RGB) composited over the terrain texture.
    glm::vec3 waterColor{0.045f, 0.095f, 0.115f};
    // Whitewater/foam strength and bank wet darkening/sheen strength.
    float foam = kDefaultFoam;
    float wetness = kDefaultWetness;
    // Opaque octree paint tile / maximum refinement cell size in metres.
    float tile = kDefaultTile;

    // Constants shared with RiverSurface.glsl and RiverPaintBrush.
    static constexpr float kDefaultWidth = 48.0f;
    static constexpr float kDefaultFlowSpeed = 2.4f;
    static constexpr float kDefaultFoam = 1.0f;
    static constexpr float kDefaultWetness = 1.0f;
    static constexpr float kDefaultTile = 8.0f;
    static constexpr float kFallbackWaterBrightness = 0.08f;
    static constexpr float kMinPaintedWidth = 8.0f;
    static constexpr float kMaxPaintedWidth = 160.0f;
    static constexpr float kMinTile = 4.0f;
    static constexpr float kMaxTile = 64.0f;
    static constexpr float kMaxFlowSpeed = 12.0f;
    static constexpr float kMaxFoam = 2.5f;
    static constexpr float kMaxWetness = 2.5f;
    static constexpr float kMinPaintedRiverLength = 500.0f;
    static constexpr float kSampleSpacing = 10.0f;
    static constexpr float kSlopeEdgeThreshold = 1.0e-4f;
    static constexpr float kMaxSlopeSteepness = 4.0f;
    static constexpr float kFlowSpeedMinFactor = 0.65f;
    static constexpr float kFlowSpeedMaxFactor = 1.75f;
    static constexpr float kFlowSlopeSmoothStart = 0.02f;
    static constexpr float kFlowSlopeSmoothEnd = 0.70f;

    // Parses `sceneConfiguration.riverPaint` (null/missing keeps defaults).
    // Values are clamped to the documented ranges; malformed members keep the
    // default.
    static RiverSurfaceConfig fromSceneValue(const geojson::Value *riverPaint);

    // Serializes the full configuration object; parse(toSceneValue()) == *this.
    geojson::Value toSceneValue() const;

    // Reserved HSV marker helpers (mirror of RiverPaintBrush and the shader).
    static glm::vec3 markerHsv();
    static bool isMarkerHsv(const glm::vec3 &hsv);
    static float markerMask(const glm::vec3 &hsv);

    // Downhill flow direction in XZ from the terrain geometric normal. For a
    // heightfield H(x, z) the outward normal is proportional to
    // (-dH/dx, 1, -dH/dz), so its horizontal projection (-dH/dx, -dH/dz)
    // points downhill. Flat/degenerate normals fall back to normalised
    // `fallback`.
    static glm::vec2 downhillDirection(const glm::vec3 &geometricNormal,
                                       const glm::vec2 &fallback = glm::vec2(0.0f, 1.0f));

    // Clamped tan(slope) = |n.xz| / max(|n.y|, 1e-3), bounded to [0, 4].
    static float slopeSteepness(const glm::vec3 &geometricNormal);

    // Multiplier in [0.65, 1.75] from smoothstep(0.02, 0.70, steepness).
    static float flowSpeedScale(float slopeSteepness);

    // Base flow speed scaled by the slope multiplier.
    static float flowSpeedForSlope(float baseFlowSpeed, float slopeSteepness);
};

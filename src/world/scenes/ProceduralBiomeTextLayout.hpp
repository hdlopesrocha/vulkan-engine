#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Shared dimensions and authoring constants for the procedural biome-text
// cinematic scene (`procedural-biome-text`). The loader stamps the multi-glyph
// font SDF at exactly these bounds and the app-side biome animation maps the
// Lab's normalized [0,1] biome bands onto the same world width, so the two
// halves must share one source of truth.
namespace biome_text_layout {

inline constexpr const char* kText = "procedural";
inline constexpr const char* kFont = "assets/fonts/Rajdhani-SemiBold.ttf";
inline constexpr float kWordWidth = 42.0f;
inline constexpr float kWordHeight = 9.5f;
inline constexpr float kWordDepth = 2.0f;
inline constexpr float kGroundTopY = 1.4f;
inline constexpr float kWordCenterY = kGroundTopY + kWordHeight * 0.5f;
inline constexpr float kWordCenterZ = 0.0f;
inline constexpr float kRootHalfExtent = 64.0f;
inline constexpr float kTileSize = 0.5f;
inline constexpr float kGroundTileSize = 1.0f;
// Lab object mapping: world positions are rotated by the inverse object
// rotation and scaled by 1/kLabObjectScale into the Lab's +/-128 base plane,
// so planeU spans [0,1] across the whole word. The small yaw/pitch tilt sweeps
// the sampled iso-surface through the 3D graph volume across the word instead
// of cutting a single flat slice at the letters' constant front-face Z.
inline constexpr float kLabObjectScale = kWordWidth / 256.0f;
// Scene painterScale is the real-world 1.0 (uvScale 1.0 -> one texture cycle
// per metre). The original tuning used painterScale 0.01 with mappingScale 14,
// so mappingScale is scaled inversely to 0.14 to preserve the same 0.256 q
// units per world metre at kLabEntryScale 0.30 (20-70 cm natural features).
inline constexpr float kLabMappingScale = 0.14f;
inline constexpr glm::vec3 kLabObjectRotationDeg{16.0f, -12.0f, 0.0f};
inline constexpr float kLabEntryScale = 0.30f;
// Object-space flow translation is ~6x smaller in world metres; pre-scale the
// packed flow time so the animated coordinate drift still covers ~0.9 q
// units over the 4 s shot (the world-space shader offset stays unchanged).
inline constexpr float kLabFlowTimeScale = 6.0f;
inline constexpr uint32_t kBiomeCount = 8u;

}  // namespace biome_text_layout

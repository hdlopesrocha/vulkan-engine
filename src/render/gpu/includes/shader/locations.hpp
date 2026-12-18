#pragma once

#include <cstdint>

// Shared shader location constants (must match shaders/includes/Locations.glsl)
// Keep these in sync with the GLSL header to avoid mismatches.
static constexpr uint32_t ATTR_POS = 0u;
static constexpr uint32_t ATTR_COLOR = 1u;
static constexpr uint32_t ATTR_UV = 2u;
static constexpr uint32_t ATTR_NORMAL = 3u;
static constexpr uint32_t ATTR_BRUSH_INDEX = 4u;
static constexpr uint32_t ATTR_HSV = 6u;
static constexpr uint32_t ATTR_INSTANCE = 5u;
// Per-vertex texture-coordinate technique (src/core/types/TextureType.hpp), painted by
// the BrushPainter.
static constexpr uint32_t ATTR_TEXTURE_TYPE = 9u;
// Baked per-instance vegetation height scale (perf report 22 C2/H4):
// float per instance in the concatenated aux buffer (binding 2).
static constexpr uint32_t ATTR_VEG_AUX = 7u;
// Per-instance surface normal (second vec4 of the 32-byte instance payload,
// binding 1, offset 16): grass grows along the terrain normal, not +Y.
static constexpr uint32_t ATTR_VEG_NORMAL = 8u;

// Fragment output locations (match render pass attachments)
static constexpr uint32_t FRAG_OUT_COLOR = 0u;
static constexpr uint32_t FRAG_OUT_NORMAL = 1u;
static constexpr uint32_t FRAG_OUT_DEPTH = 2u;

// Inter-stage varyings (compact contiguous range to match shaders/includes/Locations.glsl)
static constexpr uint32_t VARY_COLOR = 22u;
static constexpr uint32_t VARY_UV = 7u;
static constexpr uint32_t VARY_NORMAL = 8u;
static constexpr uint32_t VARY_POSWORLD = 9u;
static constexpr uint32_t VARY_BRUSHPATCH = 10u;
static constexpr uint32_t VARY_POSLIGHT = 11u;
// geometry-used varyings kept low to avoid maxGeometryInputComponents overflow
static constexpr uint32_t VARY_PLANE_NORMAL = 12u;
static constexpr uint32_t VARY_FACE_NORMAL = 13u;
static constexpr uint32_t VARY_ROTFRAC = 14u;
static constexpr uint32_t VARY_LOCALNORMAL = 15u;
static constexpr uint32_t VARY_TEXWEIGHTS = 16u;
static constexpr uint32_t VARY_POSCLIP = 17u;
static constexpr uint32_t VARY_DEBUG = 18u;
static constexpr uint32_t VARY_TANGENTWS = 19u;
static constexpr uint32_t VARY_LOCALPOS = 20u;
static constexpr uint32_t VARY_SDF = 21u;
static constexpr uint32_t VARY_HSV = 23u;
static constexpr uint32_t VARY_SHARPNORMAL = 6u;
// Solid terrain: per-vertex texture-coordinate technique, carried as the patch's
// three unique slots (flat ivec3), parallel to VARY_BRUSHPATCH. Only the solid
// path reads it; it has no geometry stage, so it sits above the <=15 range used
// by the geometry-limited varyings.
static constexpr uint32_t VARY_TEXTURETYPE = 24u;
// Water: wind-driven wave direction/amplitude (see Locations.glsl).
static constexpr uint32_t VARY_WAVEDIR = 25u;
static constexpr uint32_t VARY_WINDWAVE = 26u;
// Vegetation: terrain material under the tuft (flat int) for texture-driven
// blade colour. Written by the blade VS, read by the blade FS.
static constexpr uint32_t VARY_VEG_MATERIAL = 27u;

#pragma once

// Canonical SDF container — ONE definition shared by the CPU scene builder
// and the GPU shaders (GLSL twin: shaders/types/SdfContainer.glsl,
// identical layout). Uploaded verbatim as an array into the set=1 binding=3
// SSBO (std430; array stride = sizeof).
//
// boundsMin/boundsMax are conceptual vectors (the broadphase AABB);
// resX/resY/resZ (uniform-grid resolution) and cellStart (global offset into
// the cell buffer) are independent scalars.
//
// The per-container instance membership is CPU-only bookkeeping and does NOT
// live in this GPU struct.
//
// Member alignment is pinned with alignas to the std430 vector rules
// (vec3 -> 16) so the layout never depends on glm packing.
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

struct SdfContainer {
    alignas(16) glm::vec3 boundsMin{0.0f}; // offset  0  world AABB min
    alignas(16) glm::vec3 boundsMax{0.0f}; // offset 16  world AABB max
    uint32_t resX = 8u;                    // offset 28  grid resolution X (> 0)
    uint32_t resY = 8u;                    // offset 32
    uint32_t resZ = 8u;                    // offset 36
    uint32_t cellStart = 0u;               // offset 40  global cell-buffer start
    // Per-container shader hint. Text and football-pitch turf containers are
    // opaque, tightly bounded geometry: the smoke march-start dither must not
    // be applied to them (it can skip a whole thin glyph or blade), while
    // fire/smoke keep their volumetric dither. 0 = no hint.
    uint32_t flags = 0u;                   // offset 44
};
static_assert(sizeof(SdfContainer) == 48, "SdfContainer must be 48 bytes");
static_assert(offsetof(SdfContainer, boundsMin) == 0, "boundsMin offset");
static_assert(offsetof(SdfContainer, boundsMax) == 16, "boundsMax offset");
static_assert(offsetof(SdfContainer, resX) == 28, "resX offset");
static_assert(offsetof(SdfContainer, resY) == 32, "resY offset");
static_assert(offsetof(SdfContainer, resZ) == 36, "resZ offset");
static_assert(offsetof(SdfContainer, cellStart) == 40, "cellStart offset");
static_assert(offsetof(SdfContainer, flags) == 44, "flags offset");

// SdfContainer::flags bits. Bit 0 is the opaque tight-container no-dither hint
// (historically named for text glyphs; PitchGrass containers use it too and
// the GLSL side exposes the same bit as SDF_CONTAINER_TEXT).
inline constexpr uint32_t kSdfContainerFlagsText = 1u;

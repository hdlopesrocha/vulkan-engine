#pragma once

#include <cstdint>
#include <memory>

#include <glm/glm.hpp>

#include "src/world/layers/LayerImpostorAtlas.hpp"

class SignedDistanceFunction;

// Generic CPU SDF-model impostor atlas baker.
//
// Produces the same fixed 12x4 view layout / 256 px tiles / premultiplied mip
// chain / 128 px shading atlas consumed by the existing LayerImpostor and
// TreeImpostorRenderer, but from an arbitrary SignedDistanceFunction (for
// example a CompositeBrushSdf or a new stadium primitive) instead of the
// tree/leaf rasterizer. Each view is orthographically sphere-traced against
// the SDF; canonical model-space normals come from the SDF gradient and the B
// mask is zero (solid geometry) so the shared impostor shader uses the hard
// solid alpha test and live sun/point lighting without foliage treatment.
//
// `boundsMin`/`boundsMax` are the model-space bounds the caller wants framed;
// the canonical height/width are derived from them and instances scale the
// atlas relative to that canonical height. `linearAlbedo` is linear RGB.
// Deterministic: the same input, bounds and seed always produce the same
// atlas bytes. `tileResolution` lets callers trade bake time for detail while
// the atlas ABI stays fixed (128 is the normal-atlas tile size; the color
// tile is resampled to 256).
std::shared_ptr<const LayerImpostorAtlas> bakeSdfModelImpostorAtlas(
    const SignedDistanceFunction& function,
    const glm::vec3& boundsMin,
    const glm::vec3& boundsMax,
    const glm::vec3& linearAlbedo,
    uint32_t seed = 0,
    uint32_t maxSteps = 56,
    float surfaceEpsilon = 0.004f,
    uint32_t tileResolution = 128);

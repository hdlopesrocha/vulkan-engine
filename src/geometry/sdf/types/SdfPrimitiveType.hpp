#pragma once

// Primitive type encoded in SdfDefinition::meta.x.
// GLSL twin: shaders/types/SdfPrimitiveType.glsl (SDF_PRIM_*).
#include <cstdint>

enum class SdfPrimitiveType : uint32_t {
    Sphere = 0,
    Box = 1,
    RoundedBox = 2,
    Capsule = 3,
    Cylinder = 4,
    Cone = 5,
    Torus = 6,
    Plane = 7,
    // Tapered, base-anchored flame: exact round cone (sphere-capped) from
    // (0,0,rBase) to (0,height,rTip) in local space, i.e. a rounded capsule
    // with two different radii. Base sits at the instance point, axis +Y
    // (aligned to the surface normal via instance euler). Spikes are added
    // procedurally in-shader (see params1).
    Flame = 8,
    // Smoke bomb volume: sphere domain whose radius grows on a looped time
    // curve (see params0); layered-noise density, wind, bullet interaction
    // and lighting are evaluated procedurally in-shader from the smoke
    // state buffer (set=1 binding 8). Marching uses the grown radius;
    // density handles growth envelope, tunnel, wake and refill.
    Smoke = 9,
    // 10 was Rock (Perlin-displaced boulders) — removed; the value is
    // retired so the remaining primitive IDs stay stable.
    // Wind-reactive SDF vegetation patch (SDF-repetition grass, flowers and
    // small plants): parameters in SdfDefinition.hpp and
    // shaders/includes/sdf/SdfVegetation.glsl (sdGrassPatch).
    Grass = 11,
    // Extruded font glyph. The 2D signed distance comes from the glyph SDF
    // atlas (set=1 binding=12) through SdfInstance::glyphIdx; local space is
    // em units, XY is the glyph plane and Z is the extrusion axis
    // (params0.x = half depth in local units). One instance per glyph keeps a
    // dedicated world AABB and a dedicated container/grid cell, so the march
    // rejects each glyph independently.
    TextGlyph = 12,
    // Wind-reactive SDF leaf cluster (tree crown volume filled by 3D SDF
    // repetition of leaf ellipsoids, with a smooth far-camera canopy
    // impostor): see SdfVegetation.glsl (sdLeafCluster).
    LeafCluster = 13,
    // Dedicated football-pitch SDF grass primitive: dense mown curved SDF
    // blades repeated per small cell plus a flat painted turf base with
    // analytic football markings, mowing stripes, wear and distance LOD.
    // Parameters/material packing: SdfPitchGrass.hpp and
    // shaders/includes/sdf/SdfPitchGrass.glsl (sdPitchGrassPatch).
    PitchGrass = 14
};

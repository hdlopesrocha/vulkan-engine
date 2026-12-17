#ifndef VIRTUAL_SDF_DEBUG_MODES_GLSL
#define VIRTUAL_SDF_DEBUG_MODES_GLSL

// Experimental SVSO diagnostic view IDs (mirror DebugMode.hpp). Kept in a
// dedicated small include so the normal flat/procedural trace and telemetry
// modules do not pay any SPIR-V growth for the experimental debug constants.
const int DEBUG_MODE_VIRTUAL_SDF_DEPTH = 138;
const int DEBUG_MODE_VIRTUAL_SDF_BOUNDARIES = 139;
const int DEBUG_MODE_VIRTUAL_SDF_OUTSIDE = 140;
const int DEBUG_MODE_VIRTUAL_SDF_INSIDE = 141;
const int DEBUG_MODE_VIRTUAL_SDF_SUBDIVIDE = 142;
const int DEBUG_MODE_VIRTUAL_SDF_CACHE_HITS = 143;
const int DEBUG_MODE_VIRTUAL_SDF_CACHE_MISSES = 144;
const int DEBUG_MODE_VIRTUAL_SDF_CACHE_COLLISIONS = 145;
const int DEBUG_MODE_VIRTUAL_SDF_FALLBACK = 146;
const int DEBUG_MODE_VIRTUAL_SDF_BOUNDS_UNAVAILABLE = 147;

#endif // VIRTUAL_SDF_DEBUG_MODES_GLSL

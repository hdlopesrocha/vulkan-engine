#pragma once

// Live procedural solid-shade module selection.
//
// The full procedural solid-shade module (OctreeRaymarchShade.frag) is
// ~1.85 MB SPIR-V. RADV Mesa 25.2.8 SIGSEGVs inside ACO while cold-compiling
// that module for the Football Stadium scene. A scene-scoped compact-stadium
// module keeps live stadium profile shading (microgeometry, geometry-aware
// weathering, optical clamps, LED emission) while compiling out the dynamic
// SDF, Surface Effects/Graph runtime and generic Graph interpreter that the
// Football Stadium scene never uses. Unaffected drivers and non-stadium scenes
// keep the full live procedural module; the flat module is never selected by
// this policy and remains an explicit fallback when live compilation fails.
enum class ProceduralShadeMode {
    Full,
    StadiumCompact,
};

// True when the driver strings identify RADV Mesa 25.2.8 (the exact reported
// cold-compile SIGSEGV environment). Null pointers are treated as unmatched.
bool proceduralDriverNeedsCompactStadium(const char* driverName,
                                         const char* driverInfo);

// Stadium scene + affected driver selects the compact live module; every other
// combination keeps the normal full live procedural module.
ProceduralShadeMode selectProceduralShadeMode(bool stadiumScene,
                                              const char* driverName,
                                              const char* driverInfo);

// Module path relative to bin/ for a live mode (never the flat module).
const char* proceduralShadeModulePath(ProceduralShadeMode mode);

// Stable short mode name used in compile/adoption/variant logs.
const char* proceduralShadeModeName(ProceduralShadeMode mode);

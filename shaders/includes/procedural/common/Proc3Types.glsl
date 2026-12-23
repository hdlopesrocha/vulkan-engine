#ifndef PROC3_TYPES_GLSL
#define PROC3_TYPES_GLSL

#include "../../../types/ProceduralTextureParamsGpu.glsl"

// Shared procedural 3D material types. The geometry-only octree trace variant
// keeps a reduced Proc3Fields to stay within its SPIR-V budget.
const int PROC3_TECH_UNION = 0;
const int PROC3_TECH_INTERSECTION = 1;
const int PROC3_TECH_SURFACE_SHIFT = 2;

struct Proc3Cell {
    vec3 local;    // cell-local position in [-0.5, 0.5]^3
    vec3 cell;     // wrapped cell index
    float hash;    // per-cell hash [0,1]
    float hash2;   // secondary hash [0,1]
    float edge;    // distance to nearest cell face [0, 0.5]
};

#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Trace/march variants only consume the structural solid/accent SDF and a few
// geometry helpers; keeping the record small shrinks the procedural trace
// SPIR-V module without changing the rendered geometry.
struct Proc3Fields {
    float sdSolid;     // combined structural SDF: negative inside solids
    float sdAccent;    // accent blob SDF: negative inside the accent component
    float macro;       // low-frequency 3D noise [-1,1]
    float accentBias;  // family bias favouring accent growth in crevices
};
#else
struct Proc3Fields {
    float sdSolid;     // combined structural SDF: negative inside solids
    float sdAccent;    // accent blob SDF: negative inside the accent component
    float sdWater;     // water film/puddle SDF: negative inside water
    float accentMask;  // accent coverage [0,1] (shading only)
    float gapEstimate; // structural joint/crevice mask [0,1] (shading only)
    float bump;        // additional SDF feature relief [0,1]
    float cellHash;    // representative per-cell hash [0,1]
    float macro;       // low-frequency 3D noise [-1,1]
    float accentBias;  // family bias favouring accent growth in crevices
    float secondaryMix;// geometric secondary-component mask [0,1] (shading only)
    float jointMask;   // resolved joint/soil/crack mask [0,1] (shading only)
    float strata;      // band/layer selector [0,1] (shading only)
    float motif;       // geometric colour pattern mask [0,1] (shading only)
    float waterMask;   // standing water/puddle coverage [0,1] (shading only)
    float wetMask;     // thin wet film coverage [0,1] (shading only)
    // Per-material appearance/displacement response authored by the material
    // profile file: x = roughness bias, y = AO/cavity bias, z = emissive bias,
    // w = albedo contrast/saturation bias.
    vec4 materialStyle;
};
#endif

struct Proc3Sample {
    float height;          // canonical 0..1 height (slice bake / debug)
    float relief;          // signed field in [-1,1], positive = outward
    vec3 albedo;           // linear RGB
    float roughness;       // [0.02, 1]
    float metallic;        // [0,1] metallic response
    float ao;              // [0,1], 1 = open
    float primaryWeight;   // resolved component weights
    float secondaryWeight;
    float jointWeight;
    float accentWeight;
    float water;           // resolved water film/puddle response [0,1]
    float wet;             // thin wetness sheen [0,1]
    vec3 emissive;         // linear emitted radiance (lava/crystal accents)
};

#endif // PROC3_TYPES_GLSL

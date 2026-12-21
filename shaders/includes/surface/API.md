# `shaders/includes/surface/` API

Unified procedural surface runtime helpers. `SurfaceRuntime.glsl` includes
`../surfaceeffects/SurfaceEffectCommon.glsl` and
`../procedural/ProceduralSdfGraph.glsl` and requires `SceneBindings.glsl`
(`ubo`, `proceduralLab`, `BrushIndex.glsl` helpers) before use.

## Constants (`SurfaceRuntime.glsl`)

```glsl
// Material property request bits (selective additional-source sampling).
const uint SURF_PROP_ALBEDO    = 1u << 0u;
const uint SURF_PROP_NORMAL    = 1u << 1u;
const uint SURF_PROP_ROUGHNESS = 1u << 2u;
const uint SURF_PROP_METALLIC  = 1u << 3u;
const uint SURF_PROP_AO        = 1u << 4u;
const uint SURF_PROP_HEIGHT    = 1u << 5u;
const uint SURF_PROP_EMISSIVE  = 1u << 6u;
const uint SURF_PROP_WETNESS   = 1u << 7u;
const uint SURF_PROP_ALL       = 0xFFu;

// Geometry evaluation flags.
const uint SURF_GEO_BASE        = 1u << 0u;
const uint SURF_GEO_DISPLACEMENT = 1u << 1u;
const uint SURF_GEO_PATTERN_CSG = 1u << 2u;
const uint SURF_GEO_PROCEDURAL  = 1u << 3u;
const uint SURF_GEO_GRAPH       = 1u << 4u;
const uint SURF_GEO_EFFECTS     = 1u << 5u;
const uint SURF_GEO_SNOW        = 1u << 6u;

// Result field classes.
const int SURF_FIELD_EXACT_TRILINEAR = 0;
const int SURF_FIELD_DISTANCE_ESTIMATOR = 1;
const int SURF_FIELD_INVALID = 2;

// Operation-level policy bits (declared, currently unused by shaders).
const uint SURF_EVAL_GEOMETRY      = 1u << 0u;
const uint SURF_EVAL_MAPPING       = 1u << 1u;
const uint SURF_EVAL_MATERIAL      = 1u << 2u;
const uint SURF_EVAL_SHADOW        = 1u << 3u;
const uint SURF_EVAL_GEOMETRY_ONLY = 1u << 4u;
```

`SURF_PROP_*` is currently applied only to additional-material-source Graph and
texture sampling in `SurfaceEffectShading.glsl`, not to base PBR or Graph
realism/tint branch skipping. `SURF_GEO_*` is passed as an aggregate mask by
`rmIndirectGeoField()`; `rmEvaluateSurfaceGeometry()` currently tests only
`SURF_GEO_SNOW`.

## Types

```glsl
struct SurfaceGeometryResult {
    float field;        // combined F(p)
    float base;         // octree base value d_base(p)
    float maxDisp;      // conservative displacement/snow shell bound
    float lip;          // conservative Lipschitz bound L >= 1
    float clearance;    // conservative guarantee |F| >= clearance
    float baseError;    // compressed-field error bound
    bool csgField;      // combined field is not a pure scalar offset
    bool early;         // outside-band early-out surrogate
    int fieldClass;     // SURF_FIELD_*
    bool valid;         // finite result
};

struct SurfaceMappingContext {
    vec3 coord;         // unscaled surface/pattern coordinate
    vec3 worldPos;
    vec3 localPos;      // object/local position (authored Lab object frame)
    vec3 normal;
    vec3 tangent;
    vec3 bitangent;
    vec3 triW;          // continuous normal-projection weights
    float pixelWorld;
    int space;          // SE_SPACE_WORLD/SURFACE/OBJECT/TRIPLANAR
    bool mapped;        // true when a cached chart coordinate was used
    bool fieldSafe;     // true when no chart/SDF solver was required
    bool valid;
};

struct SurfaceEvaluationContext {
    vec3 worldPos;
    vec3 localPos;
    vec3 geomNormal;
    SurfaceMappingContext mapping;
    int material;
    int brush;
    float pixelWorld;
    uint policyFlags;   // SURF_EVAL_* bits
    float fieldValue;
    float lipBound;
    uint graphRevision;
    bool valid;
};
```

`SurfaceGeometryResult` is populated by
`rmEvaluateSurfaceGeometry(id, p, material, waterRoot, geometryFlags)` in
`../octree/RaymarchField.glsl`. `SurfaceEvaluationContext` and `SURF_EVAL_*` are
declared but currently unused by shaders (no shader builds or consumes it).
`SurfaceMappingContext` is produced by `surfBuildMappingContext()` and consumed
by `SurfaceEffectField.glsl` (geometry) and
`SurfaceEffectShading.glsl::seLayerCoord()` (appearance, with cached chart
coordinates applied for visual Surface layers when available).

## Functions

```glsl
void surfBuildFrame(vec3 n, out vec3 T, out vec3 B);
vec3 surfTriplanarWeights(vec3 n);
vec3 surfTriplanarCoord(vec3 p, vec3 n);
vec3 surfObjectCoord(vec3 p);

SurfaceMappingContext surfBuildMappingContext(
        vec3 worldPos, vec3 geomN, int space, float pixelWorld);

SurfaceEvaluationContext surfBuildEvaluationContext(
        vec3 worldPos, vec3 geomN, int material, int brush, float pixelWorld,
        int space, uint policyFlags);

vec3 surfLayerPatternCoord(int li, SurfaceMappingContext m,
                           float extraScale, out float pixelQ);

bool surfGraphPresent(bool useEntryGraphs, int graphIndex);
```

- `surfBuildFrame(n, T, B)` — finite-safe deterministic tangent/bitangent
  frame from a normal with pole fallback (`y` up, or `x` up near vertical);
  no vertex tangent buffer is used.
- `surfTriplanarWeights(n)` — continuous `|n|^3` normalized weights with a
  `(0,1,0)` fallback for degenerate/non-finite normals.
- `surfTriplanarCoord(p, n)` — dominant-axis world projection (collapses the
  dominant axis of `p` to zero) using `surfTriplanarWeights(n)`.
- `surfObjectCoord(p)` — applies the authored Lab object frame when
  `proceduralLab.mapping.x > 0.5` (quaternion inverse rotation from
  `proceduralLab.objectInvRotation`, then scale by `proceduralLab.mapping.y`);
  otherwise returns `p` unchanged.
- `surfBuildMappingContext(worldPos, geomN, space, pixelWorld)` — builds a
  field-safe context (no screen derivatives, no chart/SDF solver): normalizes
  `geomN` with `(0,1,0)` fallback, fills `localPos = surfObjectCoord(worldPos)`,
  `triW`, tangent/bitangent, clamps `pixelWorld >= 0`, sets `mapped=false`,
  `fieldSafe=true`, `valid=true`. `space` selects `coord`: World = `worldPos`,
  Object = `localPos`, Triplanar = `surfTriplanarCoord(worldPos, n)`, Surface =
  the same field-safe normal projection; unknown values fall back to World.
- `surfBuildEvaluationContext(...)` — fills a `SurfaceEvaluationContext` from
  the inputs, normalizing `geomNormal`, building `mapping` via
  `surfBuildMappingContext`, copying `material`, `brush`, `pixelWorld`,
  `policyFlags`, and setting `fieldValue=0`, `lipBound=1`,
  `graphRevision=proceduralLab.header.x`, `valid=true`. Currently unused.
- `surfLayerPatternCoord(li, m, extraScale, out pixelQ)` — converts the
  mapping coordinate into layer `li`'s pattern coordinate `q` using
  `surfaceEffectLayers[li].spatial`: scale/frequency clamping
  (`max(min(spatial.xyz),0.001)`, `freq = max(spatial.w,0.01)*max(extraScale,0.01)`),
  `q = coord / max(spatial.xyz, 0.001) * freq`, and `pixelQ = pixelWorld * freq /
  scaleMin`. A cached/chart (`m.mapped`) coordinate is collapsed to
  `vec3(coord.xy, 0.0)`.
- `surfGraphPresent(useEntryGraphs, graphIndex)` — range-checks `graphIndex`
  (`< 8` entry graphs or `< 113` definition graphs) and returns
  `header.x > 0u` from the binding-46 `proceduralLab` table; surfaces use it to
  treat an empty graph as absent rather than a constant SDF.

Requires: `SceneBindings.glsl` (`ubo`, `proceduralLab`, brush helpers). Includes
`../surfaceeffects/SurfaceEffectCommon.glsl` and
`../procedural/ProceduralSdfGraph.glsl`, so flat/geometry-only consumers compile
the Graph runtime even with `OCTREE_NO_PROCEDURAL_SDF`.

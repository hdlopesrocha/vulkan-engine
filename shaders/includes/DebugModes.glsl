// Canonical debug view IDs — mirror of src/render/gpu/includes/debug/DebugMode.hpp.
// Keep the enum, names and helper in sync with the C++ header.
//
// The solid (SolidRenderer.frag) and water (water*.frag) fragment paths dispatch
// on the same IDs. Views that have no meaning on a surface fall through to
// that surface's normal shading, so both surfaces always honor the selection.
const int DEBUG_MODE_NONE = 0;
const int DEBUG_MODE_SHADING_NORMAL = 1;
const int DEBUG_MODE_GEOMETRIC_NORMAL = 2;
const int DEBUG_MODE_FACE_NORMAL = 3;
const int DEBUG_MODE_ALBEDO = 4;
const int DEBUG_MODE_NORMAL_MAP = 5;
const int DEBUG_MODE_HEIGHT_MAP = 6;
const int DEBUG_MODE_ROUGHNESS = 7;
const int DEBUG_MODE_AMBIENT_OCCLUSION = 8;
const int DEBUG_MODE_TRIPLANAR_WEIGHTS = 9;
const int DEBUG_MODE_MATERIAL_INDEX = 10;
const int DEBUG_MODE_UV = 11;
const int DEBUG_MODE_N_DOT_L = 12;
const int DEBUG_MODE_LIGHT_VECTOR = 13;
const int DEBUG_MODE_SHADOW = 14;
const int DEBUG_MODE_REFLECTION_COLOR = 15;
const int DEBUG_MODE_REFLECTION_VECTOR = 16;
const int DEBUG_MODE_FRESNEL = 17;
const int DEBUG_MODE_TESS_HEAT = 18;
const int DEBUG_MODE_SKY_REFLECTION = 19;
const int DEBUG_MODE_REFRACTION_COLOR = 20;
const int DEBUG_MODE_WATER_NOISE = 21;
const int DEBUG_MODE_DISPLACEMENT = 22;
const int DEBUG_MODE_THICKNESS = 23;
const int DEBUG_MODE_ABSORPTION = 24;
const int DEBUG_MODE_CAUSTICS = 25;
const int DEBUG_MODE_DEPTH_SOURCE = 26;
const int DEBUG_MODE_WATER_COMPOSE = 27;
const int DEBUG_MODE_WATER_COLOR = 28;
const int DEBUG_MODE_WATER_DEPTH_SOURCES = 29;
const int DEBUG_MODE_SCENE_DEPTH = 30;
const int DEBUG_MODE_REFLECTION_SOURCE = 31;
const int DEBUG_MODE_WATER_SLOPE = 32;
const int DEBUG_MODE_WATER_CONTACT = 33;
const int DEBUG_MODE_WATER_SWELL = 34;
const int DEBUG_MODE_WATER_FOAM_MASK = 35;
const int DEBUG_MODE_WATER_SPECULAR_NOISE = 36;
const int DEBUG_MODE_SHORE_DIRECTION = 37;
const int DEBUG_MODE_WATER_GERSTNER = 38;
const int DEBUG_MODE_VEGETATION_LOD = 39;
const int DEBUG_MODE_CLOUD_SDF = 40;
const int DEBUG_MODE_CLOUD_BASE_DENSITY = 41;
const int DEBUG_MODE_CLOUD_COVERAGE = 42;
const int DEBUG_MODE_CLOUD_WARP = 43;
const int DEBUG_MODE_CLOUD_EROSION = 44;
const int DEBUG_MODE_CLOUD_FINAL_DENSITY = 45;
const int DEBUG_MODE_CLOUD_LIGHTING = 46;
const int DEBUG_MODE_CLOUD_SHADOWS = 47;
const int DEBUG_MODE_CLOUD_STEPS = 48;
const int DEBUG_MODE_CLOUD_SKIP = 49;
const int DEBUG_MODE_OCTREE_SDF_RAYMARCH = 50;
// True raymarched displacement diagnostics (octree raymarch only).
const int DEBUG_MODE_ORIGINAL_SDF_SURFACE = 51;
const int DEBUG_MODE_DISPLACEMENT_MAGNITUDE = 52;
const int DEBUG_MODE_DISPLACEMENT_BOUNDS = 53;
const int DEBUG_MODE_DISPLACED_NORMALS = 54;
const int DEBUG_MODE_DISPLACEMENT_ITERATIONS = 55;
const int DEBUG_MODE_DISPLACEMENT_STEP = 56;
const int DEBUG_MODE_DISPLACEMENT_RESIDUAL = 57;
const int DEBUG_MODE_DISPLACEMENT_SHADOW = 58;
// SDF shadow LOD contract diagnostics (octree raymarch only). The primary and
// shadow LOD views must show the same cell size for every shaded pixel.
const int DEBUG_MODE_PRIMARY_LOD = 59;
const int DEBUG_MODE_SHADOW_LOD = 60;
const int DEBUG_MODE_SHADOW_VISIBILITY = 61;
const int DEBUG_MODE_SHADOW_DISTANCE = 62;
const int DEBUG_MODE_SHADOW_LOD_MISSING = 63;
// Primary camera-ray march steps (T1). Read by OctreeRaymarchShade.frag from
// the hit record's meta.w; the view runs the split pair (needsMarchTelemetry()
// deliberately does not list it), unlike the displacement counters above.
const int DEBUG_MODE_PRIMARY_MARCH_ITERATIONS = 64;
// Hierarchical material mixing (solid path).
const int DEBUG_MODE_MATERIAL_GROUP = 65;
const int DEBUG_MODE_GROUP_MIXER_MASK = 66;
const int DEBUG_MODE_TERRAIN_MIXER_MASK = 67;
const int DEBUG_MODE_FINAL_BLEND_WEIGHTS = 68;
const int DEBUG_MODE_MATERIAL_VARIATION = 69;
// Material-driven vegetation diagnostics (solid path).
const int DEBUG_MODE_VEGETATION_GRASS_DENSITY = 70;
const int DEBUG_MODE_VEGETATION_BUSH_DENSITY = 71;
const int DEBUG_MODE_VEGETATION_GROUND_DENSITY = 72;
const int DEBUG_MODE_VEGETATION_TREE_DENSITY = 73;
const int DEBUG_MODE_VEGETATION_CANOPY = 74;
const int DEBUG_MODE_VEGETATION_TYPE = 75;
// Forest / LOD inspection.
//   FOREST: green = the hit's dominant material is one of the Forest Floor
//           Material Group packs (67/68/69), i.e. the OSM woodland brush.
//   HIT_LOD: one hue per stored-cell level of the accepted raymarch hit.
const int DEBUG_MODE_FOREST = 76;
const int DEBUG_MODE_HIT_LOD = 77;
// Per-pixel ray-visibility record (set 3 binding 3), shown for both solid and
// water hits. STATE: gray=unresolved, yellow=transparent, green=opaque,
// red=terminated. OPACITY: accumulated Q16 opacity as grayscale.
const int DEBUG_MODE_VISIBILITY_STATE = 78;
const int DEBUG_MODE_VISIBILITY_OPACITY = 79;

// Surface texture mapping diagnostics (global algorithm selector).
// These views inspect the generated surface-following coordinate frame and
// chart/seed validity; in Triplanar mode they fall back to a world-space
// checkerboard / neutral mapping display.
const int DEBUG_MODE_SURFACE_MAPPING_CHECKERBOARD = 80;
const int DEBUG_MODE_SURFACE_MAPPING_UV_DENSITY = 81;
const int DEBUG_MODE_SURFACE_MAPPING_TANGENT = 82;
const int DEBUG_MODE_SURFACE_MAPPING_BITANGENT = 83;
const int DEBUG_MODE_SURFACE_MAPPING_NORMAL = 84;
const int DEBUG_MODE_SURFACE_MAPPING_SEEDS = 85;
const int DEBUG_MODE_SURFACE_MAPPING_CHART_ORIGINS = 86;
const int DEBUG_MODE_SURFACE_MAPPING_CHART_BOUNDARIES = 87;
const int DEBUG_MODE_SURFACE_MAPPING_CHART_OVERLAP = 88;
const int DEBUG_MODE_SURFACE_MAPPING_CHART_IDS = 89;
const int DEBUG_MODE_SURFACE_MAPPING_INVALID = 90;
const int DEBUG_MODE_SURFACE_MAPPING_FALLBACK = 91;
const int DEBUG_MODE_SURFACE_MAPPING_STEPS = 92;
const int DEBUG_MODE_SURFACE_MAPPING_CURVATURE = 93;
const int DEBUG_MODE_SURFACE_MAPPING_DISTORTION = 94;
// Universal procedural SDF material diagnostics (solid path; nodes outside
// the procedural material range show a neutral dark diagnostic background).
const int DEBUG_MODE_SDF_COMBINED = 95;
const int DEBUG_MODE_SDF_LAYERS = 96;
const int DEBUG_MODE_SDF_COMPONENTS = 97;
const int DEBUG_MODE_SDF_REPETITION_CELLS = 98;
const int DEBUG_MODE_SDF_CELL_IDS = 99;
const int DEBUG_MODE_SDF_DISTANCE = 100;
const int DEBUG_MODE_SDF_NORMAL = 101;
const int DEBUG_MODE_SDF_MATERIAL_WEIGHTS = 102;
const int DEBUG_MODE_SDF_LAYER_THICKNESS = 103;
const int DEBUG_MODE_SDF_GEOMETRIC_RELIEF = 104;
const int DEBUG_MODE_SDF_LIPSCHITZ = 105;
const int DEBUG_MODE_SDF_ITERATIONS = 106;
const int DEBUG_MODE_SDF_EVALUATION_COUNT = 107;
const int DEBUG_MODE_SDF_EMPTY_SKIP = 108;
const int DEBUG_MODE_SDF_DETAIL_LOD = 109;
const int DEBUG_MODE_SDF_SHADOW_CONSISTENCY = 110;
const int DEBUG_MODE_SDF_WIREFRAME = 111;
const int DEBUG_MODE_SDF_SEAM = 112;
// Visual realism diagnostics (appended; keep in sync with DebugMode.hpp).
const int DEBUG_MODE_SNOW_WETNESS = 113;
const int DEBUG_MODE_SURFACE_WETNESS = 114;
const int DEBUG_MODE_VEGETATION_CLUMP = 115;
// Moon rendering / Moon Illusion / Moonlight diagnostics (appended).
const int DEBUG_MODE_MOON_PHYSICAL_DIAMETER = 116;
const int DEBUG_MODE_MOON_APPARENT_DIAMETER = 117;
const int DEBUG_MODE_MOON_MAGNIFICATION = 118;
const int DEBUG_MODE_MOON_ELEVATION = 119;
const int DEBUG_MODE_MOON_REFRACTION = 120;
const int DEBUG_MODE_MOON_COMPRESSION = 121;
const int DEBUG_MODE_MOON_TRANSMITTANCE = 122;
const int DEBUG_MODE_MOON_ILLUMINATION = 123;
const int DEBUG_MODE_MOONLIGHT_INTENSITY = 124;
const int DEBUG_MODE_MOONLIGHT_DIRECTION = 125;
const int DEBUG_MODE_MOON_SHADOW_CONTRIBUTION = 126;
const int DEBUG_MODE_MOON_HALO_CONTRIBUTION = 127;
const int DEBUG_MODE_MOON_BOUNDARY = 128;
// Procedural Texture Lab preview modes (keep in sync with DebugMode.hpp).
const int DEBUG_MODE_LAB_METALLIC = 129;
const int DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION = 130;
const int DEBUG_MODE_LAB_SDF_GEOMETRY = 131;
const int DEBUG_MODE_LAB_NOISE_VISUALIZATION = 132;
const int DEBUG_MODE_LAB_HEIGHT_RELIEF = 133;
// Unified ray transport diagnostics (keep in sync with DebugMode.hpp).
const int DEBUG_MODE_TRANSPORT_LAYERS = 134;
const int DEBUG_MODE_TRANSPORT_CONTRIBUTION = 135;
const int DEBUG_MODE_TRANSPORT_MEDIUM = 136;
const int DEBUG_MODE_TRANSPORT_TRAVERSAL = 137;

// Surface Effects System diagnostics (appended; keep in sync with DebugMode.hpp).
const int DEBUG_MODE_SURFACE_EFFECT_STACK = 148;
const int DEBUG_MODE_SURFACE_EFFECT_LAYER_MASK = 149;
const int DEBUG_MODE_SURFACE_EFFECT_MASK_DISTANCE = 150;
const int DEBUG_MODE_SURFACE_EFFECT_COVERAGE = 151;
const int DEBUG_MODE_SURFACE_EFFECT_SCRATCH = 152;
const int DEBUG_MODE_SURFACE_EFFECT_EROSION = 153;
const int DEBUG_MODE_SURFACE_EFFECT_CRACKS = 154;
const int DEBUG_MODE_SURFACE_EFFECT_POLISH = 155;
const int DEBUG_MODE_SURFACE_EFFECT_ADDITIONAL_MATERIAL = 156;
const int DEBUG_MODE_SURFACE_EFFECT_ALBEDO = 157;
const int DEBUG_MODE_SURFACE_EFFECT_NORMAL = 158;
const int DEBUG_MODE_SURFACE_EFFECT_ROUGHNESS = 159;
const int DEBUG_MODE_SURFACE_EFFECT_HEIGHT = 160;
const int DEBUG_MODE_SURFACE_EFFECT_AO = 161;
const int DEBUG_MODE_SURFACE_EFFECT_LOD = 162;
const int DEBUG_MODE_SURFACE_EFFECT_GEOMETRIC_DISPLACEMENT = 163;
const int DEBUG_MODE_SURFACE_EFFECT_COMBINED_FIELD = 164;
const int DEBUG_MODE_SURFACE_EFFECT_LIPSCHITZ = 165;
const int DEBUG_MODE_SURFACE_EFFECT_CLEARANCE = 166;
const int DEBUG_MODE_SURFACE_EFFECT_RAY_CONSISTENCY = 167;
// Phase 9 atmosphere / weather diagnostics (post composite; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_ATMOSPHERE_SCATTERING = 168;
const int DEBUG_MODE_ATMOSPHERE_FOG_DENSITY = 169;
const int DEBUG_MODE_ATMOSPHERE_EXTINCTION = 170;
const int DEBUG_MODE_PRECIPITATION_DENSITY = 171;
// Phase 1 cloud morphology diagnostics (sky pass; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_CLOUD_MORPH_COMPONENTS = 172;
const int DEBUG_MODE_CLOUD_MORPH_PROFILE = 173;
const int DEBUG_MODE_CLOUD_SDF_DISTANCE = 174;
const int DEBUG_MODE_CLOUD_DENSITY_STRUCTURE = 175;
const int DEBUG_MODE_CLOUD_SDF_CONSISTENCY = 176;
// Phase 2 cloud lighting diagnostics (sky pass; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_CLOUD_LIGHT_OPTICAL_DEPTH = 177;
const int DEBUG_MODE_CLOUD_LIGHT_DIRECT = 178;
const int DEBUG_MODE_CLOUD_LIGHT_MULTI_SCATTER = 179;
const int DEBUG_MODE_CLOUD_LIGHT_AMBIENT = 180;
const int DEBUG_MODE_CLOUD_LIGHT_PHASE = 181;
const int DEBUG_MODE_CLOUD_LIGHT_SILVER = 182;
const int DEBUG_MODE_CLOUD_LIGHT_MOON_LIGHTNING = 183;
const int DEBUG_MODE_CLOUD_LIGHT_FINAL = 184;
// Phase 4 planetary atmosphere diagnostics (sky pass; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_ATMOSPHERE_PLANET_BOUNDARY = 185;
const int DEBUG_MODE_ATMOSPHERE_PLANET_TRANSMITTANCE = 186;
const int DEBUG_MODE_ATMOSPHERE_PLANET_HORIZON = 187;
const int DEBUG_MODE_ATMOSPHERE_PLANET_SPACE_BLEND = 188;
// Phase 5 multi-scale cloud LOD diagnostics (sky pass; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_CLOUD_LOD_FACTORS = 189;
const int DEBUG_MODE_CLOUD_LOD_PROJECTED_PIXELS = 190;
const int DEBUG_MODE_CLOUD_LOD_TRANSITIONS = 191;
const int DEBUG_MODE_CLOUD_LOD_HIERARCHY = 192;
// Phase 6 environmental interaction diagnostics (sky pass; keep in sync with
// DebugMode.hpp).
const int DEBUG_MODE_CLOUD_SHADOW_OPTICAL_DEPTH = 193;
const int DEBUG_MODE_CLOUD_SPATIAL_PRECIPITATION = 194;

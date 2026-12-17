#ifndef MATERIAL_NAMED_GLSL
#define MATERIAL_NAMED_GLSL

// Extracted from shaders/includes/SceneBindings.glsl (single-struct GLSL type).

// Named view over the packed Material - same data, descriptive names. The builder below is the
// only place the packed component letters are read; every other access uses the
// named attributes.
struct MaterialNamed {
    bool skipEnvMap;
    float ambientFactor;
    bool mappingEnabled;
    float tessLevel;
    bool invertHeight;
    float tessHeightScale;
    float specularStrength;
    float shininess;
    float bumpMixScale;       // per-texture height scale for bump-driven mixing
    float bumpMixBias;        // per-texture height bias
    float bumpMixTransition;  // per-texture transition width
    bool flipNormalY;
    bool swapNormalXZ;
    bool invertWidth;
    // Per-material surface mapping selector: 0 = Triplanar, 1 = SDF
    // Surface-Following, 2 = Smoothed Geodesic Splines, 3 = inherit the
    // scene/global mode from ubo.mappingFlags.x.
    int surfaceMappingMode;
    float minLevel;
    float maxLevel;
    float reflectionStrength;
    float roughnessFactor;
    float aoFactor;
    bool useAO;
    // Material kind (0 = texture, 1 = video, 2 = water, 3 = foliage), texture
    // layer/slot (-1 = the material's own layer) and blend mode (0 = normal,
    // 1..19 = shader blend modes). The coordinate technique is per vertex
    // (Vertex::textureType).
    int kind;
    int textureIndex;
    int blendMode;
    vec4 mappingOrigin;
    // True displacement (new path). `displacementEnabled` is true when either
    // this path is configured or the legacy tessellation bump is active.
    float displacementAmplitude;
    float displacementFrequency;
    float displacementOffset;
    float displacementStrength;
    float displacementBounds;   // 0 = use |amplitude| * strength
    int displacementTexture;    // -1 = material's own height layer
    // Secondary SDF pattern (0 = texture, 1 = triangles, 2 = hexagons,
    // 3 = Perlin, 4 = Voronoi, 5..9 = platonic solids, 10..12 =
    // sphere/cone/cylinder, 13 = stellated icosahedron, 14 = ridged noise),
    // peak displacement, world-unit repeat, segment time/velocity/intensity.
    int displacementPattern;
    // Pattern 4 in the CSG modes evaluates the live animated 3D Voronoi cell
    // field instead of the 2D wall noise.
    bool voronoiGeometric;
    // 0 = displace, 1 = union, 2 = intersection, 3 = subtraction.
    int displacementPatternOperation;
    float displacementPatternDisplacement;
    float displacementPatternRepeat;
    float displacementSegmentTime;
    vec3 displacementSegmentVelocity;
    float displacementSegmentIntensity;
    // Shared geometric-primitive parameters (sphere/cone/cylinder).
    float displacementPatternRadius;
    float displacementPatternHeight;
    float displacementPatternTopRadius;
    float displacementPatternVariation;
    vec3 displacementPatternAxis;
    int displacementPatternAxisMode;
    bool displacementPatternCaps;
    // Smooth solid-to-solid blend (source = displacementPattern).
    int displacementPatternTarget;
    float displacementPatternBlend;
    float displacementPatternBlendEasing;
    float displacementPatternBlendRamp;
    float displacementPatternBlendRampOffset;
    float displacementPatternBlendRampLength;
    float displacementPatternTargetRadius;
    float displacementPatternTargetHeight;
    float displacementPatternTargetTopRadius;
    // Precomputed conservative Lipschitz bounds (MaterialManager::toGPU):
    // secondaryCsgLip = bound of the raw secondary SDF (rmSecondarySdf);
    // patternDisplacementLip = bound of the scalar pattern displacement
    // (rmPatternDisplacement) including strength/intensity.
    float secondaryCsgLip;
    float patternDisplacementLip;
    // Albedo-derived video bump/carving (Video Textures widget). Extraction
    // and transform are VideoBumpExtractionMode / VideoBumpTransform ids.
    bool videoBumpEnabled;
    int videoBumpExtraction;
    int videoBumpTransform;
    float videoBumpPower;
    float videoBumpSmoothstepEdge0;
    float videoBumpSmoothstepEdge1;
    float videoBumpThreshold;
    float videoBumpHeightOffset;
    float videoBumpLevelsMin;
    float videoBumpLevelsMax;
    float videoBumpContrast;
    float videoBumpStrength;
    float videoBumpWorldHeightScale;
    float videoBumpSpatialScale;
};

#endif // MATERIAL_NAMED_GLSL

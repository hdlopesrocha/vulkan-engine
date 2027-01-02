#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

#include "src/geometry/materials/MixerSetDocument.hpp"
#include "src/geometry/materials/TextureSetDocument.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

namespace {

// Organic and natural source families default to surface-following UVs
// (SDF Surface-Following) instead of the global/triplanar fallback. Man-made
// families (masonry, tile/roof, metal/tech, coating/floor) keep the global
// selector, which defaults to Triplanar.
bool isOrganicOrNaturalFamily(ProceduralTextureFamily family) {
    switch (family) {
        case ProceduralTextureFamily::Ground:
        case ProceduralTextureFamily::Grass:
        case ProceduralTextureFamily::Rock:
        case ProceduralTextureFamily::Sand:
        case ProceduralTextureFamily::Mud:
        case ProceduralTextureFamily::Gravel:
        case ProceduralTextureFamily::Wood:
        case ProceduralTextureFamily::Bark:
        case ProceduralTextureFamily::Organic:
            return true;
        default:
            return false;
    }
}

bool visibilityTestRequestedAtStartup() {
    if (std::getenv("VULKAN_VISIBILITY_TEST") != nullptr) return true;
    const char* scenePath = std::getenv("VULKAN_SCENE");
    if (!scenePath || !*scenePath) return false;
    const std::string path(scenePath);
    if (!path.ends_with(settingsDocumentKindExtension(SettingsDocumentKind::Scene))) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    std::string compact;
    compact.reserve(text.size());
    for (unsigned char c : text) {
        if (!std::isspace(c)) compact.push_back(static_cast<char>(c));
    }
    return compact.find("\"sceneType\":\"visibility-test\"") !=
           std::string::npos;
}

}  // namespace

// Source-pack layers are also mirrored by LAND_SOURCE_COUNT in
// shaders/includes/octree/LandBrush.glsl and kSourceCount in
// src/geometry/octree/terrain/LandBrush.cpp; bump both when appending a pack.
std::vector<SceneTextureTriple> sceneTextureTriples() {
    // One `.vktextures` document is the source of truth for the ordered
    // source groups; layer indices follow array order.
    static const std::vector<SceneTextureTriple> base = [] {
        const std::string path =
            TextureSetDocument::resolvePath("assets/materials/scene.vktextures");
        TextureSetDocument document;
        std::string error;
        if (!document.loadFromFile(path, &error)) {
            std::cerr << "[SceneMaterialTable] cannot load " << path << ": "
                      << error << std::endl;
            return std::vector<SceneTextureTriple>{};
        }
        return document.textures;
    }();
    std::vector<SceneTextureTriple> triples = base;
    // Test-only RGBA8 alpha texture appended at the end of the source
    // triples when the visibility/early-termination validation scene is
    // requested. Existing source indices [0,113) are unchanged.
    if (visibilityTestRequestedAtStartup()) {
        triples.push_back({
            "assets/textures/VisibilityTest/COLOR.png",
            "assets/textures/Sand_007/NORMAL.jpg",
            "assets/textures/Sand_007/HEIGHT.jpg",
            "assets/textures/Sand_007/ROUGH.jpg",
            "assets/textures/Sand_007/OCC.jpg",
        });
    }
    return triples;
}
size_t scenePatternMaterialBase() {
    // Source + generated mixers, then the editable paint layer, the spare,
    // the app-only video/demo slots and the shared texture-mixer brush slots.
    // Mirrors MyApp::setupTexturesFinish().
    return sceneTextureTriples().size() + kSceneMixerCount + 1 +
           kSceneExtraMaterialCount + kSceneTextureMixerBrushCount;
}

std::vector<SceneMixerDesc> sceneMixerDescs() {
    // One `.vkmixers` document supplies the ordered terrain-mix slots placed
    // after the .vktextures source groups. Runtime still resolves each slot as
    // a Group Mixer; these descriptors remain the exporter's CPU fallback.
    static const std::vector<SceneMixerDesc> mixers = [] {
        const std::string path =
            MixerSetDocument::resolvePath("assets/materials/scene.vkmixers");
        MixerSetDocument document;
        std::string error;
        if (!document.loadFromFile(path, &error)) {
            std::cerr << "[SceneMaterialTable] cannot load " << path << ": "
                      << error << std::endl;
            return std::vector<SceneMixerDesc>{};
        }
        return document.mixers;
    }();
    return mixers;
}
std::array<uint64_t, 2> sceneGrassBrushMask() {
    // The table is fixed at bring-up; cache the mask so per-chunk/per-frame
    // callers do not rebuild the vectors.
    static const std::array<uint64_t, 2> mask = [] {
        // Vegetation-bearing palette in LandBrush.glsl order. Keep in sync
        // with the LAND_GROUND_* / LAND_ROCK_* constants there. Grass,
        // ground-grass, forest-floor, dirt and leaf litter carry the dense
        // tufts; rock and sand are included so their Material Group rules
        // (sparse moss / dry grass) can place the occasional plant instead of
        // leaving those families completely bare. Mud, wet ground, pebbles and
        // stone paths still stay out.
        static constexpr uint32_t kBiomeMaterials[] = {
            3u,  // Grass_001
            63u, // Grass_003
            64u, // Grass_004
            65u, // Grass_005
            22u, // Ground_Grass_001
            69u, // Ground_Forest_003
            68u, // Ground_Forest_002
            67u, // Forest_Floor_004
            2u,  // Dead_leaves_001
            1u,  // Ground_Dirt_007
            21u, // Ground_Dirt_008
            // Sparse material-driven vegetation (density comes from the
            // group rules, not from the mask).
            7u,  // Rough_rock_021
            17u, // Rough_rock_006
            24u, // Rough_rock_018
            25u, // Rough_rock_001
            74u, // Rock_Moss_001
            8u,  // Sand_007
            10u, // Sand_002
        };
        constexpr uint32_t kMaskBits = 128;
        std::array<uint64_t, 2> bits{};
        auto set = [&](uint32_t material) {
            if (material >= kMaskBits) return;
            bits[material / 64] |= uint64_t{1} << (material % 64);
        };
        auto has = [&](uint32_t material) {
            return material < kMaskBits &&
                   ((bits[material / 64] >> (material % 64)) & uint64_t{1}) != 0ull;
        };
        for (uint32_t material : kBiomeMaterials) set(material);
        // Every generated mix of two grass biomes is a biome seam; those
        // layers seed the same blades. The older sand/snow/rock transitions
        // have a non-grass source and stay out of the mask.
        for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
            if (mixer.primary >= kMaskBits || mixer.secondary >= kMaskBits) continue;
            if (has(mixer.primary) && has(mixer.secondary)) set(mixer.target);
        }
        return bits;
    }();
    return mask;
}

std::vector<MaterialProperties> sceneMaterialProperties(size_t materialCount,
                                                       size_t patternMaterialBase) {
    std::vector<MaterialProperties> materials(materialCount, MaterialProperties{});

    // Per-material surface mapping defaults: organic/natural source packs use
    // SDF Surface-Following; all terrain-mix layers (combinations of those
    // natural packs) do too. Everything else keeps the global setting.
    const size_t sourceCount = sceneTextureTriples().size();
    for (size_t i = 0; i < sourceCount && i < materials.size(); ++i) {
        const ProceduralTextureInfo* info =
            proceduralTextureInfo(static_cast<uint32_t>(i));
        if (!info || !isOrganicOrNaturalFamily(info->family)) continue;
        materials[i].surfaceMappingMode =
            SurfaceMappingMode::SdfSurfaceFollowing;
    }
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= materials.size()) continue;
        materials[mixer.target].surfaceMappingMode =
            SurfaceMappingMode::SdfSurfaceFollowing;
    }

    // Table-driven overrides: every entry shares the same src/geometry/mapping/invert
    // defaults and only the listed values differ. Kept index-identical
    // to MyApp::setupTextures (this is the same table the GPU upload uses).
    struct MaterialInit {
        uint32_t index;
        float tessLevel;
        float tessMinLevel;
        float tessMaxLevel;
        float tessHeightScale;
        float reflectionStrength;
    };
    static constexpr MaterialInit kMaterialInits[] = {
        {  0u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        {  5u, 5.0f, 2.0f, 16.0f,  2.0f, 0.8f },
        {  6u, 1.0f, 1.0f,  1.0f,  0.0f, 1.0f },
        {  7u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 12u, 6.0f, 2.0f, 16.0f, 32.0f, 0.3f },
        { 14u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        { 15u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        { 16u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 17u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 18u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 20u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 24u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 25u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
    };
    for (const MaterialInit& mi : kMaterialInits) {
        if (mi.index >= materials.size()) continue;
        MaterialProperties& mat = materials[mi.index];
        mat.mappingMode = true;
        mat.tessLevel = mi.tessLevel;
        mat.tessMinLevel = mi.tessMinLevel;
        mat.tessMaxLevel = mi.tessMaxLevel;
        mat.tessHeightScale = mi.tessHeightScale;
        mat.invertHeight = true;
        mat.reflectionStrength = mi.reflectionStrength;
    }
    // Dedicated stadium material slots (199..252), mapped one-to-one to the
    // canonical stadium profiles in slots 113..166. Apply physical
    // optical/material properties only here so source slots 0..112, terrain
    // mixers 113..145, paint/video/extra slots 146..198 and the Lab range stay
    // untouched for every scene.
    if (materials.size() > StadiumMaterialProfiles::kMaterialSlotLimit) {
        for (uint32_t base = StadiumMaterialProfiles::kMaterialBase;
             base < StadiumMaterialProfiles::kMaterialSlotLimit; ++base) {
            const ProceduralTextureEntry* profile =
                StadiumMaterialProfiles::entryForMaterialBase(base);
            if (!profile) continue;
            const uint32_t slot =
                StadiumMaterialProfiles::profileSlotForMaterialBase(base);
            MaterialProperties& mat = materials[base];
            const auto family = profile->family;
            mat.surfaceMappingMode =
                isOrganicOrNaturalFamily(family)
                    ? SurfaceMappingMode::SdfSurfaceFollowing
                    : SurfaceMappingMode::Triplanar;
            mat.mappingMode = false;
            mat.tessLevel = 1.0f;
            mat.tessMinLevel = 1.0f;
            mat.tessMaxLevel = 1.0f;
            mat.tessHeightScale = 0.0f;
            mat.ambientFactor = 0.27f;
            mat.specularStrength = 0.04f;   // dielectric F0 (~4%)
            mat.shininess = 24.0f;
            mat.roughnessFactor = 1.0f;
            mat.aoFactor = 1.0f;
            mat.useAO = true;
            mat.surfaceOpacity = 1.0f;
            mat.reflectionStrength = 0.0f;
            switch (slot) {
                case 113u: case 114u: case 115u: case 116u:
                    // cast/exposed/roof/kerb architectural concrete: matte
                    mat.ambientFactor = 0.26f;
                    mat.specularStrength = 0.035f;
                    mat.shininess = 20.0f;
                    break;
                case 117u: // concrete paving
                    mat.ambientFactor = 0.26f;
                    mat.specularStrength = 0.035f;
                    mat.shininess = 20.0f;
                    break;
                case 118u: // asphalt
                    mat.ambientFactor = 0.26f;
                    mat.specularStrength = 0.030f;
                    mat.shininess = 18.0f;
                    break;
                case 119u: // painted steel (dielectric paint coat)
                    mat.ambientFactor = 0.36f;
                    mat.roughnessFactor = 0.96f; mat.specularStrength = 0.055f;
                    mat.shininess = 30.0f; mat.reflectionStrength = 0.10f;
                    break;
                case 120u: // dark painted steel
                    mat.ambientFactor = 0.36f;
                    mat.roughnessFactor = 0.97f; mat.specularStrength = 0.050f;
                    mat.shininess = 26.0f; mat.reflectionStrength = 0.08f;
                    break;
                case 121u: // galvanised steel / structural metal
                    mat.ambientFactor = 0.38f;
                    mat.roughnessFactor = 0.88f; mat.specularStrength = 0.55f;
                    mat.shininess = 56.0f; mat.reflectionStrength = 0.40f;
                    break;
                case 122u: // weathered exterior metal
                    mat.ambientFactor = 0.36f;
                    mat.roughnessFactor = 0.96f; mat.specularStrength = 0.28f;
                    mat.shininess = 24.0f; mat.reflectionStrength = 0.18f;
                    break;
                case 123u: // polished stainless / handrail
                    mat.ambientFactor = 0.38f;
                    mat.roughnessFactor = 0.76f; mat.specularStrength = 0.72f;
                    mat.shininess = 90.0f; mat.reflectionStrength = 0.62f;
                    break;
                case 124u: // chrome
                    mat.ambientFactor = 0.38f;
                    mat.roughnessFactor = 0.60f; mat.specularStrength = 0.82f;
                    mat.shininess = 128.0f; mat.reflectionStrength = 0.82f;
                    break;
                case 125u: // architectural glass
                    mat.ambientFactor = 0.30f;
                    mat.surfaceOpacity = 0.34f; mat.roughnessFactor = 0.86f;
                    mat.specularStrength = 0.045f; mat.shininess = 120.0f;
                    mat.reflectionStrength = 0.62f;
                    break;
                case 126u: // clear glazing
                    mat.ambientFactor = 0.28f;
                    mat.surfaceOpacity = 0.24f; mat.roughnessFactor = 0.82f;
                    mat.specularStrength = 0.040f; mat.shininess = 140.0f;
                    mat.reflectionStrength = 0.52f;
                    break;
                case 127u: // acrylic roof panels (dedicated roof profile)
                    mat.ambientFactor = 0.28f;
                    mat.surfaceOpacity = 0.74f; mat.roughnessFactor = 0.78f;
                    mat.specularStrength = 0.045f; mat.shininess = 90.0f;
                    mat.reflectionStrength = 0.40f;
                    break;
                case 128u: // moulded polymer seats
                    mat.ambientFactor = 0.34f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.045f;
                    mat.shininess = 22.0f; mat.reflectionStrength = 0.06f;
                    break;
                case 129u: case 130u: case 131u: case 132u:
                    // paint / render / painted plaster (pre-light HSV pigment)
                    mat.ambientFactor = 0.26f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.045f;
                    mat.shininess = 24.0f; mat.reflectionStrength = 0.0f;
                    break;
                case 133u: case 162u: case 163u: case 164u: case 165u:
                case 166u: // LED display pixels (neutral + colour variants)
                    mat.ambientFactor = 0.34f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.040f;
                    mat.shininess = 24.0f; mat.reflectionStrength = 0.0f;
                    break;
                case 134u: // visible lamp emitter
                    mat.ambientFactor = 0.34f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.040f;
                    mat.shininess = 24.0f; mat.reflectionStrength = 0.0f;
                    break;
                case 149u: // glazed ceramic wall (sanitary fixtures)
                    mat.ambientFactor = 0.28f;
                    mat.roughnessFactor = 0.88f; mat.specularStrength = 0.050f;
                    mat.shininess = 60.0f; mat.reflectionStrength = 0.16f;
                    break;
                case 150u: // ceramic wall/floor tile (non-slip)
                    mat.ambientFactor = 0.28f;
                    mat.roughnessFactor = 0.90f; mat.specularStrength = 0.045f;
                    mat.shininess = 42.0f; mat.reflectionStrength = 0.12f;
                    break;
                case 151u: // interior terrazzo/linoleum floor
                    mat.ambientFactor = 0.28f;
                    mat.roughnessFactor = 0.88f; mat.specularStrength = 0.040f;
                    mat.shininess = 34.0f; mat.reflectionStrength = 0.08f;
                    break;
                case 152u: case 153u: // interior wall plaster / acoustic ceiling
                    mat.ambientFactor = 0.26f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.040f;
                    mat.shininess = 20.0f; mat.reflectionStrength = 0.0f;
                    break;
                case 154u: // painted goal frame
                    mat.ambientFactor = 0.34f;
                    mat.roughnessFactor = 0.94f; mat.specularStrength = 0.055f;
                    mat.shininess = 32.0f; mat.reflectionStrength = 0.08f;
                    break;
                case 155u: // goal net fibre
                    mat.ambientFactor = 0.32f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.030f;
                    mat.shininess = 16.0f; mat.reflectionStrength = 0.0f;
                    break;
                case 156u: // mirror
                    mat.ambientFactor = 0.38f;
                    mat.roughnessFactor = 0.48f; mat.specularStrength = 0.88f;
                    mat.shininess = 140.0f; mat.reflectionStrength = 0.92f;
                    break;
                case 157u: // lamp/floodlight housing
                    mat.ambientFactor = 0.36f;
                    mat.roughnessFactor = 0.94f; mat.specularStrength = 0.10f;
                    mat.shininess = 30.0f; mat.reflectionStrength = 0.10f;
                    break;
                case 135u: case 136u: case 137u: // finished / weathered wood
                    mat.ambientFactor = 0.28f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.040f;
                    mat.shininess = 26.0f; mat.reflectionStrength = 0.02f;
                    break;
                case 148u: case 158u: case 159u: case 160u: case 161u:
                    // woven upholstery fabric
                    mat.ambientFactor = 0.28f;
                    mat.roughnessFactor = 1.0f; mat.specularStrength = 0.030f;
                    mat.shininess = 14.0f; mat.reflectionStrength = 0.0f;
                    break;
                default:
                    // concrete/plaster/soil/rock/vegetation: matte dielectric
                    mat.specularStrength = 0.035f;
                    mat.shininess = 20.0f;
                    break;
            }
        }
    }
    // The source 99 (Metal_Panels_009) procedural profile is authored as the
    // stadium acrylic roof: translucent panel plates with strong seam/bump
    // normals. Material 99 is dedicated to that role.
    if (materials.size() > 99) {
        materials[99].surfaceOpacity = 0.66f;
        materials[99].reflectionStrength = std::max(materials[99].reflectionStrength, 0.35f);
        materials[99].roughnessFactor = 0.55f;
        materials[99].specularStrength = 0.75f;
        materials[99].shininess = 64.0f;
        materials[99].mappingMode = true;
        materials[99].tessLevel = 4.0f;
        materials[99].tessMinLevel = 4.0f;
        materials[99].tessMaxLevel = 16.0f;
        materials[99].tessHeightScale = 2.0f;
        materials[99].invertHeight = true;
        materials[99].surfaceMappingMode = SurfaceMappingMode::Triplanar;
    }
    // GPU-only secondary SDF patterns for the swept directional sphere test
    // objects. The primary SDF and its material index are stored in the octree;
    // these scale patterns are re-evaluated by the raymarcher every frame.
    // The block is skipped for export tables that do not allocate the app-only
    // video/pattern materials (patternMaterialBase == 0).
    if (patternMaterialBase > 0) {
        auto setPattern = [&](size_t offset, int type, const char* label) {
            const size_t index = patternMaterialBase + offset;
            if (index >= materials.size()) return;
            MaterialProperties& mat = materials[index];
            mat.displacementPattern = type;
            // Pattern 4 is the live animated 3D cell field: cells are solid,
            // the borders are carved gaps.
            mat.voronoiGeometric = (type == 4);
            // Catalogue examples demonstrate the secondary SDF as an
            // intersection against the primary swept-sphere SDF. Voronoi uses a
            // wider border gap so the carved cell gaps read clearly.
            mat.displacementPatternOperation = SecondarySdfOperation::Intersection;
            mat.displacementPatternDisplacement =
                (type == secondary_sdf::kVoronoi) ? 8.0f : 4.0f;
            mat.displacementPatternRepeat = 48.0f;
            mat.displacementSegmentTime = 0.0f;
            mat.displacementSegmentVelocity = glm::vec3(0.0f, 48.0f, 0.0f);
            mat.displacementSegmentIntensity = 1.0f;
            mat.displacementPatternRadius = 16.0f;
            mat.displacementPatternHeight = 36.0f;
            mat.displacementPatternTopRadius = type == secondary_sdf::kCone ? 0.0f : 16.0f;
            mat.displacementPatternVariation = 0.15f;
            mat.displacementPatternAxis = glm::vec3(0.0f, 1.0f, 0.0f);
            mat.displacementPatternAxisMode = 0;
            mat.displacementPatternCaps = true;
            mat.displacementStrength = 1.0f;
            mat.mappingMode = true;
            mat.textureIndex = 6; // neutral linoleum: pattern relief is readable
            mat.reflectionStrength = 0.05f;
            std::cout << "[SceneMaterialTable] material " << index
                      << " secondary SDF: " << label
                      << " (intersection)" << std::endl;
        };
        setPattern( 0u, secondary_sdf::kTriangles, "triangular scales");
        setPattern( 1u, secondary_sdf::kHexagons, "hexagonal scales");
        setPattern( 2u, secondary_sdf::kPerlin, "perlin noise");
        setPattern( 3u, secondary_sdf::kVoronoi, "voronoi cells");
        setPattern( 4u, secondary_sdf::kTetrahedron, "tetrahedron");
        setPattern( 5u, secondary_sdf::kCube, "cube");
        setPattern( 6u, secondary_sdf::kOctahedron, "octahedron");
        setPattern( 7u, secondary_sdf::kDodecahedron, "dodecahedron");
        setPattern( 8u, secondary_sdf::kIcosahedron, "icosahedron");
        setPattern( 9u, secondary_sdf::kSphere, "sphere");
        setPattern(10u, secondary_sdf::kCone, "cone");
        setPattern(11u, secondary_sdf::kCylinder, "cylinder");
        setPattern(12u, secondary_sdf::kStarIcosahedron,
                   "stellated icosahedron");
        setPattern(13u, secondary_sdf::kRidgedNoise, "ridged noise");
    }

    // Grass/foliage biome layers receive the weather/season foliage tint in
    // addition to their authored texture. Mark the two grass sources and the
    // grass-grass biome seam so SolidSurface can blend the tint by material
    // weight (the tree foliage uses Grass_001 as well).
    for (uint32_t index : {3u, 22u}) {
        if (index < materials.size()) materials[index].kind = MaterialKind::Foliage;
    }
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= materials.size()) continue;
        const bool primaryGrass = (mixer.primary == 3u || mixer.primary == 22u);
        const bool secondaryGrass = (mixer.secondary == 3u || mixer.secondary == 22u);
        if (primaryGrass && secondaryGrass) {
            materials[mixer.target].kind = MaterialKind::Foliage;
        }
    }

    // The rock biome seam layers must displace like the rock sources they
    // blend, otherwise the tessellation/bump detail drops out exactly at the
    // biome boundaries. Derive their layer indices from the mixer table so a
    // future texture import cannot desynchronise them.
    constexpr uint64_t kRockMask = (uint64_t{1} << 7) | (uint64_t{1} << 17) |
                                   (uint64_t{1} << 24) | (uint64_t{1} << 25);
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= materials.size()) continue;
        if (mixer.primary >= 64 || mixer.secondary >= 64) continue;
        const bool primaryRock = ((kRockMask >> mixer.primary) & 1ull) != 0ull;
        const bool secondaryRock = ((kRockMask >> mixer.secondary) & 1ull) != 0ull;
        if (!primaryRock || !secondaryRock) continue;
        MaterialProperties& mat = materials[mixer.target];
        mat.mappingMode = true;
        mat.tessLevel = 2.0f;
        mat.tessMinLevel = 2.0f;
        mat.tessMaxLevel = 16.0f;
        mat.tessHeightScale = 8.0f;
        mat.invertHeight = true;
        mat.reflectionStrength = 0.2f;
    }
    // Neutral automotive-studio blocker slots (287..291): clean smooth matte
    // / satin surfaces with no procedural texture, evaluated by the shared
    // automotive BRDF so the showroom never samples a noisy placeholder atlas.
    if (materials.size() > kStudioMaterialBase) {
        struct StudioInit { uint32_t slot; float r, g, b, rough, coat, coatRough; };
        static constexpr StudioInit kStudio[] = {
            {0u, 0.040f, 0.042f, 0.046f, 0.86f, 0.0f, 0.5f}, // cyclorama floor
            {1u, 0.080f, 0.083f, 0.090f, 0.90f, 0.0f, 0.5f}, // cyclorama wall
            {2u, 0.028f, 0.030f, 0.034f, 0.66f, 0.08f, 0.25f},// display plinth
            {3u, 0.14f, 0.145f, 0.155f, 0.50f, 0.10f, 0.18f}, // studio edge trim
            {4u, 0.020f, 0.021f, 0.023f, 0.35f, 0.50f, 0.10f}, // dark floor seam
        };
        for (const StudioInit& si : kStudio) {
            const uint32_t slot = kStudioMaterialBase + si.slot;
            if (slot >= materials.size()) continue;
            MaterialProperties& mat = materials[slot];
            mat.surfaceMappingMode = SurfaceMappingMode::Triplanar;
            mat.mappingMode = false;
            mat.tessLevel = 1.0f;
            mat.tessMinLevel = 1.0f;
            mat.tessMaxLevel = 1.0f;
            mat.tessHeightScale = 0.0f;
            mat.ambientFactor = 0.35f;
            mat.specularStrength = 0.5f;
            mat.shininess = 48.0f;
            mat.roughnessFactor = 1.0f;
            mat.aoFactor = 1.0f;
            mat.useAO = true;
            mat.surfaceOpacity = 1.0f;
            mat.kind = MaterialKind::Texture;
            mat.textureIndex = 7;
            mat.automotive.active = true;
            mat.automotive.albedo = glm::vec3(si.r, si.g, si.b);
            mat.automotive.metallic = 0.0f;
            mat.automotive.roughness = si.rough;
            mat.automotive.clearcoat = si.coat;
            mat.automotive.clearcoatRoughness = si.coatRough;
            mat.automotive.f0 = 0.04f;
            mat.automotive.transmission = 0.0f;
            mat.automotive.opacity = 1.0f;
            mat.automotive.thickness = 0.0f;
            mat.automotive.microVariation = 0.0f;
            mat.automotive.emission = glm::vec3(0.0f);
            mat.automotive.emissionIntensity = 0.0f;
        }
    }

    return materials;
}

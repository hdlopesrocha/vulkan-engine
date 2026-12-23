// CPU acceptance tests for the dedicated football-pitch SDF grass system:
// sceneConfiguration.pitchGrass resolution, dense mown blade dimensions /
// density, packed SDF parameter parity, analytic football markings, CPU
// bounds/scene determinism and the raised-line-free stadium model alignment.
//
// Build/run: scripts/test_football_stadium_pitch.sh

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/types/SdfContainer.hpp"
#include "src/geometry/sdf/types/SdfDefinition.hpp"
#include "src/geometry/sdf/types/SdfInstance.hpp"
#include "src/geometry/sdf/types/SdfMaterial.hpp"
#include "src/geometry/sdf/types/SdfPitchGrass.hpp"
#include "src/geometry/sdf/types/SdfPitchGrassConfig.hpp"
#include "src/geometry/sdf/types/SdfPrimitiveType.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void nearf(float a, float b, float tol, const std::string& what) {
    ++gChecks;
    if (!std::isfinite(a) || std::fabs(a - b) > tol) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (%.6f vs %.6f, tol %.6f)\n",
                     what.c_str(), a, b, tol);
    }
}

bool vecNear(const glm::vec3& a, const glm::vec3& b, float tol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol &&
           std::fabs(a.z - b.z) <= tol;
}

bool sameDefinition(const SdfDefinition& a, const SdfDefinition& b) {
    return a.prim == b.prim && a.op == b.op &&
           a.deformFlags == b.deformFlags && a.smoothK == b.smoothK &&
           a.params0 == b.params0 && a.params1 == b.params1;
}

bool sameMaterial(const SdfMaterial& a, const SdfMaterial& b) {
    return a.baseColor == b.baseColor && a.roughness == b.roughness &&
           a.metallic == b.metallic && a.opacity == b.opacity &&
           a.mode == b.mode && a.emission == b.emission &&
           a.emissionIntensity == b.emissionIntensity &&
           a.density == b.density && a.absorption == b.absorption &&
           a.scattering == b.scattering && a.tempScale == b.tempScale &&
           a.noiseScale == b.noiseScale && a.turbulence == b.turbulence &&
           a.riseSpeed == b.riseSpeed && a.textureLayer == b.textureLayer &&
           a.textureTiling == b.textureTiling;
}

bool sameInstance(const SdfInstance& a, const SdfInstance& b) {
    return a.position == b.position && a.scale == b.scale &&
           a.rotation == b.rotation && a.heightScale == b.heightScale &&
           a.radiusScale == b.radiusScale && a.intensity == b.intensity &&
           a.seed == b.seed && a.defIdx == b.defIdx &&
           a.matIdx == b.matIdx && a.containerIdx == b.containerIdx &&
           a.glyphIdx == b.glyphIdx && a.boundsMin == b.boundsMin &&
           a.boundsMax == b.boundsMax;
}

const geojson::Value* objectMember(const geojson::Value& object,
                                   const char* key) {
    if (!object.isObject()) return nullptr;
    for (const auto& [name, value] : object.object)
        if (name == key) return &value;
    return nullptr;
}

bool readNumber(const geojson::Value& object, const char* key, double& out) {
    return documentJsonReadNumber(object, key, out);
}

void testSceneConfigurationAndModel() {
    geojson::Value scene;
    std::string error;
    const bool parsed =
        geojson::parseFile("assets/scenes/football-stadium.vkscene", scene,
                           error);
    check(parsed, "football-stadium.vkscene parses: " + error);
    if (!parsed) return;
    const geojson::Value* configuration =
        objectMember(scene, "sceneConfiguration");
    check(configuration && configuration->isObject(),
          "scene has sceneConfiguration");
    if (!configuration) return;

    const SdfPitchGrassConfig cfg =
        SdfPitchGrass::configFromConfiguration(*configuration);
    check(cfg.enabled, "pitchGrass block resolves enabled");
    nearf(cfg.length, 105.0f, 1.0e-4f, "pitchGrass length 105 m");
    nearf(cfg.width, 68.0f, 1.0e-4f, "pitchGrass width 68 m");
    nearf(cfg.surfaceY, 0.1f, 1.0e-4f, "pitchGrass surfaceY matches pitchTopY");
    check(cfg.bladeLengthMin >= 0.024f && cfg.bladeLengthMax <= 0.046f &&
              cfg.bladeLengthMin <= cfg.bladeLengthMax,
          "blade length is mown football turf range 25-45 mm");
    check(cfg.bladeWidthMin >= 0.0029f && cfg.bladeWidthMax <= 0.0052f &&
              cfg.bladeWidthMin <= cfg.bladeWidthMax,
          "blade width is 3-5 mm");
    check(cfg.bladesPerCell >= 32 && cfg.bladesPerCell <= 64,
          "32-64+ thick blades per repetition cell");
    check(cfg.cellSize >= 0.10f && cfg.cellSize <= 0.20f,
          "cell size is 10-20 cm");
    nearf(cfg.coverage, 1.0f, 1.0e-4f, "full turf coverage");
    nearf(cfg.mowingStripeWidth, 5.25f, 1.0e-4f,
          "mowing stripe width 5.25 m");
    nearf(cfg.greenVariation, 0.12f, 1.0e-4f, "green variation configured");
    nearf(cfg.lineWidth, 0.12f, 1.0e-4f, "painted line width 12 cm");
    nearf(cfg.lineWear, 0.22f, 1.0e-4f, "painted line wear configured");
    check(cfg.lineColor.r > 0.8f && cfg.lineColor.g > 0.8f &&
              cfg.lineColor.b > 0.75f,
          "line paint colour is white");
    check(cfg.windMaxLean > 0.0f && cfg.windGain > 0.0f,
          "subtle wind configured");
    check(cfg.lodNear > 0.0f && cfg.lodFar > cfg.lodNear,
          "near/far blade LOD configured");

    const float density = SdfPitchGrass::bladeDensityPerSquareMeter(cfg);
    check(density > 1000.0f && density < 6000.0f,
          "dense mown turf > 1000 blades/m^2 (" +
              std::to_string(density) + ")");
    nearf(density, 3072.0f, 4.0f,
          "48 blades / 0.125 m cell = 3072 blades/m^2");

    // Deterministic parsing and packing.
    const SdfPitchGrassConfig cfg2 =
        SdfPitchGrass::configFromConfiguration(*configuration);
    const SdfDefinition defA = SdfPitchGrass::makeDefinition(cfg);
    const SdfDefinition defB = SdfPitchGrass::makeDefinition(cfg2);
    check(sameDefinition(defA, defB),
          "definition packing is deterministic");
    check(SdfPitchGrass::makeMaterial(cfg).baseColor ==
              SdfPitchGrass::makeMaterial(cfg2).baseColor &&
              SdfPitchGrass::makeMaterial(cfg).roughness ==
                  SdfPitchGrass::makeMaterial(cfg2).roughness,
          "material packing is deterministic");

    // Model alignment: no raised line SDFs, pitch box preserved, policy on.
    geojson::Value model;
    std::string modelError;
    const bool modelLoaded = geojson::parseFile(
        "assets/models/stadium/football-stadium.vkmodel", model, modelError);
    check(modelLoaded, "football-stadium.vkmodel parses: " + modelError);
    if (!modelLoaded) return;
    const geojson::Value* program = objectMember(model, "program");
    check(program && program->isObject(), "stadium model has program");
    if (!program) return;
    const std::string programText = documentJsonString(*program);
    check(programText.find("lineX") == std::string::npos &&
              programText.find("lineZ") == std::string::npos &&
              programText.find("\"torus\"") == std::string::npos,
          "stadium model has no raised white line SDF geometry");
    check(programText.find("pitchHalfX") != std::string::npos &&
              programText.find("pitchHalfZ") != std::string::npos &&
              programText.find("pitchTopY") != std::string::npos,
          "stadium model retains the pitch box constants/surface");
    const geojson::Value* constants = objectMember(*program, "constants");
    double halfX = 0.0, halfZ = 0.0, topY = 0.0;
    check(constants && readNumber(*constants, "pitchHalfX", halfX) &&
              readNumber(*constants, "pitchHalfZ", halfZ) &&
              readNumber(*constants, "pitchTopY", topY),
          "stadium pitch constants readable");
    nearf(static_cast<float>(halfX), cfg.length * 0.5f, 1.0e-4f,
          "model pitchHalfX matches pitchGrass length");
    nearf(static_cast<float>(halfZ), cfg.width * 0.5f, 1.0e-4f,
          "model pitchHalfZ matches pitchGrass width");
    nearf(static_cast<float>(topY), cfg.surfaceY, 1.0e-4f,
          "model pitchTopY matches pitchGrass surfaceY");
    const geojson::Value* policy = objectMember(*program, "graphicsPolicy");
    std::string grassMode;
    bool vegetation = false;
    check(policy && documentJsonReadString(*policy, "grassMode", grassMode) &&
              grassMode == "sdf" &&
              documentJsonReadBool(*policy, "vegetation", vegetation) &&
              vegetation,
          "stadium graphicsPolicy enables SDF grass");
}

void testDefinitionMaterialAndPacking() {
    SdfPitchGrassConfig cfg;
    cfg.enabled = true;
    SdfPitchGrass::sanitize(cfg);
    const SdfDefinition def = SdfPitchGrass::makeDefinition(cfg);
    check(sizeof(SdfDefinition) == 48,
          "SdfDefinition 48-byte layout unchanged");
    check(sizeof(SdfMaterial) == 96,
          "SdfMaterial 96-byte layout unchanged");
    check(def.prim == SdfPrimitiveType::PitchGrass &&
              static_cast<uint32_t>(def.prim) == 14u,
          "PitchGrass primitive id is 14");
    check(def.op == SdfOpType::Union && def.deformFlags == 0u,
          "PitchGrass is an undeformed union primitive");
    nearf(def.params0.x, 52.5f, 1.0e-4f, "params0.x half length");
    nearf(def.params0.y, 34.0f, 1.0e-4f, "params0.y half width");
    nearf(def.params0.z, 0.045f, 1.0e-5f, "params0.z max blade length");
    nearf(def.params0.w, 0.125f, 1.0e-5f, "params0.w cell size");
    nearf(def.params1.x, 0.0025f, 1.0e-6f,
          "params1.x max blade radius = 5 mm / 2");

    const SdfPitchGrassConfig decoded = SdfPitchGrass::decodePacked(def);
    nearf(decoded.length, cfg.length, 1.0e-3f, "packed length round-trip");
    nearf(decoded.width, cfg.width, 1.0e-3f, "packed width round-trip");
    nearf(decoded.bladeLengthMax, cfg.bladeLengthMax, 1.0e-5f,
          "packed max blade length round-trip");
    nearf(decoded.bladeLengthMin, cfg.bladeLengthMin, 5.0e-4f,
          "packed min blade length quantised round-trip");
    nearf(decoded.bladeWidthMax, cfg.bladeWidthMax, 1.0e-5f,
          "packed max blade width round-trip");
    nearf(decoded.bladeWidthMin, cfg.bladeWidthMin, 2.0e-4f,
          "packed min blade width quantised round-trip");
    check(decoded.bladesPerCell == 48, "packed bladesPerCell round-trip");
    nearf(decoded.coverage, 1.0f, 1.0e-2f, "packed coverage round-trip");
    nearf(decoded.cellSize, cfg.cellSize, 1.0e-5f,
          "packed cell size round-trip");
    nearf(decoded.mowingStripeWidth, cfg.mowingStripeWidth, 0.051f,
          "packed stripe width quantised round-trip");
    nearf(decoded.greenVariation, cfg.greenVariation, 0.002f,
          "packed green variation quantised round-trip");
    nearf(decoded.lineWidth, cfg.lineWidth, 0.0011f,
          "packed line width quantised round-trip");
    nearf(decoded.lineWear, cfg.lineWear, 0.004f,
          "packed line wear quantised round-trip");
    nearf(decoded.windMaxLean, cfg.windMaxLean, 0.0026f,
          "packed wind lean quantised round-trip");
    nearf(decoded.windGain, cfg.windGain, 0.00026f,
          "packed wind gain quantised round-trip");
    nearf(decoded.lodNear, cfg.lodNear, 0.26f,
          "packed LOD near quantised round-trip");
    nearf(decoded.lodFar, cfg.lodFar, 1.01f,
          "packed LOD far quantised round-trip");

    const SdfMaterial mat = SdfPitchGrass::makeMaterial(cfg);
    check(mat.mode == SdfMaterialType::Surface,
          "pitch material is a surface");
    check(vecNear(glm::vec3(mat.baseColor), cfg.stripeColorLight, 1.0e-5f),
          "material baseColor carries light stripe green");
    check(vecNear(mat.emission, cfg.stripeColorDark, 1.0e-5f),
          "material emission carries dark stripe green");
    check(vecNear(glm::vec3(mat.density, mat.absorption, mat.scattering),
                  cfg.lineColor, 1.0e-5f),
          "material density/absorption/scattering carry line paint RGB");
    nearf(mat.roughness, cfg.turfRoughness, 1.0e-5f,
          "material roughness carries turf roughness");
    check(mat.turbulence == 0.0f && mat.opacity == 1.0f &&
              mat.metallic == 0.0f && mat.textureLayer < 0.0f,
          "pitch material keeps volumetric/skip radius fields neutral");
}

void testMarkingsAndStripes() {
    SdfPitchGrassConfig cfg;
    cfg.enabled = true;
    SdfPitchGrass::sanitize(cfg);

    auto onLine = [&](float x, float z, const std::string& what) {
        const float m = SdfPitchGrass::lineMask(x, z, cfg);
        check(m > 0.60f, what + " painted (mask " + std::to_string(m) + ")");
    };
    auto offLine = [&](float x, float z, const std::string& what) {
        const float m = SdfPitchGrass::lineMask(x, z, cfg);
        check(m < 1.0e-4f, what + " unpainted (mask " +
                               std::to_string(m) + ")");
    };

    onLine(0.0f, 34.0f, "touchline +Z");
    onLine(0.0f, -34.0f, "touchline -Z");
    onLine(52.5f, 0.0f, "goal line +X");
    onLine(-52.5f, 10.0f, "goal line -X");
    onLine(0.0f, 10.0f, "halfway line");
    onLine(9.15f, 0.0f, "centre circle ring +X");
    onLine(0.0f, -9.15f, "centre circle ring -Z");
    onLine(0.0f, 0.0f, "centre spot");
    onLine(36.0f, 0.0f, "penalty box front +X");
    onLine(45.0f, 20.16f, "penalty box side +Z");
    onLine(45.0f, -20.16f, "penalty box side -Z");
    onLine(-36.0f, 0.0f, "penalty box front -X");
    onLine(47.0f, 0.0f, "six-yard box front +X");
    onLine(50.0f, 9.16f, "six-yard box side +Z");
    onLine(-47.0f, -5.0f, "six-yard box front -X");
    onLine(41.5f, 0.0f, "penalty spot +X");
    onLine(-41.5f, 0.0f, "penalty spot -X");
    onLine(41.5f - 9.15f, 0.0f, "penalty arc apex +X (outside box)");
    onLine(41.5f - 9.15f * 0.70710678f, 9.15f * 0.70710678f,
           "penalty arc diagonal");
    onLine(52.5f - 0.70710678f, 34.0f - 0.70710678f,
           "corner arc +X +Z");
    onLine(-52.5f + 0.70710678f, -34.0f + 0.70710678f,
           "corner arc -X -Z");

    // Penalty arc ring inside the penalty box must NOT be painted.
    offLine(41.5f + 9.15f, 0.0f, "penalty arc continuation inside box");
    // Standard off-line points.
    offLine(-26.25f, 8.0f, "open turf between halfway and box");
    offLine(40.0f, 12.0f, "inside penalty box open turf");
    offLine(4.0f, 4.0f, "inside centre circle open turf");
    offLine(20.0f, 8.0f, "open turf in own half");
    // Centre spot/penalty spot radius boundaries.
    check(SdfPitchGrass::lineMask(0.10f, 0.0f, cfg) > 0.6f,
          "centre spot extends to 0.15 m radius");
    check(SdfPitchGrass::lineMask(0.25f, 0.0f, cfg) < 0.05f,
          "centre spot ends outside 0.15 m radius");

    // Mask bounds and determinism across a grid.
    bool maskRangeOk = true;
    bool deterministic = true;
    for (int iz = -20; iz <= 20; ++iz) {
        for (int ix = -30; ix <= 30; ++ix) {
            const float x = ix * 1.7f;
            const float z = iz * 1.6f;
            const float m = SdfPitchGrass::lineMask(x, z, cfg);
            if (!(m >= 0.0f && m <= 1.0f) || !std::isfinite(m))
                maskRangeOk = false;
            if (m != SdfPitchGrass::lineMask(x, z, cfg))
                deterministic = false;
        }
    }
    check(maskRangeOk, "line mask in [0,1] across pitch samples");
    check(deterministic, "line mask deterministic");

    // Wear reduces average paint on line samples.
    SdfPitchGrassConfig worn = cfg;
    worn.lineWear = 0.8f;
    SdfPitchGrass::sanitize(worn);
    float cleanSum = 0.0f;
    float wornSum = 0.0f;
    for (int i = -16; i <= 16; ++i) {
        const float x = i * 2.5f;
        cleanSum += SdfPitchGrass::lineMask(x, 34.0f, cfg);
        wornSum += SdfPitchGrass::lineMask(x, 34.0f, worn);
    }
    check(wornSum <= cleanSum && wornSum < cleanSum * 0.96f,
          "line wear breaks up paint coverage (clean " +
              std::to_string(cleanSum) + ", worn " +
              std::to_string(wornSum) + ")");

    // Mowing stripes alternate every 5.25 m along X.
    nearf(SdfPitchGrass::stripeFactor(-52.5f, cfg), 0.0f, 1.0e-6f,
          "first mowing stripe light");
    nearf(SdfPitchGrass::stripeFactor(-52.5f + 5.25f, cfg), 1.0f, 1.0e-6f,
          "second mowing stripe dark");
    nearf(SdfPitchGrass::stripeFactor(-52.5f + 10.5f, cfg), 0.0f, 1.0e-6f,
          "third mowing stripe light");
    check(vecNear(SdfPitchGrass::stripeColor(-52.5f, cfg),
                  cfg.stripeColorLight, 1.0e-6f) &&
              vecNear(SdfPitchGrass::stripeColor(-47.25f, cfg),
                      cfg.stripeColorDark, 1.0e-6f),
          "stripe colours alternate light/dark");
}

void testSceneBoundsAndDeterminism() {
    SdfPitchGrassConfig cfg;
    cfg.enabled = true;
    SdfPitchGrass::sanitize(cfg);
    const float baseY = cfg.surfaceY + cfg.baseLift;
    const sdf_gpu::SdfScene scene =
        SdfPitchGrass::buildScene(cfg, cfg.surfaceY);
    check(scene.definitions().size() == 1u,
          "pitch scene has one definition");
    check(scene.materials().size() == 1u,
          "pitch scene has one material");
    check(scene.containers().size() == 1u,
          "pitch scene has one container");
    check(scene.instances().size() == 1u,
          "pitch scene has one pitch instance");
    if (scene.instances().empty() || scene.definitions().empty() ||
        scene.containers().empty())
        return;
    const SdfDefinition& def = scene.definitions()[0];
    const SdfInstance& inst = scene.instances()[0];
    const SdfContainer& container = scene.containers()[0];
    check(def.prim == SdfPrimitiveType::PitchGrass,
          "scene definition is PitchGrass");
    nearf(inst.position.x, 0.0f, 1.0e-6f, "pitch centered X");
    nearf(inst.position.z, 0.0f, 1.0e-6f, "pitch centered Z");
    nearf(inst.position.y, baseY, 1.0e-6f,
          "pitch surface lifted above octree box");
    check(baseY > cfg.surfaceY && baseY - cfg.surfaceY <= 0.01f,
          "turf base lift keeps painted field flush and in front");
    nearf(inst.seed, cfg.seed, 1.0e-3f, "instance carries pitch seed");
    nearf(inst.scale, 1.0f, 1.0e-6f, "pitch scale is real meters (1.0)");

    // CPU bounds: finite pitch rectangle, slab + blade height, tiny padding.
    check(inst.boundsMin.x <= -52.5f && inst.boundsMax.x >= 52.5f,
          "bounds cover 105 m pitch length");
    check(inst.boundsMin.z <= -34.0f && inst.boundsMax.z >= 34.0f,
          "bounds cover 68 m pitch width");
    check(inst.boundsMin.y <= baseY - SdfPitchGrass::kSlabThickness &&
              inst.boundsMax.y >= baseY + cfg.bladeLengthMax,
          "bounds cover turf slab and blade tips");
    check(inst.boundsMax.x < 52.5f + 0.05f &&
              inst.boundsMax.z < 34.0f + 0.05f,
          "bounds stay tight (no generic noise inflation)");
    check(container.boundsMin.x <= inst.boundsMin.x &&
              container.boundsMin.y <= inst.boundsMin.y &&
              container.boundsMin.z <= inst.boundsMin.z &&
              container.boundsMax.x >= inst.boundsMax.x &&
              container.boundsMax.y >= inst.boundsMax.y &&
              container.boundsMax.z >= inst.boundsMax.z,
          "container encloses pitch instance bounds");
    check((container.flags & kSdfContainerFlagsText) != 0u,
          "opaque pitch container skips smoke march dither");
    check(scene.cells().size() == 1u && scene.indices().size() == 1u,
          "single-container pitch grid has one cell/instance index");

    // Tight bounds ignore material turbulence (no noise padding path).
    SdfDefinition customDef = def;
    customDef.params0 = glm::vec4(10.0f, 5.0f, 0.04f, 0.125f);
    sdf_gpu::SdfScene probeScene;
    probeScene.addDefinition(customDef);
    SdfMaterial roughMat = SdfPitchGrass::makeMaterial(cfg);
    roughMat.turbulence = 1.0f;
    probeScene.addMaterial(roughMat);
    SdfInstance probeInst = inst;
    probeInst.position = glm::vec3(0.0f);
    const BoundingBox customBounds =
        probeScene.computeInstanceBounds(probeInst);
    nearf(customBounds.getMax().x, 10.01f, 2.0e-3f,
          "PitchGrass bounds half X = params0.x + 1 cm pad");
    nearf(customBounds.getMax().z, 5.01f, 2.0e-3f,
          "PitchGrass bounds half Z = params0.y + 1 cm pad");
    nearf(customBounds.getMax().y, 0.05f, 2.0e-3f,
          "PitchGrass bounds half Y = max(blade length, slab) + pad");

    // Deterministic rebuild.
    const sdf_gpu::SdfScene scene2 =
        SdfPitchGrass::buildScene(cfg, cfg.surfaceY);
    check(scene2.definitions().size() == 1u &&
              sameDefinition(scene2.definitions()[0], def) &&
              sameMaterial(scene2.materials()[0], scene.materials()[0]) &&
              sameInstance(scene2.instances()[0], inst),
          "pitch scene rebuild is deterministic");
    check(scene2.containers().size() == 1u &&
              scene2.containers()[0].boundsMin == container.boundsMin &&
              scene2.containers()[0].boundsMax == container.boundsMax &&
              scene2.containers()[0].flags == container.flags,
          "pitch container is deterministic");

    // Merging with another vegetation/pitch scene rebases defs/mats/
    // containers and rebuilds the cell/index arrays deterministically.
    sdf_gpu::SdfScene merged = sdf_gpu::SdfScene::merge(scene, scene);
    merged.rebuild();
    check(merged.definitions().size() == 2u &&
              merged.materials().size() == 2u &&
              merged.containers().size() == 2u &&
              merged.instances().size() == 2u &&
              merged.cells().size() == 2u && merged.indices().size() == 2u,
          "merged pitch scenes rebase definitions/materials/containers");
    if (merged.instances().size() == 2u) {
        check(merged.instances()[0].defIdx == 0u &&
                  merged.instances()[1].defIdx == 1u &&
                  merged.instances()[1].matIdx == 1u &&
                  merged.instances()[1].containerIdx == 1u &&
                  merged.definitions()[1].prim == SdfPrimitiveType::PitchGrass,
              "merged pitch instance indices rebase correctly");
    }
    check(merged.containers().size() == 2u &&
              (merged.containers()[0].flags & kSdfContainerFlagsText) != 0u &&
              (merged.containers()[1].flags & kSdfContainerFlagsText) != 0u,
          "merged pitch containers preserve opaque no-dither flag");

    SdfPitchGrassConfig disabled = cfg;
    disabled.enabled = false;
    const sdf_gpu::SdfScene empty =
        SdfPitchGrass::buildScene(disabled, cfg.surfaceY);
    check(empty.containers().empty() && empty.instances().empty(),
          "disabled pitchGrass builds an empty scene");

    // Sanitization clamps unrealistic values into shader-supported ranges.
    SdfPitchGrassConfig bad;
    bad.enabled = true;
    bad.bladeLengthMax = 3.0f;
    bad.bladeWidthMax = 0.5f;
    bad.bladesPerCell = 999;
    bad.cellSize = 0.001f;
    bad.coverage = 3.0f;
    bad.lineWidth = 2.0f;
    SdfPitchGrass::sanitize(bad);
    check(bad.bladeLengthMax <= 0.20f && bad.bladeWidthMax <= 0.02f &&
              bad.bladesPerCell <= SdfPitchGrass::kMaxBladesPerCell &&
              bad.cellSize >= 0.06f && bad.coverage <= 1.0f &&
              bad.lineWidth <= 0.50f,
          "sanitize clamps pitch parameters to supported ranges");
}

} // namespace

int main() {
    testSceneConfigurationAndModel();
    testDefinitionMaterialAndPacking();
    testMarkingsAndStripes();
    testSceneBoundsAndDeterminism();
    std::printf("football stadium pitch test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}

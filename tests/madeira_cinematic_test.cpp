// CPU contract test for the Madeira river cinematic: scene document, tropical
// environment, deterministic Animation Studio project/camera path, banner
// overlay, real Ribeira da Janela projection, DEM clearance profile, OSM
// woodland density and autotest selection/readiness helpers.
//
// Build/run: scripts/test_madeira_cinematic.sh (no Vulkan device or window).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/app/controllers/MadeiraCinematicProject.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/geodata/UtmProjection.hpp"
#include "src/world/scenes/MadeiraCinematicRiver.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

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

bool nearf(float a, float b, float eps = 1.0e-3f) {
    return std::fabs(a - b) <= eps;
}

bool nearVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-3f) {
    return nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps) &&
           nearf(a.z, b.z, eps);
}

// Terrain height (metres) sampled bilinearly from the Copernicus GLO-30 DSM
// (UTM 28N, 200 m grid) under the camera position track at every frame i/30 s
// for i = 0..240. Generated from the same three staged GeoTIFF tiles as the
// scene (see docs/specs/madeira-river-cinematic.md). Used as a cached DEM
// profile so the CPU test can assert terrain clearance without GDAL.
const float kTerrainHeights[241] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 46.0f, 309.2f, 420.4f,
    392.0f, 348.0f, 376.3f, 423.3f, 566.7f, 644.9f, 613.2f, 597.2f, 602.1f, 604.5f,
    642.3f, 683.1f, 713.2f, 691.8f, 786.8f, 889.9f, 957.1f, 891.1f, 909.6f, 990.8f,
    1037.9f, 1048.8f, 1051.0f, 1088.8f, 1158.1f, 1166.6f, 1122.1f, 1129.7f, 1105.5f, 988.8f,
    884.8f, 794.2f, 740.1f, 744.7f, 784.1f, 813.3f, 809.2f, 863.8f, 862.6f, 810.8f,
    733.5f, 732.6f, 724.5f, 720.4f, 705.9f, 692.8f, 682.5f, 665.8f, 639.9f, 606.1f,
    566.7f, 530.0f, 494.9f, 464.0f, 438.3f, 431.2f, 427.0f, 425.2f, 426.7f, 428.8f,
    431.1f, 433.2f, 418.0f, 403.7f, 390.2f, 377.3f, 370.4f, 365.6f, 360.0f, 353.7f,
    348.8f, 354.7f, 359.4f, 362.8f, 364.9f, 361.2f, 355.6f, 348.3f, 339.8f, 328.4f,
    316.2f, 307.3f, 301.2f, 295.2f, 291.2f, 288.8f, 286.3f, 283.7f, 280.9f, 278.1f,
    275.1f, 274.7f, 274.7f, 274.6f, 274.3f, 274.0f, 273.7f, 273.4f, 273.1f, 273.0f,
    275.3f, 278.8f, 282.3f, 285.9f, 289.5f, 293.2f, 297.0f, 300.9f, 304.8f, 308.8f,
    312.9f, 308.5f, 304.3f, 300.4f, 296.7f, 293.0f, 289.4f, 285.9f, 282.4f, 279.7f,
    278.0f, 276.6f, 275.1f, 273.5f, 272.1f, 270.8f, 269.7f, 268.6f, 267.7f, 266.7f,
    265.8f, 264.8f, 263.9f, 262.8f, 261.7f, 260.4f, 259.0f, 257.4f, 255.6f, 253.5f,
    251.2f, 251.2f, 251.0f, 250.8f, 250.3f, 249.7f, 249.0f, 248.1f, 247.0f, 245.8f,
    244.4f, 242.8f, 241.1f, 239.2f, 237.2f, 235.1f, 232.8f, 232.4f, 232.5f, 232.3f,
    232.0f, 231.6f, 230.9f, 230.3f, 231.5f, 232.6f, 233.4f, 234.1f, 234.7f, 235.2f,
    235.5f,
};

float pointSegmentDistance(const glm::vec2& p, const glm::vec2& a,
                           const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    if (len2 <= 1.0e-8f) return glm::distance(p, a);
    const float t = std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
    return glm::distance(p, a + ab * t);
}

float distanceToPolyline(const glm::vec2& p,
                         const std::vector<glm::vec2>& line) {
    float best = 1.0e30f;
    for (size_t i = 0; i + 1 < line.size(); ++i)
        best = std::min(best, pointSegmentDistance(p, line[i], line[i + 1]));
    return best;
}

float evaluateFloat(const AnimationSequence& seq, const char* id, double time) {
    AnimationValue value;
    if (!seq.evaluateTrack(id, time, value)) return -99999.0f;
    return value.component(0);
}

glm::vec3 evaluateVec3(const AnimationSequence& seq, const char* id,
                       double time) {
    AnimationValue value;
    if (!seq.evaluateTrack(id, time, value)) return glm::vec3(-99999.0f);
    return value.vec3();
}

bool allRenderOverridesMinusOne(const RenderSettings& rs) {
    return rs.overrideRaycastPixelSize == -1 && rs.overrideSdfMaxSteps == -1 &&
           rs.overrideSdfSmokeSamples == -1 && rs.overrideShadowMaxSteps == -1 &&
           rs.overrideVegetationRenderScalePercent == -1 &&
           rs.overrideCloudRaymarchSteps == -1 &&
           rs.overrideCloudLightSteps == -1 && rs.overrideReflections == -1 &&
           rs.overrideRefractions == -1 && rs.overrideShadows == -1 &&
           rs.overrideClouds == -1 && rs.overrideVegetation == -1 &&
           rs.overrideRayMarching == -1;
}

void testSceneDocument() {
    SceneDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "scene document library loads: " + error);
    check(library.documents().size() >= 29,
          "built-in scene documents include Madeira river cinematic (" +
              std::to_string(library.documents().size()) + " loaded)");
    check(std::string(scene::kMadeiraRiverCinematicType) ==
              "madeira-river-cinematic",
          "Madeira river cinematic scene type id constant");

    const SceneDocument* document =
        library.findByType("madeira-river-cinematic");
    check(document != nullptr, "madeira-river-cinematic document present");
    if (!document) return;
    std::string validationError;
    check(document->validate(&validationError),
          "scene document validates: " + validationError);
    check(document->formatVersion == SceneDocument::kFormatVersion,
          "scene document version current");
    check(document->worldSize == 262144.0f && document->chunkSize == 200.0f,
          "scene document 262144 m root / 200 m chunk");
    check(document->seed == 20261223ull, "scene document deterministic seed");
    check(document->displayName == "Madeira River Cinematic" &&
              document->category == "Cinematics" && document->editable &&
              !document->testShapePicker && !document->musicReactive &&
              !document->globalForest && document->sceneForest,
          "scene presentation flags: Cinematics, editable, scene-local forest");
    check(document->camera.valid &&
              nearVec3(document->camera.position,
                       glm::vec3(-25000.0f, 7600.0f, 31500.0f), 0.5f) &&
              nearf(document->camera.farPlane, 180000.0f, 1.0f),
          "scene initial camera matches the aerial establishing key");
    check(document->lights.size() == 1 &&
              document->lights[0].type ==
                  SceneDocumentLight::Type::Directional &&
              document->lights[0].name == "Subtropical Afternoon Sun",
          "one authored subtropical afternoon sun");

    check(document->configString("sceneKind", "") == "satellite-dem",
          "scene uses satellite-dem terrain kind");
    check(document->configString("site", "") == "Madeira",
          "scene site is Madeira");
    check(document->configString("georeference", "") ==
              "assets/geo/madeira.vkgeo",
          "scene points at Madeira georeference");
    check(nearf(document->configFloat("painterScale", 0.0f), 1.0f, 1.0e-5f),
          "scene uses real-world painterScale 1.0");
    check(document->configBool("forest.enabled", false) ||
              [&] {
                  const geojson::Value* forest =
                      document->configMember("forest");
                  bool enabled = false;
                  double trees = 0.0;
                  return forest && forest->isObject() &&
                         documentJsonReadBool(*forest, "enabled", enabled) &&
                         enabled &&
                         documentJsonReadNumber(*forest, "treesPerFamily",
                                                trees) &&
                         trees >= 1000.0;
              }(),
          "scene enables dense OSM scene forest with a memory-safe budget");
    const geojson::Value* cinematic =
        document->configMember("madeiraCinematic");
    std::string riverName;
    double tropical = 0.0, banana = 0.0, riparian = 0.0;
    double minOffset = 0.0, maxOffset = 0.0;
    check(cinematic && cinematic->isObject() &&
              documentJsonReadString(*cinematic, "riverName", riverName) &&
              riverName == "Ribeira da Janela" &&
              documentJsonReadNumber(*cinematic, "tropicalTrees", tropical) &&
              documentJsonReadNumber(*cinematic, "bananaPlants", banana) &&
              documentJsonReadNumber(*cinematic, "riparianTrees", riparian) &&
              tropical > 0.0 && banana > 0.0 && riparian > 0.0 &&
              documentJsonReadNumber(*cinematic, "minOffsetMeters", minOffset) &&
              documentJsonReadNumber(*cinematic, "maxOffsetMeters", maxOffset) &&
              minOffset >= 28.0 && maxOffset > minOffset,
          "madeiraCinematic config: Ribeira da Janela foreground counts/offets");

    check(document->dynamicLayers.size() == 12,
          "12 declared layers (3 tropical foreground + 9 scene forest)");
    check(document->dynamicLayers.size() >= 12 &&
              document->dynamicLayers[0].id == 12 &&
              document->dynamicLayers[0].name ==
                  "Madeira Tropical Canopy" &&
              document->dynamicLayers[0].role == "vegetation" &&
              document->dynamicLayers[1].id == 13 &&
              document->dynamicLayers[1].name == "Madeira Banana Plants" &&
              document->dynamicLayers[2].id == 14 &&
              document->dynamicLayers[2].name == "Madeira Riverbank Trees",
          "tropical foreground layers precede the scene-forest tail");
    std::set<int> forestIds;
    for (size_t i = 3; i < document->dynamicLayers.size(); ++i) {
        const SceneDocumentLayer& layer = document->dynamicLayers[i];
        if (layer.role == "scene-forest") forestIds.insert(layer.id);
    }
    check(forestIds == std::set<int>({3, 4, 5, 6, 7, 8, 9, 10, 11}),
          "nine canonical scene-forest layers preserved");
    check(document->assets.assets.size() == 2,
          "scene manifest lists the two OSM assets");
    bool hasForestAsset = false, hasWaterAsset = false;
    for (const AnimationAsset& asset : document->assets.assets) {
        if (asset.key == "madeira_forest" &&
            asset.path == "assets/osm/forest/madeira_forest.geojson" &&
            asset.type == "osm-forest")
            hasForestAsset = true;
        if (asset.key == "madeira_water" &&
            asset.path == "assets/osm/water/madeira_water.geojson" &&
            asset.type == "osm-water")
            hasWaterAsset = true;
    }
    check(hasForestAsset && hasWaterAsset,
          "asset manifest references Madeira OSM woodland and water");
    std::set<std::string> features(document->requiredFeatures.begin(),
                                   document->requiredFeatures.end());
    for (const char* required :
         {"scene-document-v1", "gdal-satellite-dem", "osm-forest",
          "osm-water", "scene-forest", "madeira-cinematic-vegetation",
          "cinematic-camera"}) {
        check(features.count(required) == 1,
              std::string("required feature declared: ") + required);
    }
    check(document->weatherProfile.profileId == "mediterranean" &&
              document->weatherProfile.enabled,
          "default climate profile stays Mediterranean for library invariants");
    check(nearf(document->weatherSimulation.startHour, 15.0f, 1.0e-3f) &&
              document->weatherSimulation.startMonth == 6 &&
              document->weatherSimulation.startDay == 21,
          "weather simulation seeded to summer afternoon");

    const std::string text = document->serialize();
    SceneDocument loaded;
    std::string parseError;
    check(loaded.deserialize(text, &parseError),
          "scene document round-trips: " + parseError);
    check(loaded.serialize() == text,
          "canonical scene serialization stable");
    check(loaded.contentHash() == document->contentHash(),
          "scene document content hash stable");
    check(!document->containsForbiddenState(),
          "scene document contains no generated octree/GPU state");
    check(document->validateWeatherProfileAvailability("assets/scenes",
                                                       &error, nullptr),
          "scene weather profile resolves: " + error);

    GeoReferenceDocument geo;
    check(geo.loadFromFile("assets/geo/madeira.vkgeo", &error),
          "Madeira georeference loads: " + error);
    check(geo.site == "Madeira" && geo.utmZone == 28 &&
              geo.centerEasting == 333000.0 &&
              geo.centerNorthing == 3626500.0 &&
              geo.extentX == 56000.0 && geo.extentZ == 44000.0 &&
              geo.mapRootSize == 262144.0 && geo.pixelSize == 200.0,
          "Madeira georeference constants match 112 x 88 km UTM 28N crop");
    check(geo.oceanHalfExtent == 200000.0 && geo.oceanDepth == -2000.0 &&
              geo.waterLevel == 0.0,
          "Madeira ocean slab/water level authored");
}

void testTropicalEnvironment(const SceneDocument& document) {
    const geojson::Value& env = document.initialEnvironment;
    const geojson::Value* weather = documentJsonMember(env, "weather");
    std::string preset, season, timeOfDay;
    bool weatherEnabled = false;
    check(weather && weather->isObject() &&
              documentJsonReadString(*weather, "preset", preset) &&
              documentJsonReadString(*weather, "season", season) &&
              documentJsonReadString(*weather, "timeOfDay", timeOfDay) &&
              documentJsonReadBool(*weather, "enabled", weatherEnabled) &&
              preset == "PartlyCloudy" && season == "Summer" &&
              timeOfDay == "Afternoon" && weatherEnabled,
          "tropical weather: PartlyCloudy summer afternoon enabled");
    const geojson::Value* snow = documentJsonMember(env, "snow");
    bool snowEnabled = true;
    check(snow && documentJsonReadBool(*snow, "enabled", snowEnabled) &&
              !snowEnabled,
          "tropical scene explicitly disables snow");

    const geojson::Value* sky = documentJsonMember(env, "sky");
    glm::vec3 horizon(0.0f), zenith(0.0f);
    double warmth = 0.0;
    check(sky &&
              documentJsonReadVec3(documentJsonMember(*sky, "horizonColor"),
                                   horizon) &&
              documentJsonReadVec3(documentJsonMember(*sky, "zenithColor"),
                                   zenith) &&
              documentJsonReadNumber(*sky, "warmth", warmth),
          "sky block authored");
    check(horizon.b > horizon.r && horizon.g > horizon.r &&
              horizon.b >= 0.8f && zenith.b > zenith.g &&
              zenith.b >= 0.4f && warmth > 0.0,
          "rich blue/turquoise sky gradient with warm afternoon tint");

    const geojson::Value* clouds = documentJsonMember(env, "clouds");
    bool cloudsEnabled = false;
    double lowCoverage = 0.0, midCoverage = 0.0, highCoverage = 0.0;
    double lowBase = 0.0, lowThickness = 0.0, raymarchSteps = 0.0,
           lightSteps = 0.0, timeScale = 0.0, windResponse = 0.0;
    check(clouds && clouds->isObject() &&
              documentJsonReadBool(*clouds, "enabled", cloudsEnabled) &&
              cloudsEnabled &&
              documentJsonReadNumber(*clouds, "lowCoverage", lowCoverage) &&
              documentJsonReadNumber(*clouds, "midCoverage", midCoverage) &&
              documentJsonReadNumber(*clouds, "highCoverage", highCoverage) &&
              documentJsonReadNumber(*clouds, "lowBaseHeight", lowBase) &&
              documentJsonReadNumber(*clouds, "lowThickness", lowThickness) &&
              documentJsonReadNumber(*clouds, "raymarchSteps", raymarchSteps) &&
              documentJsonReadNumber(*clouds, "lightSteps", lightSteps) &&
              documentJsonReadNumber(*clouds, "timeScale", timeScale) &&
              documentJsonReadNumber(*clouds, "windResponse", windResponse),
          "cloud block authored");
    check(lowCoverage >= 0.3 && lowCoverage <= 0.7 && midCoverage > 0.2 &&
              highCoverage > 0.1 && lowBase >= 600.0 && lowBase <= 1200.0 &&
              lowThickness >= 200.0 && raymarchSteps >= 16.0 &&
              lightSteps >= 3.0 && timeScale > 0.2 && windResponse > 1.5,
          "partly cloudy cumulus with low mist around the peaks");

    const geojson::Value* atmosphere = documentJsonMember(env, "atmosphere");
    bool atmoEnabled = false;
    double density = 0.0, distanceDensity = 0.0, scattering = 0.0;
    glm::vec3 fogColor(0.0f);
    check(atmosphere &&
              documentJsonReadBool(*atmosphere, "enabled", atmoEnabled) &&
              atmoEnabled &&
              documentJsonReadNumber(*atmosphere, "density", density) &&
              documentJsonReadNumber(*atmosphere, "distanceDensity",
                                     distanceDensity) &&
              documentJsonReadNumber(*atmosphere, "scatteringScale",
                                     scattering) &&
              documentJsonReadVec3(documentJsonMember(*atmosphere, "color"),
                                   fogColor),
          "atmosphere block authored");
    check(density > 2.0e-5 && density < 2.0e-4 && distanceDensity > 0.0 &&
              scattering > 0.8 && fogColor.b > fogColor.r,
          "lush humid atmospheric haze with blue tint");

    const geojson::Value* wind = documentJsonMember(env, "wind");
    bool windEnabled = false;
    double windSpeed = 0.0, windAmplitude = 0.0, gust = 0.0, turbulence = 0.0;
    check(wind && documentJsonReadBool(*wind, "enabled", windEnabled) &&
              windEnabled &&
              documentJsonReadNumber(*wind, "speed", windSpeed) &&
              documentJsonReadNumber(*wind, "fbmAmplitude", windAmplitude) &&
              documentJsonReadNumber(*wind, "gustStrength", gust) &&
              documentJsonReadNumber(*wind, "turbulence", turbulence),
          "wind block authored");
    check(windSpeed > 0.4 && windSpeed < 1.5 && windAmplitude >= 8.0 &&
              windAmplitude <= 18.0 && gust > 0.2 && turbulence > 0.2,
          "moderate trade wind with gusts and turbulence");

    const geojson::Value* water = documentJsonMember(env, "water");
    glm::vec3 waterColor(0.0f);
    double waveAmplitude = 0.0, waveSpeed = 0.0, wavePeriod = 0.0,
           reflection = 0.0, transparency = 0.0;
    check(water &&
              documentJsonReadVec3(documentJsonMember(*water, "waterColor"),
                                   waterColor) &&
              documentJsonReadNumber(*water, "waveAmplitude", waveAmplitude) &&
              documentJsonReadNumber(*water, "waveSpeed", waveSpeed) &&
              documentJsonReadNumber(*water, "wavePeriod", wavePeriod) &&
              documentJsonReadNumber(*water, "reflectionStrength", reflection) &&
              documentJsonReadNumber(*water, "transparency", transparency),
          "water block authored");
    check(waterColor.b > waterColor.g && waterColor.g > waterColor.r &&
              waterColor.b >= 0.35f && waveAmplitude >= 5.0 &&
              waveAmplitude <= 15.0 && waveSpeed >= 20.0 &&
              wavePeriod >= 300.0 && reflection > 0.2 && transparency > 0.5,
          "turquoise/blue ocean with moderate trade-wind swell");

    const geojson::Value* sun = documentJsonMember(env, "sun");
    double azimuth = 0.0, elevation = 0.0, intensity = 0.0;
    glm::vec3 sunColor(0.0f);
    check(sun &&
              documentJsonReadNumber(*sun, "azimuthDeg", azimuth) &&
              documentJsonReadNumber(*sun, "elevationDeg", elevation) &&
              documentJsonReadNumber(*sun, "intensity", intensity) &&
              documentJsonReadVec3(documentJsonMember(*sun, "color"),
                                   sunColor),
          "sun block authored");
    check(nearf(static_cast<float>(azimuth), 225.0f, 0.01f) &&
              nearf(static_cast<float>(elevation), 48.0f, 0.01f) &&
              intensity > 1.0 && sunColor.r >= sunColor.b,
          "warm afternoon sun at 225 deg / 48 deg elevation");
}

void testProject(const SceneDocument& document) {
    const std::string scenePath = "assets/scenes/madeira-river-cinematic.vkscene";
    const RenderSettings rs =
        MadeiraCinematicProject::defaultRenderSettings("output/animations");
    AnimationProject project =
        MadeiraCinematicProject::buildProject(scenePath, &document, rs);
    std::string error;
    check(project.validate(&error), "project validates: " + error);
    check(project.frameRate() == 30.0, "project frame rate is 30 FPS");
    check(project.durationSeconds == 8.0, "project duration is 8.0 s");
    check(static_cast<int>(std::lround(project.durationSeconds *
                                       project.frameRate())) == 240 &&
              MadeiraCinematicProject::kFrameCount == 240,
          "8 s at 30 FPS = 240 frames");
    check(project.name == MadeiraCinematicProject::kProjectName &&
              !project.description.empty(),
          "project name and description authored");
    const AnimationSceneRecipe& recipe = project.sceneRecipe;
    check(recipe.sceneType == "madeira-river-cinematic" &&
              recipe.sceneName == "Madeira River Cinematic",
          "recipe carries Madeira river cinematic scene type/title");
    check(project.scenePath == scenePath &&
              recipe.sceneConfiguration.isObject(),
          "scene path referenced canonically");
    const geojson::Value* source =
        animationJsonMember(recipe.sceneConfiguration, "sourceScene");
    std::string sourcePath;
    check(source && animationJsonReadString(*source, "path", sourcePath) &&
              sourcePath == scenePath,
          "sceneRecipe.sourceScene mirrors scene.path");
    check(recipe.worldSize == document.worldSize &&
              recipe.chunkSize == document.chunkSize &&
              recipe.seed == document.seed &&
              recipe.dynamicLayers.size() == 12 &&
              recipe.assets.assets.size() == 2 &&
              recipe.requiredFeatures == document.requiredFeatures,
          "recipe copies document dimensions/layers/assets/features");
    std::string forbidden;
    check(!recipe.containsForbiddenState(&forbidden),
          "recipe contains no forbidden octree/GPU state: " + forbidden);
    const std::string projectText = project.serialize();
    check(projectText.find("\"octree\"") == std::string::npos &&
              projectText.find("\"gpuBuffer\"") == std::string::npos,
          "project JSON stores no octree/GPU payload");
    check(recipe.initialEnvironment.isObject() &&
              animationJsonMember(recipe.initialEnvironment, "clouds") !=
                  nullptr,
          "recipe copies the authored tropical initialEnvironment");

    check(project.sequences.size() == 1, "single sequence project");
    const AnimationSequence& seq = project.sequences[0];
    check(seq.name == MadeiraCinematicProject::kSequenceName &&
              seq.durationSeconds == 8.0 &&
              seq.transition.type == SequenceTransition::Type::Cut,
          "single 8 s cut sequence");
    check(seq.overlayLayers.size() == 1 &&
              seq.overlayLayers[0].id == "branding-banner" &&
              seq.overlayLayers[0].type == OverlayLayerType::Video &&
              seq.overlayLayers[0].enabled &&
              seq.overlayLayers[0].x == 0.0f &&
              seq.overlayLayers[0].y == 0.0f &&
              seq.overlayLayers[0].width == 0.0f &&
              seq.overlayLayers[0].height == 480.0f &&
              seq.overlayLayers[0].videoPath ==
                  "assets/branding/developed-by-banner.mp4" &&
              seq.overlayLayers[0].chromaKey &&
              seq.overlayLayers[0].chromaKeyColor ==
                  glm::vec3(0.0f, 1.0f, 0.0f) &&
              nearf(seq.overlayLayers[0].chromaKeySimilarity, 0.60f) &&
              nearf(seq.overlayLayers[0].chromaKeySmoothness, 0.20f),
          "sequence carries the bottom-left 480 px green-keyed branding banner");
    check(seq.overlayLayers[0].validate(&error),
          "branding overlay validates: " + error);

    const RenderSettings& seqRs = seq.renderSettings;
    check(seqRs.width == 1920 && seqRs.height == 1080 &&
              seqRs.outputMode == OutputMode::Mp4 &&
              seqRs.videoCodec == VideoCodec::H264 &&
              seqRs.videoPath == "madeira_river_cinematic_banner.mp4" &&
              seqRs.videoPath == MadeiraCinematicProject::kVideoFileName &&
              seqRs.audioEnabled == false &&
              seqRs.qualityPreset == RenderQualityPreset::Custom &&
              allRenderOverridesMinusOne(seqRs) &&
              seqRs.frameRangeAll && seqRs.frameStart == -1 &&
              seqRs.frameEnd == -1 && !seqRs.streamingEncode &&
              seqRs.outputDirectory == "output/animations",
          "8 s H.264 MP4 1920x1080 settings, banner video path, audio off, "
          "Custom quality with -1 overrides");
    check(seqRs.videoPath.size() > 11 &&
              seqRs.videoPath.compare(seqRs.videoPath.size() - 11, 11,
                                      "_banner.mp4") == 0,
          "video path is a new *_banner.mp4 export");
    check(project.renderSettings.width == seqRs.width &&
              project.renderSettings.videoPath == seqRs.videoPath &&
              project.renderSettings.audioEnabled == false &&
              allRenderOverridesMinusOne(project.renderSettings),
          "project render settings mirror the sequence");

    const AnimationTrack* pos = seq.findTrack("camera.position");
    const AnimationTrack* target = seq.findTrack("camera.target");
    const AnimationTrack* fov = seq.findTrack("camera.fov");
    const AnimationTrack* roll = seq.findTrack("camera.roll");
    check(pos && target && fov && roll,
          "editable camera position/target/FOV/roll tracks present");
    if (pos && target && fov && roll) {
        check(pos->defaultInterpolation == InterpolationMode::CatmullRom &&
                  target->defaultInterpolation ==
                      InterpolationMode::CatmullRom &&
                  pos->keyframes.size() == 8 &&
                  target->keyframes.size() == 8 &&
                  nearf(static_cast<float>(pos->keyframes.front().timeSeconds),
                        0.0f) &&
                  nearf(static_cast<float>(pos->keyframes.back().timeSeconds),
                        8.0f),
              "camera position/target are 8-key Catmull-Rom paths 0..8 s");
        bool posMatchesKeys = pos->keyframes.size() ==
                              MadeiraCinematicProject::positionKeys().size();
        for (size_t i = 0;
             posMatchesKeys && i < pos->keyframes.size(); ++i) {
            const auto key = MadeiraCinematicProject::positionKeys()[i];
            posMatchesKeys =
                nearf(static_cast<float>(
                          pos->keyframes[i].timeSeconds),
                      static_cast<float>(key.timeSeconds)) &&
                nearVec3(pos->keyframes[i].value.vec3(), key.value);
        }
        check(posMatchesKeys, "position track matches authored keys");
        check(fov->defaultInterpolation == InterpolationMode::Linear &&
                  fov->keyframes.size() == 8 &&
                  roll->defaultInterpolation == InterpolationMode::Linear &&
                  roll->keyframes.size() == 5,
              "FOV/roll linear camera tracks authored");
        check(seq.camera.lookAtTargetActive && seq.camera.showPath,
              "camera look-at-target and path display enabled");
        const glm::vec3 p0 = evaluateVec3(seq, "camera.position", 0.0);
        const glm::vec3 p8 = evaluateVec3(seq, "camera.position", 8.0);
        check(nearVec3(p0, glm::vec3(-25000.0f, 7600.0f, 31500.0f), 0.1f) &&
                  nearVec3(p8, glm::vec3(-36280.0f, 290.0f, -8620.0f), 0.1f),
              "camera path starts high aerial and ends low in the valley");
        check(nearf(evaluateFloat(seq, "camera.fov", 0.0), 52.0f, 0.01f) &&
                  nearf(evaluateFloat(seq, "camera.fov", 3.6), 44.0f, 0.01f) &&
                  nearf(evaluateFloat(seq, "camera.fov", 8.0), 60.0f, 0.01f),
              "camera zooms from 52 to 44 deg then widens to 60 deg");
        check(nearf(evaluateFloat(seq, "camera.roll", 2.4), -1.2f, 0.01f) &&
                  nearf(evaluateFloat(seq, "camera.roll", 8.0), 0.0f, 0.01f),
              "camera roll banks smoothly and settles level");
    }

    check(nearf(evaluateFloat(seq, "environment.season", 0.0), 1.0f) &&
              nearf(evaluateFloat(seq, "environment.season", 8.0), 1.0f),
          "Summer season constant track");
    check(nearf(evaluateFloat(seq, "environment.timeOfDay", 0.0), 3.0f) &&
              nearf(evaluateFloat(seq, "environment.timeOfDay", 8.0), 3.0f),
          "Afternoon time-of-day constant track");
    check(nearf(evaluateFloat(seq, "environment.weatherPreset", 0.0), 1.0f) &&
              nearf(evaluateFloat(seq, "environment.weatherPreset", 8.0),
                    1.0f),
          "Partly Cloudy weather preset constant track");
    check(nearf(evaluateFloat(seq, "environment.sunAzimuth", 0.0), 225.0f,
                0.01f) &&
              nearf(evaluateFloat(seq, "environment.sunAzimuth", 4.0), 228.0f,
                    0.01f) &&
              nearf(evaluateFloat(seq, "environment.sunAzimuth", 8.0), 231.0f,
                    0.01f) &&
              nearf(evaluateFloat(seq, "environment.sunElevation", 0.0), 48.0f,
                    0.01f) &&
              nearf(evaluateFloat(seq, "environment.sunElevation", 8.0), 45.0f,
                    0.01f),
          "deterministic warm sun azimuth/elevation drift");
    check(nearVec3(evaluateVec3(seq, "environment.sky.horizonColor", 4.0),
                   glm::vec3(0.58f, 0.80f, 0.94f)) &&
              nearVec3(evaluateVec3(seq, "environment.sky.zenithColor", 4.0),
                       glm::vec3(0.05f, 0.20f, 0.50f)) &&
              nearf(evaluateFloat(seq, "environment.sky.warmth", 0.0), 0.12f,
                    0.001f) &&
              nearf(evaluateFloat(seq, "environment.sky.warmth", 8.0), 0.16f,
                    0.001f),
          "tropical blue sky tracks match the authored sky block");
    check(nearf(evaluateFloat(seq, "environment.clouds.coverage", 0.0), 0.48f,
                0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.coverage", 4.0),
                    0.54f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.coverage", 8.0),
                    0.50f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.midCoverage", 4.0),
                    0.44f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.highCoverage", 4.0),
                    0.32f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.timeScale", 8.0),
                    0.52f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.windResponse", 8.0),
                    3.2f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.clouds.exposure", 8.0),
                    1.06f, 0.001f),
          "cloud coverage/drift tracks vary deterministically");
    check(nearf(evaluateFloat(seq, "environment.atmosphere.density", 0.0),
                0.000065f, 1.0e-6f) &&
              nearf(evaluateFloat(seq, "environment.atmosphere.density", 4.0),
                    0.000075f, 1.0e-6f) &&
              nearf(evaluateFloat(seq,
                                  "environment.atmosphere.distanceDensity", 8.0),
                    0.000010f, 1.0e-6f) &&
              nearVec3(evaluateVec3(seq, "environment.atmosphere.color", 4.0),
                       glm::vec3(0.60f, 0.78f, 0.92f)) &&
              nearf(evaluateFloat(seq, "environment.atmosphere.scattering", 8.0),
                    1.14f, 0.001f),
          "atmospheric haze tracks match the authored humidity block");
    check(nearf(evaluateFloat(seq, "environment.wind.speed", 0.0), 0.85f,
                0.001f) &&
              nearf(evaluateFloat(seq, "environment.wind.speed", 4.0), 1.0f,
                    0.001f) &&
              nearf(evaluateFloat(seq, "environment.wind.speed", 8.0), 0.92f,
                    0.001f) &&
              nearf(evaluateFloat(seq, "environment.wind.amplitude", 0.0),
                    11.5f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.wind.amplitude", 4.0),
                    13.5f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.wind.amplitude", 8.0),
                    12.0f, 0.001f),
          "moderate trade-wind speed/amplitude tracks");
    check(nearVec3(evaluateVec3(seq, "environment.water.color", 4.0),
                   glm::vec3(0.035f, 0.30f, 0.44f)) &&
              nearf(evaluateFloat(seq, "environment.water.waveAmplitude", 0.0),
                    7.8f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.water.waveAmplitude", 4.0),
                    9.2f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.water.waveAmplitude", 8.0),
                    8.6f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.water.waveSpeed", 0.0),
                    31.0f, 0.001f) &&
              nearf(evaluateFloat(seq, "environment.water.waveSpeed", 8.0),
                    34.0f, 0.001f),
          "turquoise ocean colour and trade-wind swell tracks");

    const geojson::Value* simWeather =
        animationJsonMember(project.simulation.weather, "enabled");
    const geojson::Value* simPreset =
        animationJsonMember(project.simulation.weather, "preset");
    const geojson::Value* simSeason =
        animationJsonMember(project.simulation.weather, "season");
    const geojson::Value* simTime =
        animationJsonMember(project.simulation.weather, "timeOfDay");
    const geojson::Value* simSnow =
        animationJsonMember(project.simulation.snow, "enabled");
    check(simWeather && simWeather->boolean && simPreset &&
              nearf(static_cast<float>(simPreset->number), 1.0f) &&
              simSeason && nearf(static_cast<float>(simSeason->number), 1.0f) &&
              simTime && nearf(static_cast<float>(simTime->number), 3.0f) &&
              simSnow && !simSnow->boolean,
          "deterministic simulation weather aligned to tropical afternoon, "
          "snow off");

    AnimationProject rebuilt =
        MadeiraCinematicProject::buildProject(scenePath, &document, rs);
    check(rebuilt.serialize() == project.serialize() &&
              rebuilt.contentHash() == project.contentHash(),
          "project build is deterministic");
    AnimationProject roundtrip;
    check(roundtrip.deserialize(projectText, &error),
          "project round-trips through JSON: " + error);
    check(roundtrip.serialize() == projectText &&
              roundtrip.contentHash() == project.contentHash(),
          "project canonical serialization/content hash stable");
    const std::string dir = "logs/madeira-cinematic";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::string file = dir + "/roundtrip_test.vkanim";
    check(project.saveToFile(file, &error),
          "project saves to .vkanim: " + error);
    AnimationProject fromFile;
    check(fromFile.loadFromFile(file, &error),
          "project loads from .vkanim: " + error);
    check(fromFile.serialize() == projectText &&
              fromFile.contentHash() == project.contentHash(),
          "saved .vkanim round-trip preserves content");
    std::filesystem::remove(file, ec);
}

void testRiverAndCamera(const AnimationProject& project,
                        const GeoReferenceDocument& geo) {
    std::vector<glm::vec2> river;
    std::string error;
    check(MadeiraCinematicRiver::loadWorldPolyline(
              geo, MadeiraCinematicRiver::kRiverName, geo.waterData, river,
              &error),
          "Ribeira da Janela polyline projects from OSM water: " + error);
    check(river.size() >= 200, "Ribeira da Janela has full OSM detail (" +
                                   std::to_string(river.size()) +
                                   " vertices)");
    bool insideMap = !river.empty();
    float minX = 1.0e30f, maxX = -1.0e30f, minZ = 1.0e30f, maxZ = -1.0e30f;
    for (const glm::vec2& p : river) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minZ = std::min(minZ, p.y);
        maxZ = std::max(maxZ, p.y);
        if (std::fabs(p.x) >= static_cast<float>(geo.extentX) ||
            std::fabs(p.y) >= static_cast<float>(geo.extentZ))
            insideMap = false;
    }
    check(insideMap, "all river polyline points lie inside the 112 x 88 km map");
    const float length = MadeiraCinematicRiver::polylineLength(river);
    check(length >= 14000.0f && length <= 15500.0f,
          "Ribeira da Janela length ~14.8 km (" +
              std::to_string(length / 1000.0f) + " km)");
    check(!river.empty() &&
              glm::distance(river.front(), glm::vec2(-32885.8f, -851.6f)) <
                  80.0f &&
              glm::distance(river.back(), glm::vec2(-34565.7f, -10844.7f)) <
                  80.0f,
          "river source/mouth match OSM-projected UTM 28N world coordinates");

    const AnimationSequence& seq = project.sequences[0];
    const glm::vec3 finalCam = evaluateVec3(seq, "camera.position", 8.0);
    const glm::vec3 finalTarget = evaluateVec3(seq, "camera.target", 8.0);
    const float camToRiver = distanceToPolyline(
        glm::vec2(finalCam.x, finalCam.z), river);
    const float targetToRiver = distanceToPolyline(
        glm::vec2(finalTarget.x, finalTarget.z), river);
    check(camToRiver < 150.0f,
          "final camera sits within 150 m of the OSM river (" +
              std::to_string(camToRiver) + " m)");
    check(targetToRiver < 300.0f,
          "final look target follows the river corridor (" +
              std::to_string(targetToRiver) + " m)");
    check(std::fabs(finalCam.x) < static_cast<float>(geo.extentX) &&
              std::fabs(finalCam.z) < static_cast<float>(geo.extentZ),
          "final camera XZ inside map bounds");

    // Frame-by-frame path clearance against the cached real DEM profile.
    float minClearance = 1.0e30f;
    float worstTime = 0.0f;
    bool finitePath = true;
    bool withinBounds = true;
    for (int frame = 0; frame <= 240; ++frame) {
        const double t = static_cast<double>(frame) / 30.0;
        const glm::vec3 p = evaluateVec3(seq, "camera.position", t);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            !std::isfinite(p.z)) {
            finitePath = false;
            continue;
        }
        if (std::fabs(p.x) > static_cast<float>(geo.extentX) ||
            std::fabs(p.z) > static_cast<float>(geo.extentZ))
            withinBounds = false;
        const float clearance =
            p.y - kTerrainHeights[frame];
        if (clearance < minClearance) {
            minClearance = clearance;
            worstTime = static_cast<float>(t);
        }
    }
    check(finitePath, "all 241 camera position samples are finite");
    check(withinBounds, "all 241 camera XZ samples stay inside the map bounds");
    check(minClearance >= 30.0f,
          "minimum terrain clearance >= 30 m across all 240 frames (min " +
              std::to_string(minClearance) + " m at t=" +
              std::to_string(worstTime) + " s)");
    check(minClearance <= 150.0f && minClearance >= 30.0f,
          "minimum clearance stays in the low-valley cinematic band (30..150 m)");
    const float finalClearance =
        finalCam.y - kTerrainHeights[240];
    check(finalClearance >= 30.0f && finalClearance <= 120.0f,
          "final valley shot keeps 30..120 m clearance above the river "
          "terrain (" +
              std::to_string(finalClearance) + " m)");
    check(finalCam.y > finalTarget.y,
          "final low valley camera looks slightly down at the river/forest");

    // Dense OSM woodland check around the final valley position using the
    // real forest GeoJSON (projected through the same UTM transform).
    geojson::Value forestRoot;
    const std::string forestPath =
        MadeiraCinematicRiver::resolveDataPath(geo.forestData);
    std::string parseError;
    check(geojson::parseFile(forestPath, forestRoot, parseError),
          "Madeira forest GeoJSON loads: " + parseError);
    const geojson::Value* features = forestRoot.find("features");
    check(features && features->isArray() && features->array.size() > 500,
          "Madeira OSM woodland has >500 features");
    struct Polygon {
        std::vector<glm::vec2> ring;
        float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
    };
    const float queryMinX = finalCam.x - 600.0f;
    const float queryMaxX = finalCam.x + 600.0f;
    const float queryMinZ = finalCam.z - 600.0f;
    const float queryMaxZ = finalCam.z + 600.0f;
    std::vector<Polygon> nearPolys;
    if (features && features->isArray()) {
        auto addRing = [&](const geojson::Value& ringNode) {
            if (!ringNode.isArray()) return;
            Polygon poly;
            for (const geojson::Value& pos : ringNode.array) {
                if (!pos.isArray() || pos.array.size() < 2) continue;
                if (pos.array[0].type != geojson::Value::Type::Number ||
                    pos.array[1].type != geojson::Value::Type::Number)
                    continue;
                const glm::dvec2 projected = utm::forward(
                    pos.array[1].number, pos.array[0].number, geo.utmZone);
                const glm::vec2 p(
                    static_cast<float>(projected.x - geo.centerEasting),
                    static_cast<float>(geo.centerNorthing - projected.y));
                if (poly.ring.empty()) {
                    poly.minX = poly.maxX = p.x;
                    poly.minZ = poly.maxZ = p.y;
                } else {
                    poly.minX = std::min(poly.minX, p.x);
                    poly.maxX = std::max(poly.maxX, p.x);
                    poly.minZ = std::min(poly.minZ, p.y);
                    poly.maxZ = std::max(poly.maxZ, p.y);
                }
                poly.ring.push_back(p);
            }
            if (poly.ring.size() < 3) return;
            if (poly.maxX < queryMinX || poly.minX > queryMaxX ||
                poly.maxZ < queryMinZ || poly.minZ > queryMaxZ)
                return;
            nearPolys.push_back(std::move(poly));
        };
        for (const geojson::Value& feature : features->array) {
            if (!feature.isObject()) continue;
            const geojson::Value* geometry = feature.find("geometry");
            if (!geometry) continue;
            const geojson::Value* typeNode = geometry->find("type");
            const geojson::Value* coords = geometry->find("coordinates");
            if (!typeNode || !coords) continue;
            const std::string* type = typeNode->asString();
            if (!type) continue;
            if (*type == "Polygon" && coords->isArray() &&
                !coords->array.empty()) {
                addRing(coords->array.front());
            } else if (*type == "MultiPolygon" && coords->isArray()) {
                for (const geojson::Value& poly : coords->array) {
                    if (poly.isArray() && !poly.array.empty())
                        addRing(poly.array.front());
                }
            }
        }
    }
    check(!nearPolys.empty(),
          "OSM woodland polygons overlap the final river valley view");
    auto insideForest = [&](const glm::vec2& p) {
        for (const Polygon& poly : nearPolys) {
            if (p.x < poly.minX || p.x > poly.maxX || p.y < poly.minZ ||
                p.y > poly.maxZ)
                continue;
            bool inside = false;
            const std::vector<glm::vec2>& ring = poly.ring;
            for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                const glm::vec2& a = ring[i];
                const glm::vec2& b = ring[j];
                if (((a.y > p.y) != (b.y > p.y)) &&
                    (p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)) {
                    inside = !inside;
                }
            }
            if (inside) return true;
        }
        return false;
    };
    int forestHits = 0;
    int forestSamples = 0;
    for (int dx = -2; dx <= 2; ++dx) {
        for (int dz = -2; dz <= 2; ++dz) {
            const glm::vec2 p(finalCam.x + static_cast<float>(dx) * 150.0f,
                              finalCam.z + static_cast<float>(dz) * 150.0f);
            ++forestSamples;
            if (insideForest(p)) ++forestHits;
        }
    }
    const float forestCoverage =
        static_cast<float>(forestHits) / static_cast<float>(forestSamples);
    check(forestCoverage >= 0.40f,
          "dense OSM woodland surrounds the final river view (" +
              std::to_string(forestHits) + "/" +
              std::to_string(forestSamples) + " samples inside woodland)");
}

void testAutotestHelpers() {
    for (const char* alias :
         {"madeira_river", "madeira-river", "madeira_cinematic",
          "madeira-cinematic"}) {
        check(MadeiraCinematicProject::isAutotestMode(alias),
              std::string("autotest alias accepted: ") + alias);
    }
    check(!MadeiraCinematicProject::isAutotestMode("football_stadium") &&
              !MadeiraCinematicProject::isAutotestMode("") &&
              !MadeiraCinematicProject::isAutotestMode("madeira"),
          "non-Madeira-cinematic modes are not claimed");
    check(MadeiraCinematicProject::sceneForestSettled(false, false, 0),
          "no scene-forest layers is immediately ready");
    check(!MadeiraCinematicProject::sceneForestSettled(true, false, 0),
          "late-bound forest without all assets or revision bump waits");
    check(MadeiraCinematicProject::sceneForestSettled(true, true, 0),
          "synchronous forest with all layers attached is ready");
    check(MadeiraCinematicProject::sceneForestSettled(true, false, 1),
          "late-binding revision bump settles the forest even with empty units");
    check(MadeiraCinematicProject::sceneForestSettled(true, true, 1),
          "settled forest with all assets attached is ready");
}

} // namespace

int main(int argc, char** argv) {
    testSceneDocument();
    SceneDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const SceneDocument* document =
        library.findByType("madeira-river-cinematic");
    if (document) {
        testTropicalEnvironment(*document);
        testProject(*document);
        GeoReferenceDocument geo;
        geo.loadFromFile("assets/geo/madeira.vkgeo", &error);
        const RenderSettings rs =
            MadeiraCinematicProject::defaultRenderSettings("output/animations");
        const AnimationProject project = MadeiraCinematicProject::buildProject(
            "assets/scenes/madeira-river-cinematic.vkscene", document, rs);
        testRiverAndCamera(project, geo);
        if (argc >= 3 && std::string(argv[1]) == "--write-project") {
            std::string saveError;
            const bool saved = project.saveToFile(argv[2], &saveError);
            check(saved, "writes tracked .vkanim project '" +
                             std::string(argv[2]) + "': " + saveError);
        }
    }
    testAutotestHelpers();
    std::printf("madeira cinematic test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}

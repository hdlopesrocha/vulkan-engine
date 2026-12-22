// CPU contract test for the complete `.vksettings` application settings
// document: complete Settings serialization/validation, Minimal/Maximum
// graphics profiles, directories/defaults, unknown-field preservation,
// deterministic hash and atomic save/load.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "src/core/settings/Settings.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentLibrary.hpp"
#include "src/core/settings/document/SettingsSerializer.hpp"
#include "src/core/types/GraphicsQuality.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {
int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}
uint32_t bits(float v) {
    uint32_t out = 0;
    std::memcpy(&out, &v, sizeof(out));
    return out;
}
} // namespace

int main() {
    // Complete built-in active document (default.vksettings).
    {
        SettingsDocumentLibrary library;
        std::string error;
        check(library.loadDirectory("assets/settings", &error),
              "settings library loads assets/settings");
        check(library.documents().size() >= 3,
              "default + minimal + maximum .vksettings documents discovered");
        check(library.findByFilename("minimal.vksettings") != nullptr,
              "minimal.vksettings discovered");
        check(library.findByFilename("maximum.vksettings") != nullptr,
              "maximum.vksettings discovered");
        const SettingsDocument* def = library.findByFilename("default.vksettings");
        check(def != nullptr, "default.vksettings discovered");
        if (def) {
            check(def->graphicsMode == "minimal", "default mode is minimal");
            check(def->hasSettings, "default document carries a settings block");
            check(def->settings.grassMode == Settings::GrassMode::Sdf &&
                      def->settings.sdfVegetation.enabled &&
                      def->settings.sdfVegetation.sdfLeaves,
                  "default profile uses SDF-repetition grass and leaves");
            check(def->directories.weather == "assets/weather" &&
                      def->directories.scenes == "assets/scenes" &&
                      def->directories.animations == "assets/animations" &&
                      def->directories.models == "assets/models",
                  "default document carries all document directories");
            check(def->defaults.weatherProfile == "mediterranean" &&
                      def->defaults.scene == "main" &&
                      def->defaults.model == "cristo-rei",
                  "default document carries default document references");
        }
        const SettingsDocument* mini = library.findByFilename("minimal.vksettings");
        const SettingsDocument* maxi = library.findByFilename("maximum.vksettings");
        check(mini && maxi, "both graphics profiles exist");
        if (mini && maxi) {
            check(mini->graphicsMode == "minimal" && mini->hasSettings,
                  "minimal profile declares minimal mode and settings");
            check(maxi->graphicsMode == "maximum" && maxi->hasSettings,
                  "maximum profile declares maximum mode and settings");
            check(!mini->settings.enableShadows &&
                      !mini->settings.enableReflections &&
                      !mini->settings.enableRefractions &&
                      !mini->settings.diffuseGIEnabled &&
                      !mini->settings.cloudsEnabled &&
                      !mini->settings.rayMarchingEnabled &&
                      !mini->settings.windRaymarchEnabled &&
                      !mini->settings.volumetricSunlight.enabled &&
                      !mini->settings.displacementEnabled &&
                      !mini->settings.tessellationEnabled &&
                      mini->settings.raycastPixelSize == 4 &&
                      mini->settings.sdfMaxSteps == 32 &&
                      mini->settings.sdfSmokeSamples == 6 &&
                      mini->settings.grassMode == Settings::GrassMode::None,
                  "minimal profile enables only the flat primary march");
            check(maxi->settings.enableShadows &&
                      maxi->settings.enableReflections &&
                      maxi->settings.enableRefractions &&
                      maxi->settings.diffuseGIEnabled &&
                      maxi->settings.cloudsEnabled &&
                      maxi->settings.rayMarchingEnabled &&
                      maxi->settings.windRaymarchEnabled &&
                      !maxi->settings.volumetricSunlight.enabled &&
                      maxi->settings.displacementEnabled &&
                      maxi->settings.tessellationEnabled &&
                      maxi->settings.raycastPixelSize == 2 &&
                      maxi->settings.sdfMaxSteps == 64 &&
                      maxi->settings.sdfSmokeSamples == 12 &&
                      maxi->settings.grassMode == Settings::GrassMode::Sdf &&
                      maxi->settings.sdfVegetation.enabled &&
                      maxi->settings.sdfVegetation.sdfLeaves &&
                      !maxi->settings.vegetationEnabled &&
                      !maxi->settings.dropletsEnabled,
                  "maximum profile enables every reference ray feature");
            const SettingsDocument builtinMax =
                SettingsDocument::makeGraphicsProfile(GraphicsQuality::Maximum);
            check(builtinMax.settings.grassMode == maxi->settings.grassMode &&
                      builtinMax.settings.sdfMaxSteps == maxi->settings.sdfMaxSteps &&
                      builtinMax.settings.enableShadows == maxi->settings.enableShadows,
                  "built-in maximum profile matches maximum.vksettings");
        }
    }

    // Complete Settings round-trip: touch every field block and compare the
    // serialized form before/after JSON round-trip.
    {
        Settings s;
        s.uiTheme = Settings::UiTheme::Classic;
        s.enableShadows = true;
        s.enableReflections = true;
        s.enableRefractions = true;
        s.diffuseGIEnabled = true;
        s.diffuseGISamples = 7;
        s.diffuseGISteps = 33;
        s.diffuseGIDistance = 91.5f;
        s.diffuseGIIntensity = 1.75f;
        s.shadowSoftness = 4.5f;
        s.shadowMaxDistance = 512.0f;
        s.shadowMaxSteps = 90;
        s.cloudsEnabled = true;
        s.vegetationEnabled = true;
        s.corkTreesEnabled = false;
        s.eucalyptusTreesEnabled = false;
        s.pineTreesEnabled = true;
        s.windParticlesEnabled = true;
        s.windParticles.particleCount = 123;
        s.windParticles.trailDuration = 1.25f;
        s.windParticles.colorSpeedMax = 22.0f;
        s.windParticles.opacity = 0.4f;
        s.windParticles.lineWidth = 3.5f;
        s.windParticles.spawnNearDistance = 4.0f;
        s.windParticles.spawnFarDistance = 777.0f;
        s.windRaymarchEnabled = true;
        s.windRaymarch.targetSpeed = 18.0f;
        s.windRaymarch.maxDistance = 640.0f;
        s.windRaymarch.steps = 72;
        s.windRaymarch.opacity = 0.55f;
        s.volumetricSunlight.enabled = true;
        s.volumetricSunlight.crepuscular = false;
        s.volumetricSunlight.intensity = 1.7f;
        s.volumetricSunlight.scattering = 1.3f;
        s.volumetricSunlight.maxDistance = 420.0f;
        s.volumetricSunlight.density = 0.0031f;
        s.volumetricSunlight.resolutionScale = 0.75f;
        s.volumetricSunlight.samples = 72;
        s.volumetricSunlight.earlyOutTransmittance = 0.02f;
        s.volumetricSunlight.sunScattering = 1.9f;
        s.volumetricSunlight.sunShadows = false;
        s.volumetricSunlight.shadowMaxDistance = 180.0f;
        s.volumetricSunlight.shadowSoftness = 6.0f;
        s.volumetricSunlight.shadowSteps = 44;
        s.volumetricSunlight.shadowCellSize = 1.25f;
        s.volumetricSunlight.shaftIntensity = 2.4f;
        s.volumetricSunlight.shaftContrast = 2.1f;
        s.volumetricSunlight.shaftAnisotropy = 0.88f;
        s.volumetricSunlight.rayleigh = 1.4f;
        s.volumetricSunlight.mie = 1.6f;
        s.volumetricSunlight.mieAnisotropy = 0.72f;
        s.volumetricSunlight.forwardScattering = 1.2f;
        s.volumetricSunlight.backwardScattering = 0.25f;
        s.volumetricSunlight.color = glm::vec3(0.9f, 0.95f, 1.0f);
        s.volumetricSunlight.homogeneousFog = 0.0003f;
        s.volumetricSunlight.scaleHeight = 210.0f;
        s.volumetricSunlight.referenceAltitude = 12.0f;
        s.volumetricSunlight.localDensity = 0.0007f;
        s.volumetricSunlight.localRange = 42.0f;
        s.volumetricSunlight.cloudShadows = false;
        s.volumetricSunlight.cloudShadowStrength = 0.65f;
        s.volumetricSunlight.temporalEnabled = false;
        s.volumetricSunlight.temporalHistory = 0.72f;
        s.volumetricSunlight.depthRejection = 0.12f;
        s.volumetricSunlight.debugView = VolumetricDebugView::ShadowVisibility;
        s.foliage.enabled = false;
        s.foliage.density = 0.65f;
        s.foliage.size = 0.8f;
        s.foliage.sizeJitter = 0.2f;
        s.foliage.cardsPerCluster = 9;
        s.foliage.leafTypeOverride = 3;
        s.foliage.seed = 42u;
        s.foliage.cardLod.nearRanks = 8;
        s.foliage.cardLod.farRanks = 4;
        s.foliage.cardLod.distance = 120.0f;
        s.foliage.windStrength = 2.5f;
        s.foliage.flutterAmplitude = 0.4f;
        s.foliage.flutterFrequency = 4.2f;
        s.foliage.branchSway = 0.3f;
        s.foliage.cullDistance = 1234.0f;
        s.foliage.alphaCutoff = 0.42f;
        s.foliage.tint = glm::vec3(0.8f, 0.9f, 0.7f);
        s.sdfVegetation.enabled = true;
        s.sdfVegetation.patchSize = 2.4f;
        s.sdfVegetation.heightScale = 0.7f;
        s.sdfVegetation.density = 0.8f;
        s.sdfVegetation.windResponse = 1.2f;
        s.sdfVegetation.flowerProbability = 0.2f;
        s.sdfVegetation.smallPlantProbability = 0.15f;
        s.sdfVegetation.maxPatches = 12345;
        s.sdfVegetation.sdfLeaves = false;
        s.sdfVegetation.leafDensity = 0.6f;
        s.sdfVegetation.leafWindResponse = 0.9f;
        s.grassMode = Settings::GrassMode::Bladed;
        s.raycastPixelSize = 1;
        s.sdfMaxSteps = 111;
        s.sdfSmokeSamples = 9;
        s.rayMarchingEnabled = true;
        s.normalMappingEnabled = false;
        s.roughnessEnabled = false;
        s.aoEnabled = false;
        s.dropletsEnabled = true;
        s.dropletCount = 1024;
        s.dropletSpawnRadius = 64.0f;
        s.dropletSpawnHeight = 320.0f;
        s.dropletRadius = 1.25f;
        s.dropletResetSeconds = 12.0f;
        s.dropletGravity = 4.5f;
        s.dropletRestitution = 0.5f;
        s.dropletFriction = 0.2f;
        s.dropletDamping = 0.1f;
        s.dropletIor = 1.4f;
        s.dropletSolverIterations = 5;
        s.dropletSubsteps = 3;
        s.dropletStats = true;
        s.serveScene = true;
        s.serveScenePort = 9123;
        s.showBoundingBoxes = true;
        s.showSDFDebug = true;
        s.debugMode = 12;
        s.triplanarThreshold = 0.2f;
        s.triplanarExponent = 2.5f;
        s.reservedLegacySurfaceMappingMode = 2u;
        s.sdfMappingSeedSpacing = 42.0f;
        s.sdfMappingMaxPatchRadius = 50.0f;
        s.sdfMappingIntegrationSteps = 22;
        s.sdfMappingCurvatureAware = false;
        s.sdfMappingBlendWidth = 6.0f;
        s.sdfMappingMaxConnections = 5;
        s.splineMappingRadialCurves = 16;
        s.splineMappingRadialStep = 2.5f;
        s.splineMappingMaxRadius = 40.0f;
        s.splineMappingMaxRadialSteps = 10;
        s.splineMappingNormalAlignment = 0.8f;
        s.splineMappingHolonomyStrength = 0.2f;
        s.splineMappingSampleDensity = 1.5f;
        s.splineMappingOverlapBlend = 8.0f;
        s.lodBias = 12.0f;
        s.maxTargetLod = 7;
        s.tessellationEnabled = true;
        s.octreeRaymarchScreenEps = 0.15f;
        s.octreeRaymarchLodPixels = 12.0f;
        s.octreeRaymarchLodFullDist = 400.0f;
        s.octreeRaymarchLodFarDist = 2500.0f;
        s.displacementEnabled = true;
        s.displacementAOEnabled = false;
        s.tessellationFactor = 3.0f;
        s.tessMaxDistance = 256.0f;
        s.tessMinDistance = 2.0f;
        s.nearPlane = 0.2f;
        s.farPlane = 4096.0f;
        s.infiniteTerrainEnabled = false;
        s.infiniteTerrainRadius = 2048.0f;
        s.impostorDistance = 321.0f;
        s.vegetationRenderScale = 0.5f;
        s.textureArraySize = 512;
        s.proceduralSdf.quality = ProceduralSdfQuality::HighQuality;
        s.proceduralSdf.geometryDetail = 1.1f;
        s.proceduralSdf.shadingDetail = 0.95f;
        s.proceduralSdf.noiseOctaves = 3;
        s.proceduralSdf.pebbleCandidateRadius = 0;
        s.proceduralSdf.lodFilter = 0.1f;
        s.proceduralSdf.evaluationBudget = 2;
        s.rayTransportMode = 15;
        s.rayTransportMediumSteps = 12;
        s.rayTransportContributionEpsilon = 0.02f;
        s.proceduralVirtualOctreeEnabled = true;
        s.proceduralVirtualSharedCache = true;
        s.proceduralVirtualMaxDepth = 5;
        s.proceduralVirtualMaxNodes = 128;
        s.proceduralVirtualMinCellSize = 0.25f;
        s.proceduralVirtualStrategy = 6;
        s.proceduralVirtualStats = true;

        SettingsDocument doc = SettingsDocument::makeDefaults();
        doc.captureFrom(s, "custom");
        std::string error;
        check(doc.validate(&error), "complete custom settings validate");
        const std::string json = doc.serialize();
        SettingsDocument reloaded;
        check(reloaded.deserialize(json, &error),
              "complete custom document round-trips");
        check(serializeSettings(reloaded.settings).isObject() &&
                  documentJsonString(serializeSettings(reloaded.settings)) ==
                      documentJsonString(serializeSettings(s)),
              "every Settings field survives JSON round-trip");
        check(reloaded.graphicsMode == "custom",
              "custom graphicsMode survives");
        check(reloaded.settings.foliage.cardLod.farRanks == 4 &&
                  reloaded.settings.foliage.tint.b == 0.7f &&
                  reloaded.settings.sdfVegetation.enabled &&
                  reloaded.settings.sdfVegetation.maxPatches == 12345 &&
                  !reloaded.settings.sdfVegetation.sdfLeaves &&
                  reloaded.settings.sdfVegetation.flowerProbability == 0.2f &&
                  reloaded.settings.proceduralSdf.quality ==
                      ProceduralSdfQuality::HighQuality &&
                  reloaded.settings.windParticles.particleCount == 123 &&
                  reloaded.settings.dropletIor == 1.4f &&
                  reloaded.settings.volumetricSunlight.enabled &&
                  !reloaded.settings.volumetricSunlight.crepuscular &&
                  reloaded.settings.volumetricSunlight.samples == 72 &&
                  reloaded.settings.volumetricSunlight.debugView ==
                      VolumetricDebugView::ShadowVisibility,
              "nested settings blocks match");
        Settings applied;
        reloaded.applyTo(applied);
        check(documentJsonString(serializeSettings(applied)) ==
                  documentJsonString(serializeSettings(s)),
              "applyTo restores the complete Settings aggregate");
        check(bits(applied.rayTransportContributionEpsilon) ==
                  bits(s.rayTransportContributionEpsilon),
              "float bit pattern preserved");
        check(doc.contentHash() == reloaded.contentHash(),
              "content hash is deterministic across round-trip");
    }

    // Unknown field preservation and validation rejection.
    {
        SettingsDocument base = SettingsDocument::makeDefaults();
        const std::string json = base.serialize();
        std::string patched = json;
        // Inject an unknown settings field and an unknown top-level field.
        const std::string anchor = "\"settings\": {";
        const size_t pos = patched.find(anchor);
        check(pos != std::string::npos, "serialized document contains settings block");
        if (pos != std::string::npos) {
            patched.insert(pos + anchor.size(),
                           "\"futureSetting\": {\"nested\": 7},");
        }
        const size_t close = patched.rfind('}');
        patched.insert(close, ",\"futureTopLevel\": [1,2,3]");
        SettingsDocument doc;
        std::string error;
        check(doc.deserialize(patched, &error),
              "unknown fields inside settings and top-level accepted");
        check(doc.extraFields.isObject() &&
                  documentJsonMember(doc.extraFields, "futureTopLevel") != nullptr,
              "unknown top-level field preserved");
        check(doc.settingsExtra.isObject() &&
                  documentJsonMember(doc.settingsExtra, "futureSetting") != nullptr,
              "unknown settings field preserved");
        const std::string resaved = doc.serialize();
        check(resaved.find("futureTopLevel") != std::string::npos &&
                  resaved.find("futureSetting") != std::string::npos,
              "unknown fields survive re-serialization");

        check(!doc.deserialize("{\"format\":\"vulkan-settings\",\"version\":99}", &error) &&
                  error.find("newer") != std::string::npos,
              "future version rejected");
        check(!doc.deserialize("{\"format\":\"vulkan-settings\",\"version\":1,\"directories\":{\"weather\":\"\"}}", &error),
              "empty directory entry rejected");
        check(!doc.deserialize("{\"format\":\"vulkan_synapse_controls\":{}}", &error),
              "foreign format rejected");

        SettingsDocument bad = SettingsDocument::makeDefaults();
        const std::string badJson = "{\"format\":\"vulkan-settings\",\"version\":1,"
            "\"directories\":{\"weather\":\"w\",\"scenes\":\"s\",\"animations\":\"a\",\"models\":\"m\",\"animationOutput\":\"o\"},"
            "\"defaults\":{\"weatherProfile\":\"w\",\"scene\":\"s\",\"animation\":\"a\",\"model\":\"m\"},"
            "\"graphicsMode\":\"minimal\",\"settings\":{\"sdfMaxSteps\":9999}}";
        check(!bad.deserialize(badJson, &error),
              "out-of-range settings field rejected");
        const std::string badMode = "{\"format\":\"vulkan-settings\",\"version\":1,"
            "\"directories\":{\"weather\":\"w\",\"scenes\":\"s\",\"animations\":\"a\",\"models\":\"m\",\"animationOutput\":\"o\"},"
            "\"defaults\":{\"weatherProfile\":\"w\",\"scene\":\"s\",\"animation\":\"a\",\"model\":\"m\"},"
            "\"graphicsMode\":\"turbo\"}";
        check(!bad.deserialize(badMode, &error),
              "unknown graphicsMode rejected");
        SettingsDocument wrongType = SettingsDocument::makeDefaults();
        check(!wrongType.deserialize("{\"format\":\"vulkan-settings\",\"version\":1,"
              "\"directories\":{\"weather\":\"w\",\"scenes\":\"s\",\"animations\":\"a\",\"models\":\"m\",\"animationOutput\":\"o\"},"
              "\"defaults\":{\"weatherProfile\":\"w\",\"scene\":\"s\",\"animation\":\"a\",\"model\":\"m\"},"
              "\"settings\":{\"enableShadows\":\"yes\"}}", &error),
              "wrong Settings field type rejected");
    }

    // Atomic save/load and model directory resolution.
    {
        SettingsDocument doc = SettingsDocument::makeGraphicsProfile(GraphicsQuality::Maximum);
        doc.directories.models = "assets/models";
        const std::string path = "/tmp/settings_document_test.vksettings";
        std::string error;
        check(doc.saveToFile(path, &error), "atomic save succeeds");
        check(!std::filesystem::exists(path + ".tmp"),
              "no temporary file remains after save");
        SettingsDocument loaded;
        check(loaded.loadFromFile(path, &error),
              "saved settings document loads");
        check(loaded.sourcePath == path, "loaded document records sourcePath");
        check(loaded.graphicsMode == "maximum" &&
                  loaded.settings.enableShadows &&
                  loaded.settings.sdfMaxSteps == 64,
              "saved profile round-trips content");
        std::error_code ec;
        std::filesystem::remove(path, ec);
        check(loaded.documentPath(SettingsDocumentKind::Model, "cristo-rei") ==
                  "assets/models/cristo-rei.vkmodel",
              "model document path resolves with .vkmodel extension");
        check(std::string(settingsDocumentKindExtension(
                  SettingsDocumentKind::Model)) == ".vkmodel",
              "model kind extension is .vkmodel");
    }

    // Loaded active document reports the settings profile.
    {
        SettingsDocument active = SettingsDocument::loadActive();
        check(active.graphicsMode == "minimal" || active.graphicsMode == "maximum",
              "active settings document has a graphics mode");
        SettingsDocument profile;
        std::string error;
        check(SettingsDocument::loadGraphicsProfile(GraphicsQuality::Maximum,
                                                    profile, &error),
              "maximum profile file loads");
        check(profile.settings.enableShadows &&
                  profile.graphicsMode == "maximum",
              "loaded maximum profile is complete");
        check(SettingsDocument::loadGraphicsProfile(GraphicsQuality::Minimal,
                                                    profile, &error) &&
                  !profile.settings.enableShadows &&
                  profile.graphicsMode == "minimal",
              "loaded minimal profile is complete");
    }

    if (g_failures == 0) {
        std::printf("ok: settings document test (%d checks, 0 failures)\n",
                    g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}

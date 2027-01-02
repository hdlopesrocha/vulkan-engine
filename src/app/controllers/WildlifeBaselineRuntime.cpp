#include "src/app/controllers/WildlifeBaselineRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainPatchProvider.hpp"

namespace {

std::string envString(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : fallback;
}

int envInt(const char* name, int fallback) {
    const char* value = std::getenv(name);
    if (!value || !*value) return fallback;
    char* end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    return end && end != value ? static_cast<int>(parsed) : fallback;
}

float envFloat(const char* name, float fallback) {
    const char* value = std::getenv(name);
    if (!value || !*value) return fallback;
    char* end = nullptr;
    const float parsed = std::strtof(value, &end);
    return end && end != value && std::isfinite(parsed) ? parsed : fallback;
}

std::uint8_t behaviorFromKey(const std::string& key) {
    if (key == "walking" || key == "walk")
        return static_cast<std::uint8_t>(WildlifeBehavior::Walking);
    if (key == "running" || key == "run")
        return static_cast<std::uint8_t>(WildlifeBehavior::Running);
    if (key == "grazing" || key == "graze")
        return static_cast<std::uint8_t>(WildlifeBehavior::Grazing);
    if (key == "browsing" || key == "browse")
        return static_cast<std::uint8_t>(WildlifeBehavior::Browsing);
    if (key == "drinking" || key == "drink")
        return static_cast<std::uint8_t>(WildlifeBehavior::Drinking);
    if (key == "resting" || key == "rest")
        return static_cast<std::uint8_t>(WildlifeBehavior::Resting);
    if (key == "sleeping" || key == "sleep")
        return static_cast<std::uint8_t>(WildlifeBehavior::Sleeping);
    if (key == "escaping" || key == "escape")
        return static_cast<std::uint8_t>(WildlifeBehavior::Escaping);
    if (key == "hunting" || key == "hunt")
        return static_cast<std::uint8_t>(WildlifeBehavior::Hunting);
    if (key == "stalking" || key == "stalk")
        return static_cast<std::uint8_t>(WildlifeBehavior::Stalking);
    return static_cast<std::uint8_t>(WildlifeBehavior::Idle);
}

std::string keyFromBehavior(std::uint8_t behavior) {
    switch (static_cast<WildlifeBehavior>(behavior)) {
        case WildlifeBehavior::Walking: return "walking";
        case WildlifeBehavior::Running: return "running";
        case WildlifeBehavior::Grazing: return "grazing";
        case WildlifeBehavior::Browsing: return "browsing";
        case WildlifeBehavior::Drinking: return "drinking";
        case WildlifeBehavior::Resting: return "resting";
        case WildlifeBehavior::Sleeping: return "sleeping";
        case WildlifeBehavior::Escaping: return "escaping";
        case WildlifeBehavior::Hunting: return "hunting";
        case WildlifeBehavior::Stalking: return "stalking";
        default: return "idle";
    }
}

} // namespace

void WildlifeBaselineRuntime::setDiagnosticPoseOverride(
    bool hasBehavior, const std::string& behaviorKey, bool hasPhase,
    float phaseRad, bool hasSpeed, float speedMps, bool hasAltitude,
    float altitudeMeters, bool hasTerrainPatch,
    const std::string& terrainPatch, bool hasPosX, float posX,
    bool hasPosZ, float posZ) {
    std::lock_guard<std::mutex> lock(diagnosticOverrideMutex_);
    diagnosticOverride_ = DiagnosticOverride{};
    diagnosticOverride_.enabled = hasBehavior || hasPhase || hasSpeed ||
                                  hasAltitude || hasTerrainPatch || hasPosX ||
                                  hasPosZ;
    diagnosticOverride_.hasBehavior = hasBehavior;
    diagnosticOverride_.behavior = behaviorFromKey(behaviorKey);
    diagnosticOverride_.hasPhase = hasPhase;
    diagnosticOverride_.phaseRad = std::isfinite(phaseRad) ? phaseRad : 0.0f;
    diagnosticOverride_.hasSpeed = hasSpeed;
    diagnosticOverride_.speedMps = std::isfinite(speedMps)
        ? std::max(0.0f, speedMps) : 0.0f;
    diagnosticOverride_.hasAltitude = hasAltitude;
    diagnosticOverride_.altitudeMeters = std::isfinite(altitudeMeters)
        ? std::max(0.0f, altitudeMeters) : 0.0f;
    diagnosticOverride_.hasTerrainPatch = hasTerrainPatch;
    diagnosticOverride_.terrainPatch = terrainPatch;
    diagnosticOverride_.hasPosX = hasPosX;
    diagnosticOverride_.posX = std::isfinite(posX) ? posX : 0.0f;
    diagnosticOverride_.hasPosZ = hasPosZ;
    diagnosticOverride_.posZ = std::isfinite(posZ) ? posZ : 0.0f;
}

void WildlifeBaselineRuntime::clearDiagnosticPoseOverride() {
    std::lock_guard<std::mutex> lock(diagnosticOverrideMutex_);
    diagnosticOverride_ = DiagnosticOverride{};
}

void WildlifeBaselineRuntime::reset() {
    clearDiagnosticPoseOverride();
    configuredDocument_ = nullptr;
    configured_ = false;
    loggedBuild_ = false;
    lastLoggedBodies_ = static_cast<std::size_t>(-1);
    config_ = CommandLine{};
    animals_.clear();
    animalProfiles_.clear();
    renderer_.reset();
    groundProvider_.reset();
    lastDiagSignature_ = 0u;
    bodyCount_ = 0u;
    boundsMin_ = glm::vec3(0.0f);
    boundsMax_ = glm::vec3(0.0f);
    summary_.clear();
}

WildlifeBaselineRuntime::CommandLine
WildlifeBaselineRuntime::parseConfig(const SceneDocument* document) {
    CommandLine config;
    config.enabled = true;
    if (document) {
        if (const geojson::Value* block =
                document->configObject("wildlifeBaseline");
            block && block->isObject()) {
            std::string value;
            if (documentJsonReadString(*block, "layout", value))
                config.layout = value;
            if (documentJsonReadString(*block, "defaultSpecies", value))
                config.speciesId = value;
            if (documentJsonReadString(*block, "behavior", value))
                config.behavior = value;
            if (documentJsonReadString(*block, "layoutNote", value))
                config.layoutNote = value;
            if (documentJsonReadString(*block, "terrain", value))
                config.terrainPatches = value == "patches";
            double number = 0.0;
            if (documentJsonReadNumber(*block, "scale", number)) {
                config.scale = static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "speedMps", number)) {
                config.speedMps = static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "travelPhase", number)) {
                config.travelPhase = static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "altitudeMeters", number)) {
                config.altitudeMeters = static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "renderQuality", number)) {
                config.renderQuality =
                    static_cast<int>(std::llround(number));
            }
            if (documentJsonReadNumber(*block, "nearLodDistanceMeters",
                                       number)) {
                config.nearLodDistanceMeters =
                    static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "farLodDistanceMeters",
                                       number)) {
                config.farLodDistanceMeters =
                    static_cast<float>(number);
            }
            if (documentJsonReadNumber(*block, "maxRenderBodies", number)) {
                config.maxRenderBodies =
                    static_cast<int>(std::llround(number));
            }
        }
    }
    config.layout = envString("VULKAN_WILDLIFE_BASELINE_LAYOUT",
                              config.layout);
    config.speciesId = envString("VULKAN_WILDLIFE_BASELINE_SPECIES",
                                 config.speciesId);
    config.behavior = envString("VULKAN_WILDLIFE_BASELINE_BEHAVIOR",
                                config.behavior);
    config.scale = envFloat("VULKAN_WILDLIFE_BASELINE_SCALE", config.scale);
    config.speedMps = envFloat("VULKAN_WILDLIFE_BASELINE_SPEED",
                               config.speedMps);
    config.travelPhase = envFloat("VULKAN_WILDLIFE_BASELINE_PHASE",
                                  config.travelPhase);
    config.altitudeMeters = envFloat("VULKAN_WILDLIFE_BASELINE_ALTITUDE",
                                     config.altitudeMeters);
    config.renderQuality = envInt("VULKAN_WILDLIFE_BASELINE_RENDER_QUALITY",
                                  config.renderQuality);
    config.nearLodDistanceMeters = envFloat(
        "VULKAN_WILDLIFE_BASELINE_NEAR_LOD", config.nearLodDistanceMeters);
    config.farLodDistanceMeters = envFloat(
        "VULKAN_WILDLIFE_BASELINE_FAR_LOD", config.farLodDistanceMeters);
    config.maxRenderBodies = envInt(
        "VULKAN_WILDLIFE_BASELINE_MAX_BODIES", config.maxRenderBodies);
    config.renderQuality = std::clamp(config.renderQuality, 0, 2);
    config.nearLodDistanceMeters = std::max(0.0f, config.nearLodDistanceMeters);
    config.farLodDistanceMeters = std::max(config.nearLodDistanceMeters,
                                           config.farLodDistanceMeters);
    config.maxRenderBodies = std::clamp(config.maxRenderBodies, 1, 2048);
    if (!(config.scale > 0.0f) || !std::isfinite(config.scale))
        config.scale = 1.0f;
    return config;
}

bool WildlifeBaselineRuntime::configure(const SceneDocument* document) {
    if (configured_ && configuredDocument_ == document) return true;
    reset();
    if (!document || !document->configObject("wildlifeBaseline")) return false;
    configuredDocument_ = document;
    config_ = parseConfig(document);
    if (config_.terrainPatches)
        groundProvider_ = std::make_shared<WildlifeTerrainPatchProvider>();
    displayProfiles_.clear();
    displayProfileScale_ = 0.0f;
    if (config_.terrainPatches) {
        const char* dl = std::getenv("VULKAN_WILDLIFE_TERRAIN_DISPLAY_LENGTH");
        const float targetLength = dl && *dl ? std::strtof(dl, nullptr) : 0.0f;
        if (std::isfinite(targetLength) && targetLength > 0.01f) {
            const auto& baseProfiles = defaultWildlifeSpeciesProfiles();
            displayProfiles_ = baseProfiles;
            // Per-species normalization keeps displayed body length constant
            // across the catalogue and scales dimensions + speeds together so
            // normalized gait ratios/mode selection are preserved.
            for (std::size_t i = 0; i < displayProfiles_.size(); ++i) {
                const float f = targetLength /
                    std::max(0.001f, baseProfiles[i].bodyLengthMeters);
                WildlifeSpeciesProfile& p = displayProfiles_[i];
                p.bodyLengthMeters *= f;
                p.bodyHeightMeters *= f;
                p.walkSpeedMps *= f;
                p.runSpeedMps *= f;
                p.maxSpeedMps *= f;
            }
        }
    }
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::uint8_t behavior = behaviorFromKey(config_.behavior);

    auto makeAnimal = [&](std::uint32_t speciesIndex, std::uint64_t id,
                          const glm::vec2& position,
                          float scaleMultiplier) {
        WildlifeRenderAnimal animal;
        animal.id = id;
        animal.speciesIndex = speciesIndex;
        animal.position = position;
        animal.elevationMeters = 0.0f;
        animal.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
        animal.heading = glm::vec2(1.0f, 0.0f);
        animal.speedMps = config_.speedMps;
        animal.altitudeMeters = config_.altitudeMeters;
        animal.locomotionPhase = config_.travelPhase;
        animal.behavior = behavior;
        animal.activity = 0u;
        animal.developmentalStage =
            static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
        animal.ageYears = profiles[speciesIndex].maturityAgeYears;
        animal.health = 1.0f;
        animal.energy = 0.8f;
        animal.scale = std::max(0.001f, config_.scale * scaleMultiplier);
        animal.aggregateCount = 1u;
        animal.aggregate = false;
        return animal;
    };

    if (config_.layout == "overview" || config_.layout == "overview_true_scale" ||
        config_.layout == "overview_normalized") {
        const bool normalized = config_.layout == "overview_normalized";
        if (config_.layout == "overview") config_.layout = "overview_true_scale";
        // Uniform two-row catalogue layout. True-scale overview keeps every
        // animal at scale 1.0 and spaces rows by absolute metres; normalized
        // overview gives each animal the same 1.0 m display length so the
        // 2.5 cm bumblebee is inspectable beside the 1.9 m red deer. The
        // normalized mode is diagnostic layout only and is never used for
        // anatomical scale measurements.
        constexpr int kColumns = 7;
        const float targetLength = 1.0f;
        float rowWidths[2] = {0.0f, 0.0f};
        float cursor[2] = {0.0f, 0.0f};
        std::vector<float> spacing(profiles.size(), 1.0f);
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            const int row = i < kColumns ? 0 : 1;
            const auto& p = profiles[i];
            float step = 0.0f;
            if (normalized) {
                step = std::max(1.15f, targetLength +
                    p.bodyHeightMeters / p.bodyLengthMeters * targetLength * 0.55f);
            } else {
                step = std::max(p.bodyLengthMeters * 1.25f,
                                p.bodyLengthMeters * (p.canFly ? 1.6f : 1.25f));
            }
            spacing[i] = step;
            rowWidths[row] += step;
        }
        float maxHeight = 0.15f;
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            const auto& p = profiles[i];
            const float height = normalized
                ? p.bodyHeightMeters / p.bodyLengthMeters * targetLength
                : p.bodyHeightMeters;
            maxHeight = std::max(maxHeight, height * (p.hasAntlers ? 1.25f : 1.0f));
        }
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            const auto& p = profiles[i];
            const int row = i < kColumns ? 0 : 1;
            const float scaleMultiplier = normalized
                ? targetLength / p.bodyLengthMeters : 1.0f;
            const float x = cursor[row] + spacing[i] * 0.5f -
                            rowWidths[row] * 0.5f;
            cursor[row] += spacing[i];
            const float rowSeparation = normalized ? 0.95f
                                                   : std::max(0.8f, maxHeight * 0.7f);
            const float z = row == 0 ? rowSeparation : -rowSeparation;
            animals_.push_back(makeAnimal(
                static_cast<std::uint32_t>(i),
                0xBA5E0000ull + static_cast<std::uint64_t>(i) + 1u,
                glm::vec2(x, z), scaleMultiplier));
            animalProfiles_.push_back(&p);
        }
        config_.speciesId = "*";
        config_.layoutNote = normalized
            ? "overview_normalized: display-normalized to 1.0 m body length "
              "per species (two rows, 7+6); not for anatomical scale measurement"
            : "overview_true_scale: every species at scale 1.0 in SI metres "
              "(two rows, 7+6)";
        std::ostringstream log;
        log << "[WildlifeBaseline] configured layout=" << config_.layout
            << " species=" << config_.speciesId
            << " animals=" << animals_.size()
            << " behavior=" << keyFromBehavior(behavior)
            << " scale=" << config_.scale
            << " renderQuality=" << config_.renderQuality
            << " nearLOD=" << config_.nearLodDistanceMeters
            << " farLOD=" << config_.farLodDistanceMeters
            << " maxBodies=" << config_.maxRenderBodies
            << " note=\"" << config_.layoutNote << "\"";
        summary_ = log.str();
        std::cout << summary_ << std::endl;
        configured_ = true;
        return true;
    }

    // Isolated single-species specimen.
    const std::size_t speciesIndex =
        wildlifeSpeciesIndexById(config_.speciesId.c_str());
    if (speciesIndex >= profiles.size()) {
        std::cerr << "[WildlifeBaseline] unknown species '"
                  << config_.speciesId << "' (falling back to red_deer)\n";
        config_.speciesId = "red_deer";
    }
    const std::size_t resolved =
        wildlifeSpeciesIndexById(config_.speciesId.c_str());
    const auto& profile = profiles[resolved];
    const glm::vec2 singlePosition = config_.terrainPatches
        ? WildlifeTerrainPatchProvider::patchCenter(0) : glm::vec2(0.0f);
    animals_.push_back(makeAnimal(
        static_cast<std::uint32_t>(resolved),
        0xBA5E1000ull + static_cast<std::uint64_t>(resolved) + 1u,
        singlePosition, 1.0f));
    animalProfiles_.push_back(&profile);
    config_.speciesId = profile.id;
    config_.layout = "single";
    config_.layoutNote = config_.terrainPatches
        ? "isolated_specimen on Task 05 analytic terrain patch #0 (flat); "
          "diagnostic display scale from env/camera config"
        : "isolated_specimen: single animal at origin, "
          "scale=1.0, heading +X, ground y=0";
    std::ostringstream log;
    log << "[WildlifeBaseline] configured layout=single species="
        << profile.id << " [" << profile.commonName << " / "
        << profile.scientificName << "] category="
        << wildlifeSpeciesCategoryName(profile.category)
        << " behavior=" << keyFromBehavior(behavior)
        << " scale=" << animals_.front().scale
        << " renderQuality=" << config_.renderQuality
        << " nearLOD=" << config_.nearLodDistanceMeters
        << " farLOD=" << config_.farLodDistanceMeters
        << " maxBodies=" << config_.maxRenderBodies
        << " bodyLengthMeters=" << profile.bodyLengthMeters
        << " bodyHeightMeters=" << profile.bodyHeightMeters
        << " bodyMassKg=" << profile.bodyMassKg
        << " flags[ears=" << (profile.hasEars ? 1 : 0)
        << " tail=" << (profile.hasTail ? 1 : 0)
        << " antlers=" << (profile.hasAntlers ? 1 : 0)
        << " horns=" << (profile.hasHorns ? 1 : 0)
        << " wings=" << (profile.hasWings ? 1 : 0)
        << " canFly=" << (profile.canFly ? 1 : 0) << "]"
        << " styles[body=" << static_cast<int>(profile.bodyMaterialStyle)
        << " secondary=" << static_cast<int>(profile.secondaryMaterialStyle)
        << " accent=" << static_cast<int>(profile.accentMaterialStyle) << "]";
    summary_ = log.str();
    std::cout << summary_ << std::endl;
    configured_ = true;
    return true;
}

void WildlifeBaselineRuntime::build(const glm::mat4& viewProj,
                                    const glm::vec3& cameraPosition,
                                    std::vector<DynamicSdfBodyGpu>& outBodies) {
    outBodies.clear();
    if (!configured_ || animals_.empty()) return;
    const auto& defaultProfiles = defaultWildlifeSpeciesProfiles();
    const auto& profiles = displayProfiles_.empty() ? defaultProfiles
                                                    : displayProfiles_;
    const bool displayNormalized = !displayProfiles_.empty();
    DiagnosticOverride override;
    {
        std::lock_guard<std::mutex> lock(diagnosticOverrideMutex_);
        override = diagnosticOverride_;
    }
    std::vector<WildlifeRenderAnimal> effectiveAnimals = animals_;
    if (override.enabled) {
        for (WildlifeRenderAnimal& animal : effectiveAnimals) {
            if (override.hasBehavior)
                animal.behavior = override.behavior;
            if (override.hasPhase)
                animal.locomotionPhase = override.phaseRad;
            if (override.hasSpeed)
                animal.speedMps = override.speedMps;
            if (override.hasAltitude)
                animal.altitudeMeters = override.altitudeMeters;
            if (override.hasTerrainPatch) {
                int patch = -1;
                for (int i = 0;
                     i < static_cast<int>(WildlifeTerrainPatchProvider::kPatchCount);
                     ++i) {
                    if (std::string(WildlifeTerrainPatchProvider::patchName(i)) ==
                        override.terrainPatch) {
                        patch = i;
                        break;
                    }
                }
                if (patch < 0) {
                    char* end = nullptr;
                    const long v = std::strtol(
                        override.terrainPatch.c_str(), &end, 10);
                    if (end && end != override.terrainPatch.c_str())
                        patch = static_cast<int>(v);
                }
                if (patch >= 0 &&
                    patch < static_cast<int>(WildlifeTerrainPatchProvider::kPatchCount)) {
                    const glm::vec2 c =
                        WildlifeTerrainPatchProvider::patchCenter(patch);
                    animal.position = glm::vec2(c.x, c.y);
                }
            }
            if (override.hasPosX) animal.position.x = override.posX;
            if (override.hasPosZ) animal.position.y = override.posZ;
        }
    }
    if (displayNormalized) {
        for (WildlifeRenderAnimal& animal : effectiveAnimals) {
            if (animal.speciesIndex < defaultProfiles.size() &&
                animal.speciesIndex < profiles.size()) {
                const float f = profiles[animal.speciesIndex].bodyLengthMeters /
                    std::max(0.001f, defaultProfiles[animal.speciesIndex].bodyLengthMeters);
                animal.speedMps *= f;
                // Altitude remains absolute world metres above the scene
                // ground plane; it is not body-relative display scaling.
            }
        }
    }
    if (groundProvider_) {
        for (WildlifeRenderAnimal& animal : effectiveAnimals) {
            const WildlifeGroundSample s =
                groundProvider_->sampleGround(animal.position.x, animal.position.y);
            if (s.valid()) {
                animal.elevationMeters = s.position.y;
                animal.groundNormal = s.normal;
            }
        }
    }
    const WildlifeRenderSnapshot snapshot =
        WildlifeRenderSnapshot::createDiagnostic(
            std::move(effectiveAnimals), config_.renderQuality,
            config_.nearLodDistanceMeters, config_.farLodDistanceMeters,
            config_.maxRenderBodies);
    renderer_.build(snapshot, profiles, viewProj, cameraPosition, outBodies,
                    nullptr, groundProvider_.get());
    bodyCount_ = outBodies.size();
    boundsMin_ = glm::vec3(std::numeric_limits<float>::max());
    boundsMax_ = glm::vec3(std::numeric_limits<float>::lowest());
    for (const DynamicSdfBodyGpu& body : outBodies) {
        boundsMin_ = glm::min(boundsMin_, glm::vec3(body.boundsMin));
        boundsMax_ = glm::max(boundsMax_, glm::vec3(body.boundsMax));
    }
    if (outBodies.empty()) {
        boundsMin_ = glm::vec3(0.0f);
        boundsMax_ = glm::vec3(0.0f);
    }
    if (!loggedBuild_ || bodyCount_ != lastLoggedBodies_) {
        loggedBuild_ = true;
        lastLoggedBodies_ = bodyCount_;
        const WildlifeRenderer::Stats& s = renderer_.stats();
        std::cout << "[WildlifeBaseline] build bodies=" << s.bodyCount
                  << " visible=" << s.visibleAnimals
                  << " updated=" << s.updatedAnimals
                  << " reused=" << s.reusedAnimals
                  << " near=" << s.nearLodAnimals
                  << " mid=" << s.midLodAnimals
                  << " far=" << s.farLodAnimals
                  << " capped=" << s.capSkippedAnimals
                  << " boundsMin=(" << boundsMin_.x << "," << boundsMin_.y
                  << "," << boundsMin_.z << ") boundsMax=(" << boundsMax_.x
                  << "," << boundsMax_.y << "," << boundsMax_.z << ")"
                  << std::endl;
    }
    const WildlifeRenderer::Stats& s = renderer_.stats();
    const std::uint64_t diagSig =
        (static_cast<std::uint64_t>(s.groundQueries) << 32u) ^
        (static_cast<std::uint64_t>(s.terrainContacts) << 16u) ^
        static_cast<std::uint64_t>(s.poseSolves);
    if (std::getenv("VULKAN_WILDLIFE_GROUND_DIAGNOSTICS") != nullptr &&
        s.poseSolves > 0u && diagSig != lastDiagSignature_) {
        lastDiagSignature_ = diagSig;
        std::cout << "[WildlifeGround] provider="
                  << (groundProvider_ ? groundProvider_->name() : "none")
                  << " revision="
                  << (groundProvider_ ? groundProvider_->revision() : 0u)
                  << " surface="
                  << (groundProvider_ ? groundProvider_->surfaceIdentity() : 0u)
                  << " queries=" << s.groundQueries
                  << " ok=" << s.groundQuerySuccess
                  << " fail=" << s.groundQueryFailures
                  << " dupSaved=" << s.duplicateGroundQueriesSaved
                  << " terrainContacts=" << s.terrainContacts
                  << " midTangent=" << s.midTangentContacts
                  << " planarContacts=" << s.planarContacts
                  << " invalidTargets=" << s.invalidTargets
                  << " unreachable=" << s.unreachableTargets
                  << " iterations=" << s.solverIterations
                  << " jointClamps=" << s.jointLimitClamps
                  << " jointViolations=" << s.jointLimitViolations
                  << " maxSegmentError=" << s.maxSegmentLengthError
                  << " contactChanges=" << s.contactChanges
                  << " nearQueries=" << s.nearGroundQueries
                  << " midQueries=" << s.midGroundQueries
                  << " farQueries=" << s.farGroundQueries
                  << " cacheFast=" << s.cacheFastPathReuses
                  << " cachePose=" << s.cachePoseHashReuses
                  << " invalidations=" << s.cacheInvalidations
                  << std::endl;
    }
    (void)animalProfiles_;
}

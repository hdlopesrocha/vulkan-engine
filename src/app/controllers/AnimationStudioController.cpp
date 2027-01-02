#include "src/app/controllers/AnimationStudioController.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/render/gpu/core/MemoryHeapBudget.hpp"
#include "src/world/scenes/SceneStatistics.hpp"

#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include <GLFW/glfw3.h>

#include "src/app/MyApp.hpp"
#include "src/app/controllers/AnimationAppSceneHost.hpp"
#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/voice/SpeechSynthesisRequest.hpp"
#include "src/core/voice/SpeechSynthesisResult.hpp"
#include "src/core/voice/VisemeMapper.hpp"
#include "src/core/voice/VisemeTimeline.hpp"
#include "src/core/voice/WavCodec.hpp"
#include "src/world/characters/CharacterSpeechUtterance.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/commands/animation/AnimationCommandFactory.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/render/offline/AudioClipDecoder.hpp"
#include "src/render/offline/ExportRecovery.hpp"
#include "src/render/offline/Mp4Encoder.hpp"
#include "src/render/passes/sdf/SdfRenderer.hpp"
#include "src/render/passes/sky/SkyRenderer.hpp"
#include "src/render/passes/vegetation/VegetationRenderer.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/lighting/PointLight.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/weather/WeatherSystem.hpp"

namespace {

uint64_t hashMix(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    return h;
}
uint64_t hashDouble(uint64_t h, double v) {
    uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return hashMix(h, bits);
}
uint64_t hashString(uint64_t h, const std::string& s) {
    for (unsigned char c : s) h = hashMix(h, c);
    return hashMix(h, 0xffu);
}

std::vector<std::string> splitId(const std::string& id) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : id) {
        if (c == '.') {
            parts.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    parts.push_back(cur);
    return parts;
}

bool parseIndex(const std::string& s, int& out) {
    if (s.empty()) return false;
    try {
        size_t pos = 0;
        const int v = std::stoi(s, &pos);
        if (pos != s.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

glm::quat lookAtQuat(const glm::vec3& pos, const glm::vec3& target,
                     const glm::vec3& up) {
    glm::vec3 f = target - pos;
    if (glm::dot(f, f) < 1e-10f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    f = glm::normalize(f);
    glm::vec3 s = glm::cross(f, up);
    if (glm::dot(s, s) < 1e-8f) s = glm::cross(f, glm::vec3(0.0f, 0.0f, 1.0f));
    if (glm::dot(s, s) < 1e-8f) s = glm::vec3(1.0f, 0.0f, 0.0f);
    s = glm::normalize(s);
    const glm::vec3 u = glm::cross(s, f);
    const glm::mat3 m(s, u, -f);
    return glm::normalize(glm::quat_cast(m));
}

float fovFromFocalLength(float focalMm, float sensorHeightMm) {
    const float f = std::max(focalMm, 1e-3f);
    const float sensor = std::max(sensorHeightMm, 1e-3f);
    return glm::degrees(2.0f * std::atan(sensor / (2.0f * f)));
}

std::string resolvePath (const std::string& baseDir, const std::string& path) {
    if (path.empty()) return baseDir;
    const std::filesystem::path p(path);
    if (p.is_absolute()) return p.string();
    return (std::filesystem::path(baseDir) / p).string();
}

bool fileExistsNonEmpty(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec) &&
           std::filesystem::is_regular_file(path, ec) &&
           std::filesystem::file_size(path, ec) > 0;
}

double srgb8ToLinear(uint8_t value) {
    const double s = static_cast<double>(value) / 255.0;
    return (s <= 0.04045) ? (s / 12.92)
                          : std::pow((s + 0.055) / 1.055, 2.4);
}

uint8_t linearToSrgb8(double linear) {
    const double lin = std::clamp(linear, 0.0, 1.0);
    const double s = (lin <= 0.0031308) ? (lin * 12.92)
                                        : (1.055 * std::pow(lin, 1.0 / 2.4) - 0.055);
    return static_cast<uint8_t>(std::lround(std::clamp(s, 0.0, 1.0) * 255.0));
}

// Linear-light cross-dissolve of two captured RGBA/BGRA8 frames.
bool blendCapturedFrames(const std::vector<uint8_t>& outgoing,
                         const uint8_t* incoming, size_t bytes, VkFormat format,
                         double incomingWeight, std::vector<uint8_t>& out) {
    if (!incoming || bytes == 0 || outgoing.size() != bytes) return false;
    const bool bgra = (format == VK_FORMAT_B8G8R8A8_SRGB ||
                       format == VK_FORMAT_B8G8R8A8_UNORM);
    const bool rgba = (format == VK_FORMAT_R8G8B8A8_SRGB ||
                       format == VK_FORMAT_R8G8B8A8_UNORM);
    if (!bgra && !rgba) return false;
    const double w = std::clamp(incomingWeight, 0.0, 1.0);
    const double inv = 1.0 - w;
    out.resize(bytes);
    const int ro = bgra ? 2 : 0;
    const int bo = bgra ? 0 : 2;
    for (size_t i = 0; i + 3 < bytes; i += 4) {
        for (int c = 0; c < 3; ++c) {
            const int offset = (c == 0) ? ro : ((c == 2) ? bo : 1);
            const uint8_t a = outgoing[i + static_cast<size_t>(offset)];
            const uint8_t b = incoming[i + static_cast<size_t>(offset)];
            const double mixed = srgb8ToLinear(a) * inv + srgb8ToLinear(b) * w;
            out[i + static_cast<size_t>(offset)] = linearToSrgb8(mixed);
        }
        out[i + 3] = static_cast<uint8_t>(std::lround(
            std::clamp(static_cast<double>(outgoing[i + 3]) * inv +
                       static_cast<double>(incoming[i + 3]) * w, 0.0, 255.0)));
    }
    return true;
}

bool smokeEffectEqual(const SdfSmokeConfig& a, const SdfSmokeConfig& b) {
    return a.enabled == b.enabled && a.pos == b.pos && a.scale == b.scale &&
           a.shape == b.shape && a.yawDeg == b.yawDeg && a.pitchDeg == b.pitchDeg &&
           a.rollDeg == b.rollDeg && a.seed == b.seed && a.density == b.density &&
           a.absorption == b.absorption && a.scattering == b.scattering &&
           a.growthDuration == b.growthDuration && a.loopDuration == b.loopDuration &&
           a.dissipation == b.dissipation && a.noiseScale == b.noiseScale &&
           a.noiseStrength == b.noiseStrength && a.noiseWarp == b.noiseWarp &&
           a.windSpeed == b.windSpeed && a.windAngleDeg == b.windAngleDeg &&
           a.densityScale == b.densityScale && a.shadowSamples == b.shadowSamples &&
           a.shadowStrength == b.shadowStrength && a.heatStrength == b.heatStrength &&
           a.smokeColor == b.smokeColor && a.debugView == b.debugView;
}
bool bulletEffectEqual(const SdfBulletConfig& a, const SdfBulletConfig& b) {
    return a.radius == b.radius && a.finalRadius == b.finalRadius &&
           a.loopDuration == b.loopDuration && a.speed == b.speed &&
           a.length == b.length && a.angleDeg == b.angleDeg &&
           a.autoFire == b.autoFire && a.tunnelStrength == b.tunnelStrength &&
           a.tunnelFalloff == b.tunnelFalloff && a.wakeStrength == b.wakeStrength &&
           a.wakeRadius == b.wakeRadius && a.wakeExpansion == b.wakeExpansion &&
           a.wakeLength == b.wakeLength && a.wakeDissipation == b.wakeDissipation &&
           a.pressureRadius == b.pressureRadius &&
           a.pressureStrength == b.pressureStrength && a.rippleAmp == b.rippleAmp &&
           a.rippleFreq == b.rippleFreq && a.turbScale == b.turbScale &&
           a.turbStrength == b.turbStrength && a.turbSpeed == b.turbSpeed &&
           a.goldDeep == b.goldDeep && a.goldBright == b.goldBright &&
           a.goldSpecPower == b.goldSpecPower &&
           a.goldSpecStrength == b.goldSpecStrength &&
           a.goldFresnelBoost == b.goldFresnelBoost &&
           a.goldWarmFloor == b.goldWarmFloor &&
           a.goldPatternScale == b.goldPatternScale &&
           a.goldNormalDistort == b.goldNormalDistort;
}

std::string sanitizedSlug(const std::string& name, int index) {
    std::string out;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u)) out.push_back(static_cast<char>(std::tolower(u)));
        else if (!out.empty() && out.back() != '_') out.push_back('_');
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) out = "animation_" + std::to_string(index + 1);
    return out;
}

}  // namespace

AnimationStudioController::AnimationStudioController() = default;

AnimationStudioController::~AnimationStudioController() {
    // Never touch Vulkan here: MyApp::clean/stopBackgroundThreads call
    // shutdown() before teardown. Only join CPU threads safely.
    encodeThreadCancel_.store(true);
    if (encodeThread_.joinable()) {
        if (encodeThread_.get_id() != std::this_thread::get_id())
            encodeThread_.join();
        else
            encodeThread_.detach();
    }
    if (encoder_) encoder_->cancel();
}

void AnimationStudioController::initialize(MyApp* app) {
    app_ = app;
    registry_.clear();
    registry_.registerBuiltins();
    project_.name = "Untitled Animation";
    project_.ensureDefaultSequence();
    if (project_.sequences.size() >= 1) {
        AnimationSequence& seq = project_.sequences[0];
        seq.durationSeconds = project_.durationSeconds;
        seq.renderSettings = project_.renderSettings;
    }
    appHost_ = std::make_unique<AnimationAppSceneHost>(app_);
    project_.sceneRecipe.sceneType = "referenced";
    configureClockForActiveSequence();
    clock_.reset();
    syncProjectSceneIdentity();
    configureRuntimeFromProject();
    runtimeWasReset_ = false;
    refreshPropertyRegistry();
    statusMessage_ = "Idle";
}

void AnimationStudioController::shutdown(bool deviceLost) {
    encodeThreadCancel_.store(true);
    if (encodeThread_.joinable()) {
        if (encodeThread_.get_id() != std::this_thread::get_id())
            encodeThread_.join();
        else
            encodeThread_.detach();
    }
    encodeThreadRunning_.store(false);
    if (deviceLost) {
        if (app_ && app_->videoTextureService)
            app_->videoTextureService->endDeterministicPlayback();
        encoder_.reset();
        capture_.reset();
        renderSnapshot_.reset();
        previewSnapshot_.reset();
        offlineSessionActive_ = false;
        offlineFrameSlotPrimed_ = false;
        renderState_ = RenderState::Idle;
        return;
    }
    playing_ = false;
    if (offlineSessionActive_ || encoder_ || capture_) {
        if (encoder_) encoder_->cancel();
        restoreInteractiveSession();
    }
    if (previewEnabled_) {
        restorePreviewSnapshot();
    }
    previewEnabled_ = false;
    playing_ = false;
    renderState_ = RenderState::Idle;
    if (app_) {
        app_->deterministicAnimationActive_ = false;
        app_->animationOfflineRenderActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
}

void AnimationStudioController::ensureDefaultRecipeIsReferenced() {
    AnimationSceneRecipe& r = project_.sceneRecipe;
    const bool defaultLike = r.sceneType == "empty" &&
        r.sceneConfiguration.object.empty() && r.terrainConfiguration.object.empty() &&
        r.initialEnvironment.object.empty() && r.proceduralSeeds.object.empty() &&
        r.materials.object.empty() && r.dependencyVersions.object.empty() &&
        r.dynamicLayers.empty() && r.objects.empty() && r.assets.assets.empty() &&
        r.requiredFeatures.empty() && !project_.scenePath.empty();
    if (defaultLike) r.sceneType = "referenced";
}

void AnimationStudioController::syncProjectSceneIdentity() {
    if (!app_) return;
    if (project_.scenePath.empty()) {
        project_.scenePath = "active_scene";
    }
    const std::string canonical =
        AnimationProject::canonicalSceneReferencePath(project_.scenePath);
    if (!canonical.empty()) project_.scenePath = canonical;
    if (project_.sceneTitle.empty()) {
        project_.sceneTitle = "Active Scene";
    }
    project_.sceneContentVersion = app_->raymarchTable_.version;
    ensureDefaultRecipeIsReferenced();
    if (project_.sceneRecipe.sceneType == "referenced") {
        if (project_.sceneRecipe.sceneName.empty() || project_.sceneRecipe.sceneName == "Scene")
            project_.sceneRecipe.sceneName = project_.sceneTitle;
    }
    project_.syncSceneSourceMetadata();
}

void AnimationStudioController::configureRuntimeFromProject() {
    if (!appHost_) appHost_ = std::make_unique<AnimationAppSceneHost>(app_);
    const double duration = project_.combinedDuration() > 0.0
        ? project_.combinedDuration() : project_.durationSeconds;
    commandRuntime_.configure(appHost_.get(), project_.sceneRecipe, &project_.commandLog,
                              project_.simulation, project_.frameRate(), duration);
}

bool AnimationStudioController::ensureRuntimeConfigured(bool resetIfNeeded,
                                                       std::string* error) {
    if (!appHost_) appHost_ = std::make_unique<AnimationAppSceneHost>(app_);
    if (!commandRuntime_.isConfigured()) configureRuntimeFromProject();
    if (resetIfNeeded && !runtimeWasReset_) {
        configureRuntimeFromProject();
        std::string err;
        if (!commandRuntime_.reset(&err)) {
            if (error) *error = err;
            renderError_ = "scene reconstruction failed: " + err;
            statusMessage_ = renderError_;
            return false;
        }
        runtimeWasReset_ = true;
    }
    return true;
}

void AnimationStudioController::configureClockForActiveSequence() {
    clock_.setFrameRateRational(project_.frameRateNumerator, project_.frameRateDenominator);
    const AnimationSequence& seq = project_.activeSequence();
    const double duration = seq.durationSeconds > 0.0 ? seq.durationSeconds : project_.durationSeconds;
    clock_.setDuration(duration);
    clock_.setLooping(project_.looping);
    if (clock_.mode() != AnimationClockMode::Realtime)
        clock_.setMode(AnimationClockMode::Deterministic);
}

void AnimationStudioController::refreshPropertyRegistry() {
    registry_.clear();
    registry_.registerBuiltins();
    if (!app_) return;
    if (lighting::LightCollection* lights = app_->activeLightCollection()) {
        const std::vector<lighting::Light*> all = lights->all();
        for (const lighting::Light* light : all) {
            if (!light) continue;
            const std::string prefix = "light." + std::to_string(light->id()) + ".";
            const std::string label = "Light " + std::to_string(light->id()) +
                (light->name().empty() ? "" : " (" + light->name() + ")");
            AnimationPropertyDescriptor d;
            d.id = prefix + "intensity";
            d.displayName = label + " Intensity";
            d.category = "Lights";
            d.type = AnimationValueType::Float;
            d.defaultInterpolation = InterpolationMode::Linear;
            d.hasRange = true; d.minValue = 0.0f; d.maxValue = 100.0f;
            registry_.registerProperty(d);
            d.id = prefix + "color";
            d.displayName = label + " Color";
            d.type = AnimationValueType::Color;
            d.hasRange = false;
            registry_.registerProperty(d);
            if (light->type() == lighting::LightType::Directional) {
                d.id = prefix + "direction";
                d.displayName = label + " Direction";
                d.type = AnimationValueType::Vec3;
                d.hasRange = true; d.minValue = -1.0f; d.maxValue = 1.0f;
                registry_.registerProperty(d);
            } else if (light->type() == lighting::LightType::Point) {
                d.id = prefix + "position";
                d.displayName = label + " Position";
                d.type = AnimationValueType::Vec3;
                d.hasRange = false;
                registry_.registerProperty(d);
            }
        }
    }
    if (app_->world) {
        Scene& scene = app_->world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            if (const Layer* layer = scene.layerAt(i)) {
                AnimationPropertyDescriptor d;
                d.id = "layer." + std::to_string(layer->id()) + ".visible";
                d.displayName = "Layer " + layer->name() + " Visible";
                d.category = "Scene Objects";
                d.type = AnimationValueType::Bool;
                d.defaultInterpolation = InterpolationMode::Constant;
                registry_.registerProperty(d);
            }
        }
        registryLayerCount_ = scene.layerCount();
    }
    if (app_->proceduralMaterials_ && app_->proceduralMaterials_->ready()) {
        const uint32_t count = app_->proceduralMaterials_->baseCount();
        for (uint32_t base = 0; base < count; ++base) {
            const std::string prefix = "procedural." + std::to_string(base) + ".";
            const std::string label = "Procedural " + std::to_string(base);
            AnimationPropertyDescriptor d;
            d.id = prefix + "roughness";
            d.displayName = label + " Roughness";
            d.category = "Procedural Materials";
            d.type = AnimationValueType::Float;
            d.defaultInterpolation = InterpolationMode::Linear;
            d.hasRange = true; d.minValue = 0.0f; d.maxValue = 1.0f;
            registry_.registerProperty(d);
            d.id = prefix + "metallic";
            d.displayName = label + " Metallic";
            d.hasRange = true; d.minValue = 0.0f; d.maxValue = 1.0f;
            registry_.registerProperty(d);
            d.id = prefix + "wetness";
            d.displayName = label + " Wetness";
            d.hasRange = true; d.minValue = 0.0f; d.maxValue = 1.0f;
            registry_.registerProperty(d);
            d.id = prefix + "primaryColor";
            d.displayName = label + " Primary Color";
            d.type = AnimationValueType::Color;
            d.hasRange = false;
            registry_.registerProperty(d);
        }
        registryProceduralCount_ = count;
    }
    registryScenePtr_ = app_->world ? &app_->world->activeScene() : nullptr;
    if (lighting::LightCollection* lights = app_->activeLightCollection())
        registryLightCount_ = lights->size();
}

void AnimationStudioController::refreshPropertyRegistryIfNeeded() {
    if (!app_) return;
    const void* scenePtr = app_->world ? &app_->world->activeScene() : nullptr;
    const size_t lightCount = app_->activeLightCollection()
        ? app_->activeLightCollection()->size() : 0;
    size_t layerCount = 0;
    if (app_->world) layerCount = app_->world->activeScene().layerCount();
    size_t procCount = 0;
    if (app_->proceduralMaterials_ && app_->proceduralMaterials_->ready())
        procCount = app_->proceduralMaterials_->baseCount();
    if (scenePtr != registryScenePtr_ || lightCount != registryLightCount_ ||
        layerCount != registryLayerCount_ || procCount != registryProceduralCount_) {
        refreshPropertyRegistry();
    }
}

// ── Preview playback ────────────────────────────────────────────────────────

void AnimationStudioController::ensurePreviewSnapshot() {
    if (!app_ || previewSnapshot_) return;
    previewSnapshot_ = std::make_unique<AnimationEngineSnapshot>();
    previewSnapshot_->capture(*app_);
    if (app_->activeWeather_) app_->activeWeather_->applyImmediately();
    lastTimeOfDayValue_ = -1;
    lastSeasonValue_ = -1;
    lastWeatherPresetValue_ = -1;
}

void AnimationStudioController::restorePreviewSnapshot() {
    playing_ = false;
    if (previewSnapshot_ && app_) {
        previewSnapshot_->restore(*app_);
        app_->raymarchDirty_ = true;
        app_->raymarchDirtyTime_ = 1.0f;
    }
    previewSnapshot_.reset();
    previewEnabled_ = false;
    runtimeWasReset_ = false;
    effectConfigApplied_ = false;
    clock_.setMode(AnimationClockMode::Deterministic);
    if (app_) {
        app_->deterministicAnimationActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
}

void AnimationStudioController::invalidatePreviewSnapshot() {
    if (previewEnabled_) restorePreviewSnapshot();
    previewSnapshot_.reset();
}

void AnimationStudioController::play() {
    if (!app_) return;
    ensurePreviewSnapshot();
    previewEnabled_ = true;
    playing_ = true;
    configureClockForActiveSequence();
    clock_.setMode(AnimationClockMode::Realtime);
    statusMessage_ = "Preview playing";
}

void AnimationStudioController::pause() {
    playing_ = false;
    clock_.setMode(AnimationClockMode::Deterministic);
    statusMessage_ = "Preview paused";
}

void AnimationStudioController::stop() {
    playing_ = false;
    if (previewEnabled_ && previewSnapshot_) {
        restorePreviewSnapshot();
    } else {
        previewEnabled_ = false;
    }
    clock_.setMode(AnimationClockMode::Deterministic);
    clock_.reset();
    configureClockForActiveSequence();
    if (app_) {
        app_->deterministicAnimationActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
    statusMessage_ = "Preview stopped";
}

void AnimationStudioController::stepFrame(int delta) {
    if (!app_) return;
    configureClockForActiveSequence();
    const int64_t target = std::max<int64_t>(0, clock_.frame() + delta);
    setCurrentFrame(target);
}

void AnimationStudioController::goToFirstFrame() { setCurrentFrame(0); }

void AnimationStudioController::goToLastFrame() {
    configureClockForActiveSequence();
    const int64_t count = clock_.frameCount();
    setCurrentFrame(std::max<int64_t>(0, count - 1));
}

void AnimationStudioController::setCurrentFrame(int64_t frame) {
    if (!app_) return;
    configureClockForActiveSequence();
    ensurePreviewSnapshot();
    previewEnabled_ = true;
    playing_ = false;
    clock_.setMode(AnimationClockMode::Deterministic);
    const int64_t clamped = std::max<int64_t>(0, frame);
    clock_.setFrame(clamped);
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError)) {
        renderError_ = runtimeError;
        statusMessage_ = "Seek failed: " + runtimeError;
    } else if (!commandRuntime_.seekTo(clock_.time(), clamped, &runtimeError)) {
        renderError_ = runtimeError;
        statusMessage_ = "Seek failed: " + runtimeError;
    }
    applyInteractiveState();
}

void AnimationStudioController::setLooping(bool looping) {
    project_.looping = looping;
    clock_.setLooping(looping);
}

void AnimationStudioController::setPreviewEnabled(bool enabled) {
    if (!app_) return;
    if (enabled == previewEnabled_) return;
    if (enabled) {
        configureClockForActiveSequence();
        ensurePreviewSnapshot();
        previewEnabled_ = true;
        clock_.setMode(AnimationClockMode::Deterministic);
        applyInteractiveState();
    } else {
        const int64_t keepFrame = clock_.frame();
        restorePreviewSnapshot();
        previewEnabled_ = false;
        clock_.setFrame(keepFrame);
    }
}

void AnimationStudioController::beginInteractiveFrame(float wallDeltaSeconds) {
    pollBackgroundJobs();
    if (offlineSessionActive_ || !app_) return;
    if (!previewEnabled_) {
        app_->deterministicAnimationActive_ = false;
        app_->animationFovOverride_ = -1.0f;
        // Keep an enabled destruction sequence stepped even outside preview
        // playback so scrubbing/editing shows the exact local sequence time.
        if (app_->wallDestructionRenderActive() ||
            app_->realBrickSimulationActive() ||
            project_.activeSequence().wallDestruction.enabled ||
            project_.activeSequence().realBrickDestruction.enabled) {
            std::unordered_map<std::string, AnimationValue> values;
            project_.activeSequence().evaluate(clock_.time(), values);
            syncWallDestructionRuntime(project_.activeSequenceIndex,
                                       clock_.time(), values);
            syncRealBrickDestructionRuntime(project_.activeSequenceIndex,
                                            clock_.time(), values);
        }
        if (app_->activeSceneIsMatrixSphere()) {
            std::unordered_map<std::string, AnimationValue> values;
            project_.activeSequence().evaluate(clock_.time(), values);
            syncMatrixSphereRuntime(project_.activeSequenceIndex,
                                    clock_.time(), values);
        }
        return;
    }
    app_->deterministicAnimationActive_ = true;
    app_->deterministicFrameDelta_ = static_cast<float>(clock_.frameDurationSeconds());
    if (playing_) {
        clock_.setMode(AnimationClockMode::Realtime);
        clock_.advanceRealtime(std::max(0.0, static_cast<double>(wallDeltaSeconds)));
        if (!project_.looping && clock_.duration() > 0.0 &&
            clock_.time() >= clock_.duration() - 1e-6) {
            playing_ = false;
            clock_.setMode(AnimationClockMode::Deterministic);
        }
    }
    app_->deterministicSceneTime_ = static_cast<float>(clock_.time());
    std::string runtimeError;
    if (ensureRuntimeConfigured(true, &runtimeError) &&
        !commandRuntime_.advanceTo(clock_.time(), clock_.frame(), &runtimeError)) {
        renderError_ = runtimeError;
        statusMessage_ = "Playback command failure: " + runtimeError;
        playing_ = false;
    }
}

void AnimationStudioController::applyInteractiveState() {
    if (offlineSessionActive_ || !app_ || !previewEnabled_) return;
    std::string runtimeError;
    if (ensureRuntimeConfigured(true, &runtimeError) &&
        !commandRuntime_.advanceTo(clock_.time(), clock_.frame(), &runtimeError)) {
        renderError_ = runtimeError;
        statusMessage_ = "Playback command failure: " + runtimeError;
    }
    const AnimationSequence& seq = project_.activeSequence();
    double localTime = clock_.time();
    if (seq.durationSeconds > 0.0) localTime = std::clamp(localTime, 0.0, seq.durationSeconds);
    evaluatedSequenceIndex_ = project_.activeSequenceIndex;
    if (evaluatedSequenceIndex_ < 0 || evaluatedSequenceIndex_ >= static_cast<int>(project_.sequences.size()))
        evaluatedSequenceIndex_ = 0;
    lastEvaluationTimeSeconds_ = localTime;
    std::unordered_map<std::string, AnimationValue> values;
    seq.evaluate(localTime, values);
    applyValues(values);
    syncWallDestructionRuntime(project_.activeSequenceIndex, localTime, values);
    syncRealBrickDestructionRuntime(project_.activeSequenceIndex, localTime, values);
    syncMatrixSphereRuntime(project_.activeSequenceIndex, localTime, values);
    app_->deterministicAnimationActive_ = true;
    app_->deterministicFrameDelta_ = static_cast<float>(clock_.frameDurationSeconds());
    app_->deterministicSceneTime_ = static_cast<float>(clock_.time());
}

void AnimationStudioController::pollBackgroundJobs() {
    if (!encodeThread_.joinable()) return;
    if (encodeThreadRunning_.load()) return;
    encodeThread_.join();
    const bool ok = encodeThreadOk_.load();
    std::string err;
    {
        std::lock_guard<std::mutex> lk(encodeErrorMutex_);
        err = encodeError_;
    }
    if (renderState_ == RenderState::Mp4Stage2) {
        const bool completedOk = ok && !encodeThreadCancel_.load();
        if (completedOk) {
            if (!activePlan_.manifestPath.empty())
                setManifestMp4Complete(activePlan_.manifestPath, true);
            statusMessage_ = "MP4 encoding complete";
            std::cout << "[AnimationStudio] MP4 encoding complete\n";
            const std::string statsVideoPath = !lastVideoPath_.empty()
                ? lastVideoPath_
                : resolvePath(lastOutputDirectory_, activePlan_.settings.videoPath);
            writeMp4ExportStats(statsVideoPath);
            if (!activePlan_.settings.keepImageSequence &&
                activePlan_.settings.outputMode == OutputMode::Mp4 &&
                !activePlan_.settings.streamingEncode) {
                for (const std::string& file : encodeThreadFiles_) {
                    std::error_code ec;
                    std::filesystem::remove(file, ec);
                }
                statusMessage_ = "MP4 encoding complete (image sequence removed)";
            }
            encodeThreadFiles_.clear();
        } else if (encodeThreadCancel_.load()) {
            statusMessage_ = "MP4 encoding cancelled (image sequence preserved for re-encoding)";
            std::cout << "[AnimationStudio] MP4 encoding cancelled (image sequence preserved)\n";
            encodeThreadFiles_.clear();
        } else {
            renderError_ = err.empty() ? "MP4 encoding failed" : err;
            statusMessage_ = "MP4 encoding failed: " + renderError_ +
                " (image sequence preserved for re-encoding)";
            failedOutputFrames_++;
            std::cerr << "[AnimationStudio] " << statusMessage_ << "\n";
            encodeThreadFiles_.clear();
        }
        renderState_ = RenderState::Idle;
        invalidateResumeCache();
        if (completedOk) {
            continueBatchRenderIfIdle();
        } else {
            batchRenderActive_ = false;
            batchSequenceQueue_.clear();
        }
    }
}

// ── Project file operations ─────────────────────────────────────────────────

bool AnimationStudioController::saveProject(const std::string& path, std::string* error) {
    syncProjectSceneIdentity();
    if (!project_.saveToFile(path, error)) return false;
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    projectBaseDirectory_ = parent.empty() ? std::string() : parent.string();
    return true;
}

std::string AnimationStudioController::resolvedProjectScenePath(
        std::string* error) const {
    const std::string reference = !project_.sceneReferencePath().empty()
        ? project_.sceneReferencePath() : project_.scenePath;
    if (reference.empty()) {
        if (error) *error = "project has no scene reference";
        return {};
    }
    std::string resolved =
        AnimationProject::resolveSceneReferencePath(reference);
    std::filesystem::path p(resolved);
    std::error_code ec;
    if (p.is_relative() && !std::filesystem::is_regular_file(p, ec)) {
        const std::filesystem::path library = AnimationProject::animationProjectDirectory();
        const std::filesystem::path root =
            library.parent_path().parent_path();
        if (!root.empty() && std::filesystem::is_regular_file(root / p, ec))
            p = (root / p).lexically_normal();
    }
    if (p.extension() !=
        settingsDocumentKindExtension(SettingsDocumentKind::Scene)) {
        if (error) *error = std::string("scene reference is not a ") +
                            settingsDocumentKindExtension(SettingsDocumentKind::Scene) +
                            " document: " + reference;
        return {};
    }
    if (!std::filesystem::is_regular_file(p, ec)) {
        if (error) *error = "scene document not found: " + reference;
        return {};
    }
    return p.lexically_normal().generic_string();
}

bool AnimationStudioController::requestProjectSceneLoad(std::string* error) {
    if (!app_ || !app_->sceneManager_) {
        if (error) *error = "scene manager is unavailable";
        return false;
    }
    const std::string scenePath = resolvedProjectScenePath(error);
    if (scenePath.empty()) return false;
    const std::string expectedType =
        std::filesystem::path(scenePath).stem().string();
    const scene::SceneType* active = app_->sceneManager_->activeType();
    if (active && active->id == expectedType) {
        statusMessage_ = "Project scene already active: " + scenePath;
        return true;
    }
    app_->sceneManager_->requestLoadFile(scenePath);
    statusMessage_ = "Loading project scene: " + scenePath;
    return true;
}

bool AnimationStudioController::loadProject(const std::string& path, std::string* error) {
    if (previewEnabled_) restorePreviewSnapshot();
    AnimationProject loaded;
    if (!loaded.loadFromFile(path, error)) return false;
    project_ = std::move(loaded);
    {
        const std::filesystem::path parent = std::filesystem::path(path).parent_path();
        projectBaseDirectory_ = parent.empty() ? std::string() : parent.string();
    }
    if (project_.sequences.empty()) project_.ensureDefaultSequence();
    project_.activeSequenceIndex = std::clamp(project_.activeSequenceIndex, 0,
        static_cast<int>(project_.sequences.size()) - 1);
    ensureDefaultRecipeIsReferenced();
    {
        const std::string canonical =
            AnimationProject::canonicalSceneReferencePath(project_.scenePath);
        if (!canonical.empty()) project_.scenePath = canonical;
        if (!project_.scenePath.empty()) project_.syncSceneSourceMetadata();
    }
    configureClockForActiveSequence();
    clock_.reset();
    refreshAudioWaveforms();
    refreshPropertyRegistry();
    runtimeWasReset_ = false;
    liveBrushIds_.clear();
    recordedBrushJson_.clear();
    configureRuntimeFromProject();
    std::string rebuildError;
    if (!rebuildFromRecipe(&rebuildError)) {
        if (error) *error = rebuildError;
        statusMessage_ = "Loaded project model; scene rebuild failed: " + rebuildError;
        return true; // model remains inspectable; rebuild reports its diagnostic
    }
    statusMessage_ = "Loaded and rebuilt project: " + path;
    return true;
}

void AnimationStudioController::newProject() {
    if (previewEnabled_) restorePreviewSnapshot();
    project_ = AnimationProject{};
    project_.name = "Untitled Animation";
    project_.ensureDefaultSequence();
    project_.sequences[0].durationSeconds = project_.durationSeconds;
    project_.sequences[0].renderSettings = project_.renderSettings;
    project_.sceneRecipe.sceneType = "referenced";
    configureClockForActiveSequence();
    clock_.reset();
    syncProjectSceneIdentity();
    runtimeWasReset_ = false;
    projectBaseDirectory_.clear();
    liveBrushIds_.clear();
    recordedBrushJson_.clear();
    configureRuntimeFromProject();
    refreshPropertyRegistry();
    statusMessage_ = "New project";
}

// ── Command runtime / reconstruction / project v2 controls ──────────────────

bool AnimationStudioController::recordingEnabled() const {
    return commandRuntime_.recordingMode() != AnimationRecordingMode::Disabled;
}

void AnimationStudioController::setRecordingMode(AnimationRecordingMode mode) {
    commandRuntime_.setRecordingMode(mode);
}

bool AnimationStudioController::validateProject(std::string* error,
                                                std::vector<std::string>* warnings) const {
    std::string validationError;
    if (!project_.validate(&validationError, warnings)) {
        if (error) *error = validationError;
        return false;
    }
    if (!project_.validateAssetAvailability("", &validationError, warnings) &&
        (projectBaseDirectory_.empty() ||
         !project_.validateAssetAvailability(projectBaseDirectory_, &validationError, warnings))) {
        if (error) *error = validationError;
        return false;
    }
    return true;
}

bool AnimationStudioController::rebuildFromRecipe(std::string* error) {
    if (!app_) {
        if (error) *error = "MyApp is unavailable";
        return false;
    }
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "cannot rebuild scene while a render/encode is active";
        return false;
    }
    std::string validationError;
    if (!validateProject(&validationError, nullptr)) {
        if (error) *error = validationError;
        renderError_ = "project validation failed: " + validationError;
        statusMessage_ = renderError_;
        return false;
    }
    if (runtimeRebuilding_) {
        if (error) *error = "scene rebuild already active";
        return false;
    }
    runtimeRebuilding_ = true;
    configureRuntimeFromProject();
    std::string resetError;
    const bool ok = commandRuntime_.reset(&resetError);
    runtimeRebuilding_ = false;
    runtimeWasReset_ = ok;
    liveBrushIds_.clear();
    recordedBrushJson_.clear();
    if (!ok) {
        renderError_ = "scene reconstruction failed: " + resetError;
        statusMessage_ = renderError_;
        if (error) *error = renderError_;
        return false;
    }
    renderError_.clear();
    statusMessage_ = "Scene rebuilt from recipe and command log";
    return true;
}

bool AnimationStudioController::exportPortableProject(const std::string& directory,
                                                      std::string* error) {
    syncProjectSceneIdentity();
    std::string projectPath;
    if (!project_.exportPortable(directory, "", &projectPath, error)) return false;
    statusMessage_ = "Exported portable project: " + projectPath;
    return true;
}

bool AnimationStudioController::submitAnimationCommand(AnimationCommand command,
                                                       std::string* error) {
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError)) {
        if (error) *error = runtimeError;
        return false;
    }
    if (!commandRuntime_.submit(std::move(command), &runtimeError)) {
        if (error) *error = runtimeError;
        renderError_ = runtimeError;
        statusMessage_ = "Command failed: " + runtimeError;
        return false;
    }
    runtimeWasReset_ = true;
    statusMessage_ = "Command recorded/executed";
    return true;
}

bool AnimationStudioController::recordExternalAnimationCommand(AnimationCommand command,
                                                                  std::string* error) {
    if (!appHost_) appHost_ = std::make_unique<AnimationAppSceneHost>(app_);
    // Keep the runtime pointed at the current project log without forcing a
    // scene reset: the operation already executed through the normal event
    // path and is only being recorded once at this boundary.
    if (!commandRuntime_.isConfigured()) configureRuntimeFromProject();
    std::string runtimeError;
    if (!commandRuntime_.recordExternal(std::move(command), true, &runtimeError)) {
        if (error) *error = runtimeError;
        return false;
    }
    return true;
}

bool AnimationStudioController::executeAnimationCommand(AnimationCommand command,
                                                        std::string* error) {
    return executeAnimationCommandNow(std::move(command), error);
}

bool AnimationStudioController::executeAnimationCommandNow(AnimationCommand command,
                                                           std::string* error) {
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError)) {
        if (error) *error = runtimeError;
        return false;
    }
    if (!commandRuntime_.submitImmediate(std::move(command), &runtimeError)) {
        if (error) *error = runtimeError;
        renderError_ = runtimeError;
        statusMessage_ = "Command failed: " + runtimeError;
        return false;
    }
    runtimeWasReset_ = true;
    statusMessage_ = "Command executed";
    return true;
}

bool AnimationStudioController::applyLiveBrushCommand(const BrushEntry& entry,
                                                      const glm::vec3& sweepStart,
                                                      int uiBrushIndex,
                                                      std::string* error) {
    if (!recordingEnabled()) return false;
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError)) {
        if (error) *error = runtimeError;
        return false;
    }
    auto idIt = liveBrushIds_.find(uiBrushIndex);
    if (idIt == liveBrushIds_.end()) {
        std::string id;
        do {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "brush_%03llu",
                          static_cast<unsigned long long>(nextLiveBrushNumber_++));
            id = buf;
        } while (project_.commandLog.contains(id));
        idIt = liveBrushIds_.emplace(uiBrushIndex, id).first;
    }
    const std::string& brushId = idIt->second;
    const double t = clock_.time();
    const int64_t frame = clock_.frame();
    const std::string snapshotJson = animationJsonString(brushEntryToJson(entry));
    auto recordedIt = recordedBrushJson_.find(brushId);
    if (recordedIt == recordedBrushJson_.end()) {
        AnimationCommand create = AnimationCommandFactory::createBrush(brushId, entry, t, frame);
        if (!commandRuntime_.submitImmediate(std::move(create), &runtimeError)) {
            if (error) *error = runtimeError;
            renderError_ = runtimeError;
            return false;
        }
        recordedBrushJson_[brushId] = snapshotJson;
    } else if (recordedIt->second != snapshotJson) {
        AnimationCommand edit = AnimationCommandFactory::editBrush(brushId, entry, t, frame);
        if (!commandRuntime_.submitImmediate(std::move(edit), &runtimeError)) {
            if (error) *error = runtimeError;
            renderError_ = runtimeError;
            return false;
        }
        recordedIt->second = snapshotJson;
    }
    uint64_t seed = 1469598103934665603ull;
    for (unsigned char c : brushId) { seed ^= c; seed *= 1099511628211ull; }
    seed ^= static_cast<uint64_t>(std::max<int64_t>(0, frame) + 1) * 0x9e3779b97f4a7c15ull;
    seed ^= static_cast<uint64_t>(entry.targetLayer + 1) * 0xbf58476d1ce4e5b9ull;
    AnimationCommand apply = AnimationCommandFactory::applyBrush(
        brushId, entry, sweepStart, t, frame, 0, seed);
    if (!commandRuntime_.submitImmediate(std::move(apply), &runtimeError)) {
        if (error) *error = runtimeError;
        renderError_ = runtimeError;
        statusMessage_ = "Brush command failed: " + runtimeError;
        return false;
    }
    runtimeWasReset_ = true;
    statusMessage_ = "Recorded and applied " + brushId;
    return true;
}

bool AnimationStudioController::seekToFrameDeterministic(int64_t frame,
                                                         std::string* error) {
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "cannot seek while render/encode is active";
        return false;
    }
    if (!app_) return false;
    configureClockForActiveSequence();
    const int64_t clamped = std::max<int64_t>(0, frame);
    const double t = clock_.timeForFrame(clamped);
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError)) {
        if (error) *error = runtimeError;
        return false;
    }
    if (!commandRuntime_.seekTo(t, clamped, &runtimeError)) {
        if (error) *error = runtimeError;
        renderError_ = runtimeError;
        statusMessage_ = "Seek failed: " + runtimeError;
        return false;
    }
    clock_.setFrame(clamped);
    statusMessage_ = "Seeked to frame " + std::to_string(clamped) +
        " (" + std::to_string(commandRuntime_.executedCommandCount()) + " command(s))";
    return true;
}

bool AnimationStudioController::undoRuntimeCommand(std::string* error) {
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError) ||
        !commandRuntime_.undo(&runtimeError)) {
        if (error) *error = runtimeError;
        statusMessage_ = "Undo failed: " + runtimeError;
        return false;
    }
    statusMessage_ = "Undid last command";
    return true;
}

bool AnimationStudioController::redoRuntimeCommand(std::string* error) {
    std::string runtimeError;
    if (!ensureRuntimeConfigured(true, &runtimeError) ||
        !commandRuntime_.redo(&runtimeError)) {
        if (error) *error = runtimeError;
        statusMessage_ = "Redo failed: " + runtimeError;
        return false;
    }
    statusMessage_ = "Redid command";
    return true;
}

std::string AnimationStudioController::runtimeStatus() const {
    const auto& rt = commandRuntime_;
    int pending = 0, validated = 0, executing = 0, completed = 0, failed = 0, cancelled = 0, skipped = 0;
    for (const AnimationCommand& c : project_.commandLog.commands) {
        switch (c.status) {
            case AnimationCommandStatus::Pending: ++pending; break;
            case AnimationCommandStatus::Validated: ++validated; break;
            case AnimationCommandStatus::Executing: ++executing; break;
            case AnimationCommandStatus::Completed: ++completed; break;
            case AnimationCommandStatus::Failed: ++failed; break;
            case AnimationCommandStatus::Cancelled: ++cancelled; break;
            case AnimationCommandStatus::Skipped: ++skipped; break;
        }
    }
    std::ostringstream ss;
    ss << "Runtime: time=" << rt.currentTime() << "s frame=" << rt.currentFrame()
       << " executed=" << rt.executedCommandCount()
       << " pending=" << pending << " completed=" << completed
       << " failed=" << failed << " skipped=" << skipped
       << " cancelled=" << cancelled
       << " simStep=" << rt.simulation().stepCount()
       << " recording=" << animationRecordingModeName(rt.recordingMode());
    if (!rt.lastError().empty()) ss << " error=\"" << rt.lastError() << "\"";
    return ss.str();
}

bool AnimationStudioController::renderCurrentFrame() {
    RenderSettings& rs = project_.activeSequence().renderSettings;
    const int64_t frame = std::max<int64_t>(0, clock_.frame());
    rs.frameRangeAll = false;
    rs.frameStart = static_cast<int>(frame);
    rs.frameEnd = static_cast<int>(frame);
    return startRender();
}

bool AnimationStudioController::renderFrameRange(int startFrame, int endFrame) {
    if (startFrame < 0 || endFrame < 0) {
        renderError_ = "render frame range must be non-negative";
        statusMessage_ = renderError_;
        return false;
    }
    const int start = std::min(startFrame, endFrame);
    const int end = std::max(startFrame, endFrame);
    RenderSettings& rs = project_.activeSequence().renderSettings;
    rs.frameRangeAll = false;
    rs.frameStart = start;
    rs.frameEnd = end;
    return startRender();
}

// ── Current value capture / keyframes ───────────────────────────────────────

bool AnimationStudioController::currentPropertyValue(const std::string& id, AnimationValue& out) const {
    if (!app_) return false;
    const AnimationPropertyDescriptor* desc = registry_.find(id);
    auto makeColor = [](const glm::vec3& c) { return AnimationValue::fromColor(c, 1.0f); };
    if (id == "camera.position") { out = AnimationValue::fromVec3(app_->camera.getPosition()); return true; }
    if (id == "camera.rotation") { out = AnimationValue::fromQuat(app_->camera.getOrientation()); return true; }
    if (id == "camera.target") {
        out = AnimationValue::fromVec3(app_->camera.getPosition() + app_->camera.getForward() * 100.0f);
        return true;
    }
    if (id == "camera.fov") {
        out = AnimationValue::fromFloat(app_->animationFovOverride_ > 0.0f
            ? app_->animationFovOverride_ : app_->camera.getFovYDegrees());
        return true;
    }
    if (id == "camera.focalLength") {
        const float fov = app_->animationFovOverride_ > 0.0f
            ? app_->animationFovOverride_ : app_->camera.getFovYDegrees();
        const float sensor = project_.activeSequence().camera.sensorHeightMm;
        const float focal = sensor / (2.0f * std::tan(glm::radians(fov) * 0.5f));
        out = AnimationValue::fromFloat(focal);
        return true;
    }
    if (id == "camera.roll") { out = AnimationValue::fromFloat(0.0f); return true; }
    if (id == "camera.shake") { out = AnimationValue::fromVec3(glm::vec3(0.0f)); return true; }
    if (id == "sun.direction" || id == "light.default.direction") {
        if (lighting::DirectionalLight* sun = app_->activeDirectionalLight()) {
            out = AnimationValue::fromVec3(sun->getDirection());
            return true;
        }
        return false;
    }
    if (id == "environment.timeOfDay") {
        out = AnimationValue::fromFloat(app_->activeWeather_
            ? static_cast<float>(static_cast<int>(app_->activeWeather_->timeOfDay())) : 3.0f);
        return true;
    }
    if (id == "environment.season") {
        out = AnimationValue::fromFloat(app_->activeWeather_
            ? static_cast<float>(static_cast<int>(app_->activeWeather_->season())) : 1.0f);
        return true;
    }
    if (id == "environment.weatherPreset") {
        out = AnimationValue::fromFloat(app_->activeWeather_
            ? static_cast<float>(static_cast<int>(app_->activeWeather_->preset())) : 1.0f);
        return true;
    }
    if (id == "environment.sunElevation" || id == "environment.sunAzimuth") {
        lighting::DirectionalLight* sun = app_->activeDirectionalLight();
        if (!sun) return false;
        float az = 0.0f, elev = 0.0f;
        sun->getHorizonSpherical(az, elev);
        out = AnimationValue::fromFloat(id == "environment.sunElevation" ? elev : az);
        return true;
    }
    if (id.rfind("earth.", 0) == 0) {
        const EarthAtmosphereOverrides& ov = app_->earthAtmosphereOverrides_;
        if (id == "earth.atmosphere.density") {
            out = AnimationValue::fromFloat(ov.atmosphereDensityScale);
            return true;
        }
        if (id == "earth.atmosphere.visibilityKm") {
            const float fallback = app_->sceneRenderer
                ? app_->sceneRenderer->getAtmosphereSettings().visibilityKm
                : 25.0f;
            out = AnimationValue::fromFloat(ov.visibilityKm >= 0.0f
                ? ov.visibilityKm : fallback);
            return true;
        }
        if (id == "earth.atmosphere.sunDirection") {
            if (lighting::DirectionalLight* sun = app_->activeDirectionalLight()) {
                const glm::vec3 dir = sun->getDirection();
                out = AnimationValue::fromVec3(glm::dot(dir, dir) > 1.0e-12f
                    ? -glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f));
                return true;
            }
            return false;
        }
        if (id == "earth.clouds.coverage") {
            out = AnimationValue::fromFloat(ov.cloudCoverageScale);
            return true;
        }
        if (id == "earth.clouds.altitudeMeters") {
            const float base = app_->sceneRenderer
                ? app_->sceneRenderer->getCloudSettings().lowBaseHeight
                : 2000.0f;
            out = AnimationValue::fromFloat(std::max(
                base + ov.cloudAltitudeOffsetMeters, 0.0f));
            return true;
        }
        if (id == "earth.clouds.density") {
            out = AnimationValue::fromFloat(ov.cloudDensityScale);
            return true;
        }
        if (id == "earth.weather.state") {
            out = AnimationValue::fromFloat(ov.weatherState >= 0.0f
                ? ov.weatherState : 0.0f);
            return true;
        }
        if (id == "earth.camera.altitudeMeters") {
            const float radius = static_cast<float>(kEarthPhysicalRadiusMeters);
            out = AnimationValue::fromFloat(
                std::max(glm::length(app_->camera.getPosition()) - radius, 0.0f));
            return true;
        }
    }
    if (app_->sceneRenderer) {
        AtmosphereSettings& atmo = app_->sceneRenderer->getAtmosphereSettings();
        CloudSettings& clouds = app_->sceneRenderer->getCloudSettings();
        SkySettings& sky = app_->sceneRenderer->getSkySettings();
        if (id == "environment.atmosphere.density") { out = AnimationValue::fromFloat(atmo.density); return true; }
        if (id == "environment.atmosphere.distanceDensity") { out = AnimationValue::fromFloat(atmo.distanceDensity); return true; }
        if (id == "environment.atmosphere.color") { out = makeColor(atmo.color); return true; }
        if (id == "environment.atmosphere.scattering") { out = AnimationValue::fromFloat(atmo.scatteringScale); return true; }
        if (id == "environment.sky.warmth") { out = AnimationValue::fromFloat(sky.warmth); return true; }
        if (id == "environment.sky.horizonColor") { out = makeColor(sky.horizonColor); return true; }
        if (id == "environment.sky.zenithColor") { out = makeColor(sky.zenithColor); return true; }
        if (id == "environment.clouds.coverage") { out = AnimationValue::fromFloat(clouds.lowCoverage); return true; }
        if (id == "environment.clouds.midCoverage") { out = AnimationValue::fromFloat(clouds.midCoverage); return true; }
        if (id == "environment.clouds.highCoverage") { out = AnimationValue::fromFloat(clouds.highCoverage); return true; }
        if (id == "environment.clouds.timeScale") { out = AnimationValue::fromFloat(clouds.timeScale); return true; }
        if (id == "environment.clouds.windResponse") { out = AnimationValue::fromFloat(clouds.windResponse); return true; }
        if (id == "environment.clouds.exposure") { out = AnimationValue::fromFloat(clouds.exposure); return true; }
    }
    if (id.rfind("environment.wind.", 0) == 0 && app_->sceneRenderer &&
        app_->sceneRenderer->vegetationRenderer) {
        const weather::WindSettings& w = app_->sceneRenderer->vegetationRenderer->getWindSettings();
        if (id == "environment.wind.speed") { out = AnimationValue::fromFloat(w.speed); return true; }
        if (id == "environment.wind.amplitude") { out = AnimationValue::fromFloat(w.fbmAmplitude); return true; }
    }
    if (!app_->waterParams.empty()) {
        if (id == "environment.water.color") { out = makeColor(app_->waterParams[0].waterColor); return true; }
        if (id == "environment.water.waveAmplitude") { out = AnimationValue::fromFloat(app_->waterParams[0].waveAmplitude); return true; }
        if (id == "environment.water.waveSpeed") { out = AnimationValue::fromFloat(app_->waterParams[0].waveSpeed); return true; }
    }
    if (id.rfind("matrixSphere.", 0) == 0) {
        const MatrixSphereSettings& s = project_.activeSequence().matrixSphere;
        auto f = [&](const char* leaf, float v) {
            if (id == std::string("matrixSphere.") + leaf) {
                out = AnimationValue::fromFloat(v);
                return true;
            }
            return false;
        };
        auto b = [&](const char* leaf, bool v) {
            if (id == std::string("matrixSphere.") + leaf) {
                out = AnimationValue::fromBool(v);
                return true;
            }
            return false;
        };
        auto i = [&](const char* leaf, int v) {
            if (id == std::string("matrixSphere.") + leaf) {
                out = AnimationValue::fromInt(v);
                return true;
            }
            return false;
        };
        auto c = [&](const char* leaf, const glm::vec3& v) {
            if (id == std::string("matrixSphere.") + leaf) {
                out = makeColor(v);
                return true;
            }
            return false;
        };
        if (f("sphereRadius", s.sphereRadius) ||
            f("sphereTransparency", s.sphereTransparency) ||
            f("sphereEmissionIntensity", s.sphereEmissionIntensity) ||
            c("sphereEmissionColor", s.sphereEmissionColor) ||
            f("sphereRimIntensity", s.sphereRimIntensity) ||
            f("sphereInternalIllumination", s.sphereInternalIllumination) ||
            c("sphereColor", s.sphereColor) ||
            f("rainDepthDistribution", s.rainDepthDistribution) ||
            f("rainDensity", s.rainDensity) ||
            i("rainStreamCount", s.rainStreamCount) ||
            i("rainCharsPerStream", s.rainCharsPerStream) ||
            f("rainSpeed", s.rainSpeed) ||
            f("rainSpeedVariation", s.rainSpeedVariation) ||
            f("rainStreamLength", s.rainStreamLength) ||
            f("rainChangeInterval", s.rainChangeInterval) ||
            f("rainGlyphSize", s.rainGlyphSize) ||
            f("rainBrightness", s.rainBrightness) ||
            i("rainSeed", static_cast<int>(std::min<uint32_t>(s.rainSeed, 2147483647u))) ||
            f("rainTrailIntensity", s.rainTrailIntensity) ||
            b("glyphShadowsEnabled", s.glyphShadowsEnabled) ||
            f("glyphShadowIntensity", s.glyphShadowIntensity) ||
            f("glyphShadowSoftness", s.glyphShadowSoftness) ||
            f("glyphShadowBias", s.glyphShadowBias) ||
            i("glyphShadowResolution", s.glyphShadowResolution) ||
            f("glyphShadowOpacity", s.glyphShadowOpacity) ||
            f("glyphShadowDistance", s.glyphShadowDistance) ||
            f("glyphShadowReceiverStrength", s.glyphShadowReceiverStrength) ||
            b("glyphShadowOnShell", s.glyphShadowOnShell) ||
            b("glyphShadowBetweenSymbols", s.glyphShadowBetweenSymbols) ||
            b("lensFlareEnabled", s.lensFlareEnabled) ||
            f("lensFlareIntensity", s.lensFlareIntensity) ||
            f("lensFlareThreshold", s.lensFlareThreshold) ||
            f("lensFlareHaloRadius", s.lensFlareHaloRadius) ||
            f("lensFlareStreakIntensity", s.lensFlareStreakIntensity) ||
            f("lensFlareStreakLength", s.lensFlareStreakLength) ||
            f("lensFlareGhostIntensity", s.lensFlareGhostIntensity) ||
            i("lensFlareGhostCount", s.lensFlareGhostCount) ||
            f("lensFlareChromaticStrength", s.lensFlareChromaticStrength) ||
            f("lensFlareStarburstIntensity", s.lensFlareStarburstIntensity) ||
            f("lensFlareOcclusionStrength", s.lensFlareOcclusionStrength) ||
            f("cameraDistance", s.cameraDistance) ||
            f("cameraOrbitDegrees", s.cameraOrbitDegrees) ||
            f("cameraPushIn", s.cameraPushIn) ||
            f("cameraFovDegrees", s.cameraFovDegrees)) {
            return true;
        }
        return false;
    }
    if (id.rfind("destruction.", 0) == 0) {
        SdfWallDestructionSettings s = project_.activeSequence().wallDestruction;
        if (id == "destruction.enabled") { out = AnimationValue::fromBool(s.enabled); return true; }
        if (id == "destruction.gravity") { out = AnimationValue::fromFloat(s.physics.gravity); return true; }
        if (id == "destruction.solverIterations") { out = AnimationValue::fromInt(s.physics.solverIterations); return true; }
        if (id == "destruction.restitution") { out = AnimationValue::fromFloat(s.physics.restitution); return true; }
        if (id == "destruction.staticFriction") { out = AnimationValue::fromFloat(s.physics.staticFriction); return true; }
        if (id == "destruction.dynamicFriction") { out = AnimationValue::fromFloat(s.physics.dynamicFriction); return true; }
        if (id == "destruction.seedCount") { out = AnimationValue::fromInt(s.fracture.seedCount); return true; }
        if (id == "destruction.randomSeed") { out = AnimationValue::fromInt(static_cast<int>(s.fracture.randomSeed)); return true; }
        if (id == "destruction.impactFraction") { out = AnimationValue::fromFloat(s.fracture.impactImpulseFraction); return true; }
        if (id == "destruction.affectedWidth") { out = AnimationValue::fromFloat(s.fracture.affectedWidth); return true; }
        if (id == "destruction.affectedHeight") { out = AnimationValue::fromFloat(s.fracture.affectedHeight); return true; }
        if (id == "destruction.dustIntensity") { out = AnimationValue::fromFloat(s.visual.dustIntensity); return true; }
        if (id == "destruction.debrisAmount") { out = AnimationValue::fromFloat(s.visual.secondaryDebris); return true; }
        if (id == "destruction.sphereRadius") { out = AnimationValue::fromFloat(s.sphere.radius); return true; }
        if (id == "destruction.sphereSpeed") { out = AnimationValue::fromFloat(s.sphere.initialVelocity.z); return true; }
        return false;
    }
    if (id.rfind("masonry.", 0) == 0) {
        const SdfMasonryWallDestructionSettings m =
            project_.activeSequence().realBrickDestruction;
        if (id == "masonry.enabled") { out = AnimationValue::fromBool(m.enabled); return true; }
        if (id == "masonry.gravity") { out = AnimationValue::fromFloat(m.physics.gravity); return true; }
        if (id == "masonry.solverIterations") { out = AnimationValue::fromInt(m.physics.solverIterations); return true; }
        if (id == "masonry.restitution") { out = AnimationValue::fromFloat(m.physics.restitution); return true; }
        if (id == "masonry.staticFriction") { out = AnimationValue::fromFloat(m.physics.staticFriction); return true; }
        if (id == "masonry.dynamicFriction") { out = AnimationValue::fromFloat(m.physics.dynamicFriction); return true; }
        if (id == "masonry.mortarStrength") { out = AnimationValue::fromFloat(m.structure.mortarStrength); return true; }
        if (id == "masonry.directImpactRadius") { out = AnimationValue::fromFloat(m.structure.directImpactRadius); return true; }
        if (id == "masonry.damageRadius") { out = AnimationValue::fromFloat(m.structure.damageRadius); return true; }
        if (id == "masonry.crackSpeed") { out = AnimationValue::fromFloat(m.structure.crackSpeed); return true; }
        if (id == "masonry.supportDelay") { out = AnimationValue::fromFloat(m.structure.supportDelay); return true; }
        if (id == "masonry.neighborLoad") { out = AnimationValue::fromFloat(m.structure.neighborLoad); return true; }
        if (id == "masonry.bondFailureLoad") { out = AnimationValue::fromFloat(m.structure.bondFailureLoad); return true; }
        if (id == "masonry.randomSeed") { out = AnimationValue::fromInt(static_cast<int>(m.structure.randomSeed & 0x7FFFFFFFu)); return true; }
        if (id == "masonry.sphereRadius") { out = AnimationValue::fromFloat(m.sphere.radius); return true; }
        if (id == "masonry.sphereSpeed") { out = AnimationValue::fromFloat(-m.sphere.initialVelocity.z); return true; }
        if (id == "masonry.dustIntensity") { out = AnimationValue::fromFloat(m.visual.dustIntensity); return true; }
        if (id == "masonry.debrisAmount") { out = AnimationValue::fromFloat(m.visual.secondaryDebris); return true; }
        return false;
    }
    if (id.rfind("effects.", 0) == 0) {
        if (id.rfind("effects.smoke.", 0) == 0 || id.rfind("effects.bullet.", 0) == 0) {
            if (!app_->sceneRenderer || !app_->sceneRenderer->sdfRenderer) return false;
            const SdfEffectConfig& cfg = app_->sceneRenderer->sdfRenderer->config();
            if (id == "effects.smoke.enabled") { out = AnimationValue::fromBool(cfg.smoke.enabled); return true; }
            if (id == "effects.smoke.loopDuration") { out = AnimationValue::fromFloat(cfg.smoke.loopDuration); return true; }
            if (id == "effects.smoke.growthDuration") { out = AnimationValue::fromFloat(cfg.smoke.growthDuration); return true; }
            if (id == "effects.smoke.scale") { out = AnimationValue::fromFloat(cfg.smoke.scale); return true; }
            if (id == "effects.smoke.density") { out = AnimationValue::fromFloat(cfg.smoke.density); return true; }
            if (id == "effects.bullet.enabled") { out = AnimationValue::fromBool(cfg.bullet.autoFire); return true; }
            if (id == "effects.bullet.radius") { out = AnimationValue::fromFloat(cfg.bullet.radius); return true; }
            if (id == "effects.bullet.speed") { out = AnimationValue::fromFloat(cfg.bullet.speed); return true; }
            if (id == "effects.bullet.length") { out = AnimationValue::fromFloat(cfg.bullet.length); return true; }
            if (id == "effects.bullet.angle") { out = AnimationValue::fromFloat(cfg.bullet.angleDeg); return true; }
            if (id == "effects.bullet.loopDuration") { out = AnimationValue::fromFloat(cfg.bullet.loopDuration); return true; }
            return false;
        }
        if (id.rfind("effects.particles.", 0) == 0) {
            const Settings& s = app_->settings;
            if (id == "effects.particles.enabled") { out = AnimationValue::fromBool(s.dropletsEnabled); return true; }
            if (id == "effects.particles.count") { out = AnimationValue::fromInt(s.dropletCount); return true; }
            if (id == "effects.particles.spawnRadius") { out = AnimationValue::fromFloat(s.dropletSpawnRadius); return true; }
            if (id == "effects.particles.spawnHeight") { out = AnimationValue::fromFloat(s.dropletSpawnHeight); return true; }
            if (id == "effects.particles.radius") { out = AnimationValue::fromFloat(s.dropletRadius); return true; }
            if (id == "effects.particles.resetSeconds") { out = AnimationValue::fromFloat(s.dropletResetSeconds); return true; }
            if (id == "effects.particles.gravity") { out = AnimationValue::fromFloat(s.dropletGravity); return true; }
            if (id == "effects.particles.restitution") { out = AnimationValue::fromFloat(s.dropletRestitution); return true; }
            if (id == "effects.particles.friction") { out = AnimationValue::fromFloat(s.dropletFriction); return true; }
            if (id == "effects.particles.damping") { out = AnimationValue::fromFloat(s.dropletDamping); return true; }
            if (id == "effects.particles.ior") { out = AnimationValue::fromFloat(s.dropletIor); return true; }
            if (id == "effects.particles.solverIterations") { out = AnimationValue::fromInt(s.dropletSolverIterations); return true; }
            if (id == "effects.particles.substeps") { out = AnimationValue::fromInt(s.dropletSubsteps); return true; }
            return false;
        }
        return false;
    }
    if (id == "settings.raycastPixelSize") { out = AnimationValue::fromInt(app_->settings.raycastPixelSize); return true; }
    if (id == "settings.sdfMaxSteps") { out = AnimationValue::fromInt(app_->settings.sdfMaxSteps); return true; }
    if (id == "settings.sdfSmokeSamples") { out = AnimationValue::fromInt(app_->settings.sdfSmokeSamples); return true; }
    if (id == "settings.shadows") { out = AnimationValue::fromBool(app_->settings.enableShadows); return true; }
    if (id == "settings.reflections") { out = AnimationValue::fromBool(app_->settings.enableReflections); return true; }
    if (id == "settings.refractions") { out = AnimationValue::fromBool(app_->settings.enableRefractions); return true; }
    if (id == "settings.clouds") { out = AnimationValue::fromBool(app_->settings.cloudsEnabled); return true; }
    if (id == "settings.vegetation") { out = AnimationValue::fromBool(app_->settings.grassMode != Settings::GrassMode::None); return true; }
    if (id == "settings.debugMode") { out = AnimationValue::fromInt(app_->settings.debugMode); return true; }
    if (id == "settings.exposure" && app_->sceneRenderer) {
        out = AnimationValue::fromFloat(app_->sceneRenderer->getCloudSettings().exposure);
        return true;
    }
    if (id.rfind("Character.", 0) == 0) {
        if (app_->humanCharacterController_.currentPropertyValue(id, out))
            return true;
        return false;
    }
    const std::vector<std::string> parts = splitId(id);
    if (parts.size() == 3 && parts[0] == "light") {
        int lightId = 0;
        if (!parseIndex(parts[1], lightId)) return false;
        lighting::LightCollection* lights = app_->activeLightCollection();
        if (!lights) return false;
        lighting::Light* light = lights->find(static_cast<uint32_t>(lightId));
        if (!light) return false;
        if (parts[2] == "intensity") {
            if (light->type() == lighting::LightType::Directional)
                out = AnimationValue::fromFloat(static_cast<lighting::DirectionalLight*>(light)->getIntensity());
            else
                out = AnimationValue::fromFloat(static_cast<lighting::PointLight*>(light)->getIntensity());
            return true;
        }
        if (parts[2] == "color") {
            const glm::vec3 c = light->type() == lighting::LightType::Directional
                ? static_cast<lighting::DirectionalLight*>(light)->getColor()
                : static_cast<lighting::PointLight*>(light)->getColor();
            out = makeColor(c);
            return true;
        }
        if (parts[2] == "direction" && light->type() == lighting::LightType::Directional) {
            out = AnimationValue::fromVec3(static_cast<lighting::DirectionalLight*>(light)->getDirection());
            return true;
        }
        if (parts[2] == "position" && light->type() == lighting::LightType::Point) {
            out = AnimationValue::fromVec3(static_cast<lighting::PointLight*>(light)->getPosition());
            return true;
        }
    }
    if (parts.size() == 3 && parts[0] == "layer" && parts[2] == "visible") {
        int layerId = 0;
        if (!parseIndex(parts[1], layerId) || !app_->world) return false;
        if (Layer* layer = app_->world->activeScene().findLayer(layerId)) {
            out = AnimationValue::fromBool(layer->enabled());
            return true;
        }
    }
    if (parts.size() == 3 && parts[0] == "procedural" && app_->proceduralMaterials_ &&
        app_->proceduralMaterials_->ready()) {
        int base = 0;
        if (!parseIndex(parts[1], base) || base < 0 ||
            base >= static_cast<int>(app_->proceduralMaterials_->baseCount()))
            return false;
        ProceduralTextureSettings& s = app_->proceduralMaterials_->settings(static_cast<uint32_t>(base));
        if (parts[2] == "roughness") { out = AnimationValue::fromFloat(s.roughness); return true; }
        if (parts[2] == "metallic") { out = AnimationValue::fromFloat(s.metallic); return true; }
        if (parts[2] == "wetness") { out = AnimationValue::fromFloat(s.wetness); return true; }
        if (parts[2] == "primaryColor") { out = makeColor(s.primaryColor); return true; }
    }
    (void)desc;
    return false;
}

int AnimationStudioController::keyCurrentProperty(const std::string& propertyId, int64_t frame) {
    if (!app_) return -1;
    refreshPropertyRegistryIfNeeded();
    const AnimationPropertyDescriptor* desc = registry_.find(propertyId);
    AnimationValue current;
    if (!currentPropertyValue(propertyId, current)) return -1;
    if (desc && desc->type != current.type) current = current.withType(desc->type);
    AnimationSequence& seq = project_.activeSequence();
    AnimationTrack& track = seq.ensureTrack(propertyId,
        desc ? desc->defaultInterpolation : InterpolationMode::Linear);
    if (track.displayName.empty() && desc) track.displayName = desc->displayName;
    const double t = clock_.timeForFrame(frame);
    return track.addKeyframe(t, current);
}

// ── Applying animation values to live engine state ─────────────────────────

void AnimationStudioController::applyAnimationEffects(
        const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    SdfSmokeConfig smoke;   // default Main baseline: disabled smoke cloud
    SdfBulletConfig bullet; // default: auto bullet off
    auto fval = [&](const char* id, float& out) {
        if (auto it = values.find(id); it != values.end()) out = it->second.component(0);
    };
    auto ival = [&](const char* id, int& out) {
        if (auto it = values.find(id); it != values.end()) out = it->second.intValue();
    };
    auto bval = [&](const char* id, bool& out) {
        if (auto it = values.find(id); it != values.end()) out = it->second.boolValue();
    };
    bval("effects.smoke.enabled", smoke.enabled);
    fval("effects.smoke.loopDuration", smoke.loopDuration);
    fval("effects.smoke.growthDuration", smoke.growthDuration);
    fval("effects.smoke.scale", smoke.scale);
    fval("effects.smoke.density", smoke.density);
    bval("effects.bullet.enabled", bullet.autoFire);
    fval("effects.bullet.radius", bullet.radius);
    bullet.finalRadius = bullet.radius;
    fval("effects.bullet.speed", bullet.speed);
    fval("effects.bullet.length", bullet.length);
    fval("effects.bullet.angle", bullet.angleDeg);
    fval("effects.bullet.loopDuration", bullet.loopDuration);

    if (app_->sceneRenderer && app_->sceneRenderer->sdfRenderer) {
        SdfRenderer* sdf = app_->sceneRenderer->sdfRenderer.get();
        if (!effectConfigApplied_ || !smokeEffectEqual(appliedSmoke_, smoke) ||
            !bulletEffectEqual(appliedBullet_, bullet)) {
            sdf->applySmokeEffectConfig(smoke, bullet);
            appliedSmoke_ = smoke;
            appliedBullet_ = bullet;
            effectConfigApplied_ = true;
        }
    }

    // Particle physics defaults; a sequence opts in through its effects tracks.
    static const Settings defaults{};
    Settings& s = app_->settings;
    bool particlesEnabled = defaults.dropletsEnabled;
    int particleCount = defaults.dropletCount;
    float spawnRadius = defaults.dropletSpawnRadius;
    float spawnHeight = defaults.dropletSpawnHeight;
    float particleRadius = defaults.dropletRadius;
    float resetSeconds = defaults.dropletResetSeconds;
    float gravity = defaults.dropletGravity;
    float restitution = defaults.dropletRestitution;
    float friction = defaults.dropletFriction;
    float damping = defaults.dropletDamping;
    float ior = defaults.dropletIor;
    int solverIterations = defaults.dropletSolverIterations;
    int substeps = defaults.dropletSubsteps;
    bval("effects.particles.enabled", particlesEnabled);
    ival("effects.particles.count", particleCount);
    fval("effects.particles.spawnRadius", spawnRadius);
    fval("effects.particles.spawnHeight", spawnHeight);
    fval("effects.particles.radius", particleRadius);
    fval("effects.particles.resetSeconds", resetSeconds);
    fval("effects.particles.gravity", gravity);
    fval("effects.particles.restitution", restitution);
    fval("effects.particles.friction", friction);
    fval("effects.particles.damping", damping);
    fval("effects.particles.ior", ior);
    ival("effects.particles.solverIterations", solverIterations);
    ival("effects.particles.substeps", substeps);
    s.dropletsEnabled = particlesEnabled;
    s.dropletCount = std::clamp(particleCount, 1, 8192);
    s.dropletSpawnRadius = std::clamp(spawnRadius, 16.0f, 512.0f);
    s.dropletSpawnHeight = std::clamp(spawnHeight, 5.0f, 2000.0f);
    s.dropletRadius = std::clamp(particleRadius, 0.2f, 8.0f);
    s.dropletResetSeconds = std::clamp(resetSeconds, 5.0f, 300.0f);
    s.dropletGravity = std::clamp(gravity, 0.0f, 30.0f);
    s.dropletRestitution = std::clamp(restitution, 0.0f, 1.0f);
    s.dropletFriction = std::clamp(friction, 0.0f, 1.0f);
    s.dropletDamping = std::clamp(damping, 0.0f, 1.0f);
    s.dropletIor = std::clamp(ior, 1.0f, 2.0f);
    s.dropletSolverIterations = std::clamp(solverIterations, 1, 8);
    s.dropletSubsteps = std::clamp(substeps, 1, 8);
}

bool AnimationStudioController::addWallDestructionSequence(std::string* error) {
    if (!app_) {
        if (error) *error = "Application is unavailable";
        return false;
    }
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "Cannot add a sequence while a render/encode is active";
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    const std::string name = uniqueSequenceName("Wall Destruction");
    project_.addSequence(name);
    project_.activeSequenceIndex = static_cast<int>(project_.sequences.size()) - 1;
    AnimationSequence& seq =
        project_.sequences[static_cast<size_t>(project_.activeSequenceIndex)];
    seq.name = name;
    seq.durationSeconds = 4.0;
    RenderSettings rs = project_.renderSettings;
    if (rs.width == 0) rs.width = 1920;
    if (rs.height == 0) rs.height = 1080;
    rs.outputMode = OutputMode::Mp4;
    rs.videoPath = sanitizedSlug(name, project_.activeSequenceIndex) + ".mp4";
    rs.manifestPath = "manifest.json";
    seq.renderSettings = rs;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    seq.wallDestruction = SdfWallDestructionSettings{};
    seq.wallDestruction.enabled = true;
    seq.wallDestruction.clamp();
    seq.camera.lookAtTargetActive = true;
    AnimationTrack& pos = seq.ensureTrack("camera.position",
                                          InterpolationMode::CatmullRom);
    pos.displayName = "Camera Position";
    pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(2.95f, 2.20f, 6.55f)),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(seq.durationSeconds,
                    AnimationValue::fromVec3(glm::vec3(1.88f, 1.80f, 5.35f)),
                    InterpolationMode::CatmullRom);
    AnimationTrack& tgt = seq.ensureTrack("camera.target",
                                          InterpolationMode::Linear);
    tgt.displayName = "Camera Target";
    tgt.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 1.50f, 0.0f)));
    tgt.addKeyframe(seq.durationSeconds,
                    AnimationValue::fromVec3(glm::vec3(0.05f, 1.18f, 0.15f)));
    AnimationTrack& fov = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera FOV";
    fov.addKeyframe(0.0, AnimationValue::fromFloat(43.0f));
    fov.addKeyframe(seq.durationSeconds, AnimationValue::fromFloat(40.0f));
    configureClockForActiveSequence();
    refreshPropertyRegistry();
    app_->syncWallDestruction(seq.wallDestruction, 0.0);
    statusMessage_ = "Added SDF Wall Destruction sequence (120 frames @ 30 FPS)";
    return true;
}

bool AnimationStudioController::addRealBrickWallDestructionSequence(std::string* error) {
    if (!app_) {
        if (error) *error = "Application is unavailable";
        return false;
    }
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "Cannot add a sequence while a render/encode is active";
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    const std::string name = uniqueSequenceName("Real Brick Wall Destruction");
    project_.addSequence(name);
    project_.activeSequenceIndex = static_cast<int>(project_.sequences.size()) - 1;
    AnimationSequence& seq =
        project_.sequences[static_cast<size_t>(project_.activeSequenceIndex)];
    seq.name = name;
    seq.durationSeconds = 12.0;
    RenderSettings rs = project_.renderSettings;
    if (rs.width == 0) rs.width = 1920;
    if (rs.height == 0) rs.height = 1080;
    rs.outputMode = OutputMode::Mp4;
    rs.videoPath = sanitizedSlug(name, project_.activeSequenceIndex) + ".mp4";
    rs.manifestPath = "manifest.json";
    seq.renderSettings = rs;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    seq.realBrickDestruction = SdfMasonryWallDestructionSettings{};
    seq.realBrickDestruction.enabled = true;
    seq.realBrickDestruction.clamp();
    seq.camera.lookAtTargetActive = true;
    AnimationTrack& pos = seq.ensureTrack("camera.position",
                                          InterpolationMode::CatmullRom);
    pos.displayName = "Camera Position";
    pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(3.30f, 2.05f, 6.20f)),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(2.55f, 1.65f, 4.90f)),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(5.0, AnimationValue::fromVec3(glm::vec3(2.35f, 1.55f, 4.60f)),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(8.0, AnimationValue::fromVec3(glm::vec3(2.60f, 1.65f, 4.80f)),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(12.0, AnimationValue::fromVec3(glm::vec3(3.45f, 2.00f, 5.90f)),
                    InterpolationMode::CatmullRom);
    AnimationTrack& tgt = seq.ensureTrack("camera.target",
                                          InterpolationMode::Linear);
    tgt.displayName = "Camera Target";
    tgt.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 1.05f, 0.0f)));
    tgt.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.80f, 0.0f)));
    tgt.addKeyframe(5.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.72f, -0.10f)));
    tgt.addKeyframe(8.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.62f, -0.25f)));
    tgt.addKeyframe(12.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.55f, -0.35f)));
    AnimationTrack& fov = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera FOV";
    fov.addKeyframe(0.0, AnimationValue::fromFloat(40.0f));
    fov.addKeyframe(2.0, AnimationValue::fromFloat(38.0f));
    fov.addKeyframe(5.0, AnimationValue::fromFloat(38.0f));
    fov.addKeyframe(8.0, AnimationValue::fromFloat(39.0f));
    fov.addKeyframe(12.0, AnimationValue::fromFloat(40.0f));
    configureClockForActiveSequence();
    refreshPropertyRegistry();
    app_->syncRealBrickDestruction(seq.realBrickDestruction, 0.0);
    statusMessage_ = "Added Real Brick Wall Destruction sequence (360 frames @ 30 FPS)";
    return true;
}

void AnimationStudioController::applyDestructionOverrides(
        SdfWallDestructionSettings& s,
        const std::unordered_map<std::string, AnimationValue>& values) {
    auto fval = [&](const char* id, float& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.component(0);
    };
    auto ival = [&](const char* id, int& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.intValue();
    };
    auto bval = [&](const char* id, bool& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.boolValue();
    };
    bval("destruction.enabled", s.enabled);
    fval("destruction.gravity", s.physics.gravity);
    ival("destruction.solverIterations", s.physics.solverIterations);
    fval("destruction.restitution", s.physics.restitution);
    fval("destruction.staticFriction", s.physics.staticFriction);
    fval("destruction.dynamicFriction", s.physics.dynamicFriction);
    ival("destruction.seedCount", s.fracture.seedCount);
    if (auto it = values.find("destruction.randomSeed"); it != values.end()) {
        const float v = it->second.component(0);
        if (std::isfinite(v) && v >= 0.0f)
            s.fracture.randomSeed = static_cast<uint32_t>(std::llround(v));
    }
    fval("destruction.impactFraction", s.fracture.impactImpulseFraction);
    fval("destruction.affectedWidth", s.fracture.affectedWidth);
    fval("destruction.affectedHeight", s.fracture.affectedHeight);
    fval("destruction.dustIntensity", s.visual.dustIntensity);
    fval("destruction.debrisAmount", s.visual.secondaryDebris);
    fval("destruction.sphereRadius", s.sphere.radius);
    float speedZ = s.sphere.initialVelocity.z;
    if (auto it = values.find("destruction.sphereSpeed"); it != values.end()) {
        // Preserve the vertical/lateral launch components; only the forward
        // (world +Z, wall normal) speed is driven by this property.
        speedZ = it->second.component(0);
        s.sphere.initialVelocity.z = speedZ;
    }
    s.clamp();
}

void AnimationStudioController::syncWallDestructionRuntime(
        int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    int idx = sequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size()))
        idx = project_.activeSequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size())) return;
    SdfWallDestructionSettings settings =
        project_.sequences[static_cast<size_t>(idx)].wallDestruction;
    applyDestructionOverrides(settings, values);
    app_->syncWallDestruction(settings, localTimeSeconds);
}

void AnimationStudioController::syncRealBrickDestructionRuntime(
        int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    int idx = sequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size()))
        idx = project_.activeSequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size())) return;
    SdfMasonryWallDestructionSettings settings =
        project_.sequences[static_cast<size_t>(idx)].realBrickDestruction;
    applyMasonryDestructionOverrides(settings, values);
    app_->syncRealBrickDestruction(settings, localTimeSeconds);
}

void AnimationStudioController::applyMasonryDestructionOverrides(
        SdfMasonryWallDestructionSettings& s,
        const std::unordered_map<std::string, AnimationValue>& values) {
    auto fval = [&](const char* id, float& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.component(0);
    };
    auto ival = [&](const char* id, int& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.intValue();
    };
    auto bval = [&](const char* id, bool& out) {
        if (auto it = values.find(id); it != values.end())
            out = it->second.boolValue();
    };
    bval("masonry.enabled", s.enabled);
    fval("masonry.gravity", s.physics.gravity);
    ival("masonry.solverIterations", s.physics.solverIterations);
    fval("masonry.restitution", s.physics.restitution);
    fval("masonry.staticFriction", s.physics.staticFriction);
    fval("masonry.dynamicFriction", s.physics.dynamicFriction);
    fval("masonry.mortarStrength", s.structure.mortarStrength);
    fval("masonry.directImpactRadius", s.structure.directImpactRadius);
    fval("masonry.damageRadius", s.structure.damageRadius);
    fval("masonry.crackSpeed", s.structure.crackSpeed);
    fval("masonry.supportDelay", s.structure.supportDelay);
    fval("masonry.neighborLoad", s.structure.neighborLoad);
    fval("masonry.bondFailureLoad", s.structure.bondFailureLoad);
    if (auto it = values.find("masonry.randomSeed"); it != values.end()) {
        const float v = it->second.component(0);
        if (std::isfinite(v) && v >= 0.0f)
            s.structure.randomSeed = static_cast<uint32_t>(std::llround(v));
    }
    fval("masonry.sphereRadius", s.sphere.radius);
    if (auto it = values.find("masonry.sphereSpeed"); it != values.end())
        s.sphere.initialVelocity.z = -std::fabs(it->second.component(0));
    fval("masonry.dustIntensity", s.visual.dustIntensity);
    fval("masonry.debrisAmount", s.visual.secondaryDebris);
    s.clamp();
}

void AnimationStudioController::applyMatrixSphereOverrides(
        MatrixSphereSettings& s,
        const std::unordered_map<std::string, AnimationValue>& values) {
    auto fval = [&](const char* leaf, float& out) {
        const std::string id = std::string("matrixSphere.") + leaf;
        if (auto it = values.find(id); it != values.end())
            out = it->second.component(0);
    };
    auto ival = [&](const char* leaf, int& out) {
        const std::string id = std::string("matrixSphere.") + leaf;
        if (auto it = values.find(id); it != values.end())
            out = it->second.intValue();
    };
    auto bval = [&](const char* leaf, bool& out) {
        const std::string id = std::string("matrixSphere.") + leaf;
        if (auto it = values.find(id); it != values.end())
            out = it->second.boolValue();
    };
    auto cval = [&](const char* leaf, glm::vec3& out) {
        const std::string id = std::string("matrixSphere.") + leaf;
        if (auto it = values.find(id); it != values.end())
            out = glm::vec3(it->second.v.x, it->second.v.y, it->second.v.z);
    };
    fval("sphereRadius", s.sphereRadius);
    fval("sphereTransparency", s.sphereTransparency);
    fval("sphereEmissionIntensity", s.sphereEmissionIntensity);
    cval("sphereEmissionColor", s.sphereEmissionColor);
    fval("sphereRimIntensity", s.sphereRimIntensity);
    fval("sphereInternalIllumination", s.sphereInternalIllumination);
    cval("sphereColor", s.sphereColor);

    fval("rainDepthDistribution", s.rainDepthDistribution);
    fval("rainDensity", s.rainDensity);
    ival("rainStreamCount", s.rainStreamCount);
    ival("rainCharsPerStream", s.rainCharsPerStream);
    fval("rainSpeed", s.rainSpeed);
    fval("rainSpeedVariation", s.rainSpeedVariation);
    fval("rainStreamLength", s.rainStreamLength);
    fval("rainChangeInterval", s.rainChangeInterval);
    fval("rainGlyphSize", s.rainGlyphSize);
    fval("rainBrightness", s.rainBrightness);
    if (auto it = values.find("matrixSphere.rainSeed"); it != values.end()) {
        const float v = it->second.component(0);
        if (std::isfinite(v) && v >= 0.0f)
            s.rainSeed = static_cast<uint32_t>(std::llround(v));
    }
    fval("rainTrailIntensity", s.rainTrailIntensity);

    bval("glyphShadowsEnabled", s.glyphShadowsEnabled);
    fval("glyphShadowIntensity", s.glyphShadowIntensity);
    fval("glyphShadowSoftness", s.glyphShadowSoftness);
    fval("glyphShadowBias", s.glyphShadowBias);
    ival("glyphShadowResolution", s.glyphShadowResolution);
    fval("glyphShadowOpacity", s.glyphShadowOpacity);
    fval("glyphShadowDistance", s.glyphShadowDistance);
    fval("glyphShadowReceiverStrength", s.glyphShadowReceiverStrength);
    bval("glyphShadowOnShell", s.glyphShadowOnShell);
    bval("glyphShadowBetweenSymbols", s.glyphShadowBetweenSymbols);

    bval("lensFlareEnabled", s.lensFlareEnabled);
    fval("lensFlareIntensity", s.lensFlareIntensity);
    fval("lensFlareThreshold", s.lensFlareThreshold);
    fval("lensFlareHaloRadius", s.lensFlareHaloRadius);
    fval("lensFlareStreakIntensity", s.lensFlareStreakIntensity);
    fval("lensFlareStreakLength", s.lensFlareStreakLength);
    fval("lensFlareGhostIntensity", s.lensFlareGhostIntensity);
    ival("lensFlareGhostCount", s.lensFlareGhostCount);
    fval("lensFlareChromaticStrength", s.lensFlareChromaticStrength);
    fval("lensFlareStarburstIntensity", s.lensFlareStarburstIntensity);
    fval("lensFlareOcclusionStrength", s.lensFlareOcclusionStrength);

    fval("cameraDistance", s.cameraDistance);
    fval("cameraOrbitDegrees", s.cameraOrbitDegrees);
    fval("cameraPushIn", s.cameraPushIn);
    fval("cameraFovDegrees", s.cameraFovDegrees);
    s.clamp();
}

void AnimationStudioController::syncMatrixSphereRuntime(
        int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    int idx = sequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size()))
        idx = project_.activeSequenceIndex;
    if (idx < 0 || idx >= static_cast<int>(project_.sequences.size())) return;
    MatrixSphereSettings settings =
        project_.sequences[static_cast<size_t>(idx)].matrixSphere;
    applyMatrixSphereOverrides(settings, values);
    app_->syncMatrixSphereRuntime(settings, localTimeSeconds);
}

void AnimationStudioController::addConstEffectTrack(AnimationSequence& seq,
                                                   const std::string& id,
                                                   const std::string& displayName,
                                                   const AnimationValue& value) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Constant);
    if (track.displayName.empty()) track.displayName = displayName;
    track.valueType = value.type;
    track.addKeyframe(0.0, value, InterpolationMode::Constant);
    if (seq.durationSeconds > 0.0)
        track.addKeyframe(seq.durationSeconds, value, InterpolationMode::Constant);
}

std::string AnimationStudioController::uniqueSequenceName(const std::string& baseName) const {
    auto exists = [&](const std::string& candidate) {
        for (const AnimationSequence& seq : project_.sequences)
            if (seq.name == candidate) return true;
        return false;
    };
    if (!exists(baseName)) return baseName;
    for (int suffix = 2; suffix < 10000; ++suffix) {
        const std::string candidate = baseName + " " + std::to_string(suffix);
        if (!exists(candidate)) return candidate;
    }
    return baseName + " Copy";
}

bool AnimationStudioController::addBulletAnimationSequence(std::string* error) {
    if (!app_) {
        if (error) *error = "Application is unavailable";
        return false;
    }
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "Cannot add a sequence while a render/encode is active";
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    const std::string name = uniqueSequenceName("Bullet Animation");
    project_.addSequence(name);
    project_.activeSequenceIndex = static_cast<int>(project_.sequences.size()) - 1;
    AnimationSequence& seq = project_.sequences[static_cast<size_t>(project_.activeSequenceIndex)];
    seq.name = name;
    seq.durationSeconds = 6.0;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    // The preset owns its copy of render settings (MP4 by default); per-sequence
    // export gives it a unique directory and slug-named video file.
    RenderSettings rs = project_.renderSettings;
    if (rs.width == 0) rs.width = 1280;
    if (rs.height == 0) rs.height = 720;
    rs.outputMode = OutputMode::Mp4;
    rs.videoPath = sanitizedSlug(name, project_.activeSequenceIndex) + ".mp4";
    rs.manifestPath = "manifest.json";
    seq.renderSettings = rs;

    const SdfSmokeConfig smokeDefaults{};
    const SdfBulletConfig bulletDefaults{};
    const glm::vec3 smokePos = smokeDefaults.pos;
    addConstEffectTrack(seq, "effects.smoke.enabled", "Smoke Cloud Enabled",
                        AnimationValue::fromBool(true));
    addConstEffectTrack(seq, "effects.smoke.loopDuration", "Smoke Cycle Duration (s)",
                        AnimationValue::fromFloat(seq.durationSeconds));
    addConstEffectTrack(seq, "effects.smoke.growthDuration", "Smoke Expansion (s)",
                        AnimationValue::fromFloat(1.0f));
    addConstEffectTrack(seq, "effects.smoke.scale", "Smoke Scale (m)",
                        AnimationValue::fromFloat(smokeDefaults.scale));
    addConstEffectTrack(seq, "effects.smoke.density", "Smoke Density",
                        AnimationValue::fromFloat(smokeDefaults.density));
    addConstEffectTrack(seq, "effects.bullet.enabled", "Auto Bullet Enabled",
                        AnimationValue::fromBool(true));
    addConstEffectTrack(seq, "effects.bullet.radius", "Bullet Radius (m)",
                        AnimationValue::fromFloat(bulletDefaults.radius));
    addConstEffectTrack(seq, "effects.bullet.speed", "Bullet Speed (m/s)",
                        AnimationValue::fromFloat(140.0f));
    addConstEffectTrack(seq, "effects.bullet.length", "Bullet Path Length (m)",
                        AnimationValue::fromFloat(700.0f));
    addConstEffectTrack(seq, "effects.bullet.angle", "Bullet Launch Angle (deg)",
                        AnimationValue::fromFloat(bulletDefaults.angleDeg));
    addConstEffectTrack(seq, "effects.bullet.loopDuration", "Bullet Cycle Duration (s)",
                        AnimationValue::fromFloat(seq.durationSeconds));

    const glm::vec3 pos0 = smokePos + glm::vec3(-120.0f, 120.0f, -560.0f);
    const glm::vec3 pos1 = smokePos + glm::vec3(360.0f, 80.0f, -680.0f);
    const glm::vec3 target = smokePos + glm::vec3(220.0f, 0.0f, 0.0f);
    AnimationTrack& camPos = seq.ensureTrack("camera.position", InterpolationMode::Linear);
    camPos.displayName = "Camera Position";
    camPos.addKeyframe(0.0, AnimationValue::fromVec3(pos0), InterpolationMode::Linear);
    camPos.addKeyframe(seq.durationSeconds, AnimationValue::fromVec3(pos1), InterpolationMode::Linear);
    AnimationTrack& camTarget = seq.ensureTrack("camera.target", InterpolationMode::Linear);
    camTarget.displayName = "Camera Look-At Target";
    camTarget.addKeyframe(0.0, AnimationValue::fromVec3(target), InterpolationMode::Linear);
    camTarget.addKeyframe(seq.durationSeconds, AnimationValue::fromVec3(target), InterpolationMode::Linear);
    AnimationTrack& fov = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera Field of View (deg)";
    fov.addKeyframe(0.0, AnimationValue::fromFloat(58.0f), InterpolationMode::Linear);
    fov.addKeyframe(seq.durationSeconds, AnimationValue::fromFloat(48.0f), InterpolationMode::Linear);
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;
    configureClockForActiveSequence();
    clock_.reset();
    statusMessage_ = "Added Bullet Animation sequence with editable effect/camera tracks";
    return true;
}

bool AnimationStudioController::addParticlePhysicsSequence(std::string* error) {
    if (!app_) {
        if (error) *error = "Application is unavailable";
        return false;
    }
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        if (error) *error = "Cannot add a sequence while a render/encode is active";
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    const std::string name = uniqueSequenceName("Particle Physics");
    project_.addSequence(name);
    project_.activeSequenceIndex = static_cast<int>(project_.sequences.size()) - 1;
    AnimationSequence& seq = project_.sequences[static_cast<size_t>(project_.activeSequenceIndex)];
    seq.name = name;
    seq.durationSeconds = 6.0;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    RenderSettings rs = project_.renderSettings;
    if (rs.width == 0) rs.width = 1280;
    if (rs.height == 0) rs.height = 720;
    rs.outputMode = OutputMode::Mp4;
    rs.videoPath = sanitizedSlug(name, project_.activeSequenceIndex) + ".mp4";
    rs.manifestPath = "manifest.json";
    seq.renderSettings = rs;

    const Settings& live = app_->settings;
    const int count = std::clamp(live.dropletCount, 1, 8192);
    const float spawnRadius = std::clamp(live.dropletSpawnRadius, 16.0f, 512.0f);
    const float spawnHeight = std::clamp(live.dropletSpawnHeight, 5.0f, 2000.0f);
    const float particleRadius = std::clamp(live.dropletRadius, 0.2f, 8.0f);
    const float resetSeconds = std::clamp(live.dropletResetSeconds, 5.0f, 300.0f);
    const float gravity = std::clamp(live.dropletGravity, 0.0f, 30.0f);
    const float restitution = std::clamp(live.dropletRestitution, 0.0f, 1.0f);
    const float friction = std::clamp(live.dropletFriction, 0.0f, 1.0f);
    const float damping = std::clamp(live.dropletDamping, 0.0f, 1.0f);
    const float ior = std::clamp(live.dropletIor, 1.0f, 2.0f);
    const int solver = std::clamp(live.dropletSolverIterations, 1, 8);
    const int substeps = std::clamp(live.dropletSubsteps, 1, 8);

    addConstEffectTrack(seq, "effects.particles.enabled", "Particle Physics Enabled",
                        AnimationValue::fromBool(true));
    addConstEffectTrack(seq, "effects.particles.count", "Particle Count",
                        AnimationValue::fromInt(count));
    addConstEffectTrack(seq, "effects.particles.spawnRadius", "Spawn Radius (m)",
                        AnimationValue::fromFloat(spawnRadius));
    addConstEffectTrack(seq, "effects.particles.spawnHeight", "Spawn Height (m)",
                        AnimationValue::fromFloat(spawnHeight));
    addConstEffectTrack(seq, "effects.particles.radius", "Particle Radius (m)",
                        AnimationValue::fromFloat(particleRadius));
    addConstEffectTrack(seq, "effects.particles.resetSeconds", "Reseed Interval (s)",
                        AnimationValue::fromFloat(resetSeconds));
    addConstEffectTrack(seq, "effects.particles.gravity", "Gravity (m/s^2)",
                        AnimationValue::fromFloat(gravity));
    addConstEffectTrack(seq, "effects.particles.restitution", "Restitution",
                        AnimationValue::fromFloat(restitution));
    addConstEffectTrack(seq, "effects.particles.friction", "Friction",
                        AnimationValue::fromFloat(friction));
    addConstEffectTrack(seq, "effects.particles.damping", "Damping",
                        AnimationValue::fromFloat(damping));
    addConstEffectTrack(seq, "effects.particles.ior", "Index of Refraction",
                        AnimationValue::fromFloat(ior));
    addConstEffectTrack(seq, "effects.particles.solverIterations", "Solver Iterations",
                        AnimationValue::fromInt(solver));
    addConstEffectTrack(seq, "effects.particles.substeps", "Simulation Substeps",
                        AnimationValue::fromInt(substeps));
    addConstEffectTrack(seq, "effects.smoke.enabled", "Smoke Cloud Enabled",
                        AnimationValue::fromBool(false));
    addConstEffectTrack(seq, "effects.bullet.enabled", "Auto Bullet Enabled",
                        AnimationValue::fromBool(false));

    glm::vec3 spawnCenter(0.0f, spawnHeight, 0.0f);
    if (app_->droplets_.ready()) spawnCenter = app_->droplets_.spawnCenter();
    const glm::vec3 pos0 = spawnCenter + glm::vec3(260.0f, 100.0f, -460.0f);
    const glm::vec3 pos1 = spawnCenter + glm::vec3(120.0f, -60.0f, -300.0f);
    const glm::vec3 target0 = spawnCenter + glm::vec3(0.0f, -0.30f * spawnHeight, 0.0f);
    const glm::vec3 target1 = spawnCenter + glm::vec3(0.0f, -0.45f * spawnHeight, 0.0f);
    AnimationTrack& camPos = seq.ensureTrack("camera.position", InterpolationMode::Linear);
    camPos.displayName = "Camera Position";
    camPos.addKeyframe(0.0, AnimationValue::fromVec3(pos0), InterpolationMode::Linear);
    camPos.addKeyframe(seq.durationSeconds, AnimationValue::fromVec3(pos1), InterpolationMode::Linear);
    AnimationTrack& camTarget = seq.ensureTrack("camera.target", InterpolationMode::Linear);
    camTarget.displayName = "Camera Look-At Target";
    camTarget.addKeyframe(0.0, AnimationValue::fromVec3(target0), InterpolationMode::Linear);
    camTarget.addKeyframe(seq.durationSeconds, AnimationValue::fromVec3(target1), InterpolationMode::Linear);
    AnimationTrack& fov = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera Field of View (deg)";
    fov.addKeyframe(0.0, AnimationValue::fromFloat(56.0f), InterpolationMode::Linear);
    fov.addKeyframe(seq.durationSeconds, AnimationValue::fromFloat(46.0f), InterpolationMode::Linear);
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;
    configureClockForActiveSequence();
    clock_.reset();
    statusMessage_ = "Added Particle Physics sequence with editable effect/camera tracks";
    return true;
}

void AnimationStudioController::applyCameraFov(const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    const int seqIdx = std::clamp(evaluatedSequenceIndex_, 0,
        std::max(0, static_cast<int>(project_.sequences.size()) - 1));
    const AnimationCameraConfig& cfg = project_.sequences.empty()
        ? project_.activeSequence().camera : project_.sequences[seqIdx].camera;
    auto itFov = values.find("camera.fov");
    auto itFocal = values.find("camera.focalLength");
    if (itFov != values.end()) {
        app_->animationFovOverride_ = std::clamp(itFov->second.component(0), 5.0f, 170.0f);
    } else if (itFocal != values.end()) {
        app_->animationFovOverride_ = std::clamp(fovFromFocalLength(itFocal->second.component(0), cfg.sensorHeightMm), 5.0f, 170.0f);
    } else if (cfg.useFocalLength) {
        app_->animationFovOverride_ = std::clamp(fovFromFocalLength(cfg.defaultFocalLengthMm, cfg.sensorHeightMm), 5.0f, 170.0f);
    } else {
        app_->animationFovOverride_ = -1.0f;
    }
}

void AnimationStudioController::applyCameraValue(const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    const int seqIdx = std::clamp(evaluatedSequenceIndex_, 0,
        std::max(0, static_cast<int>(project_.sequences.size()) - 1));
    const AnimationCameraConfig& cfg = project_.sequences.empty()
        ? project_.activeSequence().camera : project_.sequences[seqIdx].camera;
    glm::vec3 pos = app_->camera.getPosition();
    glm::quat orient = app_->camera.getOrientation();
    if (auto it = values.find("camera.position"); it != values.end())
        pos = it->second.vec3();
    auto itTarget = values.find("camera.target");
    auto itRot = values.find("camera.rotation");

    // Optional automatic orientation along the position spline.
    const AnimationTrack* posTrack = nullptr;
    if (!project_.sequences.empty()) {
        const AnimationSequence& evalSeq = project_.sequences[seqIdx];
        posTrack = evalSeq.findTrack("camera.position");
    }
    bool orientedAlongSpline = false;
    glm::vec3 splineTangent(0.0f);
    if (cfg.autoOrientAlongSpline && posTrack && posTrack->keyframes.size() >= 2) {
        const double h = std::max(1e-3, clock_.frameDurationSeconds() * 0.5);
        AnimationValue vp, vn;
        if (posTrack->evaluate(lastEvaluationTimeSeconds_ - h, vp) ||
            posTrack->evaluate(lastEvaluationTimeSeconds_ + h, vn)) {
            if (!posTrack->evaluate(lastEvaluationTimeSeconds_ - h, vp))
                vp = AnimationValue::fromVec3(pos);
            if (!posTrack->evaluate(lastEvaluationTimeSeconds_ + h, vn))
                vn = AnimationValue::fromVec3(pos);
            splineTangent = vn.vec3() - vp.vec3();
            const float tangentLen = glm::length(splineTangent);
            if (tangentLen > 1e-5f) {
                splineTangent /= tangentLen;
                orient = lookAtQuat(pos, pos + splineTangent, cfg.up);
                orientedAlongSpline = true;
            }
        }
    }
    if (!orientedAlongSpline) {
        if (itTarget != values.end() && (cfg.lookAtTargetActive || itRot == values.end())) {
            orient = lookAtQuat(pos, itTarget->second.vec3(), cfg.up);
        } else if (itRot != values.end()) {
            orient = glm::normalize(itRot->second.quat());
        }
    }
    if (auto itRoll = values.find("camera.roll"); itRoll != values.end()) {
        const float rollRad = glm::radians(itRoll->second.component(0));
        const glm::vec3 fwd = glm::normalize(orient * glm::vec3(0.0f, 0.0f, -1.0f));
        orient = glm::normalize(glm::angleAxis(rollRad, fwd) * orient);
    }
    // Banking during turns: signed curvature of the position path around the
    // configured up axis rolls the camera proportionally (clamped).
    if (cfg.bankInTurns && posTrack && posTrack->keyframes.size() >= 2 && cfg.bankStrength > 0.0f) {
        const double h = std::max(1e-3, clock_.frameDurationSeconds() * 0.5);
        AnimationValue vp, vc, vn;
        const bool okP = posTrack->evaluate(lastEvaluationTimeSeconds_ - h, vp);
        const bool okC = posTrack->evaluate(lastEvaluationTimeSeconds_, vc);
        const bool okN = posTrack->evaluate(lastEvaluationTimeSeconds_ + h, vn);
        if (okP && okC && okN) {
            glm::vec3 d0 = vc.vec3() - vp.vec3();
            glm::vec3 d1 = vn.vec3() - vc.vec3();
            if (glm::dot(d0, d0) > 1e-8f && glm::dot(d1, d1) > 1e-8f) {
                d0 = glm::normalize(d0);
                d1 = glm::normalize(d1);
                const float signedAngle = std::atan2(
                    glm::dot(glm::cross(d0, d1), glm::normalize(cfg.up)),
                    glm::dot(d0, d1));
                const float bankDeg = std::clamp(
                    glm::degrees(signedAngle) * cfg.bankStrength * 2.0f, -45.0f, 45.0f);
                if (std::fabs(bankDeg) > 1e-4f) {
                    const glm::vec3 fwd = glm::normalize(orient * glm::vec3(0.0f, 0.0f, -1.0f));
                    orient = glm::normalize(glm::angleAxis(glm::radians(bankDeg), fwd) * orient);
                }
            }
        }
    }
    if (auto itShake = values.find("camera.shake"); itShake != values.end())
        pos += itShake->second.vec3();
    app_->camera.setPose(pos, orient);
    applyCameraFov(values);
}

void AnimationStudioController::applyValues(const std::unordered_map<std::string, AnimationValue>& values) {
    if (!app_) return;
    // Live SDF brush preview tracks: drive the same BrushEntry consumed by
    // BrushPreviewController and the solid PAINT/REMOVE test, without UI.
    if (!values.empty()) {
        std::vector<BrushEntry>& entries = app_->brushManager.entries;
        if (entries.empty()) app_->brushManager.addEntry();
        BrushEntry* preview = app_->brushManager.getSelectedEntry();
        if (preview) {
            for (const auto& [id, value] : values) {
                if (id.rfind("brush.preview.", 0) != 0) continue;
                if (id == "brush.preview.enabled") { preview->renderEnabled = value.boolValue(); continue; }
                if (id == "brush.preview.position") { preview->translate = value.vec3(); continue; }
                if (id == "brush.preview.rotation") { preview->rot = glm::normalize(value.quat()); continue; }
                if (id == "brush.preview.scale") {
                    preview->scale = glm::max(value.vec3(), glm::vec3(0.01f));
                    continue;
                }
                if (id == "brush.preview.sdfType") {
                    preview->sdfType = std::clamp(value.intValue(), 0, 12);
                    continue;
                }
                if (id == "brush.preview.brushMode") {
                    preview->brushMode = std::clamp(value.intValue(), 0, 2);
                    continue;
                }
                if (id == "brush.preview.materialIndex") {
                    preview->materialIndex = value.intValue();
                    continue;
                }
                if (id == "brush.preview.opacity") {
                    preview->opacity = std::clamp(value.component(0), 0.0f, 1.0f);
                    continue;
                }
                if (id == "brush.preview.hsv") { preview->hsv = value.vec3(); continue; }
                if (id == "brush.preview.minSize") {
                    preview->minSize = std::max(0.05f, value.component(0));
                    continue;
                }
                if (id == "brush.preview.useEffect") { preview->useEffect = value.boolValue(); continue; }
                if (id == "brush.preview.effectType") {
                    preview->effectType = std::clamp(value.intValue(), 0, 5);
                    continue;
                }
                if (id == "brush.preview.effectAmplitude") { preview->effectAmplitude = value.component(0); continue; }
                if (id == "brush.preview.effectFrequency") { preview->effectFrequency = std::max(1.0e-6f, value.component(0)); continue; }
                if (id == "brush.preview.effectThreshold") { preview->effectThreshold = std::clamp(value.component(0), 0.0f, 1.0f); continue; }
                if (id == "brush.preview.effectCellSize") { preview->effectCellSize = std::max(0.1f, value.component(0)); continue; }
                if (id == "brush.preview.effectContrast") { preview->effectContrast = value.component(0); continue; }
                if (id == "brush.preview.sweep") { preview->sweepMode = value.boolValue(); continue; }
                if (id == "brush.preview.sweepStart") { preview->previousTranslate = value.vec3(); continue; }
            }
        }
    }
    applyAnimationEffects(values);
    app_->humanCharacterController_.applyAnimationValues(values);
    // Weather selection changes first (they rewrite weather-driven blocks),
    // then explicit environment/light/camera tracks override the result.
    if (const auto it = values.find("environment.timeOfDay"); it != values.end() && app_->activeWeather_) {
        const int idx = std::clamp(static_cast<int>(std::lround(it->second.component(0))),
                                   0, static_cast<int>(weather::TimeOfDay::Count) - 1);
        const auto target = static_cast<weather::TimeOfDay>(idx);
        if (app_->activeWeather_->timeOfDay() != target) {
            // Smooth transition (WeatherSystem honed transition clock); the
            // explicit environment tracks below/after update pin any fields
            // the shot wants deterministic.
            app_->activeWeather_->setTimeOfDay(target);
        }
    }
    if (const auto it = values.find("environment.season"); it != values.end() && app_->activeWeather_) {
        const int idx = std::clamp(static_cast<int>(std::lround(it->second.component(0))),
                                   0, static_cast<int>(weather::Season::Count) - 1);
        const auto target = static_cast<weather::Season>(idx);
        if (app_->activeWeather_->season() != target) {
            app_->activeWeather_->setSeason(target);
        }
    }
    if (const auto it = values.find("environment.weatherPreset"); it != values.end() && app_->activeWeather_) {
        const int idx = std::clamp(static_cast<int>(std::lround(it->second.component(0))),
                                   0, static_cast<int>(weather::Preset::Count) - 1);
        const auto target = static_cast<weather::Preset>(idx);
        if (app_->activeWeather_->preset() != target) {
            app_->activeWeather_->setPreset(target);
        }
    }

    bool waterChanged = false;
    for (const auto& [id, value] : values) {
        if (id.rfind("camera.", 0) == 0) continue;
        if (id.rfind("effects.", 0) == 0) continue;
        if (id.rfind("destruction.", 0) == 0) continue;
        if (id.rfind("matrixSphere.", 0) == 0) continue;
        if (id.rfind("Character.", 0) == 0) continue;
        if (id == "environment.timeOfDay" || id == "environment.season" ||
            id == "environment.weatherPreset") continue;
        if (id == "sun.direction" || id == "light.default.direction") {
            if (lighting::DirectionalLight* sun = app_->activeDirectionalLight()) {
                glm::vec3 d = value.vec3();
                if (glm::dot(d, d) > 1e-10f) sun->setDirection(glm::normalize(d));
            }
            continue;
        }
        if (id == "environment.sunElevation" || id == "environment.sunAzimuth") {
            if (lighting::DirectionalLight* sun = app_->activeDirectionalLight()) {
                float az = 0.0f, elev = 0.0f;
                sun->getHorizonSpherical(az, elev);
                if (id == "environment.sunElevation") elev = value.component(0);
                else az = value.component(0);
                sun->setFromHorizonSpherical(az, elev);
            }
            continue;
        }
        if (id.rfind("earth.", 0) == 0) {
            EarthAtmosphereOverrides& ov = app_->earthAtmosphereOverrides_;
            if (id == "earth.atmosphere.density") {
                ov.atmosphereDensityScale = std::clamp(value.component(0), 0.0f, 4.0f);
                continue;
            }
            if (id == "earth.atmosphere.visibilityKm") {
                ov.visibilityKm = std::clamp(value.component(0), 0.5f, 300.0f);
                continue;
            }
            if (id == "earth.atmosphere.sunDirection") {
                glm::vec3 d = value.vec3();
                if (glm::dot(d, d) > 1.0e-10f) {
                    if (lighting::DirectionalLight* sun = app_->activeDirectionalLight())
                        sun->setDirection(-glm::normalize(d));
                }
                continue;
            }
            if (id == "earth.clouds.coverage") {
                ov.cloudCoverageScale = std::clamp(value.component(0), 0.0f, 4.0f);
                continue;
            }
            if (id == "earth.clouds.altitudeMeters") {
                const float target = std::clamp(value.component(0), 0.0f, 30000.0f);
                const float base = app_->sceneRenderer
                    ? app_->sceneRenderer->getCloudSettings().lowBaseHeight
                    : 2000.0f;
                ov.cloudAltitudeOffsetMeters = target - base;
                continue;
            }
            if (id == "earth.clouds.density") {
                ov.cloudDensityScale = std::clamp(value.component(0), 0.0f, 4.0f);
                continue;
            }
            if (id == "earth.weather.state") {
                ov.weatherState = std::clamp(value.component(0), 0.0f, 7.0f);
                continue;
            }
            if (id == "earth.camera.altitudeMeters") {
                // Applied after camera tracks below.
                continue;
            }
        }
        if (app_->sceneRenderer) {
            AtmosphereSettings& atmo = app_->sceneRenderer->getAtmosphereSettings();
            CloudSettings& clouds = app_->sceneRenderer->getCloudSettings();
            SkySettings& sky = app_->sceneRenderer->getSkySettings();
            if (id == "environment.atmosphere.density") { atmo.density = value.component(0); continue; }
            if (id == "environment.atmosphere.distanceDensity") { atmo.distanceDensity = value.component(0); continue; }
            if (id == "environment.atmosphere.color") { atmo.color = value.vec3(); continue; }
            if (id == "environment.atmosphere.scattering") { atmo.scatteringScale = value.component(0); continue; }
            if (id == "environment.sky.warmth") { sky.warmth = value.component(0); continue; }
            if (id == "environment.sky.horizonColor") { sky.horizonColor = value.vec3(); continue; }
            if (id == "environment.sky.zenithColor") { sky.zenithColor = value.vec3(); continue; }
            if (id == "environment.clouds.coverage") { clouds.lowCoverage = value.component(0); continue; }
            if (id == "environment.clouds.midCoverage") { clouds.midCoverage = value.component(0); continue; }
            if (id == "environment.clouds.highCoverage") { clouds.highCoverage = value.component(0); continue; }
            if (id == "environment.clouds.timeScale") { clouds.timeScale = value.component(0); continue; }
            if (id == "environment.clouds.windResponse") { clouds.windResponse = value.component(0); continue; }
            if (id == "environment.clouds.exposure") { clouds.exposure = value.component(0); continue; }
            if (id == "environment.clouds.densityScale") {
                clouds.densityScale = value.component(0);
                continue;
            }
        }
        if (app_->sceneRenderer && app_->sceneRenderer->vegetationRenderer) {
            weather::WindSettings& wind = app_->sceneRenderer->vegetationRenderer->getWindSettings();
            if (id == "environment.wind.speed") { wind.speed = value.component(0); continue; }
            if (id == "environment.wind.amplitude") { wind.fbmAmplitude = value.component(0); continue; }
        }
        if (!app_->waterParams.empty()) {
            if (id == "environment.water.color") {
                for (WaterSettings& w : app_->waterParams) w.waterColor = value.vec3();
                waterChanged = true; continue;
            }
            if (id == "environment.water.waveAmplitude") {
                for (WaterSettings& w : app_->waterParams) w.waveAmplitude = value.component(0);
                waterChanged = true; continue;
            }
            if (id == "environment.water.waveSpeed") {
                for (WaterSettings& w : app_->waterParams) w.waveSpeed = value.component(0);
                waterChanged = true; continue;
            }
        }
        if (id == "settings.raycastPixelSize") { app_->settings.raycastPixelSize = value.intValue(); continue; }
        if (id == "settings.sdfMaxSteps") { app_->settings.sdfMaxSteps = value.intValue(); continue; }
        if (id == "settings.sdfSmokeSamples") { app_->settings.sdfSmokeSamples = value.intValue(); continue; }
        if (id == "settings.shadows") { app_->settings.enableShadows = value.boolValue(); continue; }
        if (id == "settings.reflections") { app_->settings.enableReflections = value.boolValue(); continue; }
        if (id == "settings.refractions") { app_->settings.enableRefractions = value.boolValue(); continue; }
        if (id == "settings.clouds") { app_->settings.cloudsEnabled = value.boolValue(); continue; }
        if (id == "settings.vegetation") {
            const bool on = value.boolValue();
            if (on) {
                if (app_->settings.grassMode == Settings::GrassMode::None)
                    app_->settings.grassMode = Settings::GrassMode::Sdf;
            } else {
                app_->settings.grassMode = Settings::GrassMode::None;
            }
            app_->settings.vegetationEnabled =
                app_->settings.grassMode == Settings::GrassMode::Bladed;
            continue;
        }
        if (id == "settings.debugMode") { app_->settings.debugMode = value.intValue(); continue; }
        if (id == "settings.exposure" && app_->sceneRenderer) {
            app_->sceneRenderer->getCloudSettings().exposure = value.component(0);
            continue;
        }
        const std::vector<std::string> parts = splitId(id);
        if (parts.size() == 3 && parts[0] == "light") {
            int lightId = 0;
            if (!parseIndex(parts[1], lightId)) continue;
            lighting::LightCollection* lights = app_->activeLightCollection();
            if (!lights) continue;
            lighting::Light* light = lights->find(static_cast<uint32_t>(lightId));
            if (!light) continue;
            if (parts[2] == "intensity") {
                if (light->type() == lighting::LightType::Directional)
                    static_cast<lighting::DirectionalLight*>(light)->setIntensity(value.component(0));
                else
                    static_cast<lighting::PointLight*>(light)->setIntensity(value.component(0));
            } else if (parts[2] == "color") {
                if (light->type() == lighting::LightType::Directional)
                    static_cast<lighting::DirectionalLight*>(light)->setColor(value.vec3());
                else
                    static_cast<lighting::PointLight*>(light)->setColor(value.vec3());
            } else if (parts[2] == "direction" && light->type() == lighting::LightType::Directional) {
                glm::vec3 d = value.vec3();
                if (glm::dot(d, d) > 1e-10f)
                    static_cast<lighting::DirectionalLight*>(light)->setDirection(glm::normalize(d));
            } else if (parts[2] == "position" && light->type() == lighting::LightType::Point) {
                static_cast<lighting::PointLight*>(light)->setPosition(value.vec3());
            }
            continue;
        }
        if (parts.size() == 3 && parts[0] == "layer" && parts[2] == "visible") {
            int layerId = 0;
            if (!parseIndex(parts[1], layerId) || !app_->world) continue;
            if (Layer* layer = app_->world->activeScene().findLayer(layerId)) {
                const bool enabled = value.boolValue();
                if (layer->enabled() != enabled) {
                    layer->setEnabled(enabled);
                    app_->raymarchDirty_ = true;
                    app_->raymarchDirtyTime_ = 1.0f;
                }
            }
            continue;
        }
        if (parts.size() == 3 && parts[0] == "procedural" && app_->proceduralMaterials_ &&
            app_->proceduralMaterials_->ready()) {
            int base = 0;
            if (!parseIndex(parts[1], base) || base < 0 ||
                base >= static_cast<int>(app_->proceduralMaterials_->baseCount()))
                continue;
            ProceduralTextureSettings& s = app_->proceduralMaterials_->settings(static_cast<uint32_t>(base));
            bool changed = false;
            if (parts[2] == "roughness") { changed = s.roughness != value.component(0); s.roughness = value.component(0); }
            else if (parts[2] == "metallic") { changed = s.metallic != value.component(0); s.metallic = value.component(0); }
            else if (parts[2] == "wetness") { changed = s.wetness != value.component(0); s.wetness = value.component(0); }
            else if (parts[2] == "primaryColor") { changed = s.primaryColor != value.vec3(); s.primaryColor = value.vec3(); }
            if (changed) app_->proceduralMaterials_->notifyEdited(static_cast<uint32_t>(base));
            continue;
        }
    }
    if (waterChanged && app_->sceneRenderer && app_->sceneRenderer->waterRenderer) {
        for (size_t i = 0; i < app_->waterParams.size(); ++i)
            app_->sceneRenderer->waterRenderer->updateGPUParamsForLayer(
                static_cast<uint32_t>(i), app_->waterParams[i]);
    }
    applyCameraValue(values);
    if (const auto it = values.find("earth.camera.altitudeMeters"); it != values.end()) {
        const float altitude = std::max(it->second.component(0), 0.0f);
        const float radius = static_cast<float>(kEarthPhysicalRadiusMeters);
        glm::vec3 pos = app_->camera.getPosition();
        float len = glm::length(pos);
        glm::vec3 dir = len > 1.0e-4f ? pos / len : glm::vec3(0.0f, 0.0f, 1.0f);
        pos = dir * (radius + altitude);
        app_->camera.setPose(pos, app_->camera.getOrientation());
    }
}

// ── Audio ───────────────────────────────────────────────────────────────────

bool AnimationStudioController::importAudioFile(const std::string& path, std::string* error) {
    if (path.empty()) {
        if (error) *error = "audio path is empty";
        return false;
    }
    if (!AudioClipDecoder::ffmpegAvailable()) {
        if (error) *error = "FFmpeg is unavailable in this build; audio import needs FFmpeg";
        return false;
    }
    AudioClip clip;
    clip.path = path;
    const std::filesystem::path p(path);
    clip.name = p.filename().string();
    double duration = 0.0;
    std::vector<float> peaks;
    if (!AudioClipDecoder::extractWaveform(path, 256, peaks, duration, error))
        return false;
    clip.duration = duration;
    clip.trimEnd = duration;
    clip.waveformPeaks = std::move(peaks);
    if (project_.audioTracks.empty()) {
        AudioTrack track;
        track.name = "Audio";
        project_.audioTracks.push_back(std::move(track));
    }
    project_.audioTracks[0].clips.push_back(std::move(clip));
    statusMessage_ = "Imported audio: " + path;
    return true;
}

void AnimationStudioController::refreshAudioWaveforms() {
    if (!AudioClipDecoder::ffmpegAvailable()) return;
    for (AudioTrack& track : project_.audioTracks) {
        for (AudioClip& clip : track.clips) {
            if (!clip.waveformPeaks.empty() || clip.path.empty()) continue;
            double duration = clip.duration;
            std::vector<float> peaks;
            std::string err;
            if (AudioClipDecoder::extractWaveform(clip.path, 256, peaks, duration, &err)) {
                clip.waveformPeaks = std::move(peaks);
                if (clip.duration <= 0.0) clip.duration = duration;
                if (clip.trimEnd < 0.0 || clip.trimEnd > duration) clip.trimEnd = duration;
            }
        }
    }
}

size_t AnimationStudioController::speechClipCount() const {
    size_t count = 0;
    for (const SpeechTrack& track : project_.speechTracks)
        count += track.clips.size();
    return count;
}

const SpeechClip* AnimationStudioController::speechClip(size_t index) const {
    size_t current = 0;
    for (const SpeechTrack& track : project_.speechTracks) {
        for (const SpeechClip& clip : track.clips) {
            if (current == index) return &clip;
            ++current;
        }
    }
    return nullptr;
}

bool AnimationStudioController::generateSpeechClip(
    size_t participantIndex, const std::string& text,
    VoiceExpression expression, double startTime, std::string* error) {
    if (!app_) {
        if (error) *error = "application host unavailable";
        return false;
    }
    if (text.empty()) {
        if (error) *error = "dialogue text is empty";
        return false;
    }
    HumanCharacterStudioController& hc = app_->humanCharacterController_;
    if (!hc.speechConfigured() ||
        participantIndex >= hc.speechParticipantCount()) {
        if (error) *error = "speech participant unavailable";
        return false;
    }
    const CharacterVoiceProfile voice = hc.speechVoiceProfile(participantIndex);
    const std::string cacheDir = "assets/animations/voice_cache";
    std::error_code ec;
    std::filesystem::create_directories(cacheDir, ec);
    hc.speechRuntime().synthesisService().setCacheDirectory(cacheDir);
    SpeechSynthesisRequest request;
    request.text = text;
    request.voice = voice;
    request.expression = expression;
    request.rateScale = 1.0f;
    request.pitchScale = 1.0f;
    request.volume = 1.0f;
    request.provider = voice.provider;
    request.useCache = true;
    SpeechSynthesisResult result;
    std::string synthError;
    if (!hc.speechRuntime().synthesisService().synthesizeSync(
            request, result, &synthError)) {
        if (error) *error = synthError.empty() ? "speech synthesis failed"
                                               : synthError;
        return false;
    }
    if (result.audioPath.empty() && !result.pcm.empty()) {
        const std::filesystem::path path =
            std::filesystem::path(cacheDir) /
            (result.cacheKey + ".wav");
        std::string wavError;
        if (WavCodec::writeMono16(path.string(), result.pcm,
                                  result.sampleRate, &wavError))
            result.audioPath = path.string();
    }
    SpeechClip clip;
    clip.id = "speech_" + std::to_string(speechClipCount() + 1u);
    clip.participantIndex = static_cast<uint32_t>(participantIndex);
    clip.text = text;
    clip.voiceProfileId = voice.id;
    clip.language = voice.language;
    clip.provider = result.provider;
    clip.audioPath = result.audioPath;
    clip.startTime = std::max(0.0, startTime);
    clip.duration = result.durationSeconds;
    clip.expression = expression;
    clip.timing = result.timing;
    clip.cacheHit = result.cached;
    clip.synthesisLatencyMs = result.synthesisMs;
    if (project_.speechTracks.empty()) {
        SpeechTrack track;
        track.name = "Speech";
        project_.speechTracks.push_back(std::move(track));
    }
    project_.speechTracks[0].clips.push_back(clip);
    if (!clip.audioPath.empty()) {
        if (project_.audioTracks.empty()) {
            AudioTrack track;
            track.name = "Speech Audio";
            project_.audioTracks.push_back(std::move(track));
        }
        AudioClip audio;
        audio.name = std::filesystem::path(clip.audioPath).filename().string();
        audio.path = clip.audioPath;
        audio.startTime = clip.startTime;
        audio.duration = clip.duration;
        audio.trimEnd = clip.duration;
        audio.volume = 1.0f;
        if (AudioClipDecoder::ffmpegAvailable()) {
            double duration = clip.duration;
            std::vector<float> peaks;
            std::string waveError;
            if (AudioClipDecoder::extractWaveform(clip.audioPath, 256, peaks,
                                                  duration, &waveError)) {
                audio.waveformPeaks = std::move(peaks);
                if (audio.duration <= 0.0) audio.duration = duration;
                if (audio.trimEnd < 0.0 || audio.trimEnd > duration)
                    audio.trimEnd = duration;
            }
        }
        project_.audioTracks[0].clips.push_back(std::move(audio));
        project_.assetManifest().ensure("speech." + clip.id, "audio",
                                        clip.audioPath);
    }
    statusMessage_ = "Generated speech clip " + clip.id + " (" +
                     std::to_string(clip.duration) + " s)";
    return true;
}

bool AnimationStudioController::regenerateSpeechClip(
    size_t clipIndex, const std::string& text, VoiceExpression expression,
    double startTime, std::string* error) {
    size_t current = 0;
    SpeechClip* target = nullptr;
    SpeechTrack* targetTrack = nullptr;
    for (SpeechTrack& track : project_.speechTracks) {
        for (SpeechClip& clip : track.clips) {
            if (current == clipIndex) {
                target = &clip;
                targetTrack = &track;
                break;
            }
            ++current;
        }
        if (target) break;
    }
    if (!target || !targetTrack) {
        if (error) *error = "speech clip not found";
        return false;
    }
    const uint32_t participantIndex = target->participantIndex;
    const std::string oldAudio = target->audioPath;
    const double oldStart = target->startTime;
    targetTrack->clips.erase(
        targetTrack->clips.begin() + static_cast<std::ptrdiff_t>(current));
    for (AudioTrack& track : project_.audioTracks) {
        track.clips.erase(
            std::remove_if(track.clips.begin(), track.clips.end(),
                           [&](const AudioClip& clip) {
                               return clip.path == oldAudio &&
                                      std::abs(clip.startTime - oldStart) < 1.0e-6;
                           }),
            track.clips.end());
    }
    return generateSpeechClip(participantIndex, text, expression, startTime,
                              error);
}

bool AnimationStudioController::previewSpeechClip(size_t clipIndex,
                                                  std::string* error) {
    if (!app_) {
        if (error) *error = "application host unavailable";
        return false;
    }
    const SpeechClip* clip = speechClip(clipIndex);
    if (!clip) {
        if (error) *error = "speech clip not found";
        return false;
    }
    HumanCharacterStudioController& hc = app_->humanCharacterController_;
    if (!hc.speechConfigured() ||
        clip->participantIndex >= hc.speechParticipantCount()) {
        if (error) *error = "speech participant unavailable";
        return false;
    }
    hc.setSpeechEnabled(true);
    hc.setSpeechConversationEnabled(false);
    CharacterSpeechUtterance utterance;
    utterance.participantId = hc.speechRuntime().participantId(
        clip->participantIndex);
    utterance.text = clip->text;
    utterance.language = clip->language;
    utterance.voiceProfileId = clip->voiceProfileId;
    utterance.provider = clip->provider;
    utterance.audioPath = clip->audioPath;
    utterance.expression = clip->expression;
    utterance.timing = clip->timing;
    utterance.events = clip->events;
    utterance.startTime = 0.0;
    utterance.durationSeconds = clip->duration;
    utterance.prepared = true;
    utterance.cacheHit = clip->cacheHit;
    utterance.synthesisLatencyMs = clip->synthesisLatencyMs;
    const uint64_t id = hc.speechRuntime().submitPreparedUtterance(utterance);
    if (id == 0u) {
        if (error) *error = "failed to queue speech preview";
        return false;
    }
    statusMessage_ = "Previewing speech clip " + clip->id;
    return true;
}

void AnimationStudioController::stopSpeechPreview() {
    if (!app_) return;
    app_->humanCharacterController_.stopSpeechConversation();
}

bool AnimationStudioController::bakeSpeechClipToActiveSequence(
    size_t clipIndex, std::string* error) {
    const SpeechClip* clip = speechClip(clipIndex);
    if (!clip) {
        if (error) *error = "speech clip not found";
        return false;
    }
    if (project_.sequences.empty()) {
        if (error) *error = "no active sequence";
        return false;
    }
    AnimationSequence& sequence = project_.activeSequence();
    const double fps = std::max(1.0, project_.frameRate());
    const int frames = std::max(1, static_cast<int>(
        std::ceil(clip->duration * fps)));
    const std::string prefix = clip->participantIndex == 0u
        ? std::string("Character.Face.")
        : "Character.Social.Participant." +
          std::to_string(clip->participantIndex) + ".Face.";
    VisemeTimeline timeline;
    timeline.setEvents(clip->timing.visemes);
    auto ensure = [&](const std::string& id, const char* name) -> AnimationTrack& {
        AnimationTrack& track = sequence.ensureTrack(id, InterpolationMode::Linear);
        if (track.displayName.empty()) track.displayName = name;
        return track;
    };
    const FacialAction actions[] = {
        FacialAction::JawOpen, FacialAction::LipRound,
        FacialAction::LipProtrude, FacialAction::MouthWiden,
        FacialAction::LipCompress, FacialAction::UpperLipRaise,
        FacialAction::LowerLipDepress, FacialAction::CheekRaiseLeft,
        FacialAction::CheekRaiseRight, FacialAction::Speak};
    std::array<AnimationTrack*, 10> actionTracks{};
    for (size_t i = 0; i < actionTracks.size(); ++i) {
        const std::string id = prefix + "Action." +
            facialActionKey(actions[i]);
        actionTracks[i] = &ensure(id, facialActionDisplayName(actions[i]));
    }
    AnimationTrack& lipContact = ensure(prefix + "Speech.LipContact", "Speech Lip Contact");
    AnimationTrack& labiodental = ensure(prefix + "Speech.Labiodental", "Speech Labiodental");
    AnimationTrack& tongueHeight = ensure(prefix + "Speech.Tongue.Height", "Tongue Height");
    AnimationTrack& tongueTip = ensure(prefix + "Speech.Tongue.Tip", "Tongue Tip");
    AnimationTrack& tongueRetract = ensure(prefix + "Speech.Tongue.Retract", "Tongue Retract");
    AnimationTrack& tongueExtension = ensure(prefix + "Speech.Tongue.Extension", "Tongue Extension");
    AnimationTrack& teethVisible = ensure(prefix + "Speech.TeethVisible", "Teeth Visible");
    AnimationTrack& jaw = ensure(prefix + "Jaw.Open", "Jaw Open");
    for (int f = 0; f <= frames; ++f) {
        const double local = std::min(clip->duration,
            static_cast<double>(f) / fps);
        const double t = clip->startTime + local;
        const VisemeTarget target = timeline.sample(local);
        const float intensity = std::clamp(
            target.intensity * clip->visemeIntensity, 0.0f, 1.0f);
        const float values[10] = {
            target.jawOpen * intensity,
            target.lipRound * intensity,
            target.lipProtrude * intensity,
            target.lipSpread * intensity,
            target.lipCompress * intensity,
            target.upperLipRaise * intensity,
            target.lowerLipDepress * intensity,
            target.cheekRaise * intensity,
            target.cheekRaise * intensity,
            0.25f + 0.55f * intensity};
        for (size_t i = 0; i < actionTracks.size(); ++i)
            actionTracks[i]->addKeyframe(
                t, AnimationValue::fromFloat(std::clamp(values[i], 0.0f, 1.0f)),
                InterpolationMode::Linear);
        lipContact.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.lipContact * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        labiodental.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.labiodental * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        tongueHeight.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.tongueHeight * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        tongueTip.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.tongueTip * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        tongueRetract.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.tongueRetract * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        tongueExtension.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.tongueExtension * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        teethVisible.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.teethVisible * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
        jaw.addKeyframe(t, AnimationValue::fromFloat(
            std::clamp(target.jawOpen * intensity, 0.0f, 1.0f)),
            InterpolationMode::Linear);
    }
    if (clip->participantIndex == 0u) {
        AnimationTrack& enabled = sequence.ensureTrack(
            "Character.Speech.Enabled", InterpolationMode::Constant);
        enabled.displayName = "Speech Enabled";
        enabled.addKeyframe(0.0, AnimationValue::fromBool(false),
                            InterpolationMode::Constant);
        enabled.addKeyframe(sequence.durationSeconds,
                            AnimationValue::fromBool(false),
                            InterpolationMode::Constant);
    }
    statusMessage_ = "Baked speech clip " + clip->id + " into sequence";
    return true;
}

// ── Render settings / quality presets ───────────────────────────────────────

void AnimationStudioController::applyRenderSettingsOverrides(const RenderSettings& rs) {
    if (!app_) return;
    Settings& s = app_->settings;
    switch (rs.qualityPreset) {
        case RenderQualityPreset::Preview:
            s.raycastPixelSize = 4;
            s.sdfMaxSteps = 32;
            s.sdfSmokeSamples = 6;
            s.shadowMaxSteps = 32;
            s.vegetationRenderScale = 0.5f;
            break;
        case RenderQualityPreset::Standard:
            s.raycastPixelSize = 2;
            s.sdfMaxSteps = 64;
            s.sdfSmokeSamples = 8;
            s.shadowMaxSteps = 64;
            s.vegetationRenderScale = 1.0f;
            break;
        case RenderQualityPreset::HighQuality:
            s.raycastPixelSize = 1;
            s.sdfMaxSteps = 128;
            s.sdfSmokeSamples = 10;
            s.shadowMaxSteps = 128;
            s.vegetationRenderScale = 1.0f;
            break;
        case RenderQualityPreset::Ultra:
            s.raycastPixelSize = 1;
            s.sdfMaxSteps = 256;
            s.sdfSmokeSamples = 12;
            s.shadowMaxSteps = 192;
            s.vegetationRenderScale = 1.0f;
            break;
        case RenderQualityPreset::Custom:
            break;
    }
    if (rs.overrideRaycastPixelSize > 0) s.raycastPixelSize = std::clamp(rs.overrideRaycastPixelSize, 1, 8);
    if (rs.overrideSdfMaxSteps > 0) s.sdfMaxSteps = std::clamp(rs.overrideSdfMaxSteps, 16, 256);
    if (rs.overrideSdfSmokeSamples > 0) s.sdfSmokeSamples = std::clamp(rs.overrideSdfSmokeSamples, 4, 12);
    if (rs.overrideShadowMaxSteps > 0) s.shadowMaxSteps = std::clamp(rs.overrideShadowMaxSteps, 1, 256);
    if (rs.overrideVegetationRenderScalePercent > 0)
        s.vegetationRenderScale = std::clamp(rs.overrideVegetationRenderScalePercent / 100.0f, 0.25f, 1.0f);
    if (rs.overrideReflections >= 0) s.enableReflections = rs.overrideReflections != 0;
    if (rs.overrideRefractions >= 0) s.enableRefractions = rs.overrideRefractions != 0;
    if (rs.overrideShadows >= 0) s.enableShadows = rs.overrideShadows != 0;
    if (rs.overrideClouds >= 0) s.cloudsEnabled = rs.overrideClouds != 0;
    if (rs.overrideVegetation >= 0) {
        s.grassMode = rs.overrideVegetation != 0 ? Settings::GrassMode::Sdf
                                                 : Settings::GrassMode::None;
        s.vegetationEnabled = false;
    }
    if (rs.overrideRayMarching >= 0) s.rayMarchingEnabled = rs.overrideRayMarching != 0;
    // The wind-velocity isosurface is an interactive diagnostic overlay, not
    // part of an exported animation frame. Keep offline renders free of it
    // even when the caller selected the Maximum preset (which turns every
    // interactive ray-march technique on).
    s.windRaymarchEnabled = false;
    if (app_->sceneRenderer) {
        CloudSettings& clouds = app_->sceneRenderer->getCloudSettings();
        if (rs.overrideCloudRaymarchSteps > 0)
            clouds.raymarchSteps = std::clamp(rs.overrideCloudRaymarchSteps, 4, 32);
        else if (rs.qualityPreset == RenderQualityPreset::Preview) clouds.raymarchSteps = 6;
        else if (rs.qualityPreset == RenderQualityPreset::Ultra) clouds.raymarchSteps = 16;
        if (rs.overrideCloudLightSteps > 0)
            clouds.lightSteps = std::clamp(rs.overrideCloudLightSteps, 2, 8);
        else if (rs.qualityPreset == RenderQualityPreset::Preview) clouds.lightSteps = 2;
        else if (rs.qualityPreset == RenderQualityPreset::Ultra) clouds.lightSteps = 5;
        app_->sceneRenderer->setVegetationRenderScale(s.vegetationRenderScale);
    }
    s.debugMode = std::clamp(rs.debugPass, 0, 300);
}

// ── Offline render pipeline ─────────────────────────────────────────────────

bool AnimationStudioController::ffmpegAvailable() const {
    return Mp4Encoder::ffmpegAvailable();
}

bool AnimationStudioController::animationCameraPose(glm::vec3& position,
                                                    glm::quat& orientation) const {
    if (!app_) return false;
    position = app_->camera.getPosition();
    orientation = app_->camera.getOrientation();
    return true;
}

bool AnimationStudioController::animationCameraViewProjection(glm::mat4& viewProjection) const {
    if (!app_) return false;
    viewProjection = app_->camera.getViewProjectionMatrix();
    return true;
}

AnimationStudioController::RenderPlan
AnimationStudioController::buildRenderPlan(const RenderSettings& settings,
                                           int sequenceIndex) const {
    RenderPlan plan;
    plan.settings = settings;
    plan.outputDirectory = settings.outputDirectory.empty() ? "animation_output" : settings.outputDirectory;
    plan.manifestPath = settings.manifestPath.empty()
        ? resolvePath(plan.outputDirectory, "manifest.json")
        : resolvePath(plan.outputDirectory, settings.manifestPath);
    plan.videoPath = settings.videoPath.empty()
        ? resolvePath(plan.outputDirectory, "animation.mp4")
        : resolvePath(plan.outputDirectory, settings.videoPath);
    // The encoder receives the resolved absolute/relative-to-CWD video path.
    plan.settings.videoPath = plan.videoPath;
    plan.settings.manifestPath = plan.manifestPath;
    const bool localSequence = sequenceIndex >= 0 &&
        sequenceIndex < static_cast<int>(project_.sequences.size());
    plan.sequenceIndex = localSequence ? sequenceIndex : -1;
    double dur = 0.0;
    if (localSequence) {
        const AnimationSequence& seq = project_.sequences[static_cast<size_t>(sequenceIndex)];
        dur = seq.durationSeconds;
    } else {
        dur = project_.combinedDuration() > 0.0
            ? project_.combinedDuration() : project_.durationSeconds;
    }
    const int64_t num = project_.frameRateNumerator;
    const int64_t den = project_.frameRateDenominator;
    const double fps = project_.frameRate();
    const int totalAll = std::max(0, static_cast<int>(std::ceil(dur * fps - 1e-9)));
    int start = settings.frameStart >= 0 ? std::min(settings.frameStart, std::max(0, totalAll - 1)) : 0;
    int end = settings.frameEnd >= 0 ? std::min(settings.frameEnd, std::max(0, totalAll - 1)) : std::max(0, totalAll - 1);
    if (totalAll == 0) { start = 0; end = -1; }
    if (end < start) { end = start; }
    plan.startFrame = start;
    plan.endFrame = end;
    plan.totalFrames = totalAll > 0 ? (end - start + 1) : 0;
    plan.frameDurationSeconds = static_cast<double>(den) / static_cast<double>(std::max<int64_t>(1, num));
    plan.effectiveSamples = settings.motionBlur
        ? std::clamp(settings.temporalSamples, 1, 16) : 1;
    const double shutterAngle = std::clamp(settings.shutterAngleDeg, 0.0f, 360.0f);
    plan.shutterSeconds = (shutterAngle / 360.0) * plan.frameDurationSeconds;
    return plan;
}

uint64_t AnimationStudioController::computeRenderSettingsHash(const RenderSettings& s) const {
    uint64_t h = 1469598103934665603ull;
    h = hashMix(h, static_cast<uint64_t>(s.outputMode));
    h = hashMix(h, static_cast<uint64_t>(s.imageFormat));
    h = hashMix(h, static_cast<uint64_t>(s.videoCodec));
    h = hashMix(h, s.streamingEncode ? 1u : 0u);
    h = hashMix(h, static_cast<uint64_t>(s.qualityPreset));
    h = hashMix(h, static_cast<uint64_t>(std::max(1, s.temporalSamples)));
    h = hashMix(h, s.motionBlur ? 1u : 0u);
    h = hashDouble(h, s.shutterAngleDeg);
    h = hashMix(h, static_cast<uint64_t>(s.crf));
    h = hashMix(h, static_cast<uint64_t>(s.bitrateKbps));
    h = hashString(h, s.preset);
    h = hashMix(h, s.audioEnabled ? 1u : 0u);
    h = hashMix(h, static_cast<uint64_t>(s.audioBitrateKbps));
    h = hashMix(h, static_cast<uint64_t>(s.debugPass));
    h = hashMix(h, static_cast<uint64_t>(s.overrideRaycastPixelSize));
    h = hashMix(h, static_cast<uint64_t>(s.overrideSdfMaxSteps));
    h = hashMix(h, static_cast<uint64_t>(s.overrideSdfSmokeSamples));
    h = hashMix(h, static_cast<uint64_t>(s.overrideShadowMaxSteps));
    h = hashMix(h, static_cast<uint64_t>(s.overrideVegetationRenderScalePercent));
    h = hashMix(h, static_cast<uint64_t>(s.overrideCloudRaymarchSteps));
    h = hashMix(h, static_cast<uint64_t>(s.overrideCloudLightSteps));
    h = hashMix(h, static_cast<uint64_t>(s.overrideReflections));
    h = hashMix(h, static_cast<uint64_t>(s.overrideRefractions));
    h = hashMix(h, static_cast<uint64_t>(s.overrideShadows));
    h = hashMix(h, static_cast<uint64_t>(s.overrideClouds));
    h = hashMix(h, static_cast<uint64_t>(s.overrideVegetation));
    h = hashMix(h, static_cast<uint64_t>(s.overrideRayMarching));
    return h;
}

OfflineEncoder::Config AnimationStudioController::buildEncoderConfig(const RenderPlan& plan) const {
    OfflineEncoder::Config c;
    c.settings = plan.settings;
    c.settings.width = plan.settings.width;
    c.settings.height = plan.settings.height;
    c.projectName = project_.name;
    c.sequenceIndex = plan.sequenceIndex;
    if (plan.sequenceIndex >= 0 &&
        plan.sequenceIndex < static_cast<int>(project_.sequences.size())) {
        c.sequenceName = project_.sequences[static_cast<size_t>(plan.sequenceIndex)].name;
    } else {
        c.sequenceName = project_.activeSequence().name;
    }
    c.sceneIdentity = project_.sceneTitle + "|" + project_.scenePath;
    c.projectHash = project_.contentHash();
    c.settingsHash = computeRenderSettingsHash(plan.settings);
    c.sceneVersion = project_.sceneContentVersion;
    c.frameRateNumerator = project_.frameRateNumerator;
    c.frameRateDenominator = project_.frameRateDenominator;
    c.startFrame = plan.startFrame;
    c.endFrame = plan.endFrame;
    c.expectedFrames = plan.totalFrames;
    c.sequenceDirectory = plan.outputDirectory;
    c.manifestPath = plan.manifestPath;
    c.colorSpaceDescription = plan.settings.imageFormat == ImageFormat::Exr
        ? "linearized sRGB (8-bit display values in half-float EXR)"
        : "sRGB (Rec.709 primaries, sRGB transfer)";
    c.audioTracks = project_.audioTracks;
    if (plan.sequenceIndex >= 0 &&
        plan.sequenceIndex < static_cast<int>(project_.sequences.size())) {
        c.overlayLayers = project_.sequences[static_cast<size_t>(plan.sequenceIndex)].overlayLayers;
    } else if (!project_.sequences.empty()) {
        c.overlayLayers = project_.activeSequence().overlayLayers;
    }
    c.timelineStartSeconds = static_cast<double>(plan.startFrame) * plan.frameDurationSeconds;
    if (plan.sequenceIndex >= 0 &&
        plan.sequenceIndex < static_cast<int>(project_.sequences.size())) {
        // Standalone sequence renders evaluate a local 0-based visual/effect
        // timeline, but keep the sequence's slice of the project soundtrack
        // aligned by offsetting the encoder's audio timeline.
        c.timelineStartSeconds += project_.sequenceStartTime(plan.sequenceIndex);
    }
    return c;
}

RenderManifest AnimationStudioController::buildRenderManifestIdentity(const RenderPlan& plan) const {
    return OfflineEncoder::buildIdentity(buildEncoderConfig(plan));
}

RenderSettings AnimationStudioController::activeRenderSettings() const {
    RenderSettings settings = project_.activeSequence().renderSettings;
    if (project_.renderSettings.width != 0 && settings.width == 0) settings.width = project_.renderSettings.width;
    if (project_.renderSettings.height != 0 && settings.height == 0) settings.height = project_.renderSettings.height;
    if (settings.width == 0) settings.width = 1280;
    if (settings.height == 0) settings.height = 720;
    return settings;
}

RenderSettings AnimationStudioController::sequenceMp4Settings(int sequenceIndex,
                                                               bool forceMp4) const {
    RenderSettings settings;
    if (sequenceIndex >= 0 && sequenceIndex < static_cast<int>(project_.sequences.size())) {
        settings = project_.sequences[static_cast<size_t>(sequenceIndex)].renderSettings;
    } else if (!project_.sequences.empty()) {
        settings = project_.activeSequence().renderSettings;
    } else {
        settings = project_.renderSettings;
    }
    if (project_.renderSettings.width != 0 && settings.width == 0)
        settings.width = project_.renderSettings.width;
    if (project_.renderSettings.height != 0 && settings.height == 0)
        settings.height = project_.renderSettings.height;
    if (settings.width == 0) settings.width = 1280;
    if (settings.height == 0) settings.height = 720;
    if (forceMp4) settings.outputMode = OutputMode::Mp4;

    const AnimationSequence& seq = sequenceIndex >= 0 &&
            sequenceIndex < static_cast<int>(project_.sequences.size())
        ? project_.sequences[static_cast<size_t>(sequenceIndex)]
        : project_.activeSequence();
    std::string slug = sanitizedSlug(seq.name, std::max(0, sequenceIndex));
    int duplicateOrdinal = 1;
    for (int i = 0; i < sequenceIndex && i < static_cast<int>(project_.sequences.size()); ++i) {
        if (sanitizedSlug(project_.sequences[static_cast<size_t>(i)].name, i) == slug)
            ++duplicateOrdinal;
    }
    if (duplicateOrdinal > 1)
        slug += "_" + std::to_string(duplicateOrdinal);

    // Every sequence owns a distinct directory/file pair even when sequences
    // were duplicated with default settings: image-sequence frames, manifest
    // and MP4 output can therefore never overwrite another sequence's export.
    const std::string baseDir = settings.outputDirectory.empty()
        ? "animation_output" : settings.outputDirectory;
    settings.outputDirectory = (std::filesystem::path(baseDir) / slug).generic_string();
    if (settings.videoPath.empty() || settings.videoPath == "animation.mp4")
        settings.videoPath = slug + ".mp4";
    if (settings.manifestPath.empty())
        settings.manifestPath = "manifest.json";
    return settings;
}

bool AnimationStudioController::startRender() {
    if (!app_) return false;
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        statusMessage_ = "A render or MP4 encode is already active";
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    syncProjectSceneIdentity();
    return startRenderPlan(-1, activeRenderSettings());
}

void AnimationStudioController::invalidateResumeCache() const {
    resumeCacheKey_.clear();
    resumeCacheValid_ = false;
    resumeCacheInfo_ = AnimationExportResumeInfo{};
}

bool AnimationStudioController::selectResumeTarget(int& sequenceIndex,
                                                   RenderSettings& settings,
                                                   RenderPlan& plan,
                                                   RenderManifest& identity,
                                                   ExportRecovery::Report* reportOut) const {
    // Prefer the combined/startRender export, then the active sequence's
    // standalone MP4 export (its own slug directory), so an interrupted
    // per-sequence render is detected by the same UI panel.
    {
        RenderSettings candidate = activeRenderSettings();
        RenderPlan candidatePlan = buildRenderPlan(candidate, -1);
        if (!(candidatePlan.settings.outputMode == OutputMode::Mp4 &&
              candidatePlan.settings.streamingEncode)) {
            const RenderManifest candidateIdentity = buildRenderManifestIdentity(candidatePlan);
            ExportRecovery::Report report = ExportRecovery::analyze(
                candidatePlan.manifestPath, candidatePlan.outputDirectory,
                candidateIdentity, true);
            if (report.manifestExists) {
                sequenceIndex = -1;
                settings = candidate;
                plan = candidatePlan;
                identity = candidateIdentity;
                if (reportOut) *reportOut = std::move(report);
                return true;
            }
        }
    }
    const int activeIndex = project_.activeSequenceIndex;
    if (activeIndex >= 0 && activeIndex < static_cast<int>(project_.sequences.size())) {
        RenderSettings candidate = sequenceMp4Settings(activeIndex, true);
        RenderPlan candidatePlan = buildRenderPlan(candidate, activeIndex);
        const RenderManifest candidateIdentity = buildRenderManifestIdentity(candidatePlan);
        ExportRecovery::Report report = ExportRecovery::analyze(
            candidatePlan.manifestPath, candidatePlan.outputDirectory,
            candidateIdentity, true);
        if (report.manifestExists) {
            sequenceIndex = activeIndex;
            settings = candidate;
            plan = candidatePlan;
            identity = candidateIdentity;
            if (reportOut) *reportOut = std::move(report);
            return true;
        }
    }
    return false;
}

AnimationExportResumeInfo AnimationStudioController::exportResumeInfo() {
    if (renderState_ != RenderState::Idle || offlineSessionActive_ ||
        encodeThreadRunning_.load()) {
        return AnimationExportResumeInfo{};
    }
    syncProjectSceneIdentity();
    std::error_code ec;
    auto statKey = [&](const std::string& path) -> std::string {
        ec.clear();
        if (!std::filesystem::exists(path, ec)) return "0:0";
        const auto size = std::filesystem::file_size(path, ec);
        ec.clear();
        const auto mtime = std::filesystem::last_write_time(path, ec);
        const auto ticks = ec ? decltype(mtime.time_since_epoch().count())(0)
                              : mtime.time_since_epoch().count();
        return std::to_string(static_cast<long long>(size)) + ":" +
               std::to_string(static_cast<long long>(ticks));
    };
    // Build a cheap cache key over both candidate export configurations and
    // their manifest file stats before scanning/validating any frame file.
    const RenderPlan defaultPlan = buildRenderPlan(activeRenderSettings(), -1);
    const RenderManifest defaultIdentity = buildRenderManifestIdentity(defaultPlan);
    std::string cacheKey =
        std::to_string(defaultIdentity.projectHash) + "|" +
        std::to_string(defaultIdentity.settingsHash) + "|" +
        std::to_string(defaultIdentity.sceneVersion) + "|" +
        defaultIdentity.projectName + "|" + defaultIdentity.sequenceName + "|" +
        std::to_string(defaultIdentity.sequenceIndex) + "|" +
        defaultIdentity.outputMode + "|" + defaultIdentity.videoPath + "|" +
        defaultPlan.manifestPath + "|" + statKey(defaultPlan.manifestPath) + "|" +
        statKey(defaultPlan.manifestPath + ".tmp");
    const int activeIndex = project_.activeSequenceIndex;
    if (activeIndex >= 0 && activeIndex < static_cast<int>(project_.sequences.size())) {
        const RenderPlan seqPlan = buildRenderPlan(sequenceMp4Settings(activeIndex, true), activeIndex);
        const RenderManifest seqIdentity = buildRenderManifestIdentity(seqPlan);
        cacheKey += "||" + std::to_string(seqIdentity.projectHash) + "|" +
            std::to_string(seqIdentity.settingsHash) + "|" +
            seqIdentity.sequenceName + "|" + seqPlan.manifestPath + "|" +
            statKey(seqPlan.manifestPath) + "|" +
            statKey(seqPlan.manifestPath + ".tmp");
    }
    if (resumeCacheValid_ && resumeCacheKey_ == cacheKey)
        return resumeCacheInfo_;

    int selectedSequence = -1;
    RenderSettings selectedSettings;
    RenderPlan plan;
    RenderManifest identity;
    ExportRecovery::Report report;
    const bool selected = selectResumeTarget(selectedSequence, selectedSettings,
                                             plan, identity, &report);
    if (!selected) {
        plan = defaultPlan;
        identity = defaultIdentity;
        report = ExportRecovery::Report{};
        report.totalFrames = plan.totalFrames;
    }
    AnimationExportResumeInfo info;
    info.outputDirectory = plan.outputDirectory;
    info.manifestPath = plan.manifestPath;
    info.videoPath = plan.videoPath;
    info.animationName = project_.name;
    info.sequenceName = identity.sequenceName;
    info.sequenceIndex = plan.sequenceIndex;
    info.startFrame = plan.startFrame;
    info.endFrame = plan.endFrame;
    info.totalFrames = plan.totalFrames;
    info.width = plan.settings.width;
    info.height = plan.settings.height;
    info.frameRateNumerator = project_.frameRateNumerator;
    info.frameRateDenominator = project_.frameRateDenominator;
    info.outputFormat = imageFormatName(plan.settings.imageFormat);
    info.outputMode = outputModeName(plan.settings.outputMode);
    info.qualityPreset = renderQualityPresetName(plan.settings.qualityPreset);
    info.temporalSamples = plan.effectiveSamples;
    info.motionBlur = plan.settings.motionBlur;
    info.shutterAngleDeg = plan.settings.shutterAngleDeg;
    info.manifestPath = plan.manifestPath;
    info.outputDirectory = plan.outputDirectory;
    info.videoPath = !report.manifest.videoPath.empty() &&
                             report.manifestValid
                         ? report.manifest.videoPath : plan.videoPath;
    info.manifestCorrupt = report.manifestExists && !report.manifestValid;
    if (report.manifestValid || report.manifestExists) {
        if (!report.manifest.projectName.empty())
            info.animationName = report.manifest.projectName;
        if (!report.manifest.sequenceName.empty())
            info.sequenceName = report.manifest.sequenceName;
        if (report.manifest.width != 0) info.width = report.manifest.width;
        if (report.manifest.height != 0) info.height = report.manifest.height;
        if (!report.manifest.outputFormat.empty()) info.outputFormat = report.manifest.outputFormat;
        if (!report.manifest.outputMode.empty()) info.outputMode = report.manifest.outputMode;
        if (!report.manifest.qualityPreset.empty()) info.qualityPreset = report.manifest.qualityPreset;
        if (report.manifest.frameRateNumerator > 0) {
            info.frameRateNumerator = report.manifest.frameRateNumerator;
            info.frameRateDenominator = report.manifest.frameRateDenominator;
        }
        if (report.manifest.temporalSamples > 0) info.temporalSamples = report.manifest.temporalSamples;
        info.motionBlur = report.manifest.motionBlur;
        info.shutterAngleDeg = report.manifest.shutterAngleDeg;
        if (report.manifest.endFrame >= report.manifest.startFrame) {
            info.startFrame = report.manifest.startFrame;
            info.endFrame = report.manifest.endFrame;
            info.totalFrames = report.manifest.endFrame - report.manifest.startFrame + 1;
        }
        info.mp4EncodingComplete = report.manifest.mp4EncodingComplete;
    }
    auto storeCache = [&]() {
        resumeCacheKey_ = cacheKey;
        resumeCacheValid_ = true;
        resumeCacheInfo_ = info;
    };
    if (!report.manifestExists) {
        storeCache();
        return info;
    }
    info.detected = true;
    info.identityMismatch = report.manifestValid && !report.identityMatches;
    info.mismatchReason = report.mismatchReason;
    if (!report.manifestValid) {
        info.statusText = "Export manifest is unreadable: " + report.loadError;
        storeCache();
        return info;
    }
    if (info.identityMismatch) {
        info.completedFrames = report.completedFrames;
        info.remainingFrames = report.remainingFrames;
        info.firstMissingFrame = report.firstMissingFrame;
        info.missingFrameCount = static_cast<int>(report.missingFrames.size());
        info.statusText = "Previous export does not match current animation/render settings: " +
            report.mismatchReason;
        storeCache();
        return info;
    }
    info.totalFrames = report.totalFrames > 0 ? report.totalFrames : plan.totalFrames;
    info.completedFrames = report.completedFrames;
    info.remainingFrames = report.remainingFrames;
    info.firstMissingFrame = report.firstMissingFrame;
    info.missingFrameCount = static_cast<int>(report.missingFrames.size());
    info.invalidFrameCount = static_cast<int>(report.invalidFrames.size());
    info.mp4EncodingComplete = report.mp4EncodingComplete;
    info.complete = report.complete;
    info.recoverable = report.recoverable;
    switch (report.stage) {
        case ExportRecovery::Stage::RenderFrames:
            info.stage = AnimationExportStage::RenderFrames;
            info.statusText = "Interrupted render is recoverable (" +
                std::to_string(info.completedFrames) + "/" +
                std::to_string(info.totalFrames) + " frames valid" +
                (info.invalidFrameCount > 0
                     ? ", " + std::to_string(info.invalidFrameCount) + " invalid"
                     : std::string()) + ")";
            break;
        case ExportRecovery::Stage::EncodeMp4:
            info.stage = AnimationExportStage::EncodeMp4;
            info.statusText = "Image sequence complete; MP4 encoding can resume without re-rendering";
            break;
        case ExportRecovery::Stage::None:
            info.stage = AnimationExportStage::None;
            info.statusText = report.complete ? "Previous export is complete" : "No work remaining";
            break;
    }
    storeCache();
    return info;
}

bool AnimationStudioController::startResumeExport(std::string* error) {
    auto fail = [&](const std::string& message) {
        renderError_ = message;
        statusMessage_ = message;
        if (error) *error = message;
        return false;
    };
    if (!app_) return fail("Application is not initialized");
    if (renderState_ != RenderState::Idle || offlineSessionActive_ || encodeThreadRunning_.load())
        return fail("A render or MP4 encode is already active");
    const AnimationExportResumeInfo info = exportResumeInfo();
    if (!info.detected) return fail("No interrupted export was found");
    if (info.manifestCorrupt) return fail(info.statusText);
    if (info.identityMismatch)
        return fail("Previous export cannot be resumed: " + info.mismatchReason +
                    ". Choose Restart Export to render a fresh export.");
    if (info.complete) {
        statusMessage_ = "Export is already complete";
        return true;
    }
    if (!info.recoverable) return fail("No resumable export progress was found");
    syncProjectSceneIdentity();
    int sequenceIndex = -1;
    RenderSettings settings;
    RenderPlan plan;
    RenderManifest identity;
    if (!selectResumeTarget(sequenceIndex, settings, plan, identity)) {
        sequenceIndex = -1;
        settings = activeRenderSettings();
    }
    settings.resume = true;
    settings.overwriteExisting = false;
    if (!startRenderPlan(sequenceIndex, settings)) {
        if (error) *error = renderError_;
        return false;
    }
    return true;
}

bool AnimationStudioController::startRestartExport(std::string* error) {
    auto fail = [&](const std::string& message) {
        renderError_ = message;
        statusMessage_ = message;
        if (error) *error = message;
        return false;
    };
    if (!app_) return fail("Application is not initialized");
    if (renderState_ != RenderState::Idle || offlineSessionActive_ || encodeThreadRunning_.load())
        return fail("A render or MP4 encode is already active");
    syncProjectSceneIdentity();
    int sequenceIndex = -1;
    RenderSettings settings;
    RenderPlan plan;
    RenderManifest identity;
    if (!selectResumeTarget(sequenceIndex, settings, plan, identity)) {
        sequenceIndex = -1;
        settings = activeRenderSettings();
        plan = buildRenderPlan(settings, -1);
    }
    RenderManifest stored;
    std::string loadError;
    const bool hasManifest = stored.loadFromFile(plan.manifestPath, &loadError);
    std::string discardError;
    const int removed = ExportRecovery::discardProgress(
        plan.manifestPath, plan.outputDirectory, plan.videoPath,
        hasManifest ? &stored : nullptr, &discardError);
    if (!discardError.empty() && error) *error = discardError;
    std::cout << "[AnimationStudio] restarting export from beginning: removed="
              << removed << " output=" << plan.outputDirectory << std::endl;
    settings.resume = false;
    settings.overwriteExisting = true;
    invalidateResumeCache();
    if (!startRenderPlan(sequenceIndex, settings)) {
        if (error) *error = renderError_;
        return false;
    }
    return true;
}

bool AnimationStudioController::startRenderSequence(int sequenceIndex, bool forceMp4) {
    if (!app_) return false;
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        statusMessage_ = "A render or MP4 encode is already active";
        return false;
    }
    if (sequenceIndex < 0 || sequenceIndex >= static_cast<int>(project_.sequences.size())) {
        renderError_ = "Sequence index out of range";
        statusMessage_ = renderError_;
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    syncProjectSceneIdentity();
    const RenderSettings settings = sequenceMp4Settings(sequenceIndex, forceMp4);
    return startRenderPlan(sequenceIndex, settings);
}

bool AnimationStudioController::startRenderAllSequences(bool forceMp4) {
    if (!app_) return false;
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        statusMessage_ = "A render or MP4 encode is already active";
        return false;
    }
    if (project_.sequences.empty()) {
        renderError_ = "Project has no sequences to render";
        statusMessage_ = renderError_;
        return false;
    }
    std::string validationError;
    std::vector<std::string> warnings;
    if (!validateProject(&validationError, &warnings)) {
        renderError_ = "project validation failed: " + validationError;
        statusMessage_ = renderError_;
        return false;
    }
    for (const std::string& warning : warnings)
        std::cout << "[AnimationStudio] validation warning: " << warning << std::endl;
    batchSequenceQueue_.clear();
    for (int i = 0; i < static_cast<int>(project_.sequences.size()); ++i)
        batchSequenceQueue_.push_back(i);
    batchForceMp4_ = forceMp4;
    batchRenderActive_ = true;
    renderError_.clear();
    continueBatchRenderIfIdle();
    if (!batchRenderActive_)
        return false;
    return renderActive() || mp4Encoding() || offlineSessionActive_;
}

void AnimationStudioController::continueBatchRenderIfIdle() {
    for (;;) {
        if (!batchRenderActive_ || !app_) return;
        if (renderState_ != RenderState::Idle || offlineSessionActive_) return;
        if (batchSequenceQueue_.empty()) {
            batchRenderActive_ = false;
            statusMessage_ = "All sequence renders complete";
            return;
        }
        const int sequenceIndex = batchSequenceQueue_.front();
        batchSequenceQueue_.erase(batchSequenceQueue_.begin());
        if (!startRenderSequence(sequenceIndex, batchForceMp4_)) {
            batchRenderActive_ = false;
            batchSequenceQueue_.clear();
            return;
        }
        // A sequence whose manifest already records complete valid frames and
        // a finished MP4 (or a complete image sequence) returns immediately in
        // Idle; skip it and continue with the next queued sequence.
        if (renderState_ == RenderState::Idle && !offlineSessionActive_ &&
            !mp4Encoding() && encodeThreadRunning_.load() == false) {
            continue;
        }
        return;
    }
}

bool AnimationStudioController::startRenderPlan(int sequenceIndex, RenderSettings settings) {
    if (!app_) return false;
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        statusMessage_ = "A render or MP4 encode is already active";
        return false;
    }
    if (!app_->sceneRenderer || !app_->world) {
        renderError_ = "Scene is not ready for offline rendering";
        statusMessage_ = renderError_;
        return false;
    }
    if (previewEnabled_) setPreviewEnabled(false);
    syncProjectSceneIdentity();
    {
        std::string validationError;
        std::vector<std::string> warnings;
        if (!validateProject(&validationError, &warnings)) {
            renderError_ = "project validation failed: " + validationError;
            statusMessage_ = renderError_;
            return false;
        }
        for (const std::string& warning : warnings)
            std::cout << "[AnimationStudio] validation warning: " << warning << std::endl;
    }

    RenderPlan plan = buildRenderPlan(settings, sequenceIndex);
    if (plan.totalFrames <= 0) {
        renderError_ = "Animation duration/frame rate produces zero frames";
        statusMessage_ = renderError_;
        return false;
    }
    if (plan.settings.outputMode == OutputMode::Mp4) {
        if (!Mp4Encoder::ffmpegAvailable()) {
            renderError_ = "FFmpeg is unavailable in this build; MP4 encoding is unavailable. Image sequence export is still available.";
            statusMessage_ = renderError_;
            return false;
        }
        if ((plan.settings.width & 1u) != 0 || (plan.settings.height & 1u) != 0) {
            renderError_ = "MP4 output resolution must be even (H.264/H.265 yuv420p)";
            statusMessage_ = renderError_;
            return false;
        }
        if (!Mp4Encoder::codecAvailable(plan.settings.videoCodec)) {
            renderError_ = "FFmpeg encoder for the selected codec is unavailable";
            statusMessage_ = renderError_;
            return false;
        }
    }

    syncProjectSceneIdentity();
    const RenderManifest identity = buildRenderManifestIdentity(plan);
    const bool resumableManifest = plan.settings.outputMode != OutputMode::Mp4 ||
                                    !plan.settings.streamingEncode;
    ExportRecovery::Report recovery;
    bool useResumeManifest = false;
    if (resumableManifest) {
        recovery = ExportRecovery::analyze(plan.manifestPath, plan.outputDirectory,
                                           identity, true);
        if (recovery.manifestExists && !recovery.manifestValid &&
            plan.settings.resume && !plan.settings.overwriteExisting) {
            renderError_ = "Previous export manifest is unreadable (" +
                recovery.loadError + "). Choose Restart Export to render a fresh export.";
            statusMessage_ = renderError_;
            return false;
        }
        if (recovery.manifestExists && recovery.manifestValid &&
            !recovery.identityMatches && plan.settings.resume &&
            !plan.settings.overwriteExisting) {
            renderError_ = "Previous export does not match the current animation/render settings (" +
                recovery.mismatchReason +
                "). Completed frames cannot be reused; choose Restart Export to render a fresh export.";
            statusMessage_ = renderError_;
            return false;
        }
        if (recovery.manifestExists && recovery.manifestValid &&
            recovery.identityMatches && plan.settings.resume &&
            !plan.settings.overwriteExisting) {
            useResumeManifest = true;
            lastOutputDirectory_ = plan.outputDirectory;
            lastManifestPath_ = plan.manifestPath;
            lastVideoPath_ = plan.videoPath;
            lastEncodedFrames_ = 0;
            lastManifestCompleted_ = static_cast<uint64_t>(recovery.completedFrames);
            lastQueueCapacity_ = 0;
            lastConversionSeconds_ = 0.0;
            failedOutputFrames_ = 0;
            renderError_.clear();
            activePlan_ = plan;
            if (recovery.complete) {
                // All frames valid (and MP4 finalized when requested): reuse
                // the existing export without starting a GPU session or
                // re-encoding the video.
                skippedOutputFrames_ = static_cast<uint64_t>(plan.totalFrames);
                completedOutputFrames_ = static_cast<uint64_t>(plan.totalFrames);
                renderCancelRequested_ = false;
                renderState_ = RenderState::Idle;
                statusMessage_ = "Export already complete (valid completed frames reused)";
                std::cout << "[AnimationStudio] export already complete: completed="
                          << recovery.completedFrames << "/" << plan.totalFrames
                          << " output=" << plan.outputDirectory << std::endl;
                return true;
            }
            if (recovery.stage == ExportRecovery::Stage::EncodeMp4 &&
                plan.settings.outputMode == OutputMode::Mp4 &&
                !plan.settings.streamingEncode) {
                // Persist the sanitized/recovered manifest (e.g. when a valid
                // .tmp manifest was recovered) before stage 2 updates its
                // mp4EncodingComplete flag.
                std::string saveError;
                if (!recovery.manifest.saveToFile(plan.manifestPath, &saveError)) {
                    renderError_ = "cannot save recovered manifest: " + saveError;
                    statusMessage_ = "Render failed: " + renderError_;
                    return false;
                }
                std::string listError;
                const std::vector<std::string> files = collectSequenceFiles(
                    recovery.manifest, plan.startFrame, plan.endFrame, &listError);
                if (files.empty()) {
                    renderError_ = listError.empty()
                        ? "completed image sequence is incomplete" : listError;
                    statusMessage_ = "Render failed: " + renderError_;
                    return false;
                }
                renderCancelRequested_ = false;
                submittedOutputFrames_ = 0;
                skippedOutputFrames_ = static_cast<uint64_t>(plan.totalFrames);
                completedOutputFrames_ = static_cast<uint64_t>(plan.totalFrames);
                nextExportOrdinal_ = 0;
                nextSampleIndex_ = 0;
                baseSimOrdinal_ = -1;
                resetCrossfadeState();
                renderStartTime_ = std::chrono::steady_clock::now();
                double timelineStart = static_cast<double>(plan.startFrame) * plan.frameDurationSeconds;
                if (plan.sequenceIndex >= 0 &&
                    plan.sequenceIndex < static_cast<int>(project_.sequences.size()))
                    timelineStart += project_.sequenceStartTime(plan.sequenceIndex);
                std::cout << "[AnimationStudio] reusing completed image sequence: frames="
                          << plan.totalFrames << " output=" << plan.outputDirectory
                          << " (MP4 re-encode only, no frames rendered)" << std::endl;
                launchStage2Encode(plan.settings, files, timelineStart);
                return true;
            }
            std::cout << "[AnimationStudio] resuming export: valid="
                      << recovery.completedFrames << "/" << plan.totalFrames
                      << " remaining=" << recovery.remainingFrames
                      << " firstMissing=" << recovery.firstMissingFrame
                      << " invalid=" << recovery.invalidFrames.size() << std::endl;
        }
    }
    // Interactive rendering may still have a frame in flight when a batch
    // advances directly from MP4 encoding to the next sequence. Drain it
    // before building droplet/physics descriptors or rebuilding runtime state.
    app_->deviceWaitIdle();
    renderError_.clear();
    renderCancelRequested_ = false;
    testEscapeHeld_ = false;
    failedOutputFrames_ = 0;
    submittedOutputFrames_ = 0;
    skippedOutputFrames_ = 0;
    completedOutputFrames_ = 0;
    nextExportOrdinal_ = 0;
    nextSampleIndex_ = 0;
    baseSimOrdinal_ = -1;
    resetCrossfadeState();
    activePlan_ = plan;
    lastEncodedFrames_ = 0;
    lastManifestCompleted_ = useResumeManifest
        ? static_cast<uint64_t>(recovery.completedFrames) : 0;
    lastQueueCapacity_ = 0;
    lastConversionSeconds_ = 0.0;
    lastOutputDirectory_ = plan.outputDirectory;
    lastManifestPath_ = plan.manifestPath;
    lastVideoPath_ = plan.videoPath;
    if (resumableManifest && !useResumeManifest) {
        ExportRecovery::removeStaleTempFiles(plan.outputDirectory, plan.manifestPath,
                                             plan.videoPath);
    }
    statusMessage_ = useResumeManifest
        ? "Resuming offline render (" + std::to_string(recovery.completedFrames) + "/" +
          std::to_string(plan.totalFrames) + " frames reused)..."
        : "Starting offline render...";

    renderSnapshot_ = std::make_unique<AnimationEngineSnapshot>();
    renderSnapshot_->capture(*app_);
    configureRuntimeFromProject();
    {
        std::string runtimeError;
        if (!commandRuntime_.reset(&runtimeError)) {
            failRender("scene reconstruction failed: " + runtimeError);
            return false;
        }
        runtimeWasReset_ = true;
    }
    if (app_->activeWeather_) app_->activeWeather_->applyImmediately();
    // Apply the first frame's effect tracks before the deterministic render
    // session resets particle state: a sequence that enables droplets needs
    // the simulation GPU resources created before resetOfflineParticleState().
    {
        std::unordered_map<std::string, AnimationValue> initialValues;
        int initialSequence = -1;
        double initialLocalTime = 0.0;
        if (plan.sequenceIndex >= 0 &&
            plan.sequenceIndex < static_cast<int>(project_.sequences.size())) {
            initialSequence = plan.sequenceIndex;
            project_.sequences[static_cast<size_t>(plan.sequenceIndex)].evaluate(0.0, initialValues);
        } else {
            initialSequence = project_.sequenceAtGlobalTime(0.0, &initialLocalTime);
            if (initialSequence >= 0 && initialSequence < static_cast<int>(project_.sequences.size()))
                project_.sequences[static_cast<size_t>(initialSequence)].evaluate(initialLocalTime, initialValues);
        }
        evaluatedSequenceIndex_ = std::max(0, initialSequence);
        lastEvaluationTimeSeconds_ = initialLocalTime;
        applyValues(initialValues);
        syncWallDestructionRuntime(initialSequence, initialLocalTime,
                                   initialValues);
        syncRealBrickDestructionRuntime(initialSequence, initialLocalTime,
                                        initialValues);
        syncMatrixSphereRuntime(initialSequence, initialLocalTime,
                                initialValues);
    }
    app_->prepareAnimationRenderSession();
    if (app_->videoTextureService)
        app_->videoTextureService->beginDeterministicPlayback();
    applyRenderSettingsOverrides(plan.settings);
    if (app_->sceneRenderer)
        app_->sceneRenderer->setVegetationRenderScale(app_->settings.vegetationRenderScale);

    app_->deviceWaitIdle();
    app_->setRenderExtentOverride(plan.settings.width, plan.settings.height);
    app_->onSwapchainResized(plan.settings.width, plan.settings.height);
    offlineSessionActive_ = true;
    offlineFrameSlotPrimed_ = false;

    capture_ = std::make_unique<OfflineFrameCapture>();
    OfflineFrameCapture::Config ccfg;
    ccfg.width = plan.settings.width;
    ccfg.height = plan.settings.height;
    ccfg.ringSize = static_cast<uint32_t>(std::clamp(plan.settings.readbackRingSize, 1, 3));
    std::string err;
    if (!capture_->create(app_, ccfg, &err)) {
        failRender(err.empty() ? "offline frame capture creation failed" : err);
        return false;
    }
    encoder_ = std::make_unique<OfflineEncoder>();
    OfflineEncoder::Config ecfg = buildEncoderConfig(plan);
    if (useResumeManifest) {
        ecfg.hasResumeManifest = true;
        ecfg.resumeManifest = recovery.manifest;
    }
    if (!encoder_->start(ecfg, &err)) {
        failRender(err.empty() ? "encoder start failed" : err);
        return false;
    }
    initialManifest_ = encoder_->manifestSnapshot();
    initialManifestValid_ = resumableManifest;
    skipCompletedFrames_ = useResumeManifest;
    invalidateResumeCache();

    renderState_ = RenderState::Rendering;
    renderStartTime_ = std::chrono::steady_clock::now();
    lastProgressLogTime_ = renderStartTime_;
    lastLoggedFrame_ = -1;
    app_->animationOfflineRenderActive_ = true;
    app_->deterministicAnimationActive_ = true;
    app_->deterministicFrameDelta_ = static_cast<float>(plan.frameDurationSeconds);
    // Deterministic pre-roll: reproduce host-side stateful simulation state
    // (weather transitions/moon orbit/wind drift accumulators) from frame 0 up
    // to the requested render start so a direct range render matches the
    // sequential render of the same frame.
    if (plan.startFrame > 0) {
        const int64_t savedFrame = clock_.frame();
        for (int f = 0; f < plan.startFrame; ++f) {
            const double t = static_cast<double>(f) * plan.frameDurationSeconds;
            if (!prepareOutputFrame(f, t)) {
                failRender("pre-roll reconstruction failed at frame " + std::to_string(f) +
                           ": " + renderError_);
                return false;
            }
        }
        baseSimOrdinal_ = -1;
        clock_.setFrame(savedFrame);
    }
    std::cout << "[AnimationStudio] offline render start: frames=" << plan.totalFrames
              << " range=[" << plan.startFrame << "," << plan.endFrame << "] res="
              << plan.settings.width << "x" << plan.settings.height
              << " fps=" << project_.frameRateNumerator << "/" << project_.frameRateDenominator
              << " samples=" << plan.effectiveSamples
              << " mode=" << outputModeName(plan.settings.outputMode)
              << (plan.settings.streamingEncode ? " (streaming)" : "")
              << " quality=" << renderQualityPresetName(plan.settings.qualityPreset)
              << " out=" << plan.outputDirectory
              << (plan.sequenceIndex >= 0
                      ? " sequence=" + std::to_string(plan.sequenceIndex)
                      : std::string())
              << std::endl;
    statusMessage_ = "Rendering...";
    return true;
}

std::vector<std::string> AnimationStudioController::collectSequenceFiles(
    const RenderManifest& manifest, int startFrame, int endFrame, std::string* error) const {
    std::vector<std::string> files;
    if (endFrame < startFrame) {
        if (error) *error = "empty frame range";
        return files;
    }
    for (int f = startFrame; f <= endFrame; ++f) {
        const RenderManifest::Entry* e = manifest.find(f);
        if (!e || e->status != RenderManifest::Status::Complete || e->filename.empty()) {
            if (error) *error = "image sequence is missing completed frame " + std::to_string(f);
            return {};
        }
        const std::string path = resolvePath(activePlan_.outputDirectory, e->filename);
        if (!fileExistsNonEmpty(path)) {
            if (error) *error = "completed frame file is missing: " + path;
            return {};
        }
        files.push_back(path);
    }
    return files;
}

bool AnimationStudioController::prepareOutputFrame(int outputFrameIndex, double baseTime) {
    if (!app_) return false;
    if (commandRuntime_.isConfigured()) {
        std::string runtimeError;
        if (!commandRuntime_.advanceTo(baseTime, outputFrameIndex, &runtimeError)) {
            renderError_ = "frame " + std::to_string(outputFrameIndex) +
                " (time " + std::to_string(baseTime) + "s) command " +
                (commandRuntime_.lastFailureCommandId().empty()
                    ? std::string("<simulation>")
                    : commandRuntime_.lastFailureCommandId()) +
                ": " + runtimeError;
            return false;
        }
    }
    std::unordered_map<std::string, AnimationValue> values;
    double localTime = 0.0;
    int seqIndex = -1;
    if (activePlan_.sequenceIndex >= 0 &&
        activePlan_.sequenceIndex < static_cast<int>(project_.sequences.size())) {
        seqIndex = activePlan_.sequenceIndex;
        localTime = baseTime;
        project_.sequences[static_cast<size_t>(seqIndex)].evaluate(localTime, values);
    } else {
        seqIndex = project_.sequenceAtGlobalTime(baseTime, &localTime);
        if (seqIndex >= 0 && seqIndex < static_cast<int>(project_.sequences.size()))
            project_.sequences[static_cast<size_t>(seqIndex)].evaluate(localTime, values);
    }
    evaluatedSequenceIndex_ = std::max(0, seqIndex);
    lastEvaluationTimeSeconds_ = localTime;
    applyValues(values);
    syncWallDestructionRuntime(seqIndex, localTime, values);
    syncRealBrickDestructionRuntime(seqIndex, localTime, values);
    syncMatrixSphereRuntime(seqIndex, localTime, values);
    if (app_->settings.dropletsEnabled && !app_->droplets_.ready()) {
        app_->deviceWaitIdle();
        app_->ensureDroplets();
    }
    app_->deterministicAnimationActive_ = true;
    app_->animationOfflineRenderActive_ = true;
    app_->deterministicSceneTime_ = static_cast<float>(baseTime);
    app_->deterministicFrameDelta_ = static_cast<float>(activePlan_.frameDurationSeconds);
    if (app_->videoTextureService) app_->syncVideoTextureVisibility();
    app_->update(static_cast<float>(activePlan_.frameDurationSeconds));
    app_->advanceOfflineParticleSimulation(
        baseTime, static_cast<float>(activePlan_.frameDurationSeconds));
    baseSimPreparedForOrdinal_ = true;
    baseSimOrdinal_ = outputFrameIndex;
    lastFrameBaseTime_ = baseTime;
    (void)outputFrameIndex;
    return true;
}

void AnimationStudioController::applySequenceShot(int sequenceIndex, double localTime,
                                                  double sampleTime) {
    if (!app_ || sequenceIndex < 0 ||
        sequenceIndex >= static_cast<int>(project_.sequences.size()))
        return;
    evaluatedSequenceIndex_ = sequenceIndex;
    lastEvaluationTimeSeconds_ = localTime;
    std::unordered_map<std::string, AnimationValue> values;
    project_.sequences[static_cast<size_t>(sequenceIndex)].evaluate(localTime, values);
    applyValues(values);
    syncWallDestructionRuntime(sequenceIndex, localTime, values);
    syncRealBrickDestructionRuntime(sequenceIndex, localTime, values);
    syncMatrixSphereRuntime(sequenceIndex, localTime, values);
    app_->deterministicAnimationActive_ = true;
    app_->animationOfflineRenderActive_ = true;
    app_->deterministicSceneTime_ = static_cast<float>(sampleTime);
    app_->deterministicFrameDelta_ = 0.0f;
    app_->update(0.0f);
    lastPreparedSampleTimestamp_ = sampleTime;
}

void AnimationStudioController::prepareSampleState(double sampleTimeSeconds, int sampleIndex, int sampleCount) {
    if (!app_) return;
    if (sampleCount <= 1 && sampleIndex == 0) {
        // Base simulation update already happened at the output frame time.
        app_->deterministicSceneTime_ = static_cast<float>(sampleTimeSeconds);
        return;
    }
    std::unordered_map<std::string, AnimationValue> values;
    double localTime = 0.0;
    int seqIndex = -1;
    if (activePlan_.sequenceIndex >= 0 &&
        activePlan_.sequenceIndex < static_cast<int>(project_.sequences.size())) {
        seqIndex = activePlan_.sequenceIndex;
        localTime = sampleTimeSeconds;
        project_.sequences[static_cast<size_t>(seqIndex)].evaluate(localTime, values);
    } else {
        seqIndex = project_.sequenceAtGlobalTime(sampleTimeSeconds, &localTime);
        if (seqIndex >= 0 && seqIndex < static_cast<int>(project_.sequences.size()))
            project_.sequences[static_cast<size_t>(seqIndex)].evaluate(localTime, values);
    }
    evaluatedSequenceIndex_ = std::max(0, seqIndex);
    lastEvaluationTimeSeconds_ = localTime;
    applyValues(values);
    app_->deterministicAnimationActive_ = true;
    app_->animationOfflineRenderActive_ = true;
    app_->deterministicSceneTime_ = static_cast<float>(sampleTimeSeconds);
    app_->deterministicFrameDelta_ = 0.0f;
    app_->update(0.0f);
    lastPreparedSampleTimestamp_ = sampleTimeSeconds;
}

void AnimationStudioController::resetCrossfadeState() {
    crossfadeStage_ = 0;
    crossfadeFirstPixels_.clear();
    crossfadeSeqA_ = crossfadeSeqB_ = 0;
    crossfadeOutputFrameIndex_ = 0;
    crossfadeOutputOrdinal_ = 0;
    crossfadeSampleIndex_ = 0;
    crossfadeSampleCount_ = 1;
    crossfadeBaseTime_ = 0.0;
    crossfadeSampleTime_ = 0.0;
    crossfadeLocalA_ = crossfadeLocalB_ = 0.0;
    crossfadeWeightB_ = 0.0;
}

void AnimationStudioController::markSampleSubmitted() {
    nextSampleIndex_++;
    if (nextSampleIndex_ >= activePlan_.effectiveSamples) {
        nextSampleIndex_ = 0;
        nextExportOrdinal_++;
        submittedOutputFrames_++;
        logProgressIfNeeded();
    }
}

bool AnimationStudioController::submitOfflineSamplePass(
        int outputFrameIndex, int outputOrdinal, int sampleIndex, int sampleCount,
        double timestampSeconds, uint32_t subpass, bool* cancelled, std::string* error) {
    if (cancelled) *cancelled = false;
    if (!app_ || !capture_) {
        if (error) *error = "offline capture is not active";
        return false;
    }
    const uint32_t slot = static_cast<uint32_t>(app_->getCurrentFrame());
    auto cancelCheck = [this]() {
        return renderCancelRequested_ || testEscapeHeld_ || !app_ || !app_->window ||
               glfwGetKey(app_->window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    };
    if (!capture_->acquireSlot(app_, slot, cancelCheck, error)) {
        if (cancelCheck() && cancelled) *cancelled = true;
        if (error && error->empty()) *error = "offline capture acquire cancelled";
        return false;
    }
    VkCommandBuffer cmd = capture_->beginRecord(app_, slot, error);
    if (cmd == VK_NULL_HANDLE) {
        if (error && error->empty()) *error = "offline command buffer begin failed";
        return false;
    }
    const auto unitStart = std::chrono::steady_clock::now();
    // preRenderPass records UBO/Wind/SDF compute work and launches the
    // async scene pass command buffers using the offline frame slot index.
    app_->preRenderPass(cmd);

    VkClearValue clearColor{};
    clearColor.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
    VkClearValue clearDepth{};
    clearDepth.depthStencil = {1.0f, 0};
    VkRenderingAttachmentInfo colorAtt{};
    colorAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAtt.imageView = capture_->colorView(slot);
    colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.clearValue = clearColor;
    VkRenderingAttachmentInfo depthAtt{};
    depthAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depthAtt.imageView = capture_->depthView(slot);
    depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAtt.clearValue = clearDepth;
    VkRenderingInfo ri{};
    ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.offset = {0, 0};
    ri.renderArea.extent = {activePlan_.settings.width, activePlan_.settings.height};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &colorAtt;
    ri.pDepthAttachment = &depthAtt;
    vkCmdBeginRendering(cmd, &ri);
    app_->drawSceneComposite(cmd);
    vkCmdEndRendering(cmd);
    const double recordSeconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - unitStart).count();
    lastRenderSeconds_ = recordSeconds;

    OfflineFrameCapture::CompletedFrame meta;
    meta.slot = slot;
    meta.outputFrameIndex = static_cast<uint32_t>(outputFrameIndex);
    meta.outputOrdinal = static_cast<uint32_t>(outputOrdinal);
    meta.sampleIndex = static_cast<uint32_t>(sampleIndex);
    meta.sampleCount = static_cast<uint32_t>(sampleCount);
    meta.subpass = subpass;
    meta.timestampSeconds = timestampSeconds;
    meta.renderSeconds = recordSeconds;
    if (!capture_->submitSlot(app_, slot, meta, recordSeconds, error)) {
        if (error && error->empty()) *error = "offline frame submission failed";
        return false;
    }
    app_->advanceOfflineFrameSlot();
    return true;
}

bool AnimationStudioController::submitCompletedFrameToEncoder(
    const OfflineFrameCapture::CompletedFrame& frame,
    const std::function<bool()>& shouldCancel, std::string* error) {
    if (frame.subpass == 1) {
        if (!capture_) {
            if (error) *error = "offline capture is not active";
            return false;
        }
        const uint8_t* src = capture_->stagingData(frame.slot);
        const size_t bytes = capture_->stagingSize(frame.slot);
        if (!src || bytes == 0) {
            if (error) *error = "crossfade outgoing frame readback unavailable";
            return false;
        }
        crossfadeFirstPixels_.assign(src, src + bytes);
        capture_->releaseStaging(frame.slot);
        crossfadeStage_ = 3;
        return true;
    }
    if (frame.subpass == 2) {
        if (!capture_ || !encoder_) {
            if (error) *error = "offline capture/encoder is not active";
            return false;
        }
        const uint8_t* src = capture_->stagingData(frame.slot);
        const size_t bytes = capture_->stagingSize(frame.slot);
        auto blended = std::make_shared<std::vector<uint8_t>>();
        if (!src || !blendCapturedFrames(crossfadeFirstPixels_, src, bytes,
                                         capture_->colorFormat(),
                                         crossfadeWeightB_, *blended)) {
            capture_->releaseStaging(frame.slot);
            if (error) *error = "crossfade frame blend failed";
            return false;
        }
        capture_->releaseStaging(frame.slot);
        OfflineFrameJob job;
        job.outputFrameIndex = frame.outputFrameIndex;
        job.outputOrdinal = frame.outputOrdinal;
        job.timestampSeconds = frame.timestampSeconds;
        job.sampleIndex = frame.sampleIndex;
        job.sampleCount = frame.sampleCount;
        job.width = capture_->width();
        job.height = capture_->height();
        job.format = capture_->colorFormat();
        job.pixels = blended->data();
        job.sizeBytes = blended->size();
        job.renderSeconds = frame.renderSeconds;
        job.readbackSeconds = frame.readbackSeconds;
        job.release = [blended]() mutable { blended.reset(); };
        lastReadbackSeconds_ = frame.readbackSeconds;
        if (frame.sampleIndex + 1 >= frame.sampleCount)
            completedOutputFrames_++;
        if (!encoder_->submitFrame(std::move(job), shouldCancel, error)) {
            crossfadeFirstPixels_.clear();
            crossfadeStage_ = 0;
            return false;
        }
        crossfadeFirstPixels_.clear();
        crossfadeStage_ = 0;
        markSampleSubmitted();
        return true;
    }
    if (!capture_ || !encoder_) {
        if (error) *error = "offline capture/encoder is not active";
        return false;
    }
    lastReadbackSeconds_ = frame.readbackSeconds;
    OfflineFrameJob job;
    job.outputFrameIndex = frame.outputFrameIndex;
    job.outputOrdinal = frame.outputOrdinal;
    job.timestampSeconds = frame.timestampSeconds;
    job.sampleIndex = frame.sampleIndex;
    job.sampleCount = frame.sampleCount;
    job.width = capture_->width();
    job.height = capture_->height();
    job.format = capture_->colorFormat();
    job.pixels = capture_->stagingData(frame.slot);
    job.sizeBytes = capture_->stagingSize(frame.slot);
    job.renderSeconds = frame.renderSeconds;
    job.readbackSeconds = frame.readbackSeconds;
    OfflineFrameCapture* cap = capture_.get();
    const uint32_t slot = frame.slot;
    job.release = [cap, slot]() { cap->releaseStaging(slot); };
    if (frame.sampleIndex + 1 >= frame.sampleCount)
        completedOutputFrames_++;
    return encoder_->submitFrame(std::move(job), shouldCancel, error);
}

void AnimationStudioController::pollCaptureIntoEncoder() {
    if (!capture_ || !encoder_) return;
    OfflineFrameCapture::CompletedFrame frame;
    while (capture_->pollCompleted(app_, frame)) {
        std::string err;
        auto cancelCheck = [this]() {
            return renderCancelRequested_ || testEscapeHeld_ || !app_ || !app_->window ||
                   glfwGetKey(app_->window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
        };
        if (!submitCompletedFrameToEncoder(frame, cancelCheck, &err)) {
            if (renderCancelRequested_ || cancelCheck()) {
                // cancellation path handled by caller
            } else {
                failRender(err.empty() ? "encoder queue rejected frame" : err);
            }
            return;
        }
    }
}

void AnimationStudioController::drainCaptureDiscard() {
    if (!capture_) return;
    capture_->waitForAllSubmissions(app_);
    OfflineFrameCapture::CompletedFrame frame;
    while (capture_->hasPendingSubmission()) {
        if (capture_->pollCompleted(app_, frame)) {
            capture_->releaseStaging(frame.slot);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}

void AnimationStudioController::restoreInteractiveSession() {
    if (app_ && app_->videoTextureService)
        app_->videoTextureService->endDeterministicPlayback();
    if (encoder_) {
        encoder_->cancel();
        encoder_.reset();
    }
    drainCaptureDiscard();
    if (capture_) {
        capture_->destroy(app_);
        capture_.reset();
    }
    if (app_) {
        app_->deviceWaitIdle();
        app_->clearRenderExtentOverride();
        app_->onSwapchainResized(app_->swapchainExtent.width, app_->swapchainExtent.height);
        if (renderSnapshot_) {
            renderSnapshot_->restore(*app_);
            app_->raymarchDirty_ = true;
            app_->raymarchDirtyTime_ = 1.0f;
        }
        app_->deterministicAnimationActive_ = false;
        app_->animationOfflineRenderActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
    renderSnapshot_.reset();
    runtimeWasReset_ = false;
    offlineSessionActive_ = false;
    offlineFrameSlotPrimed_ = false;
    effectConfigApplied_ = false;
    resetCrossfadeState();
    baseSimPreparedForOrdinal_ = false;
    baseSimOrdinal_ = -1;
    nextSampleIndex_ = 0;
}

void AnimationStudioController::failRender(const std::string& error) {
    if (app_ && app_->videoTextureService)
        app_->videoTextureService->endDeterministicPlayback();
    renderError_ = error.empty() ? "offline render failed" : error;
    statusMessage_ = "Render failed: " + renderError_;
    failedOutputFrames_++;
    std::cerr << "[AnimationStudio] " << statusMessage_ << std::endl;
    if (encoder_) {
        encoder_->cancel();
        encoder_.reset();
    }
    drainCaptureDiscard();
    if (capture_) {
        capture_->destroy(app_);
        capture_.reset();
    }
    if (app_) {
        app_->deviceWaitIdle();
        app_->clearRenderExtentOverride();
        app_->onSwapchainResized(app_->swapchainExtent.width, app_->swapchainExtent.height);
        if (renderSnapshot_) {
            renderSnapshot_->restore(*app_);
            app_->raymarchDirty_ = true;
            app_->raymarchDirtyTime_ = 1.0f;
        }
        app_->deterministicAnimationActive_ = false;
        app_->animationOfflineRenderActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
    renderSnapshot_.reset();
    runtimeWasReset_ = false;
    offlineSessionActive_ = false;
    offlineFrameSlotPrimed_ = false;
    effectConfigApplied_ = false;
    resetCrossfadeState();
    renderState_ = RenderState::Idle;
    renderCancelRequested_ = false;
    batchRenderActive_ = false;
    batchSequenceQueue_.clear();
    invalidateResumeCache();
}

void AnimationStudioController::writeMp4ExportStats(const std::string& videoPath) {
    if (videoPath.empty()) return;
    const auto now = std::chrono::steady_clock::now();
    const double totalSeconds = std::chrono::duration<double>(
        now - renderStartTime_).count();
    const double encodeSeconds = encodeStartTime_.time_since_epoch().count() != 0
        ? std::chrono::duration<double>(now - encodeStartTime_).count()
        : 0.0;
    const double renderSeconds =
        encodeStartTime_.time_since_epoch().count() != 0
            ? std::chrono::duration<double>(encodeStartTime_ - renderStartTime_).count()
            : totalSeconds;
    const int frames = activePlan_.totalFrames;
    const double meanFrameMs =
        frames > 0 ? renderSeconds * 1000.0 / static_cast<double>(frames) : 0.0;
    const double renderFps =
        renderSeconds > 1.0e-9 && frames > 0
            ? static_cast<double>(frames) / renderSeconds : 0.0;

    SceneStatistics sceneStats;
    if (app_ && app_->world) {
        sceneStats = SceneStatistics::collect(app_->world->activeScene());
        uint64_t usage = 0;
        uint64_t budget = 0;
        for (const MemoryHeapBudget& heap : app_->getMemoryBudgets()) {
            usage += heap.usage;
            budget += heap.budget;
        }
        sceneStats.setGpuMemory(usage, budget);
    }
    if (sceneStats.valid) {
        // sceneType comes from the project recipe when available.
        sceneStats.sceneType = project_.sceneRecipe.sceneType;
    }

    const std::string sequenceName =
        (activePlan_.sequenceIndex >= 0 &&
         activePlan_.sequenceIndex < static_cast<int>(project_.sequences.size()))
            ? project_.sequences[static_cast<size_t>(activePlan_.sequenceIndex)].name
            : project_.activeSequence().name;

    std::filesystem::path statsPath(videoPath);
    statsPath.replace_extension(".json");

    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string("vulkan-mp4-stats");
    w.key("version"); w.integer(1);
    w.key("project"); w.string(project_.name);
    w.key("sequence"); w.string(sequenceName);
    w.key("sceneType"); w.string(project_.sceneRecipe.sceneType);
    w.key("scenePath"); w.string(project_.scenePath);
    w.key("video");
    w.beginObject();
    w.key("path"); w.string(videoPath);
    w.key("codec"); w.string(videoCodecName(activePlan_.settings.videoCodec));
    w.key("width"); w.integer(activePlan_.settings.width);
    w.key("height"); w.integer(activePlan_.settings.height);
    w.key("frameRate"); w.number(project_.frameRate());
    w.key("qualityPreset");
    w.string(renderQualityPresetName(activePlan_.settings.qualityPreset));
    w.endObject();
    w.key("render");
    w.beginObject();
    w.key("renderSeconds"); w.number(renderSeconds);
    w.key("encodeSeconds"); w.number(encodeSeconds);
    w.key("totalSeconds"); w.number(totalSeconds);
    w.key("frameCount"); w.integer(frames);
    w.key("encodedFrames"); w.integer(static_cast<long long>(lastEncodedFrames_));
    w.key("meanFrameTimeMs"); w.number(meanFrameMs);
    w.key("renderFps"); w.number(renderFps);
    w.endObject();
    w.key("memory");
    w.beginObject();
    w.key("processMemoryBytes"); w.integer(static_cast<long long>(sceneStats.processMemoryBytes));
    w.key("processMemoryMiB");
    w.number(static_cast<double>(sceneStats.processMemoryBytes) / (1024.0 * 1024.0));
    w.key("gpuMemoryUsageBytes"); w.integer(static_cast<long long>(sceneStats.gpuMemoryUsageBytes));
    w.key("gpuMemoryBudgetBytes"); w.integer(static_cast<long long>(sceneStats.gpuMemoryBudgetBytes));
    w.key("octreeMemoryBytes"); w.integer(static_cast<long long>(sceneStats.octreeMemoryBytes));
    w.key("octreeReservedBytes"); w.integer(static_cast<long long>(sceneStats.octreeReservedBytes));
    w.key("octreeUsedBytes"); w.integer(static_cast<long long>(sceneStats.octreeUsedBytes));
    w.key("octreeSharedBytesSaved"); w.integer(static_cast<long long>(sceneStats.octreeSharedBytesSaved));
    w.key("octreeBudgetDeniedCount"); w.integer(static_cast<long long>(sceneStats.octreeBudgetDeniedCount));
    w.key("impostorMemoryBytes"); w.integer(static_cast<long long>(sceneStats.impostorMemoryBytes));
    w.key("foliageMemoryBytes"); w.integer(static_cast<long long>(sceneStats.foliageMemoryBytes));
    w.endObject();
    w.key("octree");
    w.beginObject();
    w.key("totalNodes"); w.integer(static_cast<long long>(sceneStats.octreeNodes));
    w.key("totalMemoryBytes"); w.integer(static_cast<long long>(sceneStats.octreeMemoryBytes));
    w.key("layers");
    w.beginArray();
    for (const SceneLayerStatistics& layer : sceneStats.layers) {
        w.beginObject();
        w.key("id"); w.integer(layer.id);
        w.key("name"); w.string(layer.name);
        w.key("renderer"); w.string(layer.renderer);
        w.key("enabled"); w.boolean(layer.enabled);
        w.key("hasOctree"); w.boolean(layer.hasOctree);
        w.key("nodes"); w.integer(static_cast<long long>(layer.octreeNodes));
        w.key("memoryBytes"); w.integer(static_cast<long long>(layer.octreeMemoryBytes));
        w.key("impostorInstances"); w.integer(static_cast<long long>(layer.impostorInstances));
        w.key("impostorMemoryBytes"); w.integer(static_cast<long long>(layer.impostorMemoryBytes));
        w.key("foliageTransforms"); w.integer(static_cast<long long>(layer.foliageTransforms));
        w.key("foliageCards"); w.integer(static_cast<long long>(layer.foliageCards));
        w.key("foliageMemoryBytes"); w.integer(static_cast<long long>(layer.foliageMemoryBytes));
        w.endObject();
    }
    w.endArray();
    w.endObject();
    w.endObject();

    std::error_code ec;
    if (statsPath.has_parent_path())
        std::filesystem::create_directories(statsPath.parent_path(), ec);
    std::ofstream out(statsPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "[AnimationStudio] cannot write stats JSON: "
                  << statsPath.string() << "\n";
        return;
    }
    out << w.str() << "\n";
    std::cout << "[AnimationStudio] wrote MP4 stats JSON: "
              << statsPath.string() << "\n";
}

bool AnimationStudioController::setManifestMp4Complete(const std::string& manifestPath,
                                                       bool complete) {
    if (manifestPath.empty()) return false;
    RenderManifest manifest;
    std::string err;
    if (!manifest.loadFromFile(manifestPath, &err)) {
        std::cerr << "[AnimationStudio] cannot update MP4 manifest state: " << err << "\n";
        return false;
    }
    manifest.mp4EncodingComplete = complete;
    if (!manifest.saveToFile(manifestPath, &err)) {
        std::cerr << "[AnimationStudio] cannot save MP4 manifest state: " << err << "\n";
        return false;
    }
    return true;
}

void AnimationStudioController::launchStage2Encode(const RenderSettings& settings,
                                                   const std::vector<std::string>& files,
                                                   double timelineStartSeconds) {
    if (encodeThread_.joinable()) {
        if (encodeThreadRunning_.load()) return;
        encodeThread_.join();
    }
    if (!activePlan_.manifestPath.empty())
        setManifestMp4Complete(activePlan_.manifestPath, false);
    Mp4Encoder::Config cfg;
    cfg.outputPath = lastVideoPath_.empty()
        ? resolvePath(lastOutputDirectory_, settings.videoPath)
        : lastVideoPath_;
    cfg.width = settings.width;
    cfg.height = settings.height;
    cfg.frameRateNumerator = project_.frameRateNumerator;
    cfg.frameRateDenominator = project_.frameRateDenominator;
    cfg.codec = settings.videoCodec;
    cfg.crf = settings.crf;
    cfg.bitrateKbps = settings.bitrateKbps;
    cfg.preset = settings.preset;
    cfg.audioEnabled = settings.audioEnabled;
    cfg.audioBitrateKbps = settings.audioBitrateKbps;
    cfg.timelineStartSeconds = timelineStartSeconds;
    cfg.audioTracks = project_.audioTracks;
    {
        std::lock_guard<std::mutex> lk(encodeErrorMutex_);
        encodeError_.clear();
    }
    encodeThreadCancel_.store(false);
    encodeThreadOk_.store(true);
    encodeProgress_.store(0);
    encodeTotal_.store(static_cast<int>(files.size()));
    encodeThreadRunning_.store(true);
    encodeThreadFiles_ = files;
    encodeStartTime_ = std::chrono::steady_clock::now();
    renderState_ = RenderState::Mp4Stage2;
    statusMessage_ = "Encoding MP4...";
    std::cout << "[AnimationStudio] MP4 encode start: frames=" << files.size()
              << " codec=" << videoCodecName(settings.videoCodec)
              << " output=" << cfg.outputPath << std::endl;
    encodeThread_ = std::thread([this, cfg, files]() {
        std::string err;
        const bool ok = Mp4Encoder::encodeImageFiles(
            cfg, files,
            [this](int done, int /*total*/) {
                encodeProgress_.store(done);
                if (encodeCancelAfterFrames_ > 0 && done >= encodeCancelAfterFrames_)
                    encodeThreadCancel_.store(true);
            },
            [this]() { return encodeThreadCancel_.load(); },
            &err);
        encodeThreadOk_.store(ok);
        {
            std::lock_guard<std::mutex> lk(encodeErrorMutex_);
            encodeError_ = err;
        }
        encodeThreadRunning_.store(false);
    });
}

bool AnimationStudioController::startEncodeCompletedSequence() {
    if (!app_) return false;
    if (renderState_ != RenderState::Idle || offlineSessionActive_) {
        renderError_ = "Another render/encode is active";
        statusMessage_ = renderError_;
        return false;
    }
    if (!Mp4Encoder::ffmpegAvailable()) {
        renderError_ = "FFmpeg is unavailable in this build; MP4 encoding is unavailable";
        statusMessage_ = renderError_;
        return false;
    }
    syncProjectSceneIdentity();
    const RenderSettings settings = activeRenderSettings();
    RenderPlan plan = buildRenderPlan(settings);
    activePlan_ = plan;
    lastEncodedFrames_ = 0;
    lastManifestCompleted_ = 0;
    lastQueueCapacity_ = 0;
    lastConversionSeconds_ = 0.0;
    lastOutputDirectory_ = plan.outputDirectory;
    lastManifestPath_ = plan.manifestPath;
    lastVideoPath_ = plan.videoPath;
    const RenderManifest identity = buildRenderManifestIdentity(plan);
    const ExportRecovery::Report report = ExportRecovery::analyze(
        plan.manifestPath, plan.outputDirectory, identity, true, false);
    if (!report.manifestExists) {
        renderError_ = "Cannot load completed manifest: " + plan.manifestPath;
        statusMessage_ = renderError_;
        return false;
    }
    if (!report.manifestValid) {
        renderError_ = "Cannot load completed manifest: " + report.loadError;
        statusMessage_ = renderError_;
        return false;
    }
    if (!report.identityMatches) {
        renderError_ = "Completed image sequence does not match current project/render settings: " +
            report.mismatchReason;
        statusMessage_ = renderError_;
        return false;
    }
    if (report.remainingFrames > 0) {
        renderError_ = "Completed image sequence is missing " +
            std::to_string(report.remainingFrames) +
            " frame(s)" +
            (report.firstMissingFrame >= 0
                 ? " (first missing frame " + std::to_string(report.firstMissingFrame) + ")"
                 : std::string());
        statusMessage_ = renderError_;
        return false;
    }
    {
        std::string saveError;
        if (!report.manifest.saveToFile(plan.manifestPath, &saveError)) {
            renderError_ = "Cannot update manifest: " + saveError;
            statusMessage_ = renderError_;
            return false;
        }
    }
    std::string err;
    const std::vector<std::string> files = collectSequenceFiles(
        report.manifest, plan.startFrame, plan.endFrame, &err);
    if (files.empty()) {
        renderError_ = "No completed frames found";
        statusMessage_ = renderError_;
        return false;
    }
    renderError_.clear();
    lastManifestCompleted_ = static_cast<uint64_t>(report.completedFrames);
    launchStage2Encode(plan.settings, files,
        static_cast<double>(plan.startFrame) * plan.frameDurationSeconds);
    return true;
}

void AnimationStudioController::cancelRender() {
    batchRenderActive_ = false;
    batchSequenceQueue_.clear();
    if (app_ && app_->videoTextureService &&
        renderState_ != RenderState::Mp4Stage2)
        app_->videoTextureService->endDeterministicPlayback();
    if (renderState_ == RenderState::Mp4Stage2) {
        encodeThreadCancel_.store(true);
        statusMessage_ = "Cancelling MP4 encoding...";
        return;
    }
    if (!offlineSessionActive_ && renderState_ == RenderState::Idle) return;
    renderCancelRequested_ = true;
    testEscapeHeld_ = false;
    std::cout << "[AnimationStudio] cancelling offline render\n";
    // Cancellation finishes encoding the frames already submitted/read back
    // (so completed work is preserved in the resumable manifest) and does not
    // submit any further frames. If the encoder failed, drop it instead.
    if (encoder_ && capture_) {
        std::string flushError;
        bool flushOk = true;
        auto noCancel = []() { return false; };
        if (!capture_->hasPendingSubmission()) {
            // Wait briefly for in-flight GPU readbacks, then encode them.
        }
        capture_->waitForAllSubmissions(app_);
        OfflineFrameCapture::CompletedFrame frame;
        while (flushOk && capture_->hasPendingSubmission()) {
            if (capture_->pollCompleted(app_, frame)) {
                if (frame.subpass != 0) {
                    capture_->releaseStaging(frame.slot);
                    continue;
                }
                if (!submitCompletedFrameToEncoder(frame, noCancel, &flushError)) {
                    flushOk = false;
                    break;
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (flushOk) {
            const bool finished = encoder_->finish(&flushError);
            const OfflineEncoder::Stats st = encoder_->stats();
            lastEncodedFrames_ = st.encodedFrames;
            lastManifestCompleted_ = st.completedManifestFrames;
            const RenderManifest manifest = encoder_->manifestSnapshot();
            lastManifestCompleted_ = static_cast<uint64_t>(manifest.completedCount());
            if (!finished)
                std::cerr << "[AnimationStudio] cancel flush failed: " << flushError << "\n";
        }
    } else if (encoder_) {
        encoder_->cancel();
    }
    encoder_.reset();
    drainCaptureDiscard();
    if (capture_) {
        capture_->destroy(app_);
        capture_.reset();
    }
    if (app_) {
        app_->deviceWaitIdle();
        app_->clearRenderExtentOverride();
        app_->onSwapchainResized(app_->swapchainExtent.width, app_->swapchainExtent.height);
        if (renderSnapshot_) {
            renderSnapshot_->restore(*app_);
            app_->raymarchDirty_ = true;
            app_->raymarchDirtyTime_ = 1.0f;
        }
        app_->deterministicAnimationActive_ = false;
        app_->animationOfflineRenderActive_ = false;
        app_->animationFovOverride_ = -1.0f;
    }
    renderSnapshot_.reset();
    offlineSessionActive_ = false;
    offlineFrameSlotPrimed_ = false;
    effectConfigApplied_ = false;
    resetCrossfadeState();
    renderState_ = RenderState::Idle;
    renderCancelRequested_ = false;
    testEscapeHeld_ = false;
    nextSampleIndex_ = 0;
    invalidateResumeCache();
    statusMessage_ = "Render cancelled";
    std::cout << "[AnimationStudio] render cancelled (completed frames remain resumable in manifest; completed="
              << lastManifestCompleted_ << ")\n";
}

void AnimationStudioController::logProgressIfNeeded() {
    if (!encoder_) return;
    const OfflineEncoder::Stats st = encoder_->stats();
    const int frame = nextExportOrdinal_ > 0 ? activePlan_.startFrame + nextExportOrdinal_ - 1 : activePlan_.startFrame;
    const auto now = std::chrono::steady_clock::now();
    const double sinceLog = std::chrono::duration<double>(now - lastProgressLogTime_).count();
    if (frame != lastLoggedFrame_ && (sinceLog >= 1.0 || frame % 30 == 0 ||
        nextExportOrdinal_ >= activePlan_.totalFrames)) {
        const double elapsed = std::chrono::duration<double>(now - renderStartTime_).count();
        std::cout << "[AnimationStudio] progress frame " << (frame - activePlan_.startFrame + 1)
                  << "/" << activePlan_.totalFrames
                  << " submitted=" << submittedOutputFrames_
                  << " encoded=" << st.encodedFrames
                  << " skipped=" << skippedOutputFrames_
                  << " queue=" << st.queueOccupancy << "/" << st.queueCapacity
                  << " ring=" << (capture_ ? capture_->pendingSubmissions() : 0)
                  << " lastRender=" << lastRenderSeconds_ * 1000.0 << "ms"
                  << " lastReadback=" << lastReadbackSeconds_ * 1000.0 << "ms"
                  << " lastEncode=" << st.lastEncodeSeconds * 1000.0 << "ms"
                  << " elapsed=" << elapsed << "s"
                  << std::endl;
        lastProgressLogTime_ = now;
        lastLoggedFrame_ = frame;
    }
}

bool AnimationStudioController::driveOfflineFrame() {
    if (!app_) return false;
    if (renderState_ == RenderState::Idle) return false;
    if (renderState_ == RenderState::Mp4Stage2) {
        pollBackgroundJobs();
        // Finishing a batch encode can immediately start the next sequence's
        // offline render. Report that transition as handled so the host
        // drawFrame returns before recording an interactive frame into the
        // newly started offline session's frame slots.
        return renderState_ != RenderState::Idle;
    }
    if (renderCancelRequested_) {
        cancelRender();
        return true;
    }
    if (testEscapeHeld_ ||
        (app_->window &&
         glfwGetKey(app_->window, GLFW_KEY_ESCAPE) == GLFW_PRESS)) {
        cancelRender();
        return true;
    }

    if ((renderState_ == RenderState::Rendering ||
         renderState_ == RenderState::Draining) && !offlineFrameSlotPrimed_) {
        // A UI-triggered start can still be followed by the current interactive
        // frame recording into slot 0 after the render session reset the slot.
        // Drain all queues once before beginning the offline slot's descriptor
        // updates/readbacks so that frame can never be referenced by a pending CB.
        app_->deviceWaitIdle();
        app_->resetOfflineFrameSlot();
        offlineFrameSlotPrimed_ = true;
    }
    if (renderState_ == RenderState::Rendering) {
        pollCaptureIntoEncoder();
        if (renderState_ != RenderState::Rendering) return true;
        const OfflineEncoder::Stats st = encoder_->stats();
        if (st.failed) {
            failRender(st.lastError);
            return true;
        }
        if (nextExportOrdinal_ >= activePlan_.totalFrames) {
            renderState_ = RenderState::Draining;
            return true;
        }
        // Crossfade half submitted: wait for its readback/blend completion in
        // pollCaptureIntoEncoder before doing any more GPU work.
        if (crossfadeStage_ == 2 || crossfadeStage_ == 4)
            return true;
        const uint32_t ringSize = capture_ ? capture_->ringSize() : 1;
        const uint32_t slot = static_cast<uint32_t>(app_->getCurrentFrame());
        if (capture_->pendingSubmissions() >= ringSize || capture_->isSlotInUse(slot)) {
            // Controlled backpressure: wait for a free ring slot / encoder
            // queue slot; never drop frames.
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return true;
        }
        const int outputFrameIndex = activePlan_.startFrame + nextExportOrdinal_;
        const double baseTime = static_cast<double>(outputFrameIndex) *
            activePlan_.frameDurationSeconds;
        const int sampleCount = activePlan_.effectiveSamples;

        if (crossfadeStage_ == 0) {
            const int sampleIndex = nextSampleIndex_;
            // Resume/cache: skip frames already complete in the matching manifest.
            if (sampleIndex == 0 && skipCompletedFrames_ &&
                initialManifest_.isComplete(outputFrameIndex)) {
                const RenderManifest::Entry* entry = initialManifest_.find(outputFrameIndex);
                const std::string path = entry
                    ? resolvePath(activePlan_.outputDirectory, entry->filename) : std::string();
                if (entry && entry->status == RenderManifest::Status::Complete &&
                    !entry->filename.empty() && fileExistsNonEmpty(path)) {
                    if (baseSimOrdinal_ != outputFrameIndex) {
                        if (!prepareOutputFrame(outputFrameIndex, baseTime)) {
                            failRender(renderError_.empty()
                                ? ("prepareOutputFrame failed at frame " + std::to_string(outputFrameIndex))
                                : renderError_);
                            return true;
                        }
                    }
                    nextExportOrdinal_++;
                    skippedOutputFrames_++;
                    lastEncodeSeconds_ = encoder_->stats().lastEncodeSeconds;
                    logProgressIfNeeded();
                    return true;
                }
            }
            if (baseSimOrdinal_ != outputFrameIndex) {
                if (!prepareOutputFrame(outputFrameIndex, baseTime)) {
                    failRender(renderError_.empty()
                        ? ("prepareOutputFrame failed at frame " + std::to_string(outputFrameIndex))
                        : renderError_);
                    return true;
                }
                baseSimOrdinal_ = outputFrameIndex;
                nextSampleIndex_ = 0;
            }
            const int curSampleIndex = nextSampleIndex_;
            double sampleTime = baseTime;
            if (sampleCount > 1) {
                const double f = (static_cast<double>(curSampleIndex) + 0.5) /
                                 sampleCount - 0.5;
                sampleTime = std::max(0.0, baseTime + f * activePlan_.shutterSeconds);
            }
            const bool localSequencePlan = activePlan_.sequenceIndex >= 0 &&
                activePlan_.sequenceIndex < static_cast<int>(project_.sequences.size());
            if (!localSequencePlan && project_.sequenceSampleCountAtTime(sampleTime) >= 2) {
                int seqA = 0, seqB = 0;
                double localA = 0.0, localB = 0.0, weightA = 1.0, weightB = 0.0;
                if (!project_.sequenceSampleAtTime(sampleTime, 0, seqA, localA, weightA) ||
                    !project_.sequenceSampleAtTime(sampleTime, 1, seqB, localB, weightB)) {
                    failRender("crossfade sample evaluation failed");
                    return true;
                }
                crossfadeStage_ = 1;
                crossfadeSeqA_ = seqA;
                crossfadeSeqB_ = seqB;
                crossfadeLocalA_ = localA;
                crossfadeLocalB_ = localB;
                crossfadeWeightB_ = weightB;
                crossfadeOutputFrameIndex_ = static_cast<uint32_t>(outputFrameIndex);
                crossfadeOutputOrdinal_ = static_cast<uint32_t>(nextExportOrdinal_);
                crossfadeSampleIndex_ = static_cast<uint32_t>(curSampleIndex);
                crossfadeSampleCount_ = static_cast<uint32_t>(sampleCount);
                crossfadeBaseTime_ = baseTime;
                crossfadeSampleTime_ = sampleTime;
                crossfadeFirstPixels_.clear();
            } else {
                prepareSampleState(sampleTime, curSampleIndex, sampleCount);
                bool cancelled = false;
                std::string err;
                if (!submitOfflineSamplePass(outputFrameIndex, nextExportOrdinal_,
                                             curSampleIndex, sampleCount, baseTime, 0u,
                                             &cancelled, &err)) {
                    if (cancelled) {
                        cancelRender();
                        return true;
                    }
                    failRender(err);
                    return true;
                }
                markSampleSubmitted();
                return true;
            }
        }

        if (crossfadeStage_ == 1 || crossfadeStage_ == 3) {
            const bool first = crossfadeStage_ == 1;
            applySequenceShot(first ? crossfadeSeqA_ : crossfadeSeqB_,
                              first ? crossfadeLocalA_ : crossfadeLocalB_,
                              crossfadeSampleTime_);
            bool cancelled = false;
            std::string err;
            if (!submitOfflineSamplePass(static_cast<int>(crossfadeOutputFrameIndex_),
                                         static_cast<int>(crossfadeOutputOrdinal_),
                                         static_cast<int>(crossfadeSampleIndex_),
                                         static_cast<int>(crossfadeSampleCount_),
                                         crossfadeBaseTime_, first ? 1u : 2u,
                                         &cancelled, &err)) {
                if (cancelled) {
                    cancelRender();
                    return true;
                }
                failRender(err);
                return true;
            }
            crossfadeStage_ = first ? 2 : 4;
            return true;
        }
        return true;
    }

    if (renderState_ == RenderState::Draining) {
        pollCaptureIntoEncoder();
        if (renderState_ != RenderState::Draining) return true;
        if (capture_->hasPendingSubmission()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return true;
        }
        // All GPU readbacks have been queued to the encoder worker; drain it.
        std::string err;
        const bool ok = encoder_->finish(&err);
        if (!ok) {
            failRender(err.empty() ? "encoder failed" : err);
            return true;
        }
        const OfflineEncoder::Stats st = encoder_->stats();
        completedOutputFrames_ = st.encodedFrames;
        lastEncodedFrames_ = st.encodedFrames;
        lastManifestCompleted_ = st.completedManifestFrames;
        lastEncodeSeconds_ = st.lastEncodeSeconds;
        lastConversionSeconds_ = st.lastConversionSeconds;
        lastQueueCapacity_ = st.queueCapacity;
        RenderManifest manifest = encoder_->manifestSnapshot();
        lastManifestCompleted_ = static_cast<uint64_t>(manifest.completedCount());
        const RenderSettings settings = activePlan_.settings;
        const RenderPlan plan = activePlan_;
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - renderStartTime_).count();

        // Restore interactive state/targets before optional stage-2 encoding so
        // the editor is usable while MP4 packets are being encoded.
        if (app_ && app_->videoTextureService)
            app_->videoTextureService->endDeterministicPlayback();
        if (encoder_) { encoder_->cancel(); encoder_.reset(); }
        drainCaptureDiscard();
        if (capture_) { capture_->destroy(app_); capture_.reset(); }
        if (app_) {
            app_->deviceWaitIdle();
            app_->clearRenderExtentOverride();
            app_->onSwapchainResized(app_->swapchainExtent.width, app_->swapchainExtent.height);
            if (renderSnapshot_) renderSnapshot_->restore(*app_);
            app_->deterministicAnimationActive_ = false;
            app_->animationOfflineRenderActive_ = false;
            app_->animationFovOverride_ = -1.0f;
            app_->raymarchDirty_ = true;
            app_->raymarchDirtyTime_ = 1.0f;
        }
        renderSnapshot_.reset();
        offlineSessionActive_ = false;
        offlineFrameSlotPrimed_ = false;
        effectConfigApplied_ = false;
        resetCrossfadeState();
        baseSimOrdinal_ = -1;

        if (settings.outputMode == OutputMode::Mp4 && !settings.streamingEncode) {
            std::string listError;
            const std::vector<std::string> files = collectSequenceFiles(
                manifest, plan.startFrame, plan.endFrame, &listError);
            if (files.empty()) {
                failedOutputFrames_++;
                renderError_ = listError.empty() ? "image sequence incomplete" : listError;
                statusMessage_ = "Render failed: " + renderError_;
                renderState_ = RenderState::Idle;
                return true;
            }
            statusMessage_ = "Image sequence complete; encoding MP4...";
            std::cout << "[AnimationStudio] image sequence complete in " << elapsed
                      << "s; starting MP4 encode" << std::endl;
            double timelineStart = static_cast<double>(plan.startFrame) * plan.frameDurationSeconds;
            if (plan.sequenceIndex >= 0 &&
                plan.sequenceIndex < static_cast<int>(project_.sequences.size()))
                timelineStart += project_.sequenceStartTime(plan.sequenceIndex);
            launchStage2Encode(settings, files, timelineStart);
        } else {
            renderState_ = RenderState::Idle;
            statusMessage_ = "Render complete";
            std::cout << "[AnimationStudio] render complete: frames=" << plan.totalFrames
                      << " elapsed=" << elapsed << "s"
                      << " skipped=" << skippedOutputFrames_
                      << " output=" << plan.outputDirectory << std::endl;
            continueBatchRenderIfIdle();
        }
        return true;
    }
    return false;
}

bool AnimationStudioController::renderActive() const {
    return renderState_ == RenderState::Rendering || renderState_ == RenderState::Draining;
}

bool AnimationStudioController::mp4Encoding() const {
    return renderState_ == RenderState::Mp4Stage2 || encodeThreadRunning_.load();
}

bool AnimationStudioController::applyActiveSequenceAtTime(double localTimeSeconds, float sceneTimeSeconds) {
    if (!app_) return false;
    evaluatedSequenceIndex_ = project_.activeSequenceIndex;
    lastEvaluationTimeSeconds_ = localTimeSeconds;
    std::unordered_map<std::string, AnimationValue> values;
    project_.activeSequence().evaluate(localTimeSeconds, values);
    applyValues(values);
    syncWallDestructionRuntime(project_.activeSequenceIndex, localTimeSeconds, values);
    syncRealBrickDestructionRuntime(project_.activeSequenceIndex, localTimeSeconds, values);
    syncMatrixSphereRuntime(project_.activeSequenceIndex, localTimeSeconds, values);
    app_->deterministicSceneTime_ = sceneTimeSeconds;
    return true;
}

AnimationStudioController::Diagnostics AnimationStudioController::diagnostics() const {
    Diagnostics d;
    d.state = renderState_;
    d.renderActive = renderState_ == RenderState::Rendering || renderState_ == RenderState::Draining;
    d.mp4Encoding = renderState_ == RenderState::Mp4Stage2;
    d.offlineSessionActive = offlineSessionActive_;
    d.previewEnabled = previewEnabled_;
    d.playing = playing_;
    d.ffmpegAvailable = Mp4Encoder::ffmpegAvailable();
    d.currentFrame = static_cast<int>(clock_.frame());
    d.totalFrames = activePlan_.totalFrames;
    d.exportStartFrame = activePlan_.startFrame;
    d.exportEndFrame = activePlan_.endFrame;
    d.sequenceIndex = activePlan_.sequenceIndex;
    d.batchActive = batchRenderActive_;
    d.width = activePlan_.settings.width;
    d.height = activePlan_.settings.height;
    d.frameRateNumerator = project_.frameRateNumerator;
    d.frameRateDenominator = project_.frameRateDenominator;
    d.temporalSamples = activePlan_.effectiveSamples;
    d.submittedFrames = submittedOutputFrames_;
    d.skippedFrames = skippedOutputFrames_;
    d.failedFrames = failedOutputFrames_;
    d.lastRenderSeconds = lastRenderSeconds_;
    d.lastReadbackSeconds = lastReadbackSeconds_;
    d.lastEncodeSeconds = lastEncodeSeconds_;
    d.outputDirectory = lastOutputDirectory_;
    d.manifestPath = lastManifestPath_;
    d.videoPath = lastVideoPath_;
    d.statusMessage = statusMessage_;
    d.errorMessage = renderError_;
    if (encoder_) {
        const OfflineEncoder::Stats st = encoder_->stats();
        d.encodedFrames = st.encodedFrames;
        d.manifestCompletedFrames = st.completedManifestFrames;
        d.queueOccupancy = st.queueOccupancy;
        d.queueCapacity = st.queueCapacity;
        d.lastEncodeSeconds = st.lastEncodeSeconds;
        d.lastConversionSeconds = st.lastConversionSeconds;
        d.elapsedSeconds = st.elapsedSeconds;
        if (d.encodedFrames > 0 && activePlan_.totalFrames > 0) {
            const double rate = static_cast<double>(d.encodedFrames) / std::max(0.001, st.elapsedSeconds);
            const double remaining = std::max(0.0, activePlan_.totalFrames - static_cast<double>(d.encodedFrames));
            d.estimatedRemainingSeconds = rate > 1e-6 ? remaining / rate : 0.0;
        }
    } else {
        d.encodedFrames = lastEncodedFrames_;
        d.manifestCompletedFrames = lastManifestCompleted_;
        d.queueCapacity = lastQueueCapacity_;
        d.lastConversionSeconds = lastConversionSeconds_;
    }
    if (capture_) {
        d.ringOccupancy = capture_->pendingSubmissions();
        d.ringSize = capture_->ringSize();
    }
    if (renderState_ == RenderState::Mp4Stage2) {
        d.mp4Progress = encodeProgress_.load();
        d.mp4Total = encodeTotal_.load();
        d.mp4EncodingThreadRunning = encodeThreadRunning_.load();
        d.elapsedSeconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - encodeStartTime_).count();
        if (d.mp4Progress > 0 && d.mp4Total > 0 && d.elapsedSeconds > 0.0) {
            const double rate = static_cast<double>(d.mp4Progress) / d.elapsedSeconds;
            d.estimatedRemainingSeconds = rate > 1e-6
                ? (d.mp4Total - d.mp4Progress) / rate : 0.0;
        }
    }
    if (d.renderActive && submittedOutputFrames_ > 0) {
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - renderStartTime_).count();
        const double rate = static_cast<double>(submittedOutputFrames_) / std::max(0.001, elapsed);
        d.estimatedRemainingSeconds = rate > 1e-6
            ? (activePlan_.totalFrames - submittedOutputFrames_) / rate : 0.0;
    }
    return d;
}

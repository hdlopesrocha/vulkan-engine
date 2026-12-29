#include "src/app/controllers/BrushShowcaseProject.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/commands/animation/AnimationCommandFactory.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/animation/AudioClip.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/SpeechClip.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/voice/SpeechTimingJson.hpp"
#include "src/core/voice/VoiceExpression.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"
#include "src/geometry/sdf/composition/CompositeBrushValidation.hpp"
#include "src/geometry/sdf/composition/CompositeOperationType.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/geometry/sdf/composition/SubtractionParameters.hpp"
#include "src/geometry/sdf/composition/SmoothOperationParameters.hpp"
#include "src/geometry/sdf/composition/UnionParameters.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLayer.hpp"

namespace {

int sampleFrame(double seconds) {
    return static_cast<int>(std::llround(seconds * BrushShowcaseProject::kFrameRate));
}

double snapTime(double seconds) {
    return static_cast<double>(sampleFrame(seconds)) /
           static_cast<double>(BrushShowcaseProject::kFrameRate);
}

bool requireString(const geojson::Value& obj, const char* key,
                   const std::string& context, std::string& out,
                   std::string* error) {
    if (!animationJsonReadString(obj, key, out) || out.empty()) {
        if (error) *error = context + " is missing string '" + key + "'";
        return false;
    }
    return true;
}

geojson::Value jsonBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value jsonNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

void setParam(geojson::Value& object, const char* key, geojson::Value value) {
    animationJsonSetMember(object, key, std::move(value));
}

std::string formatSrtTime(double seconds) {
    if (!(seconds > 0.0) || !std::isfinite(seconds)) seconds = 0.0;
    const long long totalMs = std::llround(seconds * 1000.0);
    const long long ms = totalMs % 1000;
    const long long totalSec = totalMs / 1000;
    const long long sec = totalSec % 60;
    const long long totalMin = totalSec / 60;
    const long long min = totalMin % 60;
    const long long hour = totalMin / 60;
    std::ostringstream out;
    out << std::setw(2) << std::setfill('0') << hour << ':'
        << std::setw(2) << std::setfill('0') << min << ':'
        << std::setw(2) << std::setfill('0') << sec << ','
        << std::setw(3) << std::setfill('0') << ms;
    return out.str();
}

void addConstantFloat(AnimationSequence& seq, const char* id, const char* name,
                      float value, double duration) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Constant);
    track.displayName = name;
    track.addKeyframe(0.0, AnimationValue::fromFloat(value),
                      InterpolationMode::Constant);
    track.addKeyframe(duration, AnimationValue::fromFloat(value),
                      InterpolationMode::Constant);
}

void addLinearFloat(AnimationSequence& seq, const char* id, const char* name,
                    std::initializer_list<std::pair<double, float>> keys) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Linear);
    track.displayName = name;
    for (const auto& [time, value] : keys)
        track.addKeyframe(time, AnimationValue::fromFloat(value),
                          InterpolationMode::Linear);
}

void addLinearColor(AnimationSequence& seq, const char* id, const char* name,
                    std::initializer_list<std::pair<double, glm::vec3>> keys) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Linear);
    track.displayName = name;
    for (const auto& [time, value] : keys)
        track.addKeyframe(time, AnimationValue::fromColor(value),
                          InterpolationMode::Linear);
}

struct CameraKey {
    double timeSeconds = 0.0;
    glm::vec3 value{0.0f};
};

struct PreviewState {
    bool enabled = false;
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    int sdfType = 0;
    int brushMode = 0;
    int materialIndex = 0;
    float opacity = 0.55f;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    float minSize = 1.0f;
    bool useEffect = false;
    int effectType = 0;
    float effectAmplitude = 0.0f;
    float effectFrequency = 0.1f;
    float effectThreshold = 0.1f;
    float effectCellSize = 4.0f;
    float effectContrast = 1.0f;
    bool sweep = false;
    glm::vec3 sweepStart{0.0f};
};

struct PreviewEvent {
    double timeSeconds = 0.0;
    PreviewState state;
};

PreviewState previewStateFromEntry(const BrushEntry& entry, bool enabled) {
    PreviewState s;
    s.enabled = enabled;
    s.position = entry.translate;
    s.rotation = entry.rot;
    s.scale = entry.scale;
    s.sdfType = entry.sdfType;
    s.brushMode = entry.brushMode;
    s.materialIndex = entry.materialIndex;
    s.opacity = entry.opacity;
    s.hsv = entry.hsv;
    s.minSize = entry.minSize;
    s.useEffect = entry.useEffect;
    s.effectType = entry.effectType;
    s.effectAmplitude = entry.effectAmplitude;
    s.effectFrequency = entry.effectFrequency;
    s.effectThreshold = entry.effectThreshold;
    s.effectCellSize = entry.effectCellSize;
    s.effectContrast = entry.effectContrast;
    s.sweep = entry.sweepMode;
    s.sweepStart = entry.previousTranslate;
    return s;
}

void pushPreviewEvent(std::vector<PreviewEvent>& events, double timeSeconds,
                      const PreviewState& state) {
    const double t = snapTime(timeSeconds);
    if (!events.empty() && std::fabs(events.back().timeSeconds - t) < 1.0e-6) {
        events.back().state = state;
        return;
    }
    PreviewEvent e;
    e.timeSeconds = t;
    e.state = state;
    events.push_back(std::move(e));
}

void addPreviewTracks(AnimationSequence& seq,
                      const std::vector<PreviewEvent>& events) {
    struct TrackSpec {
        const char* id;
        const char* name;
        InterpolationMode interpolation;
        AnimationValueType type;
    };
    const TrackSpec specs[] = {
        {"brush.preview.enabled", "Preview Enabled", InterpolationMode::Constant,
         AnimationValueType::Bool},
        {"brush.preview.position", "Preview Position", InterpolationMode::Linear,
         AnimationValueType::Vec3},
        {"brush.preview.rotation", "Preview Rotation", InterpolationMode::Constant,
         AnimationValueType::Quat},
        {"brush.preview.scale", "Preview Scale", InterpolationMode::Linear,
         AnimationValueType::Vec3},
        {"brush.preview.sdfType", "Preview SDF Type", InterpolationMode::Constant,
         AnimationValueType::Int},
        {"brush.preview.brushMode", "Preview Operation", InterpolationMode::Constant,
         AnimationValueType::Int},
        {"brush.preview.materialIndex", "Preview Material",
         InterpolationMode::Constant, AnimationValueType::Int},
        {"brush.preview.opacity", "Preview Opacity", InterpolationMode::Linear,
         AnimationValueType::Float},
        {"brush.preview.hsv", "Preview HSV", InterpolationMode::Linear,
         AnimationValueType::Vec3},
        {"brush.preview.minSize", "Preview Min Size", InterpolationMode::Linear,
         AnimationValueType::Float},
        {"brush.preview.useEffect", "Preview Effect Enabled",
         InterpolationMode::Constant, AnimationValueType::Bool},
        {"brush.preview.effectType", "Preview Effect Type",
         InterpolationMode::Constant, AnimationValueType::Int},
        {"brush.preview.effectAmplitude", "Preview Effect Amplitude",
         InterpolationMode::Linear, AnimationValueType::Float},
        {"brush.preview.effectFrequency", "Preview Effect Frequency",
         InterpolationMode::Linear, AnimationValueType::Float},
        {"brush.preview.effectThreshold", "Preview Effect Threshold",
         InterpolationMode::Linear, AnimationValueType::Float},
        {"brush.preview.effectCellSize", "Preview Effect Cell Size",
         InterpolationMode::Linear, AnimationValueType::Float},
        {"brush.preview.effectContrast", "Preview Effect Contrast",
         InterpolationMode::Linear, AnimationValueType::Float},
        {"brush.preview.sweep", "Preview Sweep Mode", InterpolationMode::Constant,
         AnimationValueType::Bool},
        {"brush.preview.sweepStart", "Preview Sweep Start",
         InterpolationMode::Linear, AnimationValueType::Vec3},
    };
    auto valueFor = [](const PreviewState& s, AnimationValueType type,
                       const char* id) -> AnimationValue {
        const std::string prop = id;
        if (prop == "brush.preview.enabled") return AnimationValue::fromBool(s.enabled);
        if (prop == "brush.preview.position") return AnimationValue::fromVec3(s.position);
        if (prop == "brush.preview.rotation") return AnimationValue::fromQuat(s.rotation);
        if (prop == "brush.preview.scale") return AnimationValue::fromVec3(s.scale);
        if (prop == "brush.preview.sdfType") return AnimationValue::fromInt(s.sdfType);
        if (prop == "brush.preview.brushMode") return AnimationValue::fromInt(s.brushMode);
        if (prop == "brush.preview.materialIndex") return AnimationValue::fromInt(s.materialIndex);
        if (prop == "brush.preview.opacity") return AnimationValue::fromFloat(s.opacity);
        if (prop == "brush.preview.hsv") return AnimationValue::fromVec3(s.hsv);
        if (prop == "brush.preview.minSize") return AnimationValue::fromFloat(s.minSize);
        if (prop == "brush.preview.useEffect") return AnimationValue::fromBool(s.useEffect);
        if (prop == "brush.preview.effectType") return AnimationValue::fromInt(s.effectType);
        if (prop == "brush.preview.effectAmplitude") return AnimationValue::fromFloat(s.effectAmplitude);
        if (prop == "brush.preview.effectFrequency") return AnimationValue::fromFloat(s.effectFrequency);
        if (prop == "brush.preview.effectThreshold") return AnimationValue::fromFloat(s.effectThreshold);
        if (prop == "brush.preview.effectCellSize") return AnimationValue::fromFloat(s.effectCellSize);
        if (prop == "brush.preview.effectContrast") return AnimationValue::fromFloat(s.effectContrast);
        if (prop == "brush.preview.sweep") return AnimationValue::fromBool(s.sweep);
        if (prop == "brush.preview.sweepStart") return AnimationValue::fromVec3(s.sweepStart);
        return type == AnimationValueType::Bool ? AnimationValue::fromBool(false)
             : type == AnimationValueType::Int ? AnimationValue::fromInt(0)
             : type == AnimationValueType::Vec3 ? AnimationValue::fromVec3(glm::vec3(0))
             : type == AnimationValueType::Quat ? AnimationValue::fromQuat(glm::quat(1, 0, 0, 0))
             : AnimationValue::fromFloat(0.0f);
    };
    for (const TrackSpec& spec : specs) {
        AnimationTrack& track = seq.ensureTrack(spec.id, spec.interpolation);
        track.displayName = spec.name;
        for (const PreviewEvent& e : events) {
            track.addKeyframe(e.timeSeconds,
                              valueFor(e.state, spec.type, spec.id),
                              spec.interpolation);
        }
    }
}

OverlayLayer makeTextOverlay(const std::string& id, const std::string& name,
                             const std::string& text, const char* fontPath,
                             float fontSize, float lineHeight, float x, float y,
                             const glm::vec4& color, double start, double end,
                             float fadeIn, float fadeOut) {
    OverlayLayer layer;
    layer.id = id;
    layer.name = name;
    layer.type = OverlayLayerType::Text;
    layer.enabled = true;
    layer.opacity = 1.0f;
    layer.blendMode = MaterialBlendMode::Normal;
    layer.x = x;
    layer.y = y;
    layer.text = text;
    layer.fontPath = fontPath;
    layer.fontSize = fontSize;
    layer.lineHeight = lineHeight;
    layer.color = color;
    layer.shadow = true;
    layer.startTimeSeconds = start;
    layer.endTimeSeconds = end;
    layer.fadeInSeconds = fadeIn;
    layer.fadeOutSeconds = fadeOut;
    return layer;
}

uint64_t deterministicSeed(const std::string& id, int index) {
    uint64_t seed = 1469598103934665603ull;
    for (unsigned char c : id) {
        seed ^= c;
        seed *= 1099511628211ull;
    }
    seed ^= static_cast<uint64_t>(index + 1) * 0x9e3779b97f4a7c15ull;
    return seed;
}

BrushEntry makeSphereEntry(int brushMode, int material, const glm::vec3& position,
                           const glm::vec3& scale, float minSize, bool effect,
                           int effectType, float amplitude, float frequency,
                           const glm::vec3& hsv = glm::vec3(0.0f, 0.5f, 0.5f),
                           float opacity = 0.55f) {
    BrushEntry e;
    e.sdfType = 0;
    e.brushMode = brushMode;
    e.targetLayer = 0;
    e.materialIndex = material;
    e.scale = scale;
    e.translate = position;
    e.rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    e.minSize = minSize;
    e.useEffect = effect;
    e.effectType = effectType;
    e.effectAmplitude = amplitude;
    e.effectFrequency = frequency;
    e.effectThreshold = 0.1f;
    e.effectCellSize = 3.5f;
    e.effectContrast = 1.0f;
    e.hsv = hsv;
    e.opacity = opacity;
    e.renderEnabled = true;
    return e;
}

BrushEntry makePrimitiveEntry(int sdfType, int brushMode, int material,
                              const glm::vec3& position, const glm::vec3& scale,
                              float minSize, bool effect, int effectType,
                              float amplitude, float frequency,
                              const glm::vec3& hsv = glm::vec3(0.0f, 0.5f, 0.5f),
                              float opacity = 0.55f) {
    BrushEntry e = makeSphereEntry(brushMode, material, position, scale, minSize,
                                   effect, effectType, amplitude, frequency, hsv,
                                   opacity);
    e.sdfType = sdfType;
    return e;
}

}  // namespace

bool BrushShowcaseProject::loadNarrationManifest(const std::string& manifestPath,
                                                 NarrationManifest& out,
                                                 std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    geojson::Value root;
    std::string parseError;
    if (!geojson::parseFile(manifestPath, root, parseError))
        return fail("cannot read narration manifest '" + manifestPath +
                    "': " + parseError);
    if (!root.isObject()) return fail("narration manifest root must be an object");

    NarrationManifest manifest;
    if (!requireString(root, "format", "narration manifest", manifest.format, error))
        return false;
    if (manifest.format != "vulkan-brush-showcase-voice")
        return fail("unexpected narration manifest format: " + manifest.format);
    if (!requireString(root, "provider", "narration manifest", manifest.provider, error))
        return false;
    if (manifest.provider != "builtin")
        return fail("narration manifest must use the builtin anatomical provider, got '" +
                    manifest.provider + "'");
    if (!requireString(root, "voiceProfileId", "narration manifest",
                       manifest.voiceProfileId, error))
        return false;
    if (manifest.voiceProfileId != kVoiceProfileId)
        return fail("unexpected narration voice profile id: " +
                    manifest.voiceProfileId);
    if (!requireString(root, "voiceProfilePath", "narration manifest",
                       manifest.voiceProfilePath, error))
        return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(manifest.voiceProfilePath, ec))
        return fail("narrator voice profile is missing: " +
                    manifest.voiceProfilePath);
    double totalSpeech = 0.0;
    if (!animationJsonReadNumber(root, "totalSpeechSeconds", totalSpeech) ||
        !(totalSpeech > 0.0))
        return fail("narration manifest totalSpeechSeconds is invalid");
    manifest.totalSpeechSeconds = totalSpeech;

    const geojson::Value* segments = animationJsonMember(root, "segments");
    if (!segments || !segments->isArray() || segments->array.empty())
        return fail("narration manifest has no segments");
    double accumulated = 0.0;
    for (size_t i = 0; i < segments->array.size(); ++i) {
        const geojson::Value& node = segments->array[i];
        if (!node.isObject()) return fail("narration segment must be an object");
        const std::string ctx = "narration segment " + std::to_string(i + 1);
        NarrationSegment seg;
        if (!requireString(node, "id", ctx, seg.id, error) ||
            !requireString(node, "section", ctx, seg.section, error) ||
            !requireString(node, "caption", ctx, seg.caption, error) ||
            !requireString(node, "captionLine2", ctx, seg.captionLine2, error) ||
            !requireString(node, "text", ctx, seg.text, error) ||
            !requireString(node, "expression", ctx, seg.expression, error) ||
            !requireString(node, "wav", ctx, seg.wavPath, error) ||
            !requireString(node, "timing", ctx, seg.timingPath, error) ||
            !requireString(node, "provider", ctx, seg.provider, error))
            return false;
        if (seg.provider != "builtin")
            return fail(ctx + " provider must be 'builtin', got '" +
                        seg.provider + "'");
        VoiceExpression expr = VoiceExpression::Neutral;
        if (!voiceExpressionFromKey(seg.expression.c_str(), expr))
            return fail(ctx + " has unknown expression '" + seg.expression + "'");
        seg.expressionKey = seg.expression;
        double duration = 0.0;
        double sampleRate = 48000.0;
        double pcmSamples = 0.0;
        if (!animationJsonReadNumber(node, "durationSeconds", duration) ||
            !(duration > 0.0))
            return fail(ctx + " durationSeconds is invalid");
        if (!animationJsonReadNumber(node, "sampleRate", sampleRate) ||
            sampleRate <= 0.0)
            return fail(ctx + " sampleRate is invalid");
        if (!animationJsonReadNumber(node, "pcmSamples", pcmSamples) ||
            pcmSamples <= 0.0)
            return fail(ctx + " pcmSamples is invalid");
        seg.durationSeconds = duration;
        seg.sampleRate = static_cast<int>(std::llround(sampleRate));
        seg.pcmSamples = static_cast<uint64_t>(std::llround(pcmSamples));
        const double measuredSeconds =
            static_cast<double>(seg.pcmSamples) / static_cast<double>(seg.sampleRate);
        if (std::fabs(measuredSeconds - duration) > 2.0e-4)
            return fail(ctx + " measured PCM duration disagrees with manifest duration");
        if (!std::filesystem::is_regular_file(seg.wavPath, ec))
            return fail(ctx + " WAV asset is missing: " + seg.wavPath);
        if (!std::filesystem::is_regular_file(seg.timingPath, ec))
            return fail(ctx + " timing asset is missing: " + seg.timingPath);

        geojson::Value timingNode;
        if (!geojson::parseFile(seg.timingPath, timingNode, parseError))
            return fail("cannot read timing file '" + seg.timingPath +
                        "': " + parseError);
        if (!speechTimingFromJson(timingNode, seg.timing) ||
            !seg.timing.valid())
            return fail(ctx + " timing payload is invalid: " + seg.timingPath);
        if (seg.timing.sampleRate != seg.sampleRate)
            return fail(ctx + " timing sampleRate disagrees with manifest");
        if (!seg.timing.hasPhonemeTiming())
            return fail(ctx + " timing payload lacks phoneme alignment");
        accumulated += seg.durationSeconds;
        manifest.segments.push_back(std::move(seg));
    }
    if (std::fabs(accumulated - manifest.totalSpeechSeconds) > 2.0e-3)
        return fail("narration manifest totalSpeechSeconds disagrees with segment sum");
    out = std::move(manifest);
    return true;
}

BrushShowcaseProject::Schedule BrushShowcaseProject::computeSchedule(
        const NarrationManifest& manifest) {
    Schedule schedule;
    schedule.totalSpeechSeconds = 0.0;
    double cursor = kLeadInSeconds;
    for (size_t i = 0; i < manifest.segments.size(); ++i) {
        const NarrationSegment& seg = manifest.segments[i];
        SectionTiming section;
        section.id = seg.id;
        section.section = seg.section;
        section.caption = seg.caption;
        section.captionLine2 = seg.captionLine2;
        section.text = seg.text;
        section.expression = seg.expression;
        section.wavPath = seg.wavPath;
        section.speechStartSeconds = cursor;
        section.durationSeconds = seg.durationSeconds;
        section.speechEndSeconds = cursor + seg.durationSeconds;
        schedule.totalSpeechSeconds += seg.durationSeconds;
        schedule.sections.push_back(std::move(section));
        cursor = schedule.sections.back().speechEndSeconds;
        if (i + 1 < manifest.segments.size())
            cursor += kSegmentGapSeconds;
    }
    const double lastEnd = schedule.sections.empty()
        ? kLeadInSeconds
        : schedule.sections.back().speechEndSeconds;
    const double targetDuration = lastEnd + kTailSeconds;
    schedule.frameCount = static_cast<int>(
        std::ceil(targetDuration * static_cast<double>(kFrameRate) - 1.0e-7));
    schedule.durationSeconds =
        static_cast<double>(schedule.frameCount) / static_cast<double>(kFrameRate);
    return schedule;
}

RenderSettings BrushShowcaseProject::defaultRenderSettings(
        const std::string& outputDirectory) {
    RenderSettings rs;
    rs.width = static_cast<uint32_t>(kDefaultWidth);
    rs.height = static_cast<uint32_t>(kDefaultHeight);
    rs.outputDirectory = outputDirectory;
    rs.manifestPath = "manifest.json";
    rs.videoPath = kVideoFileName;
    rs.outputMode = OutputMode::Mp4;
    // Stream frames straight into the MP4 encoder: avoids a multi-gigabyte
    // 1080p PNG sequence while preserving audio muxing.
    rs.streamingEncode = true;
    rs.keepImageSequence = false;
    rs.imageFormat = ImageFormat::Png;
    rs.videoCodec = VideoCodec::H264;
    rs.crf = 18;
    rs.audioEnabled = true;
    rs.audioBitrateKbps = 192;
    rs.frameRangeAll = true;
    rs.frameStart = -1;
    rs.frameEnd = -1;
    rs.resume = false;
    rs.overwriteExisting = true;
    rs.motionBlur = false;
    rs.temporalSamples = 1;
    rs.qualityPreset = RenderQualityPreset::Custom;
    rs.overrideRaycastPixelSize = -1;
    rs.overrideSdfMaxSteps = -1;
    rs.overrideSdfSmokeSamples = -1;
    rs.overrideShadowMaxSteps = -1;
    rs.overrideVegetationRenderScalePercent = -1;
    rs.overrideCloudRaymarchSteps = -1;
    rs.overrideCloudLightSteps = -1;
    rs.overrideReflections = -1;
    rs.overrideRefractions = -1;
    rs.overrideShadows = -1;
    rs.overrideClouds = -1;
    rs.overrideVegetation = -1;
    rs.overrideRayMarching = -1;
    return rs;
}

bool BrushShowcaseProject::isAutotestMode(const std::string& mode) {
    return mode == "brush_showcase" || mode == "brush-showcase" ||
           mode == "brush_showcase_cinematic" ||
           mode == "brush-showcase-cinematic";
}

AnimationProject BrushShowcaseProject::buildProject(
        const std::string& scenePath, const SceneDocument* document,
        const RenderSettings& settings, const NarrationManifest& manifest,
        const std::string& manifestPath) {
    AnimationProject project;
    const Schedule schedule = computeSchedule(manifest);
    // The showcase script has seven sections: Arrival, Sculpting, Weathering,
    // Carving, Painting, Composite and Reveal.
    if (schedule.sections.size() != 7) return project;

    project.name = kProjectName;
    project.description =
        "Cinematic Brush Showcase: a dedicated authored valley sculpted, "
        "weathered, carved, painted, detailed and crowned with a composite "
        "stone arch using real engine brush commands, narrated by measured "
        "anatomical formant speech assets, captioned with timed text overlays "
        "and exported in Maximum quality at 1920x1080 30 FPS H.264/AAC.";
    project.sceneRecipe.sceneType = kSceneTypeId;
    project.sceneRecipe.sceneName = kSceneTitle;
    project.sceneRecipe.worldSize = 256.0f;
    project.sceneRecipe.chunkSize = 16.0f;
    project.sceneRecipe.seed = 0;
    project.sceneRecipe.requiredFeatures = {
        "scene-document-v1", "authored-brush-landscape", "brush-preview",
        "cinematic-camera"};
    if (document) {
        project.sceneRecipe.worldSize = document->worldSize;
        project.sceneRecipe.chunkSize = document->chunkSize;
        project.sceneRecipe.seed = document->seed;
        project.sceneRecipe.sceneConfiguration = document->sceneConfiguration;
        project.sceneRecipe.terrainConfiguration = document->terrainConfiguration;
        project.sceneRecipe.initialEnvironment = document->initialEnvironment;
        project.sceneRecipe.proceduralSeeds = document->proceduralSeeds;
        project.sceneRecipe.materials = document->materials;
        project.sceneRecipe.dependencyVersions = document->dependencyVersions;
        project.sceneRecipe.requiredFeatures = document->requiredFeatures;
        project.sceneRecipe.objects = document->objects;
        project.sceneRecipe.assets = document->assets;
        project.sceneRecipe.dynamicLayers.clear();
        for (const SceneDocumentLayer& layer : document->dynamicLayers) {
            geojson::Value entry = layer.extraFields.isObject()
                                       ? layer.extraFields
                                       : geojson::Value{};
            if (!entry.isObject()) {
                entry = geojson::Value{};
                entry.type = geojson::Value::Type::Object;
            }
            animationJsonSetMember(entry, "layerId",
                                   [&] {
                                       geojson::Value v;
                                       v.type = geojson::Value::Type::String;
                                       v.string = std::to_string(layer.id);
                                       return v;
                                   }());
            animationJsonSetMember(entry, "id",
                                   [&] {
                                       geojson::Value v;
                                       v.type = geojson::Value::Type::Number;
                                       v.number = static_cast<double>(layer.id);
                                       return v;
                                   }());
            animationJsonSetMember(entry, "name",
                                   [&] {
                                       geojson::Value v;
                                       v.type = geojson::Value::Type::String;
                                       v.string = layer.name;
                                       return v;
                                   }());
            animationJsonSetMember(entry, "renderer",
                                   [&] {
                                       geojson::Value v;
                                       v.type = geojson::Value::Type::String;
                                       v.string = layer.renderer;
                                       return v;
                                   }());
            if (!layer.role.empty()) {
                animationJsonSetMember(entry, "role",
                                       [&] {
                                           geojson::Value v;
                                           v.type = geojson::Value::Type::String;
                                           v.string = layer.role;
                                           return v;
                                       }());
            }
            animationJsonSetMember(entry, "enabled", jsonBool(layer.enabled));
            project.sceneRecipe.dynamicLayers.push_back(std::move(entry));
        }
    }
    project.setSceneReference(scenePath, kSceneTitle, 0, kSceneTypeId);
    project.setFrameRate(static_cast<double>(kFrameRate));
    project.durationSeconds = schedule.durationSeconds;
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = kSequenceName;
    seq.durationSeconds = schedule.durationSeconds;
    seq.transition.type = SequenceTransition::Type::Cut;
    seq.overlayLayers.clear();
    seq.renderSettings = settings;
    project.renderSettings = settings;
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;

    const double duration = schedule.durationSeconds;
    auto S = [&](int i) { return schedule.sections[static_cast<size_t>(i)].speechStartSeconds; };
    auto E = [&](int i) { return schedule.sections[static_cast<size_t>(i)].speechEndSeconds; };

    // ── Camera path (Catmull-Rom position/target, linear FOV/roll) ──────
    std::vector<CameraKey> positionKeys, targetKeys;
    std::vector<std::pair<double, float>> fovKeys, rollKeys;
    auto addCameraKey = [&](double t, const glm::vec3& pos, const glm::vec3& target,
                            float fov, float roll) {
        const double st = snapTime(t);
        positionKeys.push_back({st, pos});
        targetKeys.push_back({st, target});
        fovKeys.push_back({st, fov});
        rollKeys.push_back({st, roll});
    };
    addCameraKey(0.0, glm::vec3(38, 25, 66), glm::vec3(0, 4, -12), 50.0f, 0.0f);
    addCameraKey(S(0), glm::vec3(37, 24.5f, 64.5f), glm::vec3(0, 4, -11), 49.5f, 0.0f);
    addCameraKey(S(1), glm::vec3(30, 20, 50), glm::vec3(-3, 5, -4), 46.0f, 0.2f);
    addCameraKey(E(1), glm::vec3(18, 13.5f, 27), glm::vec3(-5, 5.5f, 2), 43.0f, -0.2f);
    addCameraKey(S(2), glm::vec3(22, 15, 15), glm::vec3(9, 7.5f, -6), 42.0f, -0.4f);
    addCameraKey(E(2), glm::vec3(15, 11.5f, 8), glm::vec3(10, 7, -6), 41.0f, 0.0f);
    addCameraKey(S(3), glm::vec3(10, 13, 27), glm::vec3(0, 4.8f, 4), 42.0f, 0.2f);
    addCameraKey(E(3), glm::vec3(7, 14, 24), glm::vec3(0, 4.8f, 4), 42.0f, 0.0f);
    addCameraKey(S(4), glm::vec3(10, 12, 25), glm::vec3(1, 4.8f, 5), 41.0f, -0.1f);
    addCameraKey(E(4), glm::vec3(8, 12.5f, 22), glm::vec3(1, 4.8f, 5), 40.0f, 0.0f);
    addCameraKey(S(5), glm::vec3(17, 11, 10), glm::vec3(19, 5.8f, -9), 40.0f, -0.3f);
    addCameraKey(E(5), glm::vec3(16, 9.5f, 5), glm::vec3(19, 5.8f, -9.5f), 37.0f, 0.0f);
    addCameraKey(S(6), glm::vec3(23, 16, 39), glm::vec3(1, 5, -3), 45.0f, 0.0f);
    addCameraKey(E(6), glm::vec3(31, 21, 57), glm::vec3(-1, 4.5f, -8), 48.0f, 0.0f);
    addCameraKey(duration, glm::vec3(39, 27, 71), glm::vec3(0, 4, -12), 52.0f, 0.0f);

    seq.ensureTrack("camera.position", InterpolationMode::CatmullRom);
    seq.ensureTrack("camera.target", InterpolationMode::CatmullRom);
    seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    seq.ensureTrack("camera.roll", InterpolationMode::Linear);
    AnimationTrack* posTrack = seq.findTrack("camera.position");
    AnimationTrack* targetTrack = seq.findTrack("camera.target");
    AnimationTrack* fovTrack = seq.findTrack("camera.fov");
    AnimationTrack* rollTrack = seq.findTrack("camera.roll");
    posTrack->displayName = "Camera Position";
    targetTrack->displayName = "Camera Target";
    fovTrack->displayName = "Camera FOV";
    rollTrack->displayName = "Camera Roll";
    for (size_t i = 0; i < positionKeys.size(); ++i) {
        posTrack->addKeyframe(positionKeys[i].timeSeconds,
                              AnimationValue::fromVec3(positionKeys[i].value),
                              InterpolationMode::CatmullRom);
        targetTrack->addKeyframe(targetKeys[i].timeSeconds,
                                 AnimationValue::fromVec3(targetKeys[i].value),
                                 InterpolationMode::CatmullRom);
    }
    for (const auto& [time, value] : fovKeys)
        fovTrack->addKeyframe(time, AnimationValue::fromFloat(value), InterpolationMode::Linear);
    for (const auto& [time, value] : rollKeys)
        rollTrack->addKeyframe(time, AnimationValue::fromFloat(value), InterpolationMode::Linear);

    // ── Deterministic environment / warm final reveal ───────────────────
    addConstantFloat(seq, "environment.season", "Season (Summer)", 1.0f, duration);
    addConstantFloat(seq, "environment.timeOfDay", "Time Of Day (Afternoon)", 3.0f, duration);
    addConstantFloat(seq, "environment.weatherPreset", "Weather (Partly Cloudy)", 1.0f, duration);
    addLinearFloat(seq, "environment.sunAzimuth", "Sun Azimuth",
                   {{0.0, 220.0f}, {snapTime(S(6)), 220.0f},
                    {snapTime(E(6)), 231.0f}, {duration, 234.0f}});
    addLinearFloat(seq, "environment.sunElevation", "Sun Elevation",
                   {{0.0, 35.7f}, {snapTime(S(6)), 34.5f},
                    {snapTime(E(6)), 27.5f}, {duration, 25.0f}});
    addLinearFloat(seq, "environment.sky.warmth", "Sky Warmth",
                   {{0.0, 0.12f}, {snapTime(S(6)), 0.16f}, {duration, 0.38f}});
    addLinearColor(seq, "environment.sky.horizonColor", "Sky Horizon Color",
                   {{0.0, glm::vec3(0.56f, 0.72f, 0.88f)},
                    {snapTime(S(6)), glm::vec3(0.58f, 0.72f, 0.86f)},
                    {duration, glm::vec3(0.84f, 0.67f, 0.54f)}});
    addLinearColor(seq, "environment.sky.zenithColor", "Sky Zenith Color",
                   {{0.0, glm::vec3(0.06f, 0.18f, 0.46f)},
                    {duration, glm::vec3(0.10f, 0.20f, 0.42f)}});
    addLinearFloat(seq, "environment.atmosphere.density", "Fog Density",
                   {{0.0, 0.00018f}, {snapTime(S(6)), 0.00020f},
                    {duration, 0.00027f}});
    addLinearFloat(seq, "environment.atmosphere.distanceDensity", "Distance Haze",
                   {{0.0, 0.00004f}, {duration, 0.000065f}});
    addLinearColor(seq, "environment.atmosphere.color", "Fog Color",
                   {{0.0, glm::vec3(0.58f, 0.72f, 0.88f)},
                    {snapTime(S(6)), glm::vec3(0.60f, 0.72f, 0.86f)},
                    {duration, glm::vec3(0.76f, 0.69f, 0.62f)}});
    addLinearFloat(seq, "environment.atmosphere.scattering", "Atmosphere Scattering",
                   {{0.0, 1.0f}, {snapTime(S(6)), 1.02f}, {duration, 1.14f}});
    addLinearFloat(seq, "environment.clouds.coverage", "Cloud Low Coverage",
                   {{0.0, 0.38f}, {snapTime(S(6)), 0.40f}, {duration, 0.47f}});
    addLinearFloat(seq, "environment.clouds.midCoverage", "Cloud Mid Coverage",
                   {{0.0, 0.28f}, {snapTime(S(6)), 0.30f}, {duration, 0.35f}});
    addLinearFloat(seq, "environment.clouds.highCoverage", "Cloud High Coverage",
                   {{0.0, 0.18f}, {snapTime(S(6)), 0.20f}, {duration, 0.26f}});
    addLinearFloat(seq, "environment.clouds.timeScale", "Cloud Time Scale",
                   {{0.0, 0.38f}, {duration, 0.56f}});
    addLinearFloat(seq, "environment.clouds.windResponse", "Cloud Wind Response",
                   {{0.0, 2.0f}, {duration, 2.4f}});
    addLinearFloat(seq, "environment.clouds.exposure", "Cloud Exposure",
                   {{0.0, 1.03f}, {duration, 1.09f}});
    addConstantFloat(seq, "environment.clouds.densityScale", "Cloud Density Scale",
                     1.0f, duration);
    addLinearFloat(seq, "environment.wind.speed", "Wind Speed",
                   {{0.0, 0.65f}, {duration, 0.95f}});
    addLinearFloat(seq, "environment.wind.amplitude", "Wind Amplitude",
                   {{0.0, 2.8f}, {duration, 4.0f}});

    {
        geojson::Value simWeather;
        simWeather.type = geojson::Value::Type::Object;
        animationJsonSetMember(simWeather, "enabled", jsonBool(true));
        animationJsonSetMember(simWeather, "preset", jsonNumber(1.0));
        animationJsonSetMember(simWeather, "season", jsonNumber(1.0));
        animationJsonSetMember(simWeather, "timeOfDay", jsonNumber(3.0));
        animationJsonSetMember(simWeather, "snow", jsonNumber(0.0));
        animationJsonSetMember(simWeather, "temperatureC", jsonNumber(23.0));
        project.simulation.weather = simWeather;
        geojson::Value simSnow;
        simSnow.type = geojson::Value::Type::Object;
        animationJsonSetMember(simSnow, "enabled", jsonBool(false));
        animationJsonSetMember(simSnow, "amount", jsonNumber(0.0));
        project.simulation.snow = simSnow;
    }

    // ── Commands and synchronized brush-preview events ──────────────────
    std::vector<PreviewEvent> previewEvents;
    PreviewState initialPreview;
    pushPreviewEvent(previewEvents, 0.0, initialPreview);

    auto pushBrushPreview = [&](double t, const BrushEntry& entry, bool enabled) {
        pushPreviewEvent(previewEvents, t, previewStateFromEntry(entry, enabled));
    };
    auto addCommand = [&](AnimationCommand cmd, const std::string& id,
                          const std::string& dependency, double t) {
        const int frame = sampleFrame(t);
        cmd.id = id;
        cmd.frameIndex = frame;
        cmd.timeSeconds = static_cast<double>(frame) /
                          static_cast<double>(kFrameRate);
        if (!dependency.empty()) cmd.dependencies.push_back(dependency);
        std::string commandError;
        project.commandLog.add(std::move(cmd), &commandError);
    };
    auto makeFalloff = [&](const std::string& brushId, const BrushEntry& e,
                           double t, int64_t frame) {
        AnimationCommand cmd = AnimationCommandFactory::setBrushFalloff(
            brushId, e.minSize, e.useEffect, e.effectType, e.effectAmplitude,
            e.effectFrequency, t, frame, 0);
        setParam(cmd.parameters, "effectThreshold", jsonNumber(e.effectThreshold));
        setParam(cmd.parameters, "effectCellSize", jsonNumber(e.effectCellSize));
        return cmd;
    };

    // 02 Sculpt: soft sphere ADD with two falloff resolutions.
    {
        const SectionTiming& sec = schedule.sections[1];
        const std::string brushId = "sculpt_round";
        BrushEntry entry = makeSphereEntry(0, 3, glm::vec3(-13.5f, 6.4f, 0.5f),
                                           glm::vec3(7.0f, 4.2f, 7.0f), 2.0f,
                                           false, 0, 0.0f, 0.11f);
        const double createT = sec.speechStartSeconds + 0.12;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        struct Stamp { double offset; glm::vec3 pos; glm::vec3 scale; };
        const Stamp stamps[] = {
            {0.62, glm::vec3(-13.5f, 6.4f, 0.5f), glm::vec3(7.0f, 4.2f, 7.0f)},
            {1.08, glm::vec3(-7.0f, 6.8f, 4.0f), glm::vec3(7.8f, 4.6f, 7.8f)},
            {1.54, glm::vec3(-0.5f, 6.6f, 5.0f), glm::vec3(7.2f, 4.4f, 7.2f)},
            {2.00, glm::vec3(4.5f, 5.6f, 5.0f), glm::vec3(5.8f, 3.5f, 5.8f)},
        };
        int index = 0;
        bool falloffAdded = false;
        for (const Stamp& s : stamps) {
            ++index;
            entry.translate = s.pos;
            entry.scale = s.scale;
            if (index > 1) {
                const double moveT = sec.speechStartSeconds + s.offset;
                addCommand(AnimationCommandFactory::moveBrush(
                               brushId, entry.translate, moveT,
                               sampleFrame(moveT), 0),
                           brushId + "_move_" + std::to_string(index),
                           brushId + "_create", moveT);
            }
            if (!falloffAdded && index == 2) {
                falloffAdded = true;
                const double fallT = sec.speechStartSeconds + 0.42;
                entry.minSize = 1.4f;
                addCommand(makeFalloff(brushId, entry, fallT, sampleFrame(fallT)),
                           brushId + "_falloff", brushId + "_create", fallT);
                pushBrushPreview(fallT, entry, true);
            }
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            entry.scale = s.scale;
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        const double removeT = sec.speechStartSeconds + 2.42;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }

    // 03 Weathering: smooth octahedron -> ridged-noise pyramid in warm rock.
    {
        const SectionTiming& sec = schedule.sections[2];
        const std::string brushId = "weather_spur";
        BrushEntry entry = makePrimitiveEntry(3, 0, 25,
                                              glm::vec3(11.0f, 8.0f, -9.0f),
                                              glm::vec3(4.5f, 8.0f, 4.5f), 2.0f,
                                              false, 0, 0.0f, 0.18f);
        const double createT = sec.speechStartSeconds + 0.12;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        const double smoothT = sec.speechStartSeconds + 0.46;
        pushBrushPreview(smoothT, entry, true);
        addCommand(AnimationCommandFactory::applyBrush(
                       brushId, entry, entry.translate, smoothT,
                       sampleFrame(smoothT), 0, deterministicSeed(brushId, 0)),
                   brushId + "_apply_smooth", brushId + "_create", smoothT);

        entry.minSize = 1.4f;
        entry.useEffect = true;
        entry.effectType = 4;  // RidgedNoiseDistort
        entry.effectAmplitude = 1.7f;
        entry.effectFrequency = 0.18f;
        entry.effectThreshold = 0.1f;
        entry.effectCellSize = 3.0f;
        entry.effectContrast = 1.15f;
        const double falloffT = sec.speechStartSeconds + 0.76;
        addCommand(makeFalloff(brushId, entry, falloffT, sampleFrame(falloffT)),
                   brushId + "_falloff", brushId + "_create", falloffT);
        pushBrushPreview(falloffT, entry, true);

        entry.sdfType = 4;  // Pyramid
        const double opT = sec.speechStartSeconds + 0.86;
        addCommand(AnimationCommandFactory::setBrushOperation(
                       brushId, 0, 0, opT, sampleFrame(opT), 0),
                   brushId + "_operation", brushId + "_create", opT);
        pushBrushPreview(opT, entry, true);

        entry.materialIndex = 15;
        const double materialT = sec.speechStartSeconds + 0.94;
        addCommand(AnimationCommandFactory::setBrushMaterial(
                       brushId, 15, entry.hsv, entry.opacity, materialT,
                       sampleFrame(materialT), 0),
                   brushId + "_material", brushId + "_create", materialT);
        pushBrushPreview(materialT, entry, true);

        struct Stamp { double offset; glm::vec3 pos; glm::vec3 scale; };
        const Stamp stamps[] = {
            {1.30, glm::vec3(10.2f, 7.6f, -7.8f), glm::vec3(4.2f, 7.2f, 4.2f)},
            {1.85, glm::vec3(11.5f, 6.6f, -4.5f), glm::vec3(3.6f, 5.5f, 3.6f)},
        };
        int index = 0;
        for (const Stamp& s : stamps) {
            ++index;
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            entry.scale = s.scale;
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       brushId + "_move_" + std::to_string(index),
                       brushId + "_create", t);
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        const double removeT = sec.speechStartSeconds + 2.25;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }

    // 04 Carving: tapered capsule REMOVE opens the winding channel.
    {
        const SectionTiming& sec = schedule.sections[3];
        const std::string brushId = "carve_capsule";
        BrushEntry entry = makePrimitiveEntry(9, 0, 15,
                                              glm::vec3(-7.5f, 5.4f, 8.0f),
                                              glm::vec3(1.0f), 1.6f, false, 0,
                                              0.0f, 0.12f);
        entry.capsuleA = glm::vec3(0.0f, 0.0f, -4.5f);
        entry.capsuleB = glm::vec3(0.0f, 0.0f, 4.5f);
        entry.taperedCapsuleRadii = glm::vec2(2.9f, 2.7f);
        entry.capsuleRadius = 2.8f;
        entry.yaw = 75.0f;
        entry.rot = glm::angleAxis(glm::radians(entry.yaw), glm::vec3(0, 1, 0));
        const double createT = sec.speechStartSeconds + 0.12;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        entry.brushMode = 1;  // REMOVE
        const double opT = sec.speechStartSeconds + 0.36;
        addCommand(AnimationCommandFactory::setBrushOperation(
                       brushId, 1, 0, opT, sampleFrame(opT), 0),
                   brushId + "_operation", brushId + "_create", opT);
        pushBrushPreview(opT, entry, true);

        entry.materialIndex = 15;
        const double materialT = sec.speechStartSeconds + 0.46;
        addCommand(AnimationCommandFactory::setBrushMaterial(
                       brushId, 15, entry.hsv, entry.opacity, materialT,
                       sampleFrame(materialT), 0),
                   brushId + "_material", brushId + "_create", materialT);
        pushBrushPreview(materialT, entry, true);

        struct Stamp { double offset; glm::vec3 pos; float yaw; glm::vec2 radii; };
        const Stamp stamps[] = {
            {0.74, glm::vec3(-7.5f, 5.4f, 8.0f), 75.0f, glm::vec2(2.9f, 2.7f)},
            {1.32, glm::vec3(-0.5f, 5.2f, 5.5f), 60.0f, glm::vec2(2.8f, 2.6f)},
            {1.95, glm::vec3(6.0f, 4.7f, 3.8f), 45.0f, glm::vec2(2.7f, 2.4f)},
        };
        int index = 0;
        for (const Stamp& s : stamps) {
            ++index;
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            entry.yaw = s.yaw;
            entry.rot = glm::angleAxis(glm::radians(s.yaw), glm::vec3(0, 1, 0));
            entry.taperedCapsuleRadii = s.radii;
            const std::string moveName = brushId + "_move_" + std::to_string(index);
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       moveName, brushId + "_create", t);
            if (index > 1) {
                addCommand(AnimationCommandFactory::rotateBrush(
                               brushId, s.yaw, 0.0f, 0.0f, t,
                               sampleFrame(t), 0),
                           brushId + "_rotate_" + std::to_string(index),
                           moveName, t);
            }
            pushBrushPreview(t, entry, true);
            const std::string dep = index > 1
                ? brushId + "_rotate_" + std::to_string(index) : moveName;
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index), dep, t);
        }
        const double removeT = sec.speechStartSeconds + 2.38;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }

    // 05 Painting: soft sphere PAINT lays sand then moss, then a box PAINT
    // brush cycles fresh stone materials across the banks.
    {
        const SectionTiming& sec = schedule.sections[4];
        const std::string brushId = "paint_soft";
        BrushEntry entry = makeSphereEntry(2, 8, glm::vec3(5.5f, 5.0f, 10.0f),
                                           glm::vec3(3.2f, 2.2f, 3.2f), 1.3f,
                                           false, 0, 0.0f, 0.15f);
        const double createT = sec.speechStartSeconds + 0.10;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        struct Stamp { double offset; glm::vec3 pos; };
        const Stamp sandStamps[] = {
            {0.30, glm::vec3(5.5f, 5.0f, 10.0f)},
            {0.55, glm::vec3(10.0f, 4.8f, 7.0f)},
        };
        int index = 0;
        for (const Stamp& s : sandStamps) {
            ++index;
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       brushId + "_move_" + std::to_string(index),
                       brushId + "_create", t);
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        entry.materialIndex = 74;  // Rock_Moss_001
        const double materialT = sec.speechStartSeconds + 0.74;
        addCommand(AnimationCommandFactory::setBrushMaterial(
                       brushId, 74, entry.hsv, entry.opacity, materialT,
                       sampleFrame(materialT), 0),
                   brushId + "_material_moss", brushId + "_create", materialT);
        pushBrushPreview(materialT, entry, true);

        const Stamp mossStamps[] = {
            {0.90, glm::vec3(-6.0f, 5.2f, 10.0f)},
            {1.14, glm::vec3(-2.0f, 5.2f, 7.0f)},
        };
        for (const Stamp& s : mossStamps) {
            ++index;
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       brushId + "_move_" + std::to_string(index),
                       brushId + "_create", t);
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        const double paintRemoveT = sec.speechStartSeconds + 1.30;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, paintRemoveT, sampleFrame(paintRemoveT), 0),
                   brushId + "_remove", brushId + "_create", paintRemoveT);
        pushBrushPreview(paintRemoveT, entry, false);
    }
    {
        const SectionTiming& sec = schedule.sections[4];
        const std::string brushId = "materials_box";
        BrushEntry entry = makePrimitiveEntry(1, 2, 15,
                                              glm::vec3(10.0f, 4.9f, 9.0f),
                                              glm::vec3(3.4f, 1.8f, 3.2f), 1.2f,
                                              false, 0, 0.0f, 0.15f);
        const double createT = sec.speechStartSeconds + 1.36;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        struct MaterialStep { double materialTime; double stampTime; int material; glm::vec3 pos; };
        const MaterialStep steps[] = {
            {1.44, 1.52, 15, glm::vec3(10.0f, 4.9f, 9.0f)},
            {1.66, 1.74, 25, glm::vec3(14.0f, 4.9f, 6.0f)},
            {1.88, 1.96, 0, glm::vec3(9.2f, 4.9f, 3.8f)},
            {2.10, 2.18, 49, glm::vec3(13.8f, 4.9f, 2.8f)},
        };
        int index = 0;
        for (const MaterialStep& step : steps) {
            ++index;
            const double materialT = sec.speechStartSeconds + step.materialTime;
            entry.materialIndex = step.material;
            addCommand(AnimationCommandFactory::setBrushMaterial(
                           brushId, step.material, entry.hsv, entry.opacity,
                           materialT, sampleFrame(materialT), 0),
                       brushId + "_material_" + std::to_string(index),
                       brushId + "_create", materialT);
            pushBrushPreview(materialT, entry, true);
            entry.translate = step.pos;
            const double t = sec.speechStartSeconds + step.stampTime;
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       brushId + "_move_" + std::to_string(index),
                       brushId + "_create", t);
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        const double removeT = sec.speechStartSeconds + 2.38;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }

    // 06 Composite arch: smooth union of standing torus + two pillar boxes,
    // with the below-ground half removed by a subtraction box. A fine ridged
    // octahedron brush then adds detail rocks around the arch and banks.
    {
        const SectionTiming& sec = schedule.sections[5];
        const std::string brushId = "arch_composite";
        CompositeBrush composite;
        CompositePrimitive ring;
        ring.sdfType = 5;  // torus
        ring.materialIndex = 0;
        ring.scale = glm::vec3(1.0f);
        ring.translate = glm::vec3(19.0f, 4.6f, -10.0f);
        ring.rot = glm::angleAxis(glm::radians(90.0f), glm::vec3(1, 0, 0));
        ring.minSize = 1.0f;
        ring.torusRadii = glm::vec2(4.2f, 1.05f);
        const uint32_t prRing = composite.addPrimitive(ring);

        CompositePrimitive pillarL;
        pillarL.sdfType = 1;  // box
        pillarL.materialIndex = 0;
        pillarL.scale = glm::vec3(1.1f, 1.8f, 1.3f);
        pillarL.translate = glm::vec3(14.8f, 5.3f, -10.0f);
        pillarL.minSize = 1.0f;
        const uint32_t prPillarL = composite.addPrimitive(pillarL);

        CompositePrimitive pillarR = pillarL;
        pillarR.translate = glm::vec3(23.2f, 5.3f, -10.0f);
        const uint32_t prPillarR = composite.addPrimitive(pillarR);

        CompositePrimitive cut;
        cut.sdfType = 1;
        cut.materialIndex = 0;
        cut.scale = glm::vec3(8.0f, 3.5f, 3.0f);
        cut.translate = glm::vec3(19.0f, 0.5f, -10.0f);
        cut.minSize = 1.0f;
        const uint32_t prCut = composite.addPrimitive(cut);

        SmoothOperationParameters smooth;
        smooth.k = 0.45f;
        const BrushOperand union1Operands[] = {
            BrushOperand::primitive(prRing),
            BrushOperand::primitive(prPillarL)};
        const uint32_t opUnion1 = composite.addOperation(
            CompositeOperationType::SmoothUnion, union1Operands, smooth);
        const BrushOperand union2Operands[] = {
            BrushOperand::operation(opUnion1),
            BrushOperand::primitive(prPillarR)};
        const uint32_t opUnion2 = composite.addOperation(
            CompositeOperationType::SmoothUnion, union2Operands, smooth);
        const BrushOperand cutOperands[] = {
            BrushOperand::operation(opUnion2),
            BrushOperand::primitive(prCut)};
        const uint32_t opRoot = composite.addOperation(
            CompositeOperationType::Subtraction, cutOperands,
            SubtractionParameters{});
        composite.setRoot(BrushOperand::operation(opRoot));

        BrushEntry entry;
        entry.sdfType = 5;
        entry.brushMode = 0;
        entry.targetLayer = 0;
        entry.materialIndex = 0;
        entry.scale = glm::vec3(1.0f);
        entry.translate = glm::vec3(19.0f, 4.6f, -10.0f);
        entry.rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        entry.minSize = 1.0f;
        entry.opacity = 0.62f;
        entry.hsv = glm::vec3(0.0f, 0.5f, 0.5f);
        entry.renderEnabled = true;
        entry.useComposite = true;
        entry.composite = composite;

        const double createT = sec.speechStartSeconds + 0.10;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        const double opT = sec.speechStartSeconds + 0.32;
        addCommand(AnimationCommandFactory::setBrushOperation(
                       brushId, 0, 0, opT, sampleFrame(opT), 0),
                   brushId + "_operation", brushId + "_create", opT);
        pushBrushPreview(opT, entry, true);

        const double materialT = sec.speechStartSeconds + 0.42;
        addCommand(AnimationCommandFactory::setBrushMaterial(
                       brushId, 0, entry.hsv, entry.opacity, materialT,
                       sampleFrame(materialT), 0),
                   brushId + "_material", brushId + "_create", materialT);
        pushBrushPreview(materialT, entry, true);

        const double applyT = sec.speechStartSeconds + 1.10;
        pushBrushPreview(applyT, entry, true);
        addCommand(AnimationCommandFactory::applyBrush(
                       brushId, entry, entry.translate, applyT,
                       sampleFrame(applyT), 0, deterministicSeed(brushId, 0)),
                   brushId + "_apply_01", brushId + "_create", applyT);

        const double removeT = sec.speechStartSeconds + 1.26;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }
    {
        const SectionTiming& sec = schedule.sections[5];
        const std::string brushId = "detail_rock";
        BrushEntry entry = makePrimitiveEntry(3, 0, 25,
                                              glm::vec3(14.0f, 5.2f, -7.4f),
                                              glm::vec3(2.2f, 2.2f, 2.2f), 1.4f,
                                              false, 0, 0.0f, 0.35f);
        const double createT = sec.speechStartSeconds + 1.32;
        addCommand(AnimationCommandFactory::createBrush(
                       brushId, entry, createT, sampleFrame(createT), 0),
                   brushId + "_create", "", createT);
        pushBrushPreview(createT, entry, true);

        entry.minSize = 0.8f;
        entry.useEffect = true;
        entry.effectType = 4;  // RidgedNoiseDistort
        entry.effectAmplitude = 0.85f;
        entry.effectFrequency = 0.35f;
        entry.effectThreshold = 0.1f;
        entry.effectCellSize = 2.5f;
        entry.effectContrast = 1.2f;
        const double falloffT = sec.speechStartSeconds + 1.50;
        addCommand(makeFalloff(brushId, entry, falloffT, sampleFrame(falloffT)),
                   brushId + "_falloff", brushId + "_create", falloffT);
        pushBrushPreview(falloffT, entry, true);

        entry.materialIndex = 15;
        const double materialT = sec.speechStartSeconds + 1.58;
        addCommand(AnimationCommandFactory::setBrushMaterial(
                       brushId, 15, entry.hsv, entry.opacity, materialT,
                       sampleFrame(materialT), 0),
                   brushId + "_material", brushId + "_create", materialT);
        pushBrushPreview(materialT, entry, true);

        struct Stamp { double offset; glm::vec3 pos; glm::vec3 scale; };
        const Stamp stamps[] = {
            {1.70, glm::vec3(14.0f, 5.2f, -7.4f), glm::vec3(2.2f, 2.2f, 2.2f)},
            {1.98, glm::vec3(24.0f, 5.2f, -7.8f), glm::vec3(2.0f, 2.0f, 2.0f)},
            {2.26, glm::vec3(23.8f, 5.2f, -12.0f), glm::vec3(1.8f, 1.8f, 1.8f)},
            {2.54, glm::vec3(14.2f, 5.2f, -11.8f), glm::vec3(1.7f, 1.7f, 1.7f)},
        };
        int index = 0;
        for (const Stamp& s : stamps) {
            ++index;
            const double t = sec.speechStartSeconds + s.offset;
            entry.translate = s.pos;
            addCommand(AnimationCommandFactory::moveBrush(
                           brushId, entry.translate, t, sampleFrame(t), 0),
                       brushId + "_move_" + std::to_string(index),
                       brushId + "_create", t);
            entry.scale = s.scale;
            addCommand(AnimationCommandFactory::scaleBrush(
                           brushId, entry.scale, t, sampleFrame(t), 0),
                       brushId + "_scale_" + std::to_string(index),
                       brushId + "_create", t);
            pushBrushPreview(t, entry, true);
            addCommand(AnimationCommandFactory::applyBrush(
                           brushId, entry, entry.translate, t,
                           sampleFrame(t), 0, deterministicSeed(brushId, index)),
                       brushId + "_apply_" + std::to_string(index),
                       brushId + "_create", t);
        }
        const double removeT = sec.speechStartSeconds + 2.72;
        addCommand(AnimationCommandFactory::removeBrush(
                       brushId, removeT, sampleFrame(removeT), 0),
                   brushId + "_remove", brushId + "_create", removeT);
        pushBrushPreview(removeT, entry, false);
    }

    addPreviewTracks(seq, previewEvents);

    // ── Timed text overlays: title card + concise section captions ──────
    const double titleEnd = std::max(3.2, S(1) - 0.25);
    seq.overlayLayers.push_back(makeTextOverlay(
        "title_main", "Title", "BRUSH SHOWCASE",
        "assets/fonts/Rajdhani-SemiBold.ttf", 84.0f, 88.0f, 110.0f, 882.0f,
        glm::vec4(0.99f, 0.96f, 0.88f, 1.0f), 0.0, titleEnd, 0.45f, 0.50f));
    seq.overlayLayers.push_back(makeTextOverlay(
        "title_sub", "Title Subtitle",
        "REAL BRUSHES  |  REAL MATERIALS  |  ONE VALLEY",
        "assets/fonts/Rajdhani-Medium.ttf", 27.0f, 30.0f, 112.0f, 828.0f,
        glm::vec4(0.93f, 0.89f, 0.79f, 0.96f), 0.0, titleEnd, 0.55f, 0.50f));
    for (size_t i = 0; i < schedule.sections.size(); ++i) {
        const SectionTiming& sec = schedule.sections[i];
        const double start = std::max(0.0, sec.speechStartSeconds - 0.15);
        const double end = std::min(duration - 0.05, sec.speechEndSeconds + 0.35);
        seq.overlayLayers.push_back(makeTextOverlay(
            "caption_" + sec.id + "_heading", sec.section + " Heading",
            sec.caption, "assets/fonts/Rajdhani-SemiBold.ttf", 44.0f, 48.0f,
            110.0f, 150.0f, glm::vec4(1.0f, 0.96f, 0.88f, 1.0f), start, end,
            0.30f, 0.35f));
        seq.overlayLayers.push_back(makeTextOverlay(
            "caption_" + sec.id + "_sub", sec.section + " Subtitle",
            sec.captionLine2, "assets/fonts/Rajdhani-Medium.ttf", 27.0f, 30.0f,
            112.0f, 104.0f, glm::vec4(0.93f, 0.89f, 0.79f, 0.95f), start, end,
            0.35f, 0.40f));
    }

    // ── Measured narration audio + speech tracks ────────────────────────
    project.audioTracks.clear();
    AudioTrack audioTrack;
    audioTrack.name = "Narration";
    audioTrack.gain = 1.0f;
    audioTrack.muted = false;
    project.speechTracks.clear();
    SpeechTrack speechTrack;
    speechTrack.name = "Narration";
    speechTrack.muted = false;

    project.assetManifest().ensure("voice.manifest", "narration-manifest",
                                   manifestPath);
    project.assetManifest().ensure("voice.profile", "voice-profile",
                                   manifest.voiceProfilePath);
    for (size_t i = 0; i < manifest.segments.size(); ++i) {
        const NarrationSegment& seg = manifest.segments[i];
        const SectionTiming& sec = schedule.sections[i];
        VoiceExpression expression = VoiceExpression::Neutral;
        voiceExpressionFromKey(seg.expression.c_str(), expression);

        SpeechClip clip;
        clip.id = "speech_" + seg.id;
        clip.participantIndex = 0u;
        clip.text = seg.text;
        clip.voiceProfileId = manifest.voiceProfileId;
        clip.language = "en";
        clip.provider = seg.provider;
        clip.audioPath = seg.wavPath;
        clip.startTime = sec.speechStartSeconds;
        clip.duration = seg.durationSeconds;
        clip.expression = expression;
        clip.timing = seg.timing;
        clip.cacheHit = false;
        clip.synthesisLatencyMs = 0.0;
        clip.visemeIntensity = 1.0f;
        speechTrack.clips.push_back(std::move(clip));

        AudioClip audio;
        audio.name = std::filesystem::path(seg.wavPath).filename().string();
        audio.path = seg.wavPath;
        audio.startTime = sec.speechStartSeconds;
        audio.trimStart = 0.0;
        audio.trimEnd = seg.durationSeconds;
        audio.volume = 1.0f;
        audio.fadeIn = 0.015f;
        audio.fadeOut = 0.035f;
        audio.duration = seg.durationSeconds;
        audioTrack.clips.push_back(std::move(audio));

        project.assetManifest().ensure(
            "voice.timing." + seg.id, "voice-timing", seg.timingPath);
        project.assetManifest().ensure(
            "voice.clip." + seg.id, "audio", seg.wavPath);
    }
    project.audioTracks.push_back(std::move(audioTrack));
    project.speechTracks.push_back(std::move(speechTrack));

    std::stable_sort(project.assetManifest().assets.begin(),
                     project.assetManifest().assets.end(),
                     [](const AnimationAsset& a, const AnimationAsset& b) {
                         if (a.key != b.key) return a.key < b.key;
                         return a.path < b.path;
                     });
    project.activeSequenceIndex = 0;
    return project;
}

AnimationProject BrushShowcaseProject::buildProjectFromAssets(
        const std::string& scenePath, const SceneDocument* document,
        const RenderSettings& settings, const std::string& manifestPath,
        std::string* error) {
    NarrationManifest manifest;
    if (!loadNarrationManifest(manifestPath, manifest, error))
        return AnimationProject{};
    AnimationProject project =
        buildProject(scenePath, document, settings, manifest, manifestPath);
    std::string validationError;
    if (project.sequences.empty() || !project.validate(&validationError)) {
        if (error) *error = validationError.empty()
            ? "brush showcase project build failed" : validationError;
        return AnimationProject{};
    }
    return project;
}

std::string BrushShowcaseProject::buildSrt(const AnimationProject& project) {
    struct Cue {
        double start = 0.0;
        double end = 0.0;
        std::string text;
    };
    std::vector<Cue> cues;
    for (const SpeechTrack& track : project.speechTracks) {
        for (const SpeechClip& clip : track.clips) {
            if (clip.text.empty() || !(clip.duration > 0.0)) continue;
            Cue cue;
            cue.start = clip.startTime;
            cue.end = clip.startTime + clip.duration;
            cue.text = clip.text;
            cues.push_back(std::move(cue));
        }
    }
    std::stable_sort(cues.begin(), cues.end(),
                     [](const Cue& a, const Cue& b) {
                         return a.start < b.start;
                     });
    std::ostringstream out;
    for (size_t i = 0; i < cues.size(); ++i) {
        out << (i + 1) << '\n'
            << formatSrtTime(cues[i].start) << " --> "
            << formatSrtTime(cues[i].end) << '\n'
            << cues[i].text << "\n\n";
    }
    return out.str();
}

bool BrushShowcaseProject::writeSrt(const AnimationProject& project,
                                    const std::string& path,
                                    std::string* error) {
    if (path.empty()) {
        if (error) *error = "SRT output path is empty";
        return false;
    }
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        if (error) *error = "cannot write SRT file: " + path;
        return false;
    }
    out << buildSrt(project);
    if (!out) {
        if (error) *error = "failed writing SRT file: " + path;
        return false;
    }
    return true;
}

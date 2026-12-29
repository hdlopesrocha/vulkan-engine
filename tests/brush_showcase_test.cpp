// CPU contract test for the Brush Showcase cinematic: authored scene document,
// anatomical narration manifest/WAV assets, measured timeline, deterministic
// Animation Studio project/brush command log, synchronized preview tracks,
// timed caption overlays, audio/speech tracks, SRT generation, command replay
// and render settings. No Vulkan device, window or app build is required.
//
// Build/run: scripts/test_brush_showcase.sh

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/app/controllers/BrushShowcaseProject.hpp"
#include "src/core/animation/AnimationCpuSceneHost.hpp"
#include "src/core/animation/AnimationCommandRuntime.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/voice/SpeechTimingJson.hpp"
#include "src/core/voice/WavCodec.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushValidation.hpp"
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

bool near(double a, double b, double eps = 1.0e-3) {
    return std::fabs(a - b) <= eps;
}

int sampleFrame(double seconds) {
    return static_cast<int>(std::llround(seconds * BrushShowcaseProject::kFrameRate));
}

std::string jsonStringOf(const geojson::Value& v) {
    return animationJsonString(v);
}

std::string readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

struct SrtCue {
    double start = 0.0;
    double end = 0.0;
    std::string text;
};

double parseSrtTime(const std::string& text) {
    int h = 0, m = 0, s = 0, ms = 0;
    if (std::sscanf(text.c_str(), "%d:%d:%d,%d", &h, &m, &s, &ms) != 4)
        return -1.0;
    return h * 3600.0 + m * 60.0 + s + ms / 1000.0;
}

std::vector<SrtCue> parseSrt(const std::string& srt) {
    std::vector<SrtCue> cues;
    std::istringstream in(srt);
    std::string line;
    std::vector<std::string> lines;
    while (std::getline(in, line)) lines.push_back(line);
    for (size_t i = 0; i < lines.size();) {
        if (lines[i].empty()) { ++i; continue; }
        int index = 0;
        if (!lines[i].empty() && std::isdigit(static_cast<unsigned char>(lines[i][0])) &&
            std::sscanf(lines[i].c_str(), "%d", &index) == 1) {
            ++i;
            if (i >= lines.size()) break;
            const std::string& times = lines[i++];
            const size_t arrow = times.find(" --> ");
            if (arrow == std::string::npos) break;
            SrtCue cue;
            cue.start = parseSrtTime(times.substr(0, arrow));
            cue.end = parseSrtTime(times.substr(arrow + 5));
            std::string text;
            while (i < lines.size() && !lines[i].empty()) {
                if (!text.empty()) text += '\n';
                text += lines[i++];
            }
            cue.text = text;
            cues.push_back(std::move(cue));
        } else {
            ++i;
        }
    }
    return cues;
}

float evalFloat(const AnimationSequence& seq, const char* id, double t) {
    AnimationValue v;
    if (!seq.evaluateTrack(id, t, v)) return -99999.0f;
    return v.component(0);
}

bool evalBool(const AnimationSequence& seq, const char* id, double t) {
    AnimationValue v;
    if (!seq.evaluateTrack(id, t, v)) return false;
    return v.boolValue();
}

int evalInt(const AnimationSequence& seq, const char* id, double t) {
    AnimationValue v;
    if (!seq.evaluateTrack(id, t, v)) return -99999;
    return v.intValue();
}

glm::vec3 evalVec3(const AnimationSequence& seq, const char* id, double t) {
    AnimationValue v;
    if (!seq.evaluateTrack(id, t, v)) return glm::vec3(-99999.0f);
    return v.vec3();
}

bool allOverridesMinusOne(const RenderSettings& rs) {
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
    check(library.loadBuiltins(&error), "scene library loads: " + error);
    const SceneDocument* doc = library.findByType("brush-showcase");
    check(doc != nullptr, "brush-showcase scene document present");
    if (!doc) return;

    std::string validationError;
    check(doc->validate(&validationError),
          "scene document validates: " + validationError);
    check(!doc->containsForbiddenState(),
          "scene document stores no generated octree/GPU state");
    check(doc->sceneType == BrushShowcaseProject::kSceneTypeId &&
              doc->sceneName == BrushShowcaseProject::kSceneTitle &&
              doc->displayName == "Brush Showcase",
          "scene identity/presentation matches the showcase");
    check(doc->worldSize == 256.0f && doc->chunkSize == 16.0f &&
              near(doc->configFloat("painterScale", 0.0f), 0.1f, 1e-5f),
          "scene bounds and 0.1 triplanar painter scale (10 m cycle)");
    const geojson::Value* waterBlock = doc->initialEnvironment.isObject()
        ? animationJsonMember(doc->initialEnvironment, "surfaceWater") : nullptr;
    const geojson::Value* waterEnabled = waterBlock
        ? animationJsonMember(*waterBlock, "enabled") : nullptr;
    check(waterEnabled &&
              waterEnabled->type == geojson::Value::Type::Bool &&
              !waterEnabled->boolean,
          "scene authors surface water disabled (dry valley)");
    check(!doc->weatherProfile.enabled,
          "scene disables the weather-profile driver so explicit animation tracks own the look");
    check(doc->objects.size() == 18,
          "scene authors 18 real SDF objects (" +
              std::to_string(doc->objects.size()) + ")");
    check(doc->dynamicLayers.empty(), "scene uses only the solid base layer");
    std::set<int> materials;
    bool allObjectBrushesValid = true;
    for (const geojson::Value& object : doc->objects) {
        if (!object.isObject()) { allObjectBrushesValid = false; continue; }
        const geojson::Value* brush = animationJsonMember(object, "brush");
        double index = -1.0;
        if (!brush || !brush->isObject() ||
            !animationJsonReadNumber(*brush, "index", index) ||
            index < 0.0 || index >= 113.0)
            allObjectBrushesValid = false;
        else
            materials.insert(static_cast<int>(std::llround(index)));
    }
    check(allObjectBrushesValid, "every authored object uses a valid material index");
    check(materials.count(3) && materials.count(15) && materials.count(25) &&
              materials.count(49) && materials.count(63) && materials.count(74),
          "scene uses confirmed grass/rock/sand/pebble/moss materials");
    check(!doc->lights.empty() &&
              doc->initialEnvironment.isObject() &&
              animationJsonMember(doc->initialEnvironment, "sky") &&
              animationJsonMember(doc->initialEnvironment, "clouds") &&
              animationJsonMember(doc->initialEnvironment, "atmosphere") &&
              animationJsonMember(doc->initialEnvironment, "sun"),
          "scene authors lights and warm afternoon environment");
}

void testNarration(const BrushShowcaseProject::NarrationManifest& manifest) {
    check(manifest.provider == "builtin",
          "narration manifest uses anatomical builtin provider");
    check(manifest.voiceProfileId == BrushShowcaseProject::kVoiceProfileId,
          "narration manifest records the explicit voice profile id");
    geojson::Value voiceDoc;
    std::string voiceError;
    std::string voiceProvider, voiceId, voiceLanguage;
    double basePitch = 0.0;
    const bool voiceParsed =
        geojson::parseFile(manifest.voiceProfilePath, voiceDoc, voiceError);
    check(voiceParsed &&
              animationJsonReadString(voiceDoc, "provider", voiceProvider) &&
              animationJsonReadString(voiceDoc, "id", voiceId) &&
              animationJsonReadString(voiceDoc, "language", voiceLanguage) &&
              animationJsonReadNumber(voiceDoc, "basePitchHz", basePitch) &&
              voiceProvider == "builtin" &&
              voiceId == BrushShowcaseProject::kVoiceProfileId &&
              voiceLanguage == "en" && near(basePitch, 136.0, 1e-6),
          "tracked narrator.vkvoice is an explicit builtin English profile");
    check(manifest.segments.size() == 7,
          "narration has 7 measured segments (" +
              std::to_string(manifest.segments.size()) + ")");
    check(near(manifest.totalSpeechSeconds, 15.6040833333, 1e-3),
          "narration total speech duration matches measured WAV sum");
    double sum = 0.0;
    bool allProviderOk = true, allTimingOk = true, allWavOk = true, allUnique = true;
    bool allNonSilent = true;
    std::set<std::string> ids, texts;
    for (const auto& seg : manifest.segments) {
        sum += seg.durationSeconds;
        if (seg.provider != "builtin") allProviderOk = false;
        if (!seg.timing.valid() || !seg.timing.hasPhonemeTiming() ||
            seg.timing.phonemes.empty() || seg.timing.words.empty())
            allTimingOk = false;
        if (!ids.insert(seg.id).second || !texts.insert(seg.text).second)
            allUnique = false;
        std::vector<float> pcm;
        int sampleRate = 0;
        std::string wavError;
        if (!WavCodec::readMono(seg.wavPath, pcm, sampleRate, &wavError) ||
            sampleRate != seg.sampleRate ||
            pcm.size() != seg.pcmSamples)
            allWavOk = false;
        else {
            double energy = 0.0;
            float peak = 0.0f;
            for (float sample : pcm) {
                energy += static_cast<double>(sample) * sample;
                peak = std::max(peak, std::fabs(sample));
            }
            energy /= static_cast<double>(pcm.size());
            if (energy < 1.0e-4 || peak < 0.1f) allNonSilent = false;
        }
        if (!std::filesystem::is_regular_file(seg.timingPath)) allWavOk = false;
    }
    check(allProviderOk, "every narration segment is builtin anatomical speech");
    check(allTimingOk, "every segment carries valid phoneme/word/viseme timing");
    check(allWavOk, "every narration WAV decodes to its manifest PCM sample count");
    check(allNonSilent, "every narration WAV carries non-silent anatomical speech energy");
    check(allUnique, "narration segment ids and texts are unique");
    check(near(sum, manifest.totalSpeechSeconds, 1e-3),
          "segment durations sum to the manifest total");
}

void testSchedule(const BrushShowcaseProject::NarrationManifest& manifest) {
    const auto schedule = BrushShowcaseProject::computeSchedule(manifest);
    check(schedule.sections.size() == manifest.segments.size(),
          "schedule has one section per narration segment");
    check(near(schedule.sections.front().speechStartSeconds,
               BrushShowcaseProject::kLeadInSeconds),
          "first narration starts at the lead-in time");
    check(near(schedule.totalSpeechSeconds, manifest.totalSpeechSeconds),
          "schedule preserves total speech duration");
    bool gapsOk = true, noOverlap = true;
    for (size_t i = 0; i < schedule.sections.size(); ++i) {
        const auto& s = schedule.sections[i];
        if (!(s.speechEndSeconds > s.speechStartSeconds) ||
            !near(s.speechEndSeconds - s.speechStartSeconds,
                  manifest.segments[i].durationSeconds, 1e-9))
            noOverlap = false;
        if (i > 0) {
            const double gap = s.speechStartSeconds -
                schedule.sections[i - 1].speechEndSeconds;
            if (!near(gap, BrushShowcaseProject::kSegmentGapSeconds, 1e-9))
                gapsOk = false;
        }
        if (s.text != manifest.segments[i].text ||
            s.caption != manifest.segments[i].caption ||
            s.captionLine2 != manifest.segments[i].captionLine2)
            noOverlap = false;
    }
    check(gapsOk, "deliberate breathing gap separates every narration segment");
    check(noOverlap, "sections copy measured durations and text without truncation");
    const double tail = schedule.sections.back().speechEndSeconds +
                        BrushShowcaseProject::kTailSeconds;
    check(schedule.frameCount ==
              static_cast<int>(std::ceil(tail * BrushShowcaseProject::kFrameRate - 1e-7)),
          "frame count is the frame-aligned duration incl. closing hold");
    check(near(schedule.durationSeconds,
               static_cast<double>(schedule.frameCount) / 30.0, 1e-9),
          "duration matches the exact frame count");
    check(schedule.durationSeconds >= tail &&
              schedule.durationSeconds < tail + 1.0 / 30.0,
          "timeline duration covers every narration sentence plus tail");
}

void testProject(const SceneDocument* doc,
                 const BrushShowcaseProject::NarrationManifest& manifest) {
    const RenderSettings settings =
        BrushShowcaseProject::defaultRenderSettings("output/animations");
    const std::string scenePath =
        "assets/scenes/" + std::string(BrushShowcaseProject::kSceneFileName);
    std::string error;
    AnimationProject project = BrushShowcaseProject::buildProjectFromAssets(
        scenePath, doc, settings,
        BrushShowcaseProject::kNarrationManifestPath, &error);
    check(project.sequences.size() == 1,
          "showcase project builds with one sequence: " + error);
    if (project.sequences.empty()) return;
    const uint64_t freshBuiltHash = project.contentHash();
    const auto schedule = BrushShowcaseProject::computeSchedule(manifest);
    check(project.frameRate() == 30.0 && project.looping == false &&
              near(project.durationSeconds, schedule.durationSeconds, 1e-9),
          "project is 30 FPS and uses the measured timeline duration");
    check(project.validate(&error), "project passes full validation: " + error);
    check(project.validateAssetAvailability("", &error),
          "all required project assets resolve: " + error);
    check(project.audioTracks.size() == 1 && project.speechTracks.size() == 1,
          "project has one narration audio track and one speech track");

    const RenderSettings& rs = project.sequences[0].renderSettings;
    check(rs.width == BrushShowcaseProject::kDefaultWidth &&
              rs.height == BrushShowcaseProject::kDefaultHeight &&
              rs.videoCodec == VideoCodec::H264 &&
              rs.outputMode == OutputMode::Mp4 &&
              rs.audioEnabled && rs.audioBitrateKbps > 0 &&
              rs.streamingEncode && !rs.keepImageSequence &&
              rs.crf == 18 && allOverridesMinusOne(rs),
          "render settings are 1920x1080 H.264/AAC Maximum-preserving streaming");

    geojson::Value recipeConfig = project.sceneRecipe.sceneConfiguration;
    recipeConfig.object.erase(
        std::remove_if(recipeConfig.object.begin(), recipeConfig.object.end(),
                       [](const auto& entry) { return entry.first == "sourceScene"; }),
        recipeConfig.object.end());
    check(project.sceneRecipe.sceneType == "brush-showcase" &&
              project.sceneRecipe.objects.size() == 18 &&
              jsonStringOf(project.sceneRecipe.initialEnvironment) ==
                  jsonStringOf(doc->initialEnvironment) &&
              jsonStringOf(recipeConfig) ==
                  jsonStringOf(doc->sceneConfiguration) &&
              project.sceneRecipe.sceneConfiguration.isObject() &&
              animationJsonMember(project.sceneRecipe.sceneConfiguration, "sourceScene"),
          "scene recipe copies the authored scene document plus source metadata");
    check(!project.sceneRecipe.containsForbiddenState(),
          "project recipe stores no generated octree/GPU state");
    check(project.scenePath == scenePath,
          "project stores the canonical scene reference");

    const AnimationSequence& seq = project.sequences[0];
    check(seq.overlayLayers.size() == 2 + schedule.sections.size() * 2,
          "two title layers and two timed caption layers per section");
    bool brandingRemoved = true, overlaysValid = true;
    for (const OverlayLayer& layer : seq.overlayLayers) {
        if (layer.type != OverlayLayerType::Text || !layer.validate(&error))
            overlaysValid = false;
        if (layer.id == "branding-banner") brandingRemoved = false;
    }
    check(brandingRemoved, "default branding video banner is not retained");
    check(overlaysValid, "every title/caption overlay is valid timed text");
    bool captionsMatch = true;
    for (size_t i = 0; i < schedule.sections.size(); ++i) {
        const auto& s = schedule.sections[i];
        const OverlayLayer* heading =
            [&]() -> const OverlayLayer* {
                for (const auto& layer : seq.overlayLayers)
                    if (layer.id == "caption_" + s.id + "_heading") return &layer;
                return nullptr;
            }();
        const OverlayLayer* sub =
            [&]() -> const OverlayLayer* {
                for (const auto& layer : seq.overlayLayers)
                    if (layer.id == "caption_" + s.id + "_sub") return &layer;
                return nullptr;
            }();
        if (!heading || !sub || heading->text != s.caption ||
            sub->text != s.captionLine2 ||
            heading->startTimeSeconds < s.speechStartSeconds - 0.2 ||
            heading->endTimeSeconds > s.speechEndSeconds + 0.41 ||
            heading->fadeInSeconds <= 0.0f || heading->fadeOutSeconds <= 0.0f)
            captionsMatch = false;
    }
    check(captionsMatch,
          "in-video captions match the manifest text and speech windows");
    bool titleOk = false;
    for (const auto& layer : seq.overlayLayers)
        if (layer.id == "title_main" && layer.text == "BRUSH SHOWCASE" &&
            layer.startTimeSeconds == 0.0 && layer.endTimeSeconds > 4.0)
            titleOk = true;
    check(titleOk, "opening title card appears at the start with a fade");

    // ── Command log contents ────────────────────────────────────────────
    std::map<std::string, int> counts;
    int applyCount = 0;
    bool applyEntriesValid = true, modesSeen[3] = {false, false, false};
    bool primitivesOk = true, compositesValid = true;
    std::set<int> brushMaterials, primitiveSet;
    std::set<std::string> brushIds;
    for (const AnimationCommand& cmd : project.commandLog.commands) {
        counts[cmd.type]++;
        if (cmd.timeSeconds < -1e-9 ||
            cmd.timeSeconds > project.durationSeconds + 1.0 / 30.0)
            applyEntriesValid = false;
        if (cmd.type == "CreateBrush" || cmd.type == "RemoveBrush" ||
            cmd.type == "SetBrushOperation" || cmd.type == "SetBrushFalloff" ||
            cmd.type == "SetBrushMaterial" || cmd.type == "MoveBrush" ||
            cmd.type == "RotateBrush" || cmd.type == "ScaleBrush" ||
            cmd.type == "ApplyBrush") {
            std::string brushId;
            animationJsonReadString(cmd.parameters, "brushId", brushId);
            if (brushId.empty()) applyEntriesValid = false;
            else brushIds.insert(brushId);
        }
        if (cmd.type == "ApplyBrush") {
            ++applyCount;
            const geojson::Value* entryJson =
                animationJsonMember(cmd.parameters, "entry");
            BrushEntry entry;
            std::string parseError;
            if (!entryJson || !entryJson->isObject() ||
                !brushEntryFromJson(*entryJson, entry, &parseError) ||
                entry.targetLayer != 0 || entry.sdfType < 0 ||
                entry.sdfType > 12 || entry.brushMode < 0 ||
                entry.brushMode > 2)
                applyEntriesValid = false;
            else {
                modesSeen[entry.brushMode] = true;
                brushMaterials.insert(entry.materialIndex);
                if (entry.useComposite) {
                    if (!validateCompositeBrush(entry.composite))
                        compositesValid = false;
                    if (entry.composite.primitiveCount() < 4 ||
                        entry.composite.operationCount() < 3)
                        compositesValid = false;
                    for (const auto& p : entry.composite.primitives())
                        primitiveSet.insert(p.sdfType);
                } else {
                    if (entry.minSize <= 0.0f || entry.minSize > 16.0f ||
                        entry.scale.x <= 0.0f || entry.scale.y <= 0.0f ||
                        entry.scale.z <= 0.0f)
                        primitivesOk = false;
                    primitiveSet.insert(entry.sdfType);
                }
                if (entry.materialIndex < 0 || entry.materialIndex >= 113)
                    primitivesOk = false;
                if (entry.useEffect) {
                    if (entry.effectType < 0 || entry.effectType > 5 ||
                        entry.effectAmplitude <= 0.0f ||
                        entry.effectFrequency <= 0.0f)
                        primitivesOk = false;
                }
            }
        }
    }
    check(counts["CreateBrush"] == 7,
          "seven real brush records created (" +
              std::to_string(counts["CreateBrush"]) + ")");
    check(counts["ApplyBrush"] == 23,
          "twenty-three real octree brush applications (" +
              std::to_string(counts["ApplyBrush"]) + ")");
    check(counts["RemoveBrush"] == 7,
          "each recorded brush is removed after its section");
    check(counts["SetBrushOperation"] >= 3 &&
              counts["SetBrushFalloff"] >= 3 &&
              counts["SetBrushMaterial"] >= 7 &&
              counts["MoveBrush"] >= 10 && counts["RotateBrush"] >= 2 &&
              counts["ScaleBrush"] >= 4,
          "parameter edit commands cover operation/falloff/material (brush parameter changes)");
    check(applyEntriesValid,
          "every command has a valid brush id/snapshot and frame-aligned time");
    check(modesSeen[0] && modesSeen[1] && modesSeen[2],
          "real ADD, REMOVE and PAINT operations are all applied");
    check(compositesValid,
          "composite arch uses a valid recursive union/subtraction brush");
    check(primitivesOk,
          "all primitive parameters, materials and effects are in engine ranges");
    check(primitiveSet.count(0) && primitiveSet.count(1) &&
              primitiveSet.count(3) && primitiveSet.count(4) &&
              primitiveSet.count(5) && primitiveSet.count(9),
          "showcase exercises sphere, box, octahedron, pyramid, torus and tapered capsule");
    check(brushMaterials.count(3) && brushMaterials.count(8) &&
              brushMaterials.count(15) && brushMaterials.count(25) &&
              brushMaterials.count(49) && brushMaterials.count(74) &&
              brushMaterials.count(0),
          "brush material selections include grass/sand/canyon/rough/stone/pebbles/moss");
    check(brushIds.size() == 7, "seven stable brush identities are used");

    // ── Replay through the deterministic CPU scene host ─────────────────
    AnimationCpuSceneHost host;
    AnimationCommandRuntime runtime;
    runtime.configure(&host, project.sceneRecipe, &project.commandLog,
                      project.simulation, 30.0, project.durationSeconds);
    check(runtime.reset(&error), "command runtime resets from scene recipe: " + error);
    const double archBeforeRemove =
        schedule.sections[5].speechStartSeconds + 1.20;
    check(runtime.advanceTo(archBeforeRemove,
                            sampleFrame(archBeforeRemove), &error),
          "command runtime replays brush commands up to the arch section: " + error);
    check(host.hasBrush("arch_composite"),
          "arch composite brush is present in replayed logical state");
    geojson::Value archEntry;
    check(host.readBrushEntry("arch_composite", archEntry) &&
              animationJsonMember(archEntry, "useComposite") &&
              animationJsonMember(archEntry, "useComposite")->boolean,
          "replayed arch brush retains its composite graph");
    check(runtime.advanceTo(project.durationSeconds,
                            schedule.frameCount - 1, &error),
          "command runtime replays all brush commands: " + error);
    check(host.brushApplicationCount() ==
              static_cast<size_t>(counts["ApplyBrush"]),
          "replay reproduces the exact brush application count (" +
              std::to_string(host.brushApplicationCount()) + ")");
    check(runtime.executedCommandCount() == project.commandLog.commands.size(),
          "replay executes every enabled command exactly once");
    bool allCompleted = true;
    for (const AnimationCommand& cmd : project.commandLog.commands)
        if (cmd.status != AnimationCommandStatus::Completed)
            allCompleted = false;
    check(allCompleted, "every command completes during deterministic replay");
    const std::string stateA = host.serializeState();
    AnimationCpuSceneHost hostB;
    AnimationCommandRuntime runtimeB;
    runtimeB.configure(&hostB, project.sceneRecipe, &project.commandLog,
                       project.simulation, 30.0, project.durationSeconds);
    check(runtimeB.reset(&error) &&
              runtimeB.advanceTo(project.durationSeconds,
                                 schedule.frameCount - 1, &error),
          "second deterministic replay succeeds");
    check(hostB.serializeState() == stateA,
          "logical replay state is reproducible across runs");

    // ── Project serialize/deserialize contract ──────────────────────────
    const std::string serialized = project.serialize();
    AnimationProject loaded;
    check(loaded.deserialize(serialized, &error),
          "project serialization round-trips: " + error);
    if (loaded.contentHash() != project.contentHash()) {
        const std::string a = project.serialize();
        const std::string b = loaded.serialize();
        size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        std::fprintf(stderr, "HASH DIFF at %zu: A=%s\nB=%s\n", i,
                     a.substr(i>80?i-80:0, 260).c_str(),
                     b.substr(i>80?i-80:0, 260).c_str());
    }
    check(loaded.contentHash() == project.contentHash(),
          "project content hash is stable across round-trip");
    check(loaded.sceneRecipe.objects.size() == 18 &&
              loaded.commandLog.commands.size() ==
                  project.commandLog.commands.size(),
          "round-trip preserves recipe and commands");

    // ── Brush preview tracks ────────────────────────────────────────────
    const char* previewProps[] = {
        "brush.preview.enabled", "brush.preview.position",
        "brush.preview.rotation", "brush.preview.scale",
        "brush.preview.sdfType", "brush.preview.brushMode",
        "brush.preview.materialIndex", "brush.preview.opacity",
        "brush.preview.hsv", "brush.preview.minSize",
        "brush.preview.useEffect", "brush.preview.effectType",
        "brush.preview.effectAmplitude", "brush.preview.effectFrequency",
        "brush.preview.effectThreshold", "brush.preview.effectCellSize",
        "brush.preview.effectContrast", "brush.preview.sweep",
        "brush.preview.sweepStart"};
    bool previewTracksPresent = true;
    for (const char* prop : previewProps)
        if (!seq.findTrack(prop)) previewTracksPresent = false;
    check(previewTracksPresent, "all brush.preview.* tracks are present");
    check(!evalBool(seq, "brush.preview.enabled", 0.0),
          "brush preview is hidden before the first brush action");
    const double sculptMid = schedule.sections[1].speechStartSeconds + 1.2;
    check(evalBool(seq, "brush.preview.enabled", sculptMid) &&
              evalInt(seq, "brush.preview.sdfType", sculptMid) == 0 &&
              evalInt(seq, "brush.preview.brushMode", sculptMid) == 0 &&
              evalInt(seq, "brush.preview.materialIndex", sculptMid) == 3,
          "sculpt preview is an enabled sphere ADD grass brush");
    const double weatherMid = schedule.sections[2].speechStartSeconds + 1.6;
    check(evalBool(seq, "brush.preview.enabled", weatherMid) &&
              evalInt(seq, "brush.preview.sdfType", weatherMid) == 4 &&
              evalInt(seq, "brush.preview.materialIndex", weatherMid) == 15 &&
              evalBool(seq, "brush.preview.useEffect", weatherMid) &&
              evalInt(seq, "brush.preview.effectType", weatherMid) == 4,
          "weather preview changes to a ridged-noise pyramid in canyon rock");
    const double carveMid = schedule.sections[3].speechStartSeconds + 1.4;
    check(evalInt(seq, "brush.preview.sdfType", carveMid) == 9 &&
              evalInt(seq, "brush.preview.brushMode", carveMid) == 1 &&
              evalInt(seq, "brush.preview.materialIndex", carveMid) == 15,
          "carve preview is a tapered capsule REMOVE brush");
    const double paintMoss = schedule.sections[4].speechStartSeconds + 1.0;
    check(evalInt(seq, "brush.preview.brushMode", paintMoss) == 2 &&
              evalInt(seq, "brush.preview.materialIndex", paintMoss) == 74,
          "paint preview switches to PAINT with mossy rock");
    const double materialsEnd = schedule.sections[4].speechStartSeconds + 2.22;
    check(evalInt(seq, "brush.preview.materialIndex", materialsEnd) == 49 &&
              evalInt(seq, "brush.preview.brushMode", materialsEnd) == 2,
          "material preview cycles to pebble PAINT");
    const double archMid = schedule.sections[5].speechStartSeconds + 0.8;
    check(evalBool(seq, "brush.preview.enabled", archMid) &&
              evalInt(seq, "brush.preview.brushMode", archMid) == 0,
          "composite arch preview is enabled before the stamp");
    const double detailMid = schedule.sections[5].speechStartSeconds + 1.9;
    check(evalInt(seq, "brush.preview.sdfType", detailMid) == 3 &&
              evalBool(seq, "brush.preview.useEffect", detailMid) &&
              evalInt(seq, "brush.preview.effectType", detailMid) == 4 &&
              evalInt(seq, "brush.preview.materialIndex", detailMid) == 15,
          "detail preview is a fine ridged octahedron rock brush");
    check(!evalBool(seq, "brush.preview.enabled",
                    project.durationSeconds - 0.05),
          "brush preview is disabled for the final reveal");
    const glm::vec3 p0 = evalVec3(
        seq, "brush.preview.position",
        schedule.sections[1].speechStartSeconds + 0.62);
    const glm::vec3 p1 = evalVec3(
        seq, "brush.preview.position",
        schedule.sections[1].speechStartSeconds + 1.08);
    check(glm::distance(p0, p1) > 1.0f,
          "brush preview position animates between stamp placements");

    // ── Camera and environment tracks ───────────────────────────────────
    const glm::vec3 camStart = evalVec3(seq, "camera.position", 0.0);
    const glm::vec3 camEnd = evalVec3(seq, "camera.position",
                                      project.durationSeconds);
    if (!(glm::distance(camStart, glm::vec3(38, 25, 66)) < 0.01f &&
              glm::distance(camEnd, glm::vec3(39, 27, 71)) < 0.01f)) {
        std::fprintf(stderr, "camStart=%.3f,%.3f,%.3f camEnd=%.3f,%.3f,%.3f dur=%.4f\n",
            camStart.x,camStart.y,camStart.z,camEnd.x,camEnd.y,camEnd.z,project.durationSeconds);
    }
    check(glm::distance(camStart, glm::vec3(38, 25, 66)) < 0.01f &&
              glm::distance(camEnd, glm::vec3(39, 27, 71)) < 0.01f,
          "camera opens on the valley establishing view and pulls back out");
    check(near(evalFloat(seq, "camera.fov", 0.0), 50.0, 0.01) &&
              near(evalFloat(seq, "camera.fov", schedule.sections[4].speechStartSeconds + 0.1),
                   41.0, 0.5),
          "camera FOV keys cover establishing and close brush shots");
    check(near(evalFloat(seq, "environment.sky.warmth", 0.0), 0.12, 1e-4) &&
              near(evalFloat(seq, "environment.sky.warmth",
                             project.durationSeconds), 0.38, 1e-3),
          "environment warms the sky during the final reveal");
    const glm::vec3 horizonEnd =
        evalVec3(seq, "environment.sky.horizonColor", project.durationSeconds);
    check(horizonEnd.r > horizonEnd.g && horizonEnd.g > horizonEnd.b,
          "final sky horizon color is warm (R > G > B)");
    check(evalFloat(seq, "environment.sunElevation",
                    project.durationSeconds) <
              evalFloat(seq, "environment.sunElevation", 0.0),
          "sun descends toward golden hour for the final shot");

    // ── Audio, speech and SRT ───────────────────────────────────────────
    const AudioTrack& audio = project.audioTracks[0];
    const SpeechTrack& speech = project.speechTracks[0];
    check(audio.clips.size() == manifest.segments.size() &&
              speech.clips.size() == manifest.segments.size(),
          "all narration segments are placed on audio and speech tracks");
    bool audioOk = true, speechOk = true;
    for (size_t i = 0; i < manifest.segments.size(); ++i) {
        const auto& seg = manifest.segments[i];
        const auto& s = schedule.sections[i];
        const AudioClip& ac = audio.clips[i];
        const SpeechClip& sc = speech.clips[i];
        if (ac.path != seg.wavPath || !near(ac.startTime, s.speechStartSeconds) ||
            !near(ac.duration, seg.durationSeconds) ||
            !near(ac.trimEnd, seg.durationSeconds) || ac.volume <= 0.0f)
            audioOk = false;
        if (sc.text != seg.text || sc.provider != "builtin" ||
            sc.voiceProfileId != manifest.voiceProfileId ||
            sc.audioPath != seg.wavPath ||
            !near(sc.startTime, s.speechStartSeconds) ||
            !near(sc.duration, seg.durationSeconds) ||
            !sc.timing.valid() || sc.timing.words.empty() ||
            !sc.valid())
            speechOk = false;
        if (!project.assetManifest().find("voice.clip." + seg.id) ||
            !project.assetManifest().find("voice.timing." + seg.id))
            audioOk = false;
    }
    check(audioOk, "audio clips use measured start times, durations and WAV paths");
    check(speechOk, "speech clips preserve anatomical provider/voice/timing metadata");
    check(project.assetManifest().find("voice.manifest") &&
              project.assetManifest().find("voice.profile"),
          "asset manifest references narration manifest and voice profile");

    const std::string srt = BrushShowcaseProject::buildSrt(project);
    const auto cues = parseSrt(srt);
    check(cues.size() == manifest.segments.size(),
          "SRT contains one cue per spoken narration sentence");
    bool srtOk = cues.size() == manifest.segments.size();
    for (size_t i = 0; i < cues.size() && srtOk; ++i) {
        const auto& s = schedule.sections[i];
        if (cues[i].text != manifest.segments[i].text ||
            !near(cues[i].start, s.speechStartSeconds, 0.002) ||
            !near(cues[i].end, s.speechEndSeconds, 0.002))
            srtOk = false;
    }
    check(srtOk, "SRT cue times and complete sentences match the speech track exactly");
    check(srt.find("A quiet valley waits.") != std::string::npos &&
              srt.find("Every change is a real stroke.") != std::string::npos,
          "SRT contains the complete first and last spoken sentences");
    const std::string srtPath = "logs/brush-showcase/srt_roundtrip.srt";
    std::filesystem::create_directories("logs/brush-showcase");
    check(BrushShowcaseProject::writeSrt(project, srtPath, &error) &&
              readTextFile(srtPath) == srt,
          "writeSrt writes the exact generated SRT: " + error);

    // The tracked project must be byte-for-byte equivalent in content to a
    // fresh rebuild from the scene document + measured narration manifest with
    // the default 1920x1080 streaming render settings.
    AnimationProject tracked;
    const std::string trackedError =
        tracked.loadFromFile("assets/animations/brush_showcase.vkanim", &error)
            ? std::string()
            : error;
    check(!trackedError.empty() ? false : !tracked.sequences.empty(),
          "tracked brush_showcase.vkanim loads: " + trackedError);
    if (!tracked.sequences.empty()) {
        check(tracked.contentHash() == freshBuiltHash,
              "tracked brush_showcase.vkanim matches a fresh deterministic build");
        check(tracked.commandLog.commands.size() ==
                  project.commandLog.commands.size() &&
                  tracked.audioTracks.size() == 1 &&
                  tracked.audioTracks[0].clips.size() == 7 &&
                  tracked.speechTracks.size() == 1 &&
                  tracked.speechTracks[0].clips.size() == 7 &&
                  tracked.sequences[0].overlayLayers.size() == 16,
              "tracked project preserves commands, 7 narration clips and 16 overlays");
    }
}

}  // namespace

int main() {
    testSceneDocument();
    SceneDocumentLibrary library;
    std::string libraryError;
    check(library.loadBuiltins(&libraryError), "library ready for project build");
    const SceneDocument* doc = library.findByType("brush-showcase");
    check(doc != nullptr, "brush-showcase document available for project build");

    BrushShowcaseProject::NarrationManifest manifest;
    std::string manifestError;
    check(BrushShowcaseProject::loadNarrationManifest(
              BrushShowcaseProject::kNarrationManifestPath, manifest, &manifestError),
          "narration manifest loads: " + manifestError);
    testNarration(manifest);
    testSchedule(manifest);
    if (doc) testProject(doc, manifest);

    check(BrushShowcaseProject::isAutotestMode("brush_showcase") &&
              BrushShowcaseProject::isAutotestMode("brush-showcase") &&
              BrushShowcaseProject::isAutotestMode("brush_showcase_cinematic") &&
              BrushShowcaseProject::isAutotestMode("brush-showcase-cinematic") &&
              !BrushShowcaseProject::isAutotestMode("madeira_river"),
          "autotest mode aliases are recognized without matching other cinematics");

    std::printf("brush showcase test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}

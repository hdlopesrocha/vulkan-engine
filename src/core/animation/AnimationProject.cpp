#include "src/core/animation/AnimationProject.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <sstream>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

struct ActiveSequenceSample {
    int index = 0;
    double localTime = 0.0;
    double weight = 1.0;
};

std::vector<double> effectiveOverlaps(const AnimationProject& project) {
    const int n = static_cast<int>(project.sequences.size());
    std::vector<double> overlaps(n > 1 ? static_cast<size_t>(n - 1) : 0u, 0.0);
    double previousIncoming = 0.0;
    for (int i = 0; i + 1 < n; ++i) {
        const AnimationSequence& outgoing = project.sequences[static_cast<size_t>(i)];
        const AnimationSequence& incoming = project.sequences[static_cast<size_t>(i + 1)];
        const double durOut = std::max(0.0, outgoing.durationSeconds);
        const double durIn = std::max(0.0, incoming.durationSeconds);
        double overlap = 0.0;
        if (outgoing.transition.type == SequenceTransition::Type::CrossFade) {
            overlap = std::max(0.0, outgoing.transition.durationSeconds);
            overlap = std::min(overlap, std::max(0.0, durOut - previousIncoming));
            overlap = std::min(overlap, durIn);
        }
        overlaps[static_cast<size_t>(i)] = overlap;
        previousIncoming = overlap;
    }
    return overlaps;
}

std::vector<ActiveSequenceSample> collectActiveSamples(
        const AnimationProject& project, double globalTimeSeconds) {
    const int n = static_cast<int>(project.sequences.size());
    std::vector<ActiveSequenceSample> active;
    if (n == 0) return active;
    const std::vector<double> overlaps = effectiveOverlaps(project);
    std::vector<double> starts(static_cast<size_t>(n), 0.0);
    for (int i = 1; i < n; ++i) {
        const double prevDur = std::max(0.0,
            project.sequences[static_cast<size_t>(i - 1)].durationSeconds);
        const double ov = overlaps[static_cast<size_t>(i - 1)];
        starts[static_cast<size_t>(i)] = starts[static_cast<size_t>(i - 1)] +
                                         prevDur - ov;
    }
    const double t = std::max(0.0, globalTimeSeconds);
    for (int i = 0; i < n; ++i) {
        const AnimationSequence& seq = project.sequences[static_cast<size_t>(i)];
        const double dur = std::max(0.0, seq.durationSeconds);
        const double start = starts[static_cast<size_t>(i)];
        const double end = start + dur;
        const bool inRange = (dur > 0.0)
            ? (t >= start - 1.0e-12 && t < end - 1.0e-12)
            : (t >= start - 1.0e-12 && i == n - 1);
        if (!inRange) continue;
        ActiveSequenceSample s;
        s.index = i;
        s.localTime = std::clamp(t - start, 0.0, dur);
        s.weight = 1.0;
        active.push_back(s);
    }
    if (active.empty()) {
        // At/after the end (or for zero-length sequences) clamp to last seq.
        int index = n - 1;
        while (index > 0 && std::max(0.0,
                   project.sequences[static_cast<size_t>(index)].durationSeconds) <= 0.0)
            --index;
        if (t <= 0.0) {
            index = 0;
            while (index + 1 < n && std::max(0.0,
                       project.sequences[static_cast<size_t>(index)].durationSeconds) <= 0.0)
                ++index;
        }
        ActiveSequenceSample s;
        s.index = index;
        const double start = starts[static_cast<size_t>(index)];
        const double dur = std::max(0.0,
            project.sequences[static_cast<size_t>(index)].durationSeconds);
        s.localTime = std::clamp(t - start, 0.0, dur);
        s.weight = 1.0;
        active.push_back(s);
    }
    if (active.size() == 2) {
        const int outIdx = active[0].index;
        const double ov = (outIdx >= 0 && static_cast<size_t>(outIdx) < overlaps.size())
            ? overlaps[static_cast<size_t>(outIdx)] : 0.0;
        const double startIn = starts[static_cast<size_t>(active[1].index)];
        const double u = ov > 1.0e-12
            ? std::clamp((t - startIn) / ov, 0.0, 1.0) : 1.0;
        active[0].weight = 1.0 - u;
        active[1].weight = u;
    } else if (active.size() > 2) {
        // Defensive normalization for hand-edited timelines (effective
        // overlaps already prevent triple overlaps).
        double total = 0.0;
        for (ActiveSequenceSample& s : active) { s.weight = 1.0; total += 1.0; }
        for (ActiveSequenceSample& s : active) s.weight /= total;
    }
    return active;
}

AnimationValue blendAnimationValue(const AnimationValue& a,
                                   const AnimationValue& b, float t) {
    if (a.type != b.type) return t >= 0.5f ? b : a;
    switch (a.type) {
        case AnimationValueType::Bool:
            return t >= 0.5f ? b : a;
        case AnimationValueType::Int:
            return AnimationValue::fromInt(static_cast<int>(std::lround(
                static_cast<double>(a.component(0)) * (1.0 - t) +
                static_cast<double>(b.component(0)) * t)));
        case AnimationValueType::Quat: {
            glm::quat qa = glm::normalize(a.quat());
            glm::quat qb = glm::normalize(b.quat());
            return AnimationValue::fromQuat(glm::slerp(qa, qb, t));
        }
        default: {
            AnimationValue out = a;
            const int n = animationValueComponentCount(a.type);
            for (int i = 0; i < n; ++i) {
                out.setComponent(i, a.component(i) * (1.0f - t) + b.component(i) * t);
            }
            if (a.type == AnimationValueType::Quat) out = out.normalized();
            return out;
        }
    }
}

// ── Serialization helpers ───────────────────────────────────────────────

void writeVec4(JsonWriter& w, const glm::vec4& v, int count) {
    w.beginArray();
    for (int i = 0; i < count; ++i) w.number(static_cast<double>(v[i]));
    w.endArray();
}

glm::vec4 readVec4(const geojson::Value* node, int count, const glm::vec4& fallback) {
    glm::vec4 out = fallback;
    if (!node || !node->isArray()) return out;
    const size_t n = std::min<size_t>(node->array.size(), static_cast<size_t>(count));
    for (size_t i = 0; i < n; ++i) {
        if (node->array[i].type == geojson::Value::Type::Number)
            out[static_cast<glm::length_t>(i)] = static_cast<float>(node->array[i].number);
    }
    return out;
}

void writeRenderSettings(JsonWriter& w, const RenderSettings& s) {
    w.beginObject();
    w.key("outputMode"); w.string(outputModeName(s.outputMode));
    w.key("imageFormat"); w.string(imageFormatName(s.imageFormat));
    w.key("videoCodec"); w.string(videoCodecName(s.videoCodec));
    w.key("streamingEncode"); w.boolean(s.streamingEncode);
    w.key("keepImageSequence"); w.boolean(s.keepImageSequence);
    w.key("width"); w.integer(static_cast<long long>(s.width));
    w.key("height"); w.integer(static_cast<long long>(s.height));
    w.key("qualityPreset"); w.string(renderQualityPresetName(s.qualityPreset));
    w.key("temporalSamples"); w.integer(s.temporalSamples);
    w.key("motionBlur"); w.boolean(s.motionBlur);
    w.key("shutterAngleDeg"); w.number(s.shutterAngleDeg);
    w.key("frameRangeAll"); w.boolean(s.frameRangeAll);
    w.key("frameStart"); w.integer(s.frameStart);
    w.key("frameEnd"); w.integer(s.frameEnd);
    w.key("outputDirectory"); w.string(s.outputDirectory);
    w.key("videoPath"); w.string(s.videoPath);
    w.key("manifestPath"); w.string(s.manifestPath);
    w.key("encoderQueueCapacity"); w.integer(s.encoderQueueCapacity);
    w.key("readbackRingSize"); w.integer(s.readbackRingSize);
    w.key("resume"); w.boolean(s.resume);
    w.key("overwriteExisting"); w.boolean(s.overwriteExisting);
    w.key("cacheEnabled"); w.boolean(s.cacheEnabled);
    w.key("crf"); w.integer(s.crf);
    w.key("bitrateKbps"); w.integer(s.bitrateKbps);
    w.key("preset"); w.string(s.preset);
    w.key("audioEnabled"); w.boolean(s.audioEnabled);
    w.key("audioBitrateKbps"); w.integer(s.audioBitrateKbps);
    w.key("debugPass"); w.integer(s.debugPass);
    w.key("overrideRaycastPixelSize"); w.integer(s.overrideRaycastPixelSize);
    w.key("overrideSdfMaxSteps"); w.integer(s.overrideSdfMaxSteps);
    w.key("overrideSdfSmokeSamples"); w.integer(s.overrideSdfSmokeSamples);
    w.key("overrideShadowMaxSteps"); w.integer(s.overrideShadowMaxSteps);
    w.key("overrideVegetationRenderScalePercent"); w.integer(s.overrideVegetationRenderScalePercent);
    w.key("overrideCloudRaymarchSteps"); w.integer(s.overrideCloudRaymarchSteps);
    w.key("overrideCloudLightSteps"); w.integer(s.overrideCloudLightSteps);
    w.key("overrideReflections"); w.integer(s.overrideReflections);
    w.key("overrideRefractions"); w.integer(s.overrideRefractions);
    w.key("overrideShadows"); w.integer(s.overrideShadows);
    w.key("overrideClouds"); w.integer(s.overrideClouds);
    w.key("overrideVegetation"); w.integer(s.overrideVegetation);
    w.key("overrideRayMarching"); w.integer(s.overrideRayMarching);
    w.endObject();
}

bool readRenderSettings(const geojson::Value* node, RenderSettings& s, std::string* error) {
    if (!node || !node->isObject()) {
        if (error) *error = "renderSettings must be an object";
        return false;
    }
    auto getStr = [&](const char* key, std::string& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::String)
            out = v->string;
    };
    auto getBool = [&](const char* key, bool& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Bool)
            out = v->boolean;
    };
    auto getInt = [&](const char* key, int& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Number)
            out = static_cast<int>(std::llround(v->number));
    };
    auto getUint = [&](const char* key, uint32_t& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Number)
            out = static_cast<uint32_t>(std::max<long long>(1, std::llround(v->number)));
    };
    auto getFloat = [&](const char* key, float& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Number)
            out = static_cast<float>(v->number);
    };
    std::string mode, fmt, codec, quality;
    getStr("outputMode", mode);
    if (!mode.empty() && !outputModeFromName(mode.c_str(), s.outputMode)) {
        if (error) *error = "unknown outputMode: " + mode;
        return false;
    }
    getStr("imageFormat", fmt);
    if (!fmt.empty()) imageFormatFromName(fmt.c_str(), s.imageFormat);
    getStr("videoCodec", codec);
    if (!codec.empty()) videoCodecFromName(codec.c_str(), s.videoCodec);
    getBool("streamingEncode", s.streamingEncode);
    getBool("keepImageSequence", s.keepImageSequence);
    getUint("width", s.width);
    getUint("height", s.height);
    getStr("qualityPreset", quality);
    if (!quality.empty()) renderQualityPresetFromName(quality.c_str(), s.qualityPreset);
    getInt("temporalSamples", s.temporalSamples);
    getBool("motionBlur", s.motionBlur);
    getFloat("shutterAngleDeg", s.shutterAngleDeg);
    getBool("frameRangeAll", s.frameRangeAll);
    getInt("frameStart", s.frameStart);
    getInt("frameEnd", s.frameEnd);
    getStr("outputDirectory", s.outputDirectory);
    getStr("videoPath", s.videoPath);
    getStr("manifestPath", s.manifestPath);
    getInt("encoderQueueCapacity", s.encoderQueueCapacity);
    getInt("readbackRingSize", s.readbackRingSize);
    getBool("resume", s.resume);
    getBool("overwriteExisting", s.overwriteExisting);
    getBool("cacheEnabled", s.cacheEnabled);
    getInt("crf", s.crf);
    getInt("bitrateKbps", s.bitrateKbps);
    getStr("preset", s.preset);
    getBool("audioEnabled", s.audioEnabled);
    getInt("audioBitrateKbps", s.audioBitrateKbps);
    getInt("debugPass", s.debugPass);
    getInt("overrideRaycastPixelSize", s.overrideRaycastPixelSize);
    getInt("overrideSdfMaxSteps", s.overrideSdfMaxSteps);
    getInt("overrideSdfSmokeSamples", s.overrideSdfSmokeSamples);
    getInt("overrideShadowMaxSteps", s.overrideShadowMaxSteps);
    getInt("overrideVegetationRenderScalePercent", s.overrideVegetationRenderScalePercent);
    getInt("overrideCloudRaymarchSteps", s.overrideCloudRaymarchSteps);
    getInt("overrideCloudLightSteps", s.overrideCloudLightSteps);
    getInt("overrideReflections", s.overrideReflections);
    getInt("overrideRefractions", s.overrideRefractions);
    getInt("overrideShadows", s.overrideShadows);
    getInt("overrideClouds", s.overrideClouds);
    getInt("overrideVegetation", s.overrideVegetation);
    getInt("overrideRayMarching", s.overrideRayMarching);
    return true;
}

void writeValue(JsonWriter& w, const AnimationValue& value) {
    w.beginObject();
    w.key("type"); w.string(animationValueTypeName(value.type));
    w.key("components");
    const int n = value.componentCount();
    w.beginArray();
    for (int i = 0; i < n; ++i) w.number(static_cast<double>(value.component(i)));
    w.endArray();
    // Tangent / handle values always serialize four components so custom
    // tangents keep full precision regardless of value type.
    w.key("raw");
    writeVec4(w, value.v, 4);
    w.endObject();
}

bool parseValueType(const std::string& name, AnimationValueType& type) {
    if (name == "float") { type = AnimationValueType::Float; return true; }
    if (name == "vec2") { type = AnimationValueType::Vec2; return true; }
    if (name == "vec3") { type = AnimationValueType::Vec3; return true; }
    if (name == "vec4") { type = AnimationValueType::Vec4; return true; }
    if (name == "color") { type = AnimationValueType::Color; return true; }
    if (name == "quat") { type = AnimationValueType::Quat; return true; }
    if (name == "bool") { type = AnimationValueType::Bool; return true; }
    if (name == "int") { type = AnimationValueType::Int; return true; }
    return false;
}

AnimationValue readValue(const geojson::Value* node) {
    AnimationValue out;
    if (!node || !node->isObject()) return out;
    AnimationValueType type = AnimationValueType::Float;
    if (const auto* t = node->find("type"); t && t->type == geojson::Value::Type::String)
        parseValueType(t->string, type);
    out.type = type;
    const geojson::Value* raw = node->find("raw");
    if (raw && raw->isArray()) {
        out.v = readVec4(raw, 4, glm::vec4(0.0f));
        return out;
    }
    const geojson::Value* comps = node->find("components");
    if (comps && comps->isArray()) {
        const int n = std::min<int>(static_cast<int>(comps->array.size()), 4);
        for (int i = 0; i < n; ++i) {
            if (comps->array[static_cast<size_t>(i)].type == geojson::Value::Type::Number)
                out.v[i] = static_cast<float>(comps->array[static_cast<size_t>(i)].number);
        }
    }
    return out;
}

void writeKeyframe(JsonWriter& w, const AnimationKeyframe& key) {
    w.beginObject();
    w.key("time"); w.number(key.timeSeconds);
    w.key("value"); writeValue(w, key.value);
    w.key("interpolation"); w.string(interpolationModeName(key.interpolation));
    w.key("useCustomTangents"); w.boolean(key.useCustomTangents);
    if (key.useCustomTangents) {
        w.key("inTangent"); writeValue(w, key.inTangent);
        w.key("outTangent"); writeValue(w, key.outTangent);
    }
    w.key("bezierIn");
    w.beginArray(); w.number(key.bezierIn.x); w.number(key.bezierIn.y); w.endArray();
    w.key("bezierOut");
    w.beginArray(); w.number(key.bezierOut.x); w.number(key.bezierOut.y); w.endArray();
    w.endObject();
}

bool readKeyframe(const geojson::Value& node, AnimationKeyframe& key) {
    if (!node.isObject()) return false;
    if (const auto* t = node.find("time"); t && t->type == geojson::Value::Type::Number)
        key.timeSeconds = t->number;
    key.value = readValue(node.find("value"));
    if (const auto* i = node.find("interpolation"); i && i->type == geojson::Value::Type::String)
        interpolationModeFromName(i->string.c_str(), key.interpolation);
    if (const auto* c = node.find("useCustomTangents"); c && c->type == geojson::Value::Type::Bool)
        key.useCustomTangents = c->boolean;
    if (key.useCustomTangents) {
        key.inTangent = readValue(node.find("inTangent"));
        key.outTangent = readValue(node.find("outTangent"));
    }
    if (const auto* b = node.find("bezierIn"); b && b->isArray() && b->array.size() >= 2) {
        if (b->array[0].type == geojson::Value::Type::Number &&
            b->array[1].type == geojson::Value::Type::Number)
            key.bezierIn = glm::vec2(static_cast<float>(b->array[0].number),
                                     static_cast<float>(b->array[1].number));
    }
    if (const auto* b = node.find("bezierOut"); b && b->isArray() && b->array.size() >= 2) {
        if (b->array[0].type == geojson::Value::Type::Number &&
            b->array[1].type == geojson::Value::Type::Number)
            key.bezierOut = glm::vec2(static_cast<float>(b->array[0].number),
                                      static_cast<float>(b->array[1].number));
    }
    return true;
}

void writeModifier(JsonWriter& w, const AnimationModifier& m) {
    w.beginObject();
    w.key("type"); w.string(animationModifierTypeName(m.type));
    w.key("blend"); w.string(animationModifierBlendName(m.blend));
    w.key("enabled"); w.boolean(m.enabled);
    w.key("amplitude"); writeVec4(w, m.amplitude, 4);
    w.key("offset"); writeVec4(w, m.offset, 4);
    w.key("frequency"); w.number(m.frequency);
    w.key("phase"); w.number(m.phase);
    w.key("seed"); w.integer(static_cast<long long>(m.seed));
    w.key("octaves"); w.integer(m.octaves);
    w.key("lacunarity"); w.number(m.lacunarity);
    w.key("gain"); w.number(m.gain);
    w.key("damping"); w.number(m.damping);
    w.endObject();
}

bool readModifier(const geojson::Value& node, AnimationModifier& m) {
    if (!node.isObject()) return false;
    if (const auto* v = node.find("type"); v && v->type == geojson::Value::Type::String)
        animationModifierTypeFromName(v->string.c_str(), m.type);
    if (const auto* v = node.find("blend"); v && v->type == geojson::Value::Type::String)
        animationModifierBlendFromName(v->string.c_str(), m.blend);
    if (const auto* v = node.find("enabled"); v && v->type == geojson::Value::Type::Bool)
        m.enabled = v->boolean;
    m.amplitude = readVec4(node.find("amplitude"), 4, m.amplitude);
    m.offset = readVec4(node.find("offset"), 4, m.offset);
    auto getFloat = [&](const char* key, float& out) {
        if (const auto* v = node.find(key); v && v->type == geojson::Value::Type::Number)
            out = static_cast<float>(v->number);
    };
    getFloat("frequency", m.frequency);
    getFloat("phase", m.phase);
    getFloat("lacunarity", m.lacunarity);
    getFloat("gain", m.gain);
    getFloat("damping", m.damping);
    if (const auto* v = node.find("seed"); v && v->type == geojson::Value::Type::Number)
        m.seed = static_cast<uint32_t>(std::max(0.0, v->number));
    if (const auto* v = node.find("octaves"); v && v->type == geojson::Value::Type::Number)
        m.octaves = static_cast<int>(std::llround(v->number));
    return true;
}

void writeTrack(JsonWriter& w, const AnimationTrack& track) {
    w.beginObject();
    w.key("propertyId"); w.string(track.propertyId);
    w.key("displayName"); w.string(track.displayName);
    w.key("enabled"); w.boolean(track.enabled);
    w.key("defaultInterpolation"); w.string(interpolationModeName(track.defaultInterpolation));
    w.key("keyframes");
    w.beginArray();
    for (const AnimationKeyframe& key : track.keyframes) writeKeyframe(w, key);
    w.endArray();
    w.key("modifiers");
    w.beginArray();
    for (const AnimationModifier& modifier : track.modifiers) writeModifier(w, modifier);
    w.endArray();
    w.endObject();
}

bool readTrack(const geojson::Value& node, AnimationTrack& track, std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "track must be an object";
        return false;
    }
    if (const auto* v = node.find("propertyId"); v && v->type == geojson::Value::Type::String)
        track.propertyId = v->string;
    if (track.propertyId.empty()) {
        if (error) *error = "track missing propertyId";
        return false;
    }
    if (const auto* v = node.find("displayName"); v && v->type == geojson::Value::Type::String)
        track.displayName = v->string;
    if (const auto* v = node.find("enabled"); v && v->type == geojson::Value::Type::Bool)
        track.enabled = v->boolean;
    if (const auto* v = node.find("defaultInterpolation");
        v && v->type == geojson::Value::Type::String) {
        InterpolationMode mode = InterpolationMode::Linear;
        if (interpolationModeFromName(v->string.c_str(), mode) &&
            mode != InterpolationMode::Inherit)
            track.defaultInterpolation = mode;
    }
    if (const auto* arr = node.find("keyframes"); arr && arr->isArray()) {
        int nextId = 0;
        for (const geojson::Value& kn : arr->array) {
            AnimationKeyframe key;
            if (!readKeyframe(kn, key)) {
                if (error) *error = "invalid keyframe";
                return false;
            }
            key.id = nextId++;
            track.keyframes.push_back(key);
        }
        track.sortKeyframes();
    }
    if (const auto* arr = node.find("modifiers"); arr && arr->isArray()) {
        for (const geojson::Value& mn : arr->array) {
            AnimationModifier modifier;
            if (!readModifier(mn, modifier)) {
                if (error) *error = "invalid modifier";
                return false;
            }
            track.modifiers.push_back(modifier);
        }
    }
    return true;
}

void writeCameraConfig(JsonWriter& w, const AnimationCameraConfig& c) {
    w.beginObject();
    w.key("up");
    w.beginArray(); w.number(c.up.x); w.number(c.up.y); w.number(c.up.z); w.endArray();
    w.key("sensorHeightMm"); w.number(c.sensorHeightMm);
    w.key("defaultFocalLengthMm"); w.number(c.defaultFocalLengthMm);
    w.key("defaultFovDegrees"); w.number(c.defaultFovDegrees);
    w.key("useFocalLength"); w.boolean(c.useFocalLength);
    w.key("lookAtTargetActive"); w.boolean(c.lookAtTargetActive);
    w.key("autoOrientAlongSpline"); w.boolean(c.autoOrientAlongSpline);
    w.key("bankInTurns"); w.boolean(c.bankInTurns);
    w.key("bankStrength"); w.number(c.bankStrength);
    w.key("showPath"); w.boolean(c.showPath);
    w.endObject();
}

void readCameraConfig(const geojson::Value* node, AnimationCameraConfig& c) {
    if (!node || !node->isObject()) return;
    if (const auto* up = node->find("up"); up && up->isArray() && up->array.size() >= 3) {
        c.up = glm::vec3(static_cast<float>(up->array[0].number),
                         static_cast<float>(up->array[1].number),
                         static_cast<float>(up->array[2].number));
    }
    auto getF = [&](const char* key, float& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Number)
            out = static_cast<float>(v->number);
    };
    auto getB = [&](const char* key, bool& out) {
        if (const auto* v = node->find(key); v && v->type == geojson::Value::Type::Bool)
            out = v->boolean;
    };
    getF("sensorHeightMm", c.sensorHeightMm);
    getF("defaultFocalLengthMm", c.defaultFocalLengthMm);
    getF("defaultFovDegrees", c.defaultFovDegrees);
    getB("useFocalLength", c.useFocalLength);
    getB("lookAtTargetActive", c.lookAtTargetActive);
    getB("autoOrientAlongSpline", c.autoOrientAlongSpline);
    getB("bankInTurns", c.bankInTurns);
    getF("bankStrength", c.bankStrength);
    getB("showPath", c.showPath);
}

void writeSequence(JsonWriter& w, const AnimationSequence& s) {
    w.beginObject();
    w.key("name"); w.string(s.name);
    w.key("duration"); w.number(s.durationSeconds);
    w.key("camera"); writeCameraConfig(w, s.camera);
    w.key("renderSettings"); writeRenderSettings(w, s.renderSettings);
    w.key("transition");
    w.beginObject();
    w.key("type"); w.string(sequenceTransitionTypeName(s.transition.type));
    w.key("duration"); w.number(s.transition.durationSeconds);
    w.endObject();
    w.key("tracks");
    w.beginArray();
    for (const AnimationTrack& track : s.tracks) writeTrack(w, track);
    w.endArray();
    w.endObject();
}

bool readSequence(const geojson::Value& node, AnimationSequence& s, std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "sequence must be an object";
        return false;
    }
    if (const auto* v = node.find("name"); v && v->type == geojson::Value::Type::String)
        s.name = v->string;
    if (const auto* v = node.find("duration"); v && v->type == geojson::Value::Type::Number)
        s.durationSeconds = std::max(0.0, v->number);
    readCameraConfig(node.find("camera"), s.camera);
    if (const auto* rs = node.find("renderSettings")) {
        if (!readRenderSettings(rs, s.renderSettings, error)) return false;
    }
    if (const auto* tr = node.find("transition"); tr && tr->isObject()) {
        if (const auto* v = tr->find("type"); v && v->type == geojson::Value::Type::String) {
            if (v->string == "crossfade") s.transition.type = SequenceTransition::Type::CrossFade;
            else s.transition.type = SequenceTransition::Type::Cut;
        }
        if (const auto* v = tr->find("duration"); v && v->type == geojson::Value::Type::Number)
            s.transition.durationSeconds = std::max(0.0, v->number);
    }
    if (const auto* arr = node.find("tracks"); arr && arr->isArray()) {
        for (const geojson::Value& tn : arr->array) {
            AnimationTrack track;
            if (!readTrack(tn, track, error)) return false;
            s.tracks.push_back(std::move(track));
        }
    }
    return true;
}

void writeAudioTrack(JsonWriter& w, const AudioTrack& track) {
    w.beginObject();
    w.key("name"); w.string(track.name);
    w.key("muted"); w.boolean(track.muted);
    w.key("gain"); w.number(track.gain);
    w.key("clips");
    w.beginArray();
    for (const AudioClip& clip : track.clips) {
        w.beginObject();
        w.key("name"); w.string(clip.name);
        w.key("path"); w.string(clip.path);
        w.key("startTime"); w.number(clip.startTime);
        w.key("trimStart"); w.number(clip.trimStart);
        w.key("trimEnd"); w.number(clip.trimEnd);
        w.key("volume"); w.number(clip.volume);
        w.key("fadeIn"); w.number(clip.fadeIn);
        w.key("fadeOut"); w.number(clip.fadeOut);
        w.key("duration"); w.number(clip.duration);
        w.endObject();
    }
    w.endArray();
    w.endObject();
}

bool readAudioTrack(const geojson::Value& node, AudioTrack& track) {
    if (!node.isObject()) return false;
    if (const auto* v = node.find("name"); v && v->type == geojson::Value::Type::String)
        track.name = v->string;
    if (const auto* v = node.find("muted"); v && v->type == geojson::Value::Type::Bool)
        track.muted = v->boolean;
    if (const auto* v = node.find("gain"); v && v->type == geojson::Value::Type::Number)
        track.gain = static_cast<float>(v->number);
    if (const auto* arr = node.find("clips"); arr && arr->isArray()) {
        for (const geojson::Value& cn : arr->array) {
            if (!cn.isObject()) continue;
            AudioClip clip;
            auto getS = [&](const char* key, std::string& out) {
                if (const auto* v = cn.find(key); v && v->type == geojson::Value::Type::String)
                    out = v->string;
            };
            auto getF = [&](const char* key, float& out) {
                if (const auto* v = cn.find(key); v && v->type == geojson::Value::Type::Number)
                    out = static_cast<float>(v->number);
            };
            auto getD = [&](const char* key, double& out) {
                if (const auto* v = cn.find(key); v && v->type == geojson::Value::Type::Number)
                    out = v->number;
            };
            getS("name", clip.name);
            getS("path", clip.path);
            getD("startTime", clip.startTime);
            getD("trimStart", clip.trimStart);
            getD("trimEnd", clip.trimEnd);
            getF("volume", clip.volume);
            getF("fadeIn", clip.fadeIn);
            getF("fadeOut", clip.fadeOut);
            getD("duration", clip.duration);
            track.clips.push_back(std::move(clip));
        }
    }
    return true;
}

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnvString(uint64_t hash, const std::string& value) {
    hash = fnvMix(hash, value.data(), value.size());
    const unsigned char sep = 0xffu;
    return fnvMix(hash, &sep, 1);
}

}  // namespace

AnimationSequence& AnimationProject::activeSequence() {
    if (sequences.empty()) ensureDefaultSequence();
    if (activeSequenceIndex < 0) activeSequenceIndex = 0;
    if (activeSequenceIndex >= static_cast<int>(sequences.size()))
        activeSequenceIndex = static_cast<int>(sequences.size()) - 1;
    return sequences[static_cast<size_t>(activeSequenceIndex)];
}

const AnimationSequence& AnimationProject::activeSequence() const {
    static const AnimationSequence fallback;
    if (sequences.empty()) return fallback;
    int index = std::clamp(activeSequenceIndex, 0, static_cast<int>(sequences.size()) - 1);
    return sequences[static_cast<size_t>(index)];
}

void AnimationProject::normalize() {
    if (frameRateNumerator <= 0 || frameRateDenominator <= 0) {
        frameRateNumerator = 30;
        frameRateDenominator = 1;
    }
    const int64_t g = std::gcd(frameRateNumerator, frameRateDenominator);
    frameRateNumerator /= g;
    frameRateDenominator /= g;
    if (!(durationSeconds > 0.0)) durationSeconds = 0.0;
    for (AnimationSequence& seq : sequences) {
        if (seq.name.empty()) seq.name = "Sequence";
        if (!(seq.durationSeconds > 0.0)) seq.durationSeconds = 0.0;
        for (AnimationTrack& track : seq.tracks) {
            track.sortKeyframes();
        }
    }
    if (sequences.empty()) ensureDefaultSequence();
    activeSequenceIndex = std::clamp(activeSequenceIndex, 0, static_cast<int>(sequences.size()) - 1);
}

void AnimationProject::configureClock(AnimationClock& clock) const {
    clock.setFrameRateRational(frameRateNumerator, frameRateDenominator);
    clock.setDuration(durationSeconds);
    clock.setLooping(looping);
}

void AnimationProject::setFrameRate(double fps) {
    AnimationClock clock;
    clock.setFrameRate(fps);
    frameRateNumerator = clock.frameRateNumerator();
    frameRateDenominator = clock.frameRateDenominator();
}

double AnimationProject::frameRate() const {
    return static_cast<double>(frameRateNumerator) /
           static_cast<double>(frameRateDenominator);
}

double AnimationProject::sequenceOverlap(int sequenceIndex) const {
    const std::vector<double> overlaps = effectiveOverlaps(*this);
    if (sequenceIndex < 0 || static_cast<size_t>(sequenceIndex) >= overlaps.size())
        return 0.0;
    return overlaps[static_cast<size_t>(sequenceIndex)];
}

double AnimationProject::combinedDuration() const {
    const int n = static_cast<int>(sequences.size());
    if (n <= 0) return 0.0;
    double total = 0.0;
    for (const AnimationSequence& seq : sequences)
        total += std::max(0.0, seq.durationSeconds);
    const std::vector<double> overlaps = effectiveOverlaps(*this);
    for (double ov : overlaps) total -= ov;
    return std::max(0.0, total);
}

double AnimationProject::sequenceStartTime(int sequenceIndex) const {
    const int n = static_cast<int>(sequences.size());
    if (n <= 0 || sequenceIndex <= 0) return 0.0;
    const int clamped = std::min(sequenceIndex, n);
    const std::vector<double> overlaps = effectiveOverlaps(*this);
    double t = 0.0;
    for (int i = 0; i < clamped; ++i) {
        t += std::max(0.0, sequences[static_cast<size_t>(i)].durationSeconds);
        if (static_cast<size_t>(i) < overlaps.size())
            t -= overlaps[static_cast<size_t>(i)];
    }
    return t;
}

int AnimationProject::sequenceAtGlobalTime(double globalTime, double* localTime) const {
    const std::vector<ActiveSequenceSample> active =
        collectActiveSamples(*this, globalTime);
    if (active.empty()) {
        if (localTime) *localTime = 0.0;
        return -1;
    }
    if (localTime) *localTime = active.front().localTime;
    return active.front().index;
}

int AnimationProject::sequenceSampleCountAtTime(double globalTimeSeconds) const {
    return static_cast<int>(collectActiveSamples(*this, globalTimeSeconds).size());
}

bool AnimationProject::sequenceSampleAtTime(double globalTimeSeconds, int sampleIndex,
                                            int& sequenceIndex, double& localTime,
                                            double& weight) const {
    const std::vector<ActiveSequenceSample> active =
        collectActiveSamples(*this, globalTimeSeconds);
    if (sampleIndex < 0 || sampleIndex >= static_cast<int>(active.size()))
        return false;
    const ActiveSequenceSample& s = active[static_cast<size_t>(sampleIndex)];
    sequenceIndex = s.index;
    localTime = s.localTime;
    weight = s.weight;
    return true;
}

void AnimationProject::evaluateAtTime(double globalTimeSeconds,
                                      std::unordered_map<std::string, AnimationValue>& out,
                                      int* sequenceIndex, double* localTime) const {
    out.clear();
    const std::vector<ActiveSequenceSample> active =
        collectActiveSamples(*this, globalTimeSeconds);
    if (active.empty()) {
        if (sequenceIndex) *sequenceIndex = -1;
        if (localTime) *localTime = 0.0;
        return;
    }
    if (sequenceIndex) *sequenceIndex = active.front().index;
    if (localTime) *localTime = active.front().localTime;
    if (active.size() == 1 || active[0].weight >= 1.0) {
        sequences[static_cast<size_t>(active[0].index)].evaluate(
            active[0].localTime, out);
        return;
    }
    std::unordered_map<std::string, AnimationValue> a, b;
    sequences[static_cast<size_t>(active[0].index)].evaluate(active[0].localTime, a);
    sequences[static_cast<size_t>(active[1].index)].evaluate(active[1].localTime, b);
    const float w = static_cast<float>(active[1].weight);
    for (const auto& [id, value] : a) {
        auto it = b.find(id);
        out[id] = (it == b.end()) ? value : blendAnimationValue(value, it->second, w);
    }
    for (const auto& [id, value] : b) {
        if (a.find(id) == a.end()) out[id] = value;
    }
}

AnimationSequence& AnimationProject::addSequence(const std::string& sequenceName) {
    AnimationSequence seq;
    seq.name = sequenceName.empty() ? ("Sequence " + std::to_string(sequences.size() + 1)) : sequenceName;
    seq.durationSeconds = durationSeconds > 0.0 ? durationSeconds : 10.0;
    seq.renderSettings = renderSettings;
    sequences.push_back(std::move(seq));
    return sequences.back();
}

bool AnimationProject::removeSequence(int index) {
    if (index < 0 || index >= static_cast<int>(sequences.size())) return false;
    sequences.erase(sequences.begin() + index);
    if (sequences.empty()) ensureDefaultSequence();
    activeSequenceIndex = std::clamp(activeSequenceIndex, 0, static_cast<int>(sequences.size()) - 1);
    return true;
}

void AnimationProject::moveSequence(int index, int newIndex) {
    if (index < 0 || index >= static_cast<int>(sequences.size())) return;
    newIndex = std::clamp(newIndex, 0, static_cast<int>(sequences.size()) - 1);
    if (index == newIndex) return;
    AnimationSequence seq = std::move(sequences[static_cast<size_t>(index)]);
    sequences.erase(sequences.begin() + index);
    sequences.insert(sequences.begin() + newIndex, std::move(seq));
    activeSequenceIndex = newIndex;
}

void AnimationProject::duplicateSequence(int index) {
    if (index < 0 || index >= static_cast<int>(sequences.size())) return;
    AnimationSequence copy = sequences[static_cast<size_t>(index)];
    copy.name += " Copy";
    sequences.insert(sequences.begin() + index + 1, std::move(copy));
    activeSequenceIndex = index + 1;
}

void AnimationProject::ensureDefaultSequence() {
    if (!sequences.empty()) return;
    AnimationSequence seq;
    seq.name = "Sequence 01";
    seq.durationSeconds = durationSeconds > 0.0 ? durationSeconds : 10.0;
    seq.renderSettings = renderSettings;
    sequences.push_back(std::move(seq));
    activeSequenceIndex = 0;
}

std::string AnimationProject::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string("vulkan-engine-animation-project");
    w.key("version"); w.integer(formatVersion);
    w.key("name"); w.string(name);
    w.key("scene");
    w.beginObject();
    w.key("path"); w.string(scenePath);
    w.key("title"); w.string(sceneTitle);
    w.key("contentVersion"); w.string(std::to_string(sceneContentVersion));
    w.endObject();
    w.key("frameRate");
    w.beginObject();
    w.key("numerator"); w.integer(static_cast<long long>(frameRateNumerator));
    w.key("denominator"); w.integer(static_cast<long long>(frameRateDenominator));
    w.key("value"); w.number(frameRate());
    w.endObject();
    w.key("duration"); w.number(durationSeconds);
    w.key("looping"); w.boolean(looping);
    w.key("resolution");
    w.beginObject();
    w.key("width"); w.integer(static_cast<long long>(renderSettings.width));
    w.key("height"); w.integer(static_cast<long long>(renderSettings.height));
    w.endObject();
    w.key("renderSettings"); writeRenderSettings(w, renderSettings);
    w.key("activeSequence"); w.integer(activeSequenceIndex);
    w.key("sequences");
    w.beginArray();
    for (const AnimationSequence& seq : sequences) writeSequence(w, seq);
    w.endArray();
    w.key("audioTracks");
    w.beginArray();
    for (const AudioTrack& track : audioTracks) writeAudioTrack(w, track);
    w.endArray();
    w.endObject();
    return w.str();
}

bool AnimationProject::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "project root must be a JSON object";
        return false;
    }
    if (const auto* fmt = root.find("format");
        fmt && fmt->type == geojson::Value::Type::String &&
        fmt->string != "vulkan-engine-animation-project") {
        if (error) *error = "unrecognized project format: " + fmt->string;
        return false;
    }
    AnimationProject loaded;
    if (const auto* v = root.find("version"); v && v->type == geojson::Value::Type::Number)
        loaded.formatVersion = static_cast<int>(std::llround(v->number));
    if (loaded.formatVersion > kFormatVersion) {
        if (error) *error = "project version is newer than supported";
        return false;
    }
    if (const auto* v = root.find("name"); v && v->type == geojson::Value::Type::String)
        loaded.name = v->string;
    if (const auto* scene = root.find("scene"); scene && scene->isObject()) {
        if (const auto* v = scene->find("path"); v && v->type == geojson::Value::Type::String)
            loaded.scenePath = v->string;
        if (const auto* v = scene->find("title"); v && v->type == geojson::Value::Type::String)
            loaded.sceneTitle = v->string;
        if (const auto* v = scene->find("contentVersion")) {
            if (v->type == geojson::Value::Type::String) {
                try { loaded.sceneContentVersion = static_cast<uint64_t>(std::stoull(v->string)); }
                catch (...) { loaded.sceneContentVersion = 0; }
            } else if (v->type == geojson::Value::Type::Number) {
                loaded.sceneContentVersion = static_cast<uint64_t>(std::max(0.0, v->number));
            }
        }
    }
    if (const auto* fr = root.find("frameRate"); fr && fr->isObject()) {
        if (const auto* v = fr->find("numerator"); v && v->type == geojson::Value::Type::Number)
            loaded.frameRateNumerator = std::llround(v->number);
        if (const auto* v = fr->find("denominator"); v && v->type == geojson::Value::Type::Number)
            loaded.frameRateDenominator = std::llround(v->number);
        if (loaded.frameRateNumerator <= 0 || loaded.frameRateDenominator <= 0) {
            if (const auto* v = fr->find("value"); v && v->type == geojson::Value::Type::Number)
                loaded.setFrameRate(v->number);
        }
    }
    if (const auto* v = root.find("duration"); v && v->type == geojson::Value::Type::Number)
        loaded.durationSeconds = std::max(0.0, v->number);
    if (const auto* v = root.find("looping"); v && v->type == geojson::Value::Type::Bool)
        loaded.looping = v->boolean;
    if (const auto* rs = root.find("renderSettings")) {
        if (!readRenderSettings(rs, loaded.renderSettings, error)) return false;
    }
    if (const auto* res = root.find("resolution"); res && res->isObject()) {
        if (const auto* v = res->find("width"); v && v->type == geojson::Value::Type::Number)
            loaded.renderSettings.width = static_cast<uint32_t>(std::max<long long>(1, std::llround(v->number)));
        if (const auto* v = res->find("height"); v && v->type == geojson::Value::Type::Number)
            loaded.renderSettings.height = static_cast<uint32_t>(std::max<long long>(1, std::llround(v->number)));
    }
    if (const auto* v = root.find("activeSequence"); v && v->type == geojson::Value::Type::Number)
        loaded.activeSequenceIndex = static_cast<int>(std::llround(v->number));
    if (const auto* arr = root.find("sequences"); arr && arr->isArray()) {
        for (const geojson::Value& sn : arr->array) {
            AnimationSequence seq;
            if (!readSequence(sn, seq, error)) return false;
            loaded.sequences.push_back(std::move(seq));
        }
    }
    if (const auto* arr = root.find("audioTracks"); arr && arr->isArray()) {
        for (const geojson::Value& an : arr->array) {
            AudioTrack track;
            if (!readAudioTrack(an, track)) {
                if (error) *error = "invalid audio track";
                return false;
            }
            loaded.audioTracks.push_back(std::move(track));
        }
    }
    loaded.normalize();
    *this = std::move(loaded);
    return true;
}

bool AnimationProject::saveToFile(const std::string& path, std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string tmp = path + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open project file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            if (!out) {
                if (error) *error = "failed writing project file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(tmp, path, ec);
            if (ec) {
                if (error) *error = "failed to replace project file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool AnimationProject::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open project file: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return deserialize(ss.str(), error);
}

uint64_t AnimationProject::contentHash() const {
    const std::string text = serialize();
    uint64_t hash = 1469598103934665603ull;
    hash = fnvString(hash, scenePath);
    hash = fnvString(hash, sceneTitle);
    hash = fnvMix(hash, &sceneContentVersion, sizeof(sceneContentVersion));
    hash = fnvString(hash, text);
    return hash;
}

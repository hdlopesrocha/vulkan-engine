#include "src/core/voice/identity/VoiceIdentityProfile.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

bool inRange(float value, float lo, float hi) {
    return std::isfinite(value) && value >= lo && value <= hi;
}

geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value stringValue(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

bool readString(const geojson::Value& node, const char* key, std::string& out) {
    return documentJsonReadString(node, key, out);
}

bool readNumber(const geojson::Value& node, const char* key, float& out) {
    if (!documentJsonMember(node, key)) return false;
    double value = 0.0;
    if (!documentJsonReadNumber(node, key, value)) return false;
    if (!std::isfinite(value)) return false;
    out = static_cast<float>(value);
    return true;
}

bool readRequiredNumber(const geojson::Value& node, const char* key, float& out,
                        std::string* error) {
    if (!readNumber(node, key, out)) {
        if (error) *error = std::string("missing or non-numeric field: ") + key;
        return false;
    }
    return true;
}

}  // namespace

void VoiceIdentityProfile::sanitize() {
    if (version != kCurrentVersion) version = kCurrentVersion;
    if (id.empty()) id = "voice.identity.mid";
    if (name.empty()) name = id;
    baseF0Hz = clampFinite(baseF0Hz, 70.0f, 320.0f, 120.0f);
    pitchRangeSemitones =
        clampFinite(pitchRangeSemitones, 0.0f, 24.0f, 8.0f);
    pitchVariation = clampFinite(pitchVariation, 0.0f, 1.0f, 0.45f);
    formantScale = clampFinite(formantScale, 0.75f, 1.35f, 1.0f);
    formantBandwidthScale =
        clampFinite(formantBandwidthScale, 0.5f, 2.0f, 1.0f);
    overallGain = clampFinite(overallGain, 0.0f, 1.5f, 0.85f);
    breathiness = clampFinite(breathiness, 0.0f, 1.0f, 0.10f);
    spectralBrightness =
        clampFinite(spectralBrightness, 0.0f, 1.0f, 0.50f);
    roughness = clampFinite(roughness, 0.0f, 1.0f, 0.05f);
    voicingStrength = clampFinite(voicingStrength, 0.0f, 1.0f, 1.0f);
    speakingRate = clampFinite(speakingRate, 0.5f, 2.0f, 1.0f);
}

bool VoiceIdentityProfile::valid() const {
    return version == kCurrentVersion && !id.empty() && !name.empty() &&
           inRange(baseF0Hz, 70.0f, 320.0f) &&
           inRange(pitchRangeSemitones, 0.0f, 24.0f) &&
           inRange(pitchVariation, 0.0f, 1.0f) &&
           inRange(formantScale, 0.75f, 1.35f) &&
           inRange(formantBandwidthScale, 0.5f, 2.0f) &&
           inRange(overallGain, 0.0f, 1.5f) &&
           inRange(breathiness, 0.0f, 1.0f) &&
           inRange(spectralBrightness, 0.0f, 1.0f) &&
           inRange(roughness, 0.0f, 1.0f) &&
           inRange(voicingStrength, 0.0f, 1.0f) &&
           inRange(speakingRate, 0.5f, 2.0f);
}

geojson::Value VoiceIdentityProfile::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "version", numberValue(version));
    documentJsonSetMember(out, "id", stringValue(id));
    documentJsonSetMember(out, "name", stringValue(name));
    documentJsonSetMember(out, "baseF0Hz", numberValue(baseF0Hz));
    documentJsonSetMember(out, "pitchRangeSemitones",
                          numberValue(pitchRangeSemitones));
    documentJsonSetMember(out, "pitchVariation", numberValue(pitchVariation));
    documentJsonSetMember(out, "formantScale", numberValue(formantScale));
    documentJsonSetMember(out, "formantBandwidthScale",
                          numberValue(formantBandwidthScale));
    documentJsonSetMember(out, "overallGain", numberValue(overallGain));
    documentJsonSetMember(out, "breathiness", numberValue(breathiness));
    documentJsonSetMember(out, "spectralBrightness",
                          numberValue(spectralBrightness));
    documentJsonSetMember(out, "roughness", numberValue(roughness));
    documentJsonSetMember(out, "voicingStrength", numberValue(voicingStrength));
    documentJsonSetMember(out, "speakingRate", numberValue(speakingRate));
    return out;
}

bool VoiceIdentityProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "voice identity profile must be a JSON object";
        return false;
    }
    double versionValue = 0.0;
    if (!documentJsonReadNumber(node, "version", versionValue) ||
        versionValue != static_cast<double>(kCurrentVersion)) {
        if (error) *error = "unsupported or missing voice identity version";
        return false;
    }
    VoiceIdentityProfile loaded;
    loaded.version = kCurrentVersion;
    if (!readString(node, "id", loaded.id) || loaded.id.empty()) {
        if (error) *error = "voice identity id is required and non-empty";
        return false;
    }
    if (!readString(node, "name", loaded.name) || loaded.name.empty()) {
        if (error) *error = "voice identity name is required and non-empty";
        return false;
    }
    if (!readRequiredNumber(node, "baseF0Hz", loaded.baseF0Hz, error) ||
        !readRequiredNumber(node, "pitchRangeSemitones",
                            loaded.pitchRangeSemitones, error) ||
        !readRequiredNumber(node, "pitchVariation", loaded.pitchVariation, error) ||
        !readRequiredNumber(node, "formantScale", loaded.formantScale, error) ||
        !readRequiredNumber(node, "formantBandwidthScale",
                            loaded.formantBandwidthScale, error) ||
        !readRequiredNumber(node, "overallGain", loaded.overallGain, error) ||
        !readRequiredNumber(node, "breathiness", loaded.breathiness, error) ||
        !readRequiredNumber(node, "spectralBrightness",
                            loaded.spectralBrightness, error) ||
        !readRequiredNumber(node, "roughness", loaded.roughness, error) ||
        !readRequiredNumber(node, "voicingStrength", loaded.voicingStrength, error) ||
        !readRequiredNumber(node, "speakingRate", loaded.speakingRate, error)) {
        return false;
    }
    if (!loaded.valid()) {
        if (error) *error = "voice identity parameter out of valid range";
        return false;
    }
    *this = std::move(loaded);
    return true;
}

uint64_t VoiceIdentityProfile::contentHash() const {
    const uint64_t base = documentJsonHash(toJson());
    return base ^ (static_cast<uint64_t>(base >> 32u) * 0x9e3779b97f4a7c15ull);
}

bool VoiceIdentityProfile::saveToFile(const std::string& path,
                                      std::string* error) const {
    VoiceIdentityProfile copy = *this;
    copy.sanitize();
    if (!copy.valid()) {
        if (error) *error = "invalid voice identity profile";
        return false;
    }
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path())
        std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot open voice identity profile for writing: " + path;
        return false;
    }
    out << documentJsonString(copy.toJson()) << "\n";
    if (!out) {
        if (error) *error = "failed writing voice identity profile: " + path;
        return false;
    }
    return true;
}

bool VoiceIdentityProfile::loadFromFile(const std::string& path,
                                        std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open voice identity profile: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    geojson::Value node;
    std::string parseError;
    if (!geojson::parse(ss.str(), node, parseError)) {
        if (error) *error = "voice identity JSON parse failed: " + parseError;
        return false;
    }
    return fromJson(node, error);
}

FormantVoice VoiceIdentityProfile::toFormantVoice() const {
    // Clamp each numeric control without copying profile strings, so this
    // mapping is allocation-free on the synthesis/producer path.
    FormantVoice voice;
    voice.baseF0Hz = clampFinite(baseF0Hz, 70.0f, 320.0f, 120.0f);
    voice.pitchRangeSemitones =
        clampFinite(pitchRangeSemitones, 0.0f, 24.0f, 8.0f);
    voice.pitchVariation = clampFinite(pitchVariation, 0.0f, 1.0f, 0.45f);
    voice.formantScale = clampFinite(formantScale, 0.75f, 1.35f, 1.0f);
    voice.formantBandwidthScale =
        clampFinite(formantBandwidthScale, 0.5f, 2.0f, 1.0f);
    voice.overallGain = clampFinite(overallGain, 0.0f, 1.5f, 0.85f);
    voice.breathiness = clampFinite(breathiness, 0.0f, 1.0f, 0.10f);
    voice.spectralBrightness =
        clampFinite(spectralBrightness, 0.0f, 1.0f, 0.50f);
    voice.roughness = clampFinite(roughness, 0.0f, 1.0f, 0.05f);
    voice.voicingStrength = clampFinite(voicingStrength, 0.0f, 1.0f, 1.0f);
    voice.speakingRate = clampFinite(speakingRate, 0.5f, 2.0f, 1.0f);
    return voice;
}

VoiceIdentityProfile VoiceIdentityProfile::fromFormantVoice(
    const FormantVoice& voice, const std::string& id, const std::string& name) {
    VoiceIdentityProfile profile;
    profile.id = id;
    profile.name = name;
    profile.baseF0Hz = voice.baseF0Hz;
    profile.pitchRangeSemitones = voice.pitchRangeSemitones;
    profile.pitchVariation = voice.pitchVariation;
    profile.formantScale = voice.formantScale;
    profile.formantBandwidthScale = voice.formantBandwidthScale;
    profile.overallGain = voice.overallGain;
    profile.breathiness = voice.breathiness;
    profile.spectralBrightness = voice.spectralBrightness;
    profile.roughness = voice.roughness;
    profile.voicingStrength = voice.voicingStrength;
    profile.speakingRate = voice.speakingRate;
    profile.sanitize();
    return profile;
}

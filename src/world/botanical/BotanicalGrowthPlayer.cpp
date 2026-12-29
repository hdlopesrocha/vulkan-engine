#include "src/world/botanical/BotanicalGrowthPlayer.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jbool(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}

} // namespace

void BotanicalGrowthPlayer::seek(float seconds, float durationSeconds) {
    const float duration = std::max(0.1f, durationSeconds);
    timeSeconds = std::clamp(seconds, 0.0f, duration);
}

void BotanicalGrowthPlayer::advance(float deltaSeconds, float durationSeconds) {
    if (!playing) return;
    const float duration = std::max(0.1f, durationSeconds);
    const float step = deltaSeconds * std::max(0.0f, speed);
    timeSeconds += step;
    if (loop) {
        timeSeconds = std::fmod(timeSeconds, duration);
        if (timeSeconds < 0.0f) timeSeconds += duration;
    } else {
        timeSeconds = std::clamp(timeSeconds, 0.0f, duration);
        if (timeSeconds >= duration) playing = false;
    }
}

BotanicalGrowthState BotanicalGrowthPlayer::evaluate(
    const BotanicalGrowthTimeline& timeline) const {
    return timeline.evaluateAtDevelopment(
        timeline.normalizeTime(timeSeconds));
}

std::string BotanicalGrowthPlayer::serialize() const {
    geojson::Value root = jobject();
    geojson::Value format;
    format.type = geojson::Value::Type::String;
    format.string = "vulkan-botanical-growth-playback";
    documentJsonSetMember(root, "format", std::move(format));
    documentJsonSetMember(root, "version", jnum(1));
    documentJsonSetMember(root, "playing", jbool(playing));
    documentJsonSetMember(root, "timeSeconds", jnum(timeSeconds));
    documentJsonSetMember(root, "speed", jnum(speed));
    documentJsonSetMember(root, "loop", jbool(loop));
    JsonWriter writer;
    documentJsonWrite(writer, root);
    return writer.str();
}

bool BotanicalGrowthPlayer::deserialize(const std::string& json,
                                        std::string* error) {
    const geojson::Value node = documentJsonParseOrNull(json);
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "growth playback JSON parse error";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(node, "format", format) ||
        format != "vulkan-botanical-growth-playback") {
        if (error) *error = "growth playback format mismatch";
        return false;
    }
    double version = 1.0;
    if (!documentJsonReadNumber(node, "version", version) ||
        !std::isfinite(version) || std::floor(version) != version ||
        version < 1.0 || version > 1.0) {
        if (error) *error = "growth playback version unsupported";
        return false;
    }
    double time = 0.0, spd = 1.0;
    if (!documentJsonReadBool(node, "playing", playing) ||
        !documentJsonReadBool(node, "loop", loop) ||
        !documentJsonReadNumber(node, "timeSeconds", time) ||
        !std::isfinite(time) ||
        !documentJsonReadNumber(node, "speed", spd) || !std::isfinite(spd)) {
        if (error) *error = "growth playback field missing/invalid";
        return false;
    }
    timeSeconds = std::max(0.0f, static_cast<float>(time));
    speed = std::max(0.0f, static_cast<float>(spd));
    return validate(error);
}

bool BotanicalGrowthPlayer::validate(std::string* error) const {
    if (!std::isfinite(timeSeconds) || timeSeconds < 0.0f) {
        if (error) *error = "growth playback time invalid";
        return false;
    }
    if (!std::isfinite(speed) || speed < 0.0f || speed > 64.0f) {
        if (error) *error = "growth playback speed invalid";
        return false;
    }
    return true;
}

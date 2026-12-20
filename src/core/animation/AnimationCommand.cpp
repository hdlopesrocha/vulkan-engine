#include "src/core/animation/AnimationCommand.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
uint64_t mixHash(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}
uint64_t mixString(uint64_t hash, const std::string& value) {
    hash = mixHash(hash, value.data(), value.size());
    const unsigned char sep = 0xffu;
    return mixHash(hash, &sep, 1u);
}
uint64_t mixValue(uint64_t hash, const geojson::Value& value) {
    const std::string text = animationJsonString(value);
    return mixString(hash, text);
}
void writeUint64(JsonWriter& w, uint64_t value) {
    w.string(std::to_string(value));
}
bool readUint64(const geojson::Value* node, uint64_t& out) {
    if (!node) return false;
    if (node->type == geojson::Value::Type::String) {
        try {
            size_t used = 0;
            const unsigned long long value = std::stoull(node->string, &used);
            if (used != node->string.size()) return false;
            out = static_cast<uint64_t>(value);
            return true;
        } catch (...) {
            return false;
        }
    }
    if (node->type == geojson::Value::Type::Number && std::isfinite(node->number) &&
        node->number >= 0.0) {
        out = static_cast<uint64_t>(node->number);
        return true;
    }
    return false;
}
} // namespace

bool AnimationCommand::validBasic(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("command id is empty");
    if (type.empty()) return fail("command type is empty");
    if (schemaVersion == 0u) return fail("command schema version must be positive");
    if (!std::isfinite(timeSeconds) || timeSeconds < 0.0) {
        return fail("command time must be finite and non-negative");
    }
    if (frameIndex < 0) return fail("command frame index must be non-negative");
    if (parameters.type != geojson::Value::Type::Null &&
        parameters.type != geojson::Value::Type::Object) {
        return fail("command parameters must be a JSON object");
    }
    return true;
}

void AnimationCommand::sortDependencies() {
    std::sort(dependencies.begin(), dependencies.end());
    dependencies.erase(std::unique(dependencies.begin(), dependencies.end()),
                       dependencies.end());
}

void AnimationCommand::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("id"); w.string(id);
    w.key("type"); w.string(type);
    w.key("schemaVersion"); w.integer(static_cast<long long>(schemaVersion));
    w.key("time"); w.number(timeSeconds);
    w.key("frame"); w.integer(static_cast<long long>(frameIndex));
    w.key("sequence"); w.integer(static_cast<long long>(sequence));
    w.key("target"); w.string(target);
    w.key("parameters");
    if (parameters.type == geojson::Value::Type::Object) {
        animationWriteJson(w, parameters);
    } else {
        w.beginObject();
        w.endObject();
    }
    w.key("dependencies");
    w.beginArray();
    for (const std::string& dep : dependencies) w.string(dep);
    w.endArray();
    w.key("randomSeed"); writeUint64(w, randomSeed);
    w.key("description"); w.string(description);
    w.key("group"); w.string(group);
    w.key("metadata");
    if (metadata.type != geojson::Value::Type::Null) animationWriteJson(w, metadata);
    else w.nullValue();
    w.key("enabled"); w.boolean(enabled);
    w.key("recorded"); w.boolean(recorded);
    w.key("status"); w.string(animationCommandStatusName(status));
    w.key("error"); w.string(error);
    w.key("validation"); w.string(validationInfo);
    w.endObject();
}

bool AnimationCommand::readJson(const geojson::Value& node, AnimationCommand& out,
                                std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("command entry must be an object");
    AnimationCommand cmd;
    auto getString = [&](const char* key, std::string& dst, bool required) {
        const auto* v = animationJsonMember(node, key);
        if (!v) return !required;
        if (v->type != geojson::Value::Type::String)
            return !required ? true : (fail(std::string("command field must be string: ") + key), false);
        dst = v->string;
        return true;
    };
    if (!getString("id", cmd.id, true) ||
        !getString("type", cmd.type, true)) return false;
    if (const auto* v = animationJsonMember(node, "schemaVersion")) {
        if (!animationJsonIsFiniteNumber(*v) || v->number < 1.0 ||
            v->number > 4294967295.0)
            return fail("invalid command schemaVersion");
        cmd.schemaVersion = static_cast<uint32_t>(std::llround(v->number));
    }
    auto getNumber = [&](const char* key, double& dst, bool required) {
        const auto* v = animationJsonMember(node, key);
        if (!v) return !required;
        if (!animationJsonIsFiniteNumber(*v)) {
            fail(std::string("command field must be finite number: ") + key);
            return false;
        }
        dst = v->number;
        return true;
    };
    if (!getNumber("time", cmd.timeSeconds, true)) return false;
    if (const auto* v = animationJsonMember(node, "frame")) {
        if (!animationJsonIsFiniteNumber(*v)) return fail("invalid command frame");
        cmd.frameIndex = static_cast<int64_t>(std::llround(v->number));
    } else {
        return fail("command missing frame");
    }
    if (const auto* v = animationJsonMember(node, "sequence")) {
        if (!animationJsonIsFiniteNumber(*v) || v->number < 0.0)
            return fail("invalid command sequence");
        cmd.sequence = static_cast<uint64_t>(std::llround(v->number));
    } else {
        return fail("command missing sequence");
    }
    getString("target", cmd.target, false);
    if (const auto* v = animationJsonMember(node, "parameters")) {
        if (!v->isObject()) return fail("command parameters must be an object");
        cmd.parameters = *v;
    } else {
        cmd.parameters.type = geojson::Value::Type::Object;
    }
    if (const auto* deps = animationJsonMember(node, "dependencies")) {
        if (!deps->isArray()) return fail("command dependencies must be an array");
        for (const geojson::Value& dep : deps->array) {
            if (dep.type != geojson::Value::Type::String)
                return fail("command dependency must be a string");
            cmd.dependencies.push_back(dep.string);
        }
        cmd.sortDependencies();
    }
    if (const auto* v = animationJsonMember(node, "randomSeed")) {
        if (!readUint64(v, cmd.randomSeed)) return fail("invalid command randomSeed");
    }
    getString("description", cmd.description, false);
    getString("group", cmd.group, false);
    if (const auto* v = animationJsonMember(node, "metadata")) {
        if (v->type != geojson::Value::Type::Null) cmd.metadata = *v;
    }
    if (const auto* v = animationJsonMember(node, "enabled"); v &&
        v->type == geojson::Value::Type::Bool) cmd.enabled = v->boolean;
    if (const auto* v = animationJsonMember(node, "recorded"); v &&
        v->type == geojson::Value::Type::Bool) cmd.recorded = v->boolean;
    if (const auto* v = animationJsonMember(node, "status"); v &&
        v->type == geojson::Value::Type::String) {
        AnimationCommandStatus st = AnimationCommandStatus::Pending;
        if (!animationCommandStatusFromName(v->string.c_str(), st))
            return fail("unknown command status: " + v->string);
        cmd.status = st;
    }
    getString("error", cmd.error, false);
    getString("validation", cmd.validationInfo, false);
    std::string basicError;
    if (!cmd.validBasic(&basicError)) return fail(basicError);
    out = std::move(cmd);
    return true;
}

uint64_t AnimationCommand::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mixString(h, id);
    h = mixString(h, type);
    h = mixHash(h, &schemaVersion, sizeof(schemaVersion));
    h = mixHash(h, &timeSeconds, sizeof(timeSeconds));
    h = mixHash(h, &frameIndex, sizeof(frameIndex));
    h = mixHash(h, &sequence, sizeof(sequence));
    h = mixString(h, target);
    h = mixValue(h, parameters);
    for (const std::string& dep : dependencies) h = mixString(h, dep);
    h = mixHash(h, &randomSeed, sizeof(randomSeed));
    h = mixString(h, description);
    h = mixString(h, group);
    if (metadata.type != geojson::Value::Type::Null) h = mixValue(h, metadata);
    const uint8_t flags = static_cast<uint8_t>((enabled ? 1u : 0u) |
                                               (recorded ? 2u : 0u));
    h = mixHash(h, &flags, sizeof(flags));
    return h;
}

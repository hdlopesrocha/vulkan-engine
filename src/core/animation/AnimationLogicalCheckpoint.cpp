#include "src/core/animation/AnimationLogicalCheckpoint.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
uint64_t mix(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t mixStr(uint64_t h, const std::string& s) {
    h = mix(h, s.data(), s.size());
    const unsigned char sep = 0xffu;
    return mix(h, &sep, 1u);
}
const std::set<std::string>& forbidden() {
    static const std::set<std::string> keys = {
        "octree", "octrees", "nodes", "children", "topology", "octreenodes",
        "octree_nodes", "octree_state", "sdf", "sdfarray", "sdf_array",
        "gpu", "buffers", "gpucache", "gpu_cache", "allocations",
        "cachedgeometry", "cached_geometry", "meshcache", "mesh_cache"
    };
    return keys;
}
bool scan(const geojson::Value& v, std::string& found) {
    if (v.isObject()) {
        for (const auto& [key, child] : v.object) {
            std::string lower = key;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (forbidden().count(lower)) { found = key; return true; }
            if (scan(child, found)) return true;
        }
    } else if (v.isArray()) {
        for (const auto& child : v.array) if (scan(child, found)) return true;
    }
    return false;
}
} // namespace

AnimationLogicalCheckpoint::AnimationLogicalCheckpoint() {
    proceduralState.type = geojson::Value::Type::Object;
}

bool AnimationLogicalCheckpoint::containsForbiddenState(std::string* foundKey) const {
    std::string found;
    if (scan(proceduralState, found)) {
        if (foundKey) *foundKey = found;
        return true;
    }
    return false;
}

uint64_t AnimationLogicalCheckpoint::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mix(h, &timeSeconds, sizeof(timeSeconds));
    h = mix(h, &frameIndex, sizeof(frameIndex));
    for (const std::string& id : executedCommandIds) h = mixStr(h, id);
    h = mix(h, &commandLogHash, sizeof(commandLogHash));
    h = mix(h, &simulationStepCount, sizeof(simulationStepCount));
    h = mix(h, &simulationStateHash, sizeof(simulationStateHash));
    h = mix(h, &hostLogicalStateHash, sizeof(hostLogicalStateHash));
    return h;
}

void AnimationLogicalCheckpoint::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("time"); w.number(timeSeconds);
    w.key("frame"); w.integer(static_cast<long long>(frameIndex));
    w.key("executedCommandCount"); w.integer(static_cast<long long>(executedCommandCount));
    w.key("executedCommandIds");
    w.beginArray();
    for (const std::string& id : executedCommandIds) w.string(id);
    w.endArray();
    w.key("commandLogHash"); w.string(std::to_string(commandLogHash));
    w.key("lastCommandSequence"); w.string(std::to_string(lastCommandSequence));
    w.key("fixedTimeStep"); w.number(fixedTimeStep);
    w.key("simulationStepCount"); w.string(std::to_string(simulationStepCount));
    w.key("simulationTime"); w.number(simulationTime);
    w.key("simulationStateHash"); w.string(std::to_string(simulationStateHash));
    w.key("propertyEvaluationTime"); w.number(propertyEvaluationTime);
    w.key("proceduralStateHash"); w.string(std::to_string(proceduralStateHash));
    w.key("proceduralState"); animationWriteJson(w, proceduralState);
    w.key("hostLogicalStateHash"); w.string(std::to_string(hostLogicalStateHash));
    w.endObject();
}

bool AnimationLogicalCheckpoint::readJson(const geojson::Value& node,
                                          AnimationLogicalCheckpoint& out,
                                          std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "checkpoint must be an object";
        return false;
    }
    AnimationLogicalCheckpoint c;
    animationJsonReadNumber(node, "time", c.timeSeconds);
    if (const auto* v = animationJsonMember(node, "frame");
        v && animationJsonIsFiniteNumber(*v)) c.frameIndex = static_cast<int64_t>(std::llround(v->number));
    if (const auto* v = animationJsonMember(node, "executedCommandCount");
        v && animationJsonIsFiniteNumber(*v))
        c.executedCommandCount = static_cast<size_t>(std::max(0.0, v->number));
    if (const auto* arr = animationJsonMember(node, "executedCommandIds");
        arr && arr->isArray()) {
        for (const geojson::Value& item : arr->array)
            if (item.type == geojson::Value::Type::String) c.executedCommandIds.push_back(item.string);
    }
    auto readU = [&](const char* key, uint64_t& dst) {
        const auto* v = animationJsonMember(node, key);
        if (!v) return;
        if (v->type == geojson::Value::Type::String) {
            try { dst = std::stoull(v->string); } catch (...) {}
        } else if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0)
            dst = static_cast<uint64_t>(v->number);
    };
    readU("commandLogHash", c.commandLogHash);
    readU("lastCommandSequence", c.lastCommandSequence);
    readU("simulationStepCount", c.simulationStepCount);
    readU("simulationStateHash", c.simulationStateHash);
    readU("proceduralStateHash", c.proceduralStateHash);
    readU("hostLogicalStateHash", c.hostLogicalStateHash);
    animationJsonReadNumber(node, "fixedTimeStep", c.fixedTimeStep);
    animationJsonReadNumber(node, "simulationTime", c.simulationTime);
    animationJsonReadNumber(node, "propertyEvaluationTime", c.propertyEvaluationTime);
    if (const auto* v = animationJsonMember(node, "proceduralState"); v && v->isObject())
        c.proceduralState = *v;
    std::string found;
    if (c.containsForbiddenState(&found)) {
        if (error) *error = "checkpoint contains forbidden generated state: " + found;
        return false;
    }
    out = std::move(c);
    return true;
}

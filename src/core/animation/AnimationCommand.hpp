#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationCommandStatus.hpp"
#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// First-class serializable command record. Parameters are canonical JSON data;
// no pointers, lambdas or runtime-only objects live here.
struct AnimationCommand {
    std::string id;
    std::string type;
    uint32_t schemaVersion = 1;
    double timeSeconds = 0.0;
    int64_t frameIndex = 0;
    uint64_t sequence = 0;
    std::string target;
    geojson::Value parameters;
    std::vector<std::string> dependencies;
    uint64_t randomSeed = 0;
    std::string description;
    std::string group;
    geojson::Value metadata;
    bool enabled = true;
    bool recorded = true;
    AnimationCommandStatus status = AnimationCommandStatus::Pending;
    std::string error;
    std::string validationInfo;

    bool validBasic(std::string* error = nullptr) const;
    void sortDependencies();
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationCommand& out,
                         std::string* error = nullptr);
    uint64_t contentHash() const;
};

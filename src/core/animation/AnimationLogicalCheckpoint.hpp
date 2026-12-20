#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Logical reconstruction metadata only. A checkpoint records where playback is
// in command/simulation/property time; it never stores octree nodes, topology,
// GPU buffers or cached geometry.
struct AnimationLogicalCheckpoint {
    double timeSeconds = 0.0;
    int64_t frameIndex = 0;
    size_t executedCommandCount = 0;
    std::vector<std::string> executedCommandIds;
    uint64_t commandLogHash = 0;
    uint64_t lastCommandSequence = 0;
    double fixedTimeStep = 0.0;
    uint64_t simulationStepCount = 0;
    double simulationTime = 0.0;
    uint64_t simulationStateHash = 0;
    double propertyEvaluationTime = 0.0;
    uint64_t proceduralStateHash = 0;
    geojson::Value proceduralState; // seed/generator metadata, never geometry
    uint64_t hostLogicalStateHash = 0;

    AnimationLogicalCheckpoint();
    bool containsForbiddenState(std::string* foundKey = nullptr) const;
    uint64_t contentHash() const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationLogicalCheckpoint& out,
                         std::string* error = nullptr);
};

#pragma once

#include <map>
#include <string>

// Runtime muscle activation overrides keyed by stable muscle id. Values are
// clamped to [0,1]; muscles without an entry use their resting activation or
// pose-derived activation inside the deformer.
class MuscleActivationState {
public:
    MuscleActivationState() = default;

    void setActivation(const std::string& muscleId, float activation);
    bool hasActivation(const std::string& muscleId) const;
    float activation(const std::string& muscleId) const;
    const std::map<std::string, float>& entries() const { return values_; }
    void clear();
    void sanitize();
    bool empty() const { return values_.empty(); }
    size_t size() const { return values_.size(); }

    // Maps stable animation channel aliases such as "BicepsLeft" or
    // "QuadricepsLeft" to one or more muscle ids; returns count written.
    static size_t muscleIdsForChannelAlias(const std::string& alias,
                                           std::string* outIds,
                                           size_t maxIds);

private:
    std::map<std::string, float> values_;
};

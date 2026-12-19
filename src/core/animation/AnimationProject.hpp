#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AudioTrack.hpp"
#include "src/core/animation/RenderSettings.hpp"

// Serializable Animation Studio project document: frame rate/duration,
// multiple sequences with tracks/render settings/camera config/transitions,
// audio tracks and render defaults. Saved as deterministic pretty JSON.
class AnimationProject {
public:
    static constexpr int kFormatVersion = 1;

    std::string name = "Untitled Animation";
    int formatVersion = kFormatVersion;

    // Scene identity for snapshots/cache keys.
    std::string scenePath;
    std::string sceneTitle;
    uint64_t sceneContentVersion = 0;

    // Timing.
    int64_t frameRateNumerator = 30;
    int64_t frameRateDenominator = 1;
    double durationSeconds = 10.0;
    bool looping = false;

    // Default export settings (also copied into new sequences).
    RenderSettings renderSettings;

    std::vector<AnimationSequence> sequences;
    int activeSequenceIndex = 0;
    std::vector<AudioTrack> audioTracks;

    AnimationSequence& activeSequence();
    const AnimationSequence& activeSequence() const;

    void configureClock(AnimationClock& clock) const;
    void setFrameRate(double fps);
    double frameRate() const;

    // Combined timeline (sequences laid end-to-end; CrossFade transitions
    // overlap the outgoing tail and incoming head by the clamped transition
    // duration, so the combined duration shrinks by each effective overlap).
    double combinedDuration() const;
    double sequenceStartTime(int sequenceIndex) const;
    // Effective outgoing overlap between sequenceIndex and sequenceIndex+1
    // (clamped by both durations and previous incoming overlap so triple
    // overlaps cannot occur).
    double sequenceOverlap(int sequenceIndex) const;
    // Primary/outgoing sequence lookup (kept for single-sequence callers/UI).
    int sequenceAtGlobalTime(double globalTime, double* localTime = nullptr) const;
    // Number of active sequence samples at globalTime (1 normally, 2 inside a
    // CrossFade overlap). Sample 0 is the outgoing sequence, sample 1 incoming.
    int sequenceSampleCountAtTime(double globalTimeSeconds) const;
    bool sequenceSampleAtTime(double globalTimeSeconds, int sampleIndex,
                              int& sequenceIndex, double& localTime,
                              double& weight) const;
    // Evaluates the active sequence(s) at globalTime. Inside a CrossFade
    // overlap the two sequences' track maps are blended by the incoming weight
    // (quaternions slerped, numeric/color values lerped, bools switched at
    // 0.5). Offline export renders the two shots separately and dissolves
    // their pixels instead of using this value blend.
    void evaluateAtTime(double globalTimeSeconds,
                        std::unordered_map<std::string, AnimationValue>& out,
                        int* sequenceIndex = nullptr,
                        double* localTime = nullptr) const;

    // Sequence management helpers.
    AnimationSequence& addSequence(const std::string& name = "Sequence");
    bool removeSequence(int index);
    void moveSequence(int index, int newIndex);
    void duplicateSequence(int index);
    void ensureDefaultSequence();

    // Deterministic JSON serialization.
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    // Stable project-content hash for render identity / frame cache keys
    // (includes scene identity, timing, render settings, tracks and modifiers).
    uint64_t contentHash() const;

private:
    void normalize();
};

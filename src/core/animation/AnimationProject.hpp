#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/AnimationCommandLog.hpp"
#include "src/core/animation/AnimationSceneRecipe.hpp"
#include "src/core/animation/LunarBodyReference.hpp"
#include "src/core/animation/EarthBodyReference.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationSimulationConfig.hpp"
#include "src/core/animation/AudioTrack.hpp"
#include "src/core/animation/SpeechTrack.hpp"
#include "src/core/animation/RenderSettings.hpp"

// Serializable Animation Studio project document (version 2, .vkanim):
// five layers sharing one deterministic document: Scene Recipe, Command Log,
// continuous Animation Tracks, Simulation Timeline and Render Configuration.
// Legacy version 1 projects (vulkan-engine-animation-project) are migrated on
// load. Serialized documents never contain octree/GPU state.
class AnimationProject {
public:
    static constexpr int kFormatVersion = 2;
    static constexpr const char* kFormatIdentifier = "vulkan-animation";
    static constexpr const char* kLegacyFormatIdentifier =
        "vulkan-engine-animation-project";

    std::string name = "Untitled Animation";
    std::string description;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    int formatVersion = kFormatVersion;

    // Legacy scene identity for snapshots/cache keys and v1 migration.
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
    std::vector<SpeechTrack> speechTracks;

    // Version 2 layer data.
    AnimationSceneRecipe sceneRecipe;
    // Optional reference to the persistent lunar body (identity, physical
    // parameters, starting coordinate); generated octree/GPU state is never
    // serialized. Written only when enabled so older projects stay byte-fit.
    LunarBodyReference lunarBody;
    // Optional reference to the persistent Earth body (identity, physical
    // parameters, orientation/rotation state, destination geodetic coordinate
    // and terrain refinement requirements); generated terrain/maps/GPU state
    // is never serialized. Written only when enabled.
    EarthBodyReference earthBody;
    AnimationCommandLog commandLog;
    AnimationSimulationConfig simulation;

    // Unknown v2 fields preserved on round-trip when they cannot be migrated.
    geojson::Value extraFields;

    AnimationSequence& activeSequence();
    const AnimationSequence& activeSequence() const;

    AnimationAssetManifest& assetManifest() { return sceneRecipe.assets; }
    const AnimationAssetManifest& assetManifest() const { return sceneRecipe.assets; }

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

    // Validation over all five layers (command registry, dependencies,
    // timeline/frame consistency, recipe no-octree policy, simulation, tracks,
    // render settings, asset basic shape). Asset file availability is checked
    // separately via validateAssetAvailability().
    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    bool validateAssetAvailability(const std::string& assetBaseDirectory,
                                   std::string* error = nullptr,
                                   std::vector<std::string>* warnings = nullptr) const;

    // Deterministic JSON serialization (v2 format; legacy v1 accepted on read).
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    // Referenced export validates required assets and writes the project.
    bool exportReferenced(const std::string& path,
                          const std::string& assetBaseDirectory,
                          std::string* error = nullptr) const;
    // Portable export copies referenced assets into `directory/assets/...`,
    // rewrites manifest paths relative to the package and writes
    // `directory/<project.vkanim>`; projectFilePathOut receives the file path.
    bool exportPortable(const std::string& directory,
                        const std::string& assetBaseDirectory,
                        std::string* projectFilePathOut = nullptr,
                        std::string* error = nullptr) const;

    // Stable project-content hash for render identity / frame cache keys
    // (includes scene identity, recipe, commands, tracks, simulation and
    // render configuration).
    uint64_t contentHash() const;

    // Canonical scene reference helpers. `.vkanim` projects point at their
    // authoritative `.vkscene` document via `scene.path` and mirror it in
    // `sceneRecipe.sceneConfiguration.sourceScene`. Bare legacy scene type
    // names (for example "wall-destruction") resolve to
    // `assets/scenes/<type>.vkscene` when present in the repository.
    static std::string canonicalSceneReferencePath(const std::string& path,
                                                   const std::string& repositoryRoot = {});
    static std::string resolveSceneReferencePath(const std::string& path,
                                                 const std::string& repositoryRoot = {});
    // Animation project library location (`assets/animations` under the
    // repository root, or `envOverride` when set).
    static std::string animationProjectDirectory(const std::string& repositoryRoot = {},
                                                 const std::string& envOverride = {});
    static std::string animationProjectPath(const std::string& fileName,
                                            const std::string& repositoryRoot = {},
                                            const std::string& envOverride = {});
    // Scene reference from `sceneRecipe.sceneConfiguration.sourceScene` when
    // present, otherwise the legacy top-level `scene.path`.
    std::string sceneReferencePath() const;
    std::string resolvedSceneReferencePath(const std::string& repositoryRoot = {}) const;
    // Sets scene.path/title/contentVersion and mirrors them into
    // `sourceScene`, preserving unrelated sceneConfiguration/sourceScene keys.
    void setSceneReference(const std::string& path, const std::string& title,
                           uint64_t contentVersion = 0,
                           const std::string& sceneType = {});
    void syncSceneSourceMetadata();

private:
    void normalize();
    bool migrateLegacy();
};

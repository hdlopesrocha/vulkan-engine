#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/animation/AnimationCameraConfig.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/animation/RenderSettings.hpp"
#include "src/core/animation/SequenceTransition.hpp"
#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/core/settings/SdfMasonryWallDestructionSettings.hpp"
#include "src/core/settings/MatrixSphereSettings.hpp"

// One named sequence (shot) of an animation project with its own duration,
// camera configuration, render settings, transition and multi-track data.
class AnimationSequence {
public:
    AnimationSequence();
    std::string name = "Sequence 01";
    double durationSeconds = 10.0;
    AnimationCameraConfig camera;
    RenderSettings renderSettings;
    SequenceTransition transition;
    // Per-sequence SDF brick-wall destruction controls (disabled by default;
    // owned and serialized with this sequence, never global to the app).
    SdfWallDestructionSettings wallDestruction;
    // Per-sequence individual-brick masonry destruction controls (disabled
    // by default; independent of the Voronoi wallDestruction block).
    SdfMasonryWallDestructionSettings realBrickDestruction;
    // Per-sequence Matrix Digital Rain Sphere logical configuration (sphere,
    // rain, glyph shadows, lens flare, camera controls); only logical values
    // and seeds are stored, never generated GPU payloads.
    MatrixSphereSettings matrixSphere;
    // Optional double-precision continuous physical camera trajectory with
    // explicit reference frames (serialized only when it has keys). Empty by
    // default so existing .vkanim projects stay byte-compatible.
    PlanetaryCameraTrajectory planetaryTrajectory;
    // Per-sequence editable 2D image/text overlay layers composited over the
    // final exported frames (default: bottom-left logo + two-line credit).
    std::vector<OverlayLayer> overlayLayers;
    std::vector<AnimationTrack> tracks;

    AnimationTrack* findTrack(const std::string& propertyId);
    const AnimationTrack* findTrack(const std::string& propertyId) const;
    // Finds or appends a track with the given default interpolation.
    AnimationTrack& ensureTrack(const std::string& propertyId,
                                InterpolationMode defaultInterpolation = InterpolationMode::Linear);
    bool removeTrack(const std::string& propertyId);

    // Evaluates every enabled track at local sequence time. `out` is cleared
    // and filled in track order.
    void evaluate(double localTimeSeconds,
                  std::unordered_map<std::string, AnimationValue>& out) const;
    bool evaluateTrack(const std::string& propertyId, double localTimeSeconds,
                       AnimationValue& out) const;
    // Evaluates the optional double-precision planetary trajectory in the
    // supplied Earth/Moon frame context (pure function of local sequence time).
    bool evaluatePlanetaryTrajectory(
        double localTimeSeconds, const PlanetaryFrameSystem& frames,
        PlanetaryCameraPose& out,
        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
};

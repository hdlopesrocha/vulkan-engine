#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/PlanetaryCameraPose.hpp"
#include "src/core/animation/PlanetaryTrajectoryKey.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryRenderOrigin.hpp"

namespace geojson { struct Value; }

// Continuous deterministic physical camera trajectory evaluated as a pure
// function of animation time. Keys store double-precision positions and
// orientations in explicit reference frames; mixed-frame segments are
// interpolated in astronomical double coordinates so a frame change never
// teleports the camera. Evaluation performs no heap allocations and never
// accumulates state: evaluating any timestamp/frame directly equals
// sequential playback.
class PlanetaryCameraTrajectory {
public:
    bool enabled = true;
    std::vector<PlanetaryTrajectoryKey> keys;

    bool empty() const { return keys.empty(); }
    void sortKeys();
    int addKey(const PlanetaryTrajectoryKey& key);

    bool validate(std::string* error = nullptr) const;
    bool evaluate(double timeSeconds, const PlanetaryFrameSystem& frames,
                  PlanetaryCameraPose& out,
                  const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool evaluateAtFrame(int64_t frameIndex, int64_t fpsNumerator,
                         int64_t fpsDenominator,
                         const PlanetaryFrameSystem& frames,
                         PlanetaryCameraPose& out,
                         const PlanetaryRenderOrigin* renderOrigin = nullptr) const;

    void writeJson(JsonWriter& writer) const;
    bool readJson(const geojson::Value& node, std::string* error = nullptr);
};

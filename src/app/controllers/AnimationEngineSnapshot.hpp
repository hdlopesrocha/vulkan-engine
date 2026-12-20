#pragma once

#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/settings/Settings.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/WindSettings.hpp"
#include "src/geometry/sdf/types/SdfBulletConfig.hpp"
#include "src/geometry/sdf/types/SdfSmokeConfig.hpp"

class MyApp;

// Consistent snapshot of the editable engine state used by the Animation
// Studio: preview playback and offline rendering lock a snapshot so concurrent
// UI edits cannot invalidate the active preview/render, and restoring leaves
// interactive rendering exactly as it was. Scene geometry/octrees are treated
// as immutable during a preview/render session.
class AnimationEngineSnapshot {
public:
    void capture(MyApp& app);
    void restore(MyApp& app) const;
    bool valid() const { return valid_; }

private:
    bool valid_ = false;
    Settings settings_;
    glm::vec3 cameraPosition_{0.0f};
    glm::quat cameraOrientation_{1.0f, 0.0f, 0.0f, 0.0f};
    float cameraSpeed_ = 512.0f;
    float cameraAngularSpeed_ = 0.785398f;
    glm::vec2 cloudWindDrift_{0.0f};
    glm::vec2 dustWindDrift_{0.0f};
    SkySettings sky_;
    CloudSettings clouds_;
    AtmosphereSettings atmosphere_;
    weather::WindSettings wind_;
    std::vector<WaterSettings> water_;
    std::string lightsBlob_;
    std::string weatherBlob_;
    std::vector<std::pair<int, bool>> layerEnabled_;
    std::vector<std::pair<int, bool>> layerImpostor_;
    std::vector<ProceduralTextureSettings> procedural_;
    SdfSmokeConfig smokeEffects_;
    SdfBulletConfig bulletEffects_;
};

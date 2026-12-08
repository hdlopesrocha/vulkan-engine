#pragma once

#include "../../Widget.hpp"
#include "../../../weather/Light.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <imgui.h>

class LightWidget : public Widget {
private:
    Light* light;

    // Sun spherical coordinates in degrees. `elevation` is measured ABOVE the
    // horizon (0 = horizon, +90 = zenith), matching the weather/season model;
    // Light::setFromSpherical stores the light direction, whose elevation has
    // the opposite sign (it points from the light toward the scene).
    float azimuth = 45.0f;   // Horizontal angle (0° = North/+Z, 90° = East/+X)
    float elevation = 45.0f; // Vertical angle (0° = horizon, 90° = zenith)

    // Light properties
    float color[3] = {1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;

    // Convert spherical coordinates to direction vector
    void updateLight();
    void calculateAnglesFromDirection();

public:
    LightWidget(Light* light);

    void render() override;
    // Draws the controls without opening a window, for the Weather widget's
    // Light tab. Also refreshes the cached angles from the live light, so
    // weather/time-of-day changes are reflected immediately.
    void renderContent();
};

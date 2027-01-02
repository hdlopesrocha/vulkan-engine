#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

namespace weather { struct MoonRuntime; }
struct MoonSettings;
struct AtmosphereSettings;

// Deterministic Moon-to-Earth coordinate/navigation test scenario. It builds
// an explicit six-stage continuous camera trajectory (A Moon-fixed surface,
// B lunar climb retaining Moon-fixed reference, C astronomical transit,
// D Earth-fixed approach, E local tangent approach above destination,
// F local tangent surface position) from an existing MoonRuntime body state.
// It is a navigation foundation fixture, not a lunar/Earth renderer.
class MoonToEarthJourney {
public:
    struct Configuration {
        PlanetaryGeodeticCoordinate lunarStart{0.0, 0.0, 0.0, kMoonPhysicalRadiusMeters};
        PlanetaryGeodeticCoordinate earthDestination{38.7, -9.1, 0.0,
                                                     kEarthPhysicalRadiusMeters};
        glm::dvec3 earthCentreAstronomical{0.0};
        glm::dquat earthOrientation{1.0, 0.0, 0.0, 0.0};
        glm::dquat moonOrientation{1.0, 0.0, 0.0, 0.0};
        std::array<double, 6> stageTimesSeconds{{0.0, 20.0, 80.0, 140.0, 170.0, 200.0}};
        double lunarLiftoffAltitudeMeters = 100000.0;
        double cruiseDistanceFromMoonMeters = 80000000.0;
        double earthApproachAltitudeMeters = 400000.0;
        double localApproachAltitudeMeters = 10000.0;
        glm::dvec3 localSurfacePosition{0.0, 0.0, 0.0};
        double fovDegrees = 55.0;
    };

    static CelestialBodyState moonBodyState(const weather::MoonRuntime& runtime,
                                            const Configuration& config);
    static CelestialBodyState earthBodyState(const Configuration& config);
    static void configureFrameSystem(PlanetaryFrameSystem& frames,
                                     const weather::MoonRuntime& runtime,
                                     const Configuration& config);
    static PlanetaryCameraTrajectory buildTrajectory(
        const weather::MoonRuntime& runtime, const Configuration& config,
        std::string* error = nullptr);
};

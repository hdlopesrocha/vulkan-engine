# `src/world/planetary/` API

## `MoonToEarthJourney.hpp`

```cpp
namespace weather { struct MoonRuntime; }
struct MoonSettings;
struct AtmosphereSettings;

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
```

`buildTrajectory` returns an enabled trajectory with six keys ordered by
`stageTimesSeconds` on success; on validation/configuration failure it writes a
diagnostic to `error` (when non-null) and returns a trajectory with no keys.
All stages use `InterpolationMode::EaseInOut`. `stageTimesSeconds` drives the
six stage timestamps in order: A surface, B lunar liftoff, C astronomical
cruise, D Earth-fixed approach, E local tangent approach, F local surface.
